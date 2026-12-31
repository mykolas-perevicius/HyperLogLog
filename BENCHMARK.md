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

## Apache DataSketches 5.2.0

We compared the [Apache DataSketches Python package](https://pypi.org/project/datasketches/5.2.0/)
using its HLL_4 mode and compact serialization with this library's HLL1
format. Both had p = 12 (4,096 buckets). Each received the same 32 streams
of unique ASCII strings, formatted as trial/key with trials 0–31 and keys
1 through N. Neither sketch was merged. Each used its own native hash and
estimator. The library used seed zero. Exact counts follow from the key
construction. RMS is relative to the exact count. Bytes are mean serialized
lengths across trials, not peak RAM or memory allocator sizes.

| Keys | Our RMS % | Apache RMS % | Our bytes | Apache bytes |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 0.1232 | 0.0000 | 4,113 | 52.0 |
| 100 | 0.9784 | 0.0000 | 4,113 | 412.0 |
| 1,000 | 1.3824 | 0.7528 | 4,113 | 2,088.4 |
| 10,000 | 1.3218 | 0.8492 | 4,113 | 2,090.4 |
| 100,000 | 1.4034 | 1.0876 | 4,113 | 2,093.4 |

**We lost on both error and saved size at every checkpoint.** HLL1 always
saves one byte per bucket, even when sparse in memory. Apache uses compact
storage for small sets and packs most dense ranks into four bits. Zero at
the displayed precision does not guarantee exact counts. This test does
not measure speed or isolate the effect of the estimator from the hash.

Reproduce on Linux with Python 3.12 in a virtual environment.

```sh
python -m pip install datasketches==5.2.0
cc -O2 -std=c11 -shared -fPIC hll.c -lm -o libhll.so
python tests/compare.py ./libhll.so
```

## Overlap and error ranges

`bash tests/check.sh` runs [256 deterministic randomized trials](tests/accuracy.c)
with two sets per trial, independent trial seeds and p = 12. Set sizes range
from 40,000 to 89,999. The keys are integer ranges whose lengths and overlap
are known exactly. For the 512 input sets the relative RMS error was **1.652%**.
For the 256 unions it was **1.550%**. Both are close to the large-count HLL
standard error of 1.04 / √4096 = **1.625%**. This formula describes typical
single-sketch error. It does not apply directly to intersections.

| Shared fraction of smaller set | Raw intersection RMSE, items | RMS estimated standard error, items | Approx. 95% range covered truth | Mean absolute relative error after clipping |
| --- | ---: | ---: | ---: | ---: |
| Up to 1%, nonzero | 1,622.9 | 1,562.1 | 126/128 | 788.7% |
| 25–75% | 1,110.8 | 1,064.3 | 118/128 | 3.3% |

For each of 64 groups, omit buckets whose index modulo 64 matches the
group. Recompute A, B and their union on the remaining buckets and scale
each by 64/63. Let t be the resulting 64 differences A + B − union.
The estimated variance is 63/64 times the sum of squared deviations of t
from its mean. This preserves the dependence between estimates. Coverage
uses the clipped point estimate and unrounded radius of 1.96 standard
errors. The displayed range rounds outward. Estimates and uncertainty can
both be wrong, especially with few nonempty registers. The high relative
error in the first row includes cases with only a handful of shared keys.

### Streaming check

A 1 GiB test file contains 1,048,576 unique eight-digit decimal IDs starting
at 00000000, each followed by a comma, 1,014 x characters and one line break.
Both the CLI and the JavaScript parser estimated **1,083,536** (+3.33%) on
column 1 without a header. This single stream exceeds the typical error.
The disk-backed Node run sampled about 49 MiB peak resident memory at slice
boundaries with a 64 MiB V8 old-space limit. This measures the process in
one environment, not browser memory. Reproduce on an existing test file with
`node --max-old-space-size=64 tests/large.js FILE`. The Chromium Actions
test creates the fixture and checks the size and number of browser reads.
