# HyperLogLog benchmark

Run from the repository root with assertions enabled.

```sh
gcc -std=c11 -O3 -Wall -Wextra -Wpedantic -Werror tests/bench.c hll.c -lm -o bench
./bench
```

One run on Linux x86-64, AMD EPYC 9V74, GCC 14.2.0. Each precision
uses 32 streams with seeds 1 through 32. Every prefix consists of the
integers 1 through N, giving an exact distinct count by construction.
The original implementation in counters.h hashes uint32 values. The
library hashes the same numbers encoded as native little-endian uint64
bytes on this host. Both get the same register budget.

RMS is 100 times the square root of the mean squared relative error.
These are sampled outcomes, not guarantees. Throughput is cumulative
millions of updates per process CPU second measured with clock(), including
hashing and storage growth, excluding initial creation, estimates, file I/O
and serialization. Short timings below 10,000 keys are omitted. This is
a single-threaded shared machine measurement and rates vary between runs.
It does not predict CLI throughput for long lines.

| p | Exact | Original RMS % | Library RMS % | Original M/s | Library M/s |
|--:|--:|--:|--:|--:|--:|
| 8 | 1 | 0.1958 | 0.1951 | — | — |
| 8 | 10 | 3.5067 | 4.5391 | — | — |
| 8 | 100 | 4.8704 | 3.7187 | — | — |
| 8 | 1,000 | 5.1849 | 5.1680 | — | — |
| 8 | 10,000 | 5.0242 | 5.6829 | 67.88 | 21.25 |
| 8 | 100,000 | 7.0561 | 6.0057 | 78.06 | 29.46 |
| 8 | 1,000,000 | 7.0863 | 6.8680 | 67.48 | 30.65 |
| 8 | 10,000,000 | 6.5994 | 4.9889 | 70.95 | 29.87 |
| 10 | 1 | 0.0489 | 0.0482 | — | — |
| 10 | 10 | 2.4473 | 2.9771 | — | — |
| 10 | 100 | 2.5848 | 2.2834 | — | — |
| 10 | 1,000 | 2.8725 | 2.8141 | — | — |
| 10 | 10,000 | 2.7462 | 3.1497 | 84.25 | 30.06 |
| 10 | 100,000 | 2.7952 | 3.6144 | 62.67 | 19.16 |
| 10 | 1,000,000 | 2.4870 | 3.5977 | 70.76 | 28.70 |
| 10 | 10,000,000 | 3.3841 | 3.0237 | 71.92 | 29.66 |
| 12 | 1 | 0.0122 | 0.0116 | — | — |
| 12 | 10 | 0.1223 | 0.1232 | — | — |
| 12 | 100 | 1.0788 | 1.2626 | — | — |
| 12 | 1,000 | 1.1598 | 1.2962 | — | — |
| 12 | 10,000 | 2.8285 | 1.4094 | 61.19 | 18.97 |
| 12 | 100,000 | 1.8660 | 2.0172 | 66.82 | 27.25 |
| 12 | 1,000,000 | 1.3638 | 1.8261 | 68.29 | 32.33 |
| 12 | 10,000,000 | 2.0358 | 1.4611 | 77.57 | 33.69 |
| 14 | 1 | 0.0031 | 0.0024 | — | — |
| 14 | 10 | 0.0305 | 0.0315 | — | — |
| 14 | 100 | 0.7125 | 0.7555 | — | — |
| 14 | 1,000 | 0.5206 | 0.6618 | — | — |
| 14 | 10,000 | 0.6769 | 0.5296 | 82.14 | 23.66 |
| 14 | 100,000 | 0.8281 | 0.9093 | 65.79 | 29.08 |
| 14 | 1,000,000 | 0.8290 | 0.8501 | 69.72 | 28.65 |
| 14 | 10,000,000 | 0.8545 | 0.7940 | 69.79 | 28.04 |
