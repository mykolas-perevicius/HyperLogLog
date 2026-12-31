// No DOM access. Node tests feed the same parser and estimator as the page.
const TableSketch =
  typeof module === "undefined" ? Sketch : require("./counters.js").Sketch;
const chunkSize = 65536;
const exactLimit = 4 * 1024 * 1024;

function guessSeparator(bytes) {
  let comma = 0,
    tab = 0,
    quoted = false;
  for (const c of bytes) {
    if (c === 34) quoted = !quoted;
    if (quoted) continue;
    if (c === 10 || c === 13) break;
    if (c === 44) comma++;
    if (c === 9) tab++;
  }
  return tab > comma ? 9 : 44;
}

// Byte-level state survives chunk boundaries, including "" and CRLF pairs.
class Records {
  constructor(separator, sink) {
    this.sep = separator;
    this.sink = sink;
    this.field = 1;
    this.state = "start";
    this.rows = 0;
    this.width = 0;
  }
  end() {
    this.width = Math.max(this.width, this.field);
    this.sink.row(this.field, ++this.rows);
    this.pending = false;
    this.field = 1;
    this.state = "start";
  }
  push(bytes, preview = false) {
    for (let i = 0; i < bytes.length; i++) {
      let c = bytes[i];
      const skip = this.cr && c === 10;
      this.cr = c === 13;
      if (skip) continue;
      if (this.cr) c = 10;
      this.pending = true;
      if (this.state === "quoted") {
        if (c === 34) {
          this.state = "closed";
          continue;
        }
      } else if (c === this.sep || c === 10) {
        if (c === 10) {
          this.end();
          if (preview) return;
        } else {
          this.field++;
          this.state = "start";
        }
        continue;
      } else if (c === 34) {
        if (this.state === "plain")
          throw new Error("Quote in unquoted field. Check the delimiter.");
        const escaped = this.state === "closed";
        this.state = "quoted";
        if (!escaped) continue;
      } else {
        if (this.state === "closed")
          throw new Error(
            "Unexpected text after a quote. Check the delimiter.",
          );
        this.state = "plain";
      }
      this.sink.byte(this.field, c, this.rows);
    }
  }
  finish() {
    if (this.state === "quoted") throw new Error("Unclosed quoted field.");
    if (this.pending) this.end();
  }
}

function stripBOM(bytes) {
  return bytes[0] === 239 && bytes[1] === 187 && bytes[2] === 191
    ? bytes.subarray(3)
    : bytes;
}

function previewColumns(bytes, sep) {
  const fields = [];
  const parser = new Records(sep, {
    byte(i, c) {
      if (i > 128) return;
      const name = (fields[i - 1] ??= []);
      if (name.length < 100) name.push(c);
    },
    row(width) {
      fields.length = Math.min(128, width);
    },
  });
  parser.push(bytes, true);
  const length = parser.rows ? fields.length : Math.min(128, parser.field);
  const decoder = new TextDecoder();
  return Array.from({ length }, (_, i) =>
    decoder.decode(Uint8Array.from(fields[i] || [])),
  );
}

class ColumnCount {
  constructor(index) {
    this.index = index;
    this.sketch = new TableSketch();
    this.exact = new Set();
    this.decoder = new TextDecoder("utf-8", { ignoreBOM: true, fatal: true });
    this.buffer = new Uint8Array(256);
    this.bytes = 0;
    this.length = 0;
    this.accepted = 0;
    this.rows = 0;
    this.shared = 0;
  }
  stopExact() {
    this.lower = this.exact.size;
    this.exact = null;
    this.buffer = null;
  }
  byte(c) {
    if (!this.length) this.hash = 14695981039346656037n;
    this.hash = BigInt.asUintN(64, (this.hash ^ BigInt(c)) * 1099511628211n);
    if (this.exact) {
      if (this.length === 1048576) this.stopExact();
      else {
        if (this.length === this.buffer.length) {
          const next = new Uint8Array(this.length * 2);
          next.set(this.buffer);
          this.buffer = next;
        }
        this.buffer[this.length] = c;
      }
    }
    this.length++;
  }
  end() {
    this.rows++;
    if (!this.length) return;
    this.accepted++;
    this.sketch.addFNV(this.hash);
    if (this.exact) {
      const key = this.decoder.decode(this.buffer.subarray(0, this.length));
      if (!this.exact.has(key)) {
        if (this.bytes + this.length > exactLimit || this.exact.size >= 100000)
          this.stopExact();
        else {
          this.exact.add(key);
          this.bytes += this.length;
          if (this.peer?.exact?.has(key)) this.shared++;
        }
      }
    }
    this.length = 0;
  }
}

// One bounded slice per read, even if the entire file is one quoted field.
async function scanTable(
  file,
  sep,
  header,
  counts,
  onProgress = () => {},
  cancelled = () => false,
) {
  const decoder = new TextDecoder("utf-8", { fatal: true });
  const parser = new Records(sep, {
    byte(field, c, rows) {
      if (header && rows === 0) return;
      for (let i = 0; i < counts.length; i++) {
        if (counts[i].index === field) counts[i].byte(c);
      }
    },
    row(width, number) {
      if (!header || number > 1) for (const counter of counts) counter.end();
    },
  });
  for (let pos = 0; pos < file.size; pos += chunkSize) {
    if (cancelled()) return;
    const bytes = new Uint8Array(
      await file.slice(pos, pos + chunkSize).arrayBuffer(),
    );
    if (cancelled()) return;
    try {
      decoder.decode(bytes, { stream: pos + bytes.length < file.size });
    } catch {
      throw new Error("Invalid UTF-8 text.");
    }
    // Short files still need enough samples for a useful convergence plot.
    const step = Math.min(chunkSize, Math.max(512, Math.ceil(file.size / 48)));
    for (let i = 0; i < bytes.length; i += step) {
      const end = Math.min(bytes.length, i + step);
      const part = bytes.subarray(i, end);
      parser.push(pos + i ? part : stripBOM(part));
      onProgress(pos + end);
    }
  }
  parser.finish();
  if (counts.some((c) => c.index > parser.width))
    throw new Error("Column not found. Check the delimiter and number.");
}

// Paired delete-group jackknife, using the same bucket groups as hll.c.
function intersection(a, b) {
  const union = new TableSketch();
  union.merge(a);
  union.merge(b);
  const x = a.estimate(),
    y = b.estimate(),
    u = union.estimate();
  const m = a.regs.length,
    n = m - m / 64;
  const samples = new Float64Array(64);
  for (const s of [a, b, union]) {
    const total = new Uint32Array(54);
    for (const rank of s.regs) total[rank]++;
    for (let g = 0; g < 64; g++) {
      const bins = total.slice();
      for (let j = g; j < m; j += 64) bins[s.regs[j]]--;
      samples[g] +=
        ((s === union ? -1 : 1) * TableSketch.histogram(bins, n) * m) / n;
    }
  }
  const mean = samples.reduce((v, t) => v + t, 0) / 64;
  const se = Math.sqrt(
    (samples.reduce((v, t) => v + (t - mean) ** 2, 0) * 63) / 64,
  );
  const value = Math.max(0, Math.min(x, y, x + y - u));
  return {
    x,
    y,
    u,
    value,
    se,
    low: Math.floor(Math.max(0, value - 1.96 * se)),
    high: Math.ceil(value + 1.96 * se),
  };
}

if (typeof module !== "undefined")
  module.exports = {
    scanTable,
    ColumnCount,
    guessSeparator,
    stripBOM,
    previewColumns,
    intersection,
  };
