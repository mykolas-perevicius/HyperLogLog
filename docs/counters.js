// 32-bit operations mirror counters.h. The low p bits select a bucket.
function hash32(key, seed) {
  let h = (Math.imul(key, 0x9e3779b9) + seed) | 0;
  h = Math.imul(h ^ (h >>> 16), 0x85ebca6b);
  h = Math.imul(h ^ (h >>> 13), 0xc2b2ae35);
  return (h ^ (h >>> 16)) >>> 0;
}

function rank32(h, p) {
  const x = h >>> p;
  return x ? 32 - Math.clz32(x & -x) : 33 - p;
}

class Counters {
  constructor(p, seed) {
    this.p = p;
    this.seed = seed;
    this.events = 0;
    this.morris = new Uint8Array(1);
    this.bits = new Uint32Array(1 << (p - 2));
    // Identical updates for LogLog and HLL. Charge each for its own copy.
    this.regs = new Uint8Array(1 << p);
  }

  add(key) {
    let c = this.morris[0],
      seed = this.seed;
    const event = ++this.events;
    while (c > 32 && !hash32(event, seed)) {
      seed += 32;
      c -= 32;
    }
    if (c <= 32 && rank32(hash32(event, seed), 0) > c) this.morris[0]++;

    const h = hash32(key, this.seed);
    this.bits[h & (this.bits.length - 1)] |= 1 << (rank32(h, this.p - 2) - 1);
    const j = h & (this.regs.length - 1);
    this.regs[j] = Math.max(this.regs[j], rank32(h, this.p));
  }

  estimates() {
    const b = this.bits.length,
      m = this.regs.length;
    let zeros = 0,
      firstMissing = 0;
    for (const word of this.bits) {
      zeros += word === 0;
      firstMissing += rank32(~word, 0) - 1;
    }
    const fm =
      zeros * 10 >= b
        ? b * Math.log(b / zeros)
        : (b * 2 ** (firstMissing / b)) / 0.77351;

    let empty = 0,
      sum = 0,
      inverse = 0;
    for (const r of this.regs) {
      empty += r === 0;
      sum += r;
      inverse += 2 ** -r;
    }
    const small = (raw) =>
      empty && raw <= 2.5 * m ? m * Math.log(m / empty) : raw;
    const alpha = m === 64 ? 0.709 : 0.7213 / (1 + 1.079 / m);
    return [
      2 ** this.morris[0] - 1,
      fm,
      small(0.39701 * m * 2 ** (sum / m)),
      small((alpha * m * m) / inverse),
    ];
  }
}

if (typeof module !== "undefined") module.exports = { Counters, rank32 };
