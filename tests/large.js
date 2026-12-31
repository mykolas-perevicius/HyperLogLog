// Optional disk-backed stress check. Run with node --max-old-space-size=64.
const fs = require("node:fs");
const { ColumnCount, scanTable } = require("../docs/tables.js");

async function main() {
  const file = await fs.promises.open(process.argv[2], "r");
  const { size } = await file.stat();
  let reads = 0,
    peak = 0;
  const source = {
    size,
    slice(start, end) {
      if (end - start > 65536) throw Error("oversized read");
      return {
        async arrayBuffer() {
          const bytes = new Uint8Array(Math.min(end, size) - start);
          const r = await file.read(bytes, 0, bytes.length, start);
          if (r.bytesRead !== bytes.length) throw Error("short read");
          reads++;
          return bytes.buffer;
        },
      };
    },
  };
  const column = new ColumnCount(1);
  await scanTable(source, 44, false, [column], () => {
    peak = Math.max(peak, process.memoryUsage().rss);
  });
  await file.close();
  console.log({
    size,
    reads,
    peakBytes: peak,
    rows: column.rows,
    exact: column.exact?.size,
    estimate: column.sketch.estimate(),
  });
}
main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
