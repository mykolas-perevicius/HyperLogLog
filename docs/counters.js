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

// The two data views mirror hll.c with p=12 and seed zero.
class Sketch {
  constructor() {
    this.regs = new Uint8Array(4096);
  }

  add(bytes) {
    let h = 14695981039346656037n;
    for (const b of bytes)
      h = BigInt.asUintN(64, (h ^ BigInt(b)) * 1099511628211n);
    this.addFNV(h);
  }

  addFNV(h) {
    h = BigInt.asUintN(64, (h ^ (h >> 30n)) * 0xbf58476d1ce4e5b9n);
    h = BigInt.asUintN(64, (h ^ (h >> 27n)) * 0x94d049bb133111ebn);
    h ^= h >> 31n;
    const i = Number(h & 4095n);
    let rest = h >> 12n,
      rank = 1;
    while (rank <= 52 && !(rest & 1n)) {
      rank++;
      rest >>= 1n;
    }
    this.regs[i] = Math.max(this.regs[i], rank);
  }

  merge(other) {
    for (let i = 0; i < this.regs.length; i++)
      this.regs[i] = Math.max(this.regs[i], other.regs[i]);
  }

  estimate() {
    const m = this.regs.length,
      count = new Uint32Array(54);
    for (const r of this.regs) count[r]++;
    return Sketch.histogram(count, m);
  }

  static histogram(count, m) {
    if (count[0] === m) return 0;
    let x = 1 - count[53] / m,
      weight = 1,
      last,
      tau = 1 - x;
    if (!x) tau = 0;
    else
      do {
        last = tau;
        x = Math.sqrt(x);
        weight /= 2;
        tau -= weight * (1 - x) ** 2;
      } while (last !== tau);
    let z = (m * tau) / 3;
    for (let k = 52; k > 0; k--) z = (z + count[k]) / 2;
    x = count[0] / m;
    let sigma = x;
    weight = 1;
    do {
      last = sigma;
      x *= x;
      sigma += x * weight;
      weight *= 2;
    } while (last !== sigma);
    return (m * m) / (2 * Math.LN2 * (z + m * sigma));
  }
}
if (typeof module !== "undefined")
  module.exports = { Counters, rank32, Sketch };
