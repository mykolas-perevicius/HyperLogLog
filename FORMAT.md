# HLL1 saved sketch

Each offset is zero-based. An image contains exactly 17 + m bytes, where
m = 2^p. All integers are unsigned. There is no padding or trailing data.

| Offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 1 | ASCII H (0x48) |
| 1 | 1 | ASCII L (0x4c) |
| 2 | 1 | ASCII L (0x4c) |
| 3 | 1 | Version as ASCII **1** (0x31) |
| 4 | 1 | Precision p, from 6 through 16 |
| 5–12 | 8 | Seed, least significant byte first |
| 13 through 12 + m | m | One rank per bucket in ascending index order, including empty buckets |
| 13 + m through 16 + m | 4 | FNV-1a 32-bit checksum, least significant byte first |

Start the checksum at 2166136261. For each preceding byte in order, XOR it
into the accumulator and multiply by 16777619 modulo 2^32. Check the length
and precision before reading the ranks. Reject unknown versions, bad checksums
and ranks greater than 65 − p. A checksum provides no authentication.

## How to add compatible keys

Version 1 fixes the hash and rank convention, even for an implementation with
different in-memory storage. Hash identical bytes on each machine. Pick a
shared byte order for numbers before calling the library. Passing a pointer
to a native integer can give a different key on a different CPU.

All operations below wrap to 64 bits. Shifts fill with zero.

```text
h = 14695981039346656037
for each input byte b:
    h = (h XOR b) * 1099511628211
h = h XOR (seed * 0x9e3779b97f4a7c15)
h = (h XOR (h >> 30)) * 0xbf58476d1ce4e5b9
h = (h XOR (h >> 27)) * 0x94d049bb133111eb
h = h XOR (h >> 31)
```

The bucket is h modulo m. Shift h right by p. Its trailing zero count plus
one is the rank, or 65 − p for a zero remainder after shifting. Rank zero
marks an unused bucket. Retain the maximum rank seen per bucket. Merge only
sketches with the same version, precision and seed.

## Compatibility test

[tests/fixtures/v1.hll](tests/fixtures/v1.hll) is the 81-byte output from
commit 0f4ed23 at p = 6 with seed 0x0123456789abcdef. It ends in checksum
bytes `a0 92 28 38`. The keys in order were the empty string, alpha, beta,
the three bytes `61 00 62`, alpha, gamma, delta, epsilon, zeta, eta and theta.
All words use ASCII without terminators.

Keep this file unchanged. The library test loads it, independently rebuilds
the sketch, compares the bytes and continues adding to both. Future writers
that introduce another version should add a fixture, retain this read test
and check the decoded ranks even if new writes use a different encoding.
