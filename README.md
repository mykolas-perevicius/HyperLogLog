# Count Lab

Open [the demo](docs/index.html) with `counters.js` beside it. No build,
dependencies or external requests. **Compare** replays four algorithms.
**Your text** counts distinct lines locally with both a Set and a 4 KiB
HyperLogLog sketch. **Merge sites** lets you change the overlap between
two simulated audiences and watch the registers combine.

The browser accepts up to 4 MiB of UTF-8 to limit memory for the exact count.
The browser normalizes CRLF, CR and LF to one line break. The CLI retains
CR for bytewise compatibility with sort. For larger files use the streaming CLI.

## Count lines and merge sketches

Build on Linux with a C11 compiler and POSIX tools.

```sh
cc -std=c11 -O3 -Wall -Wextra cli.c hll.c -lm -o hll
printf 'red\nblue\nblue\n' | ./hll count --compare -o a.hll
printf 'blue\ngreen\n' > colors.txt
./hll count -p 12 -o b.hll colors.txt
./hll merge -o both.hll a.hll b.hll
./hll merge both.hll
```

The first output line is the rounded estimate. Omit the input path or use
`-` for stdin. Each line is a byte string excluding its LF. Spaces, case,
empty lines and an unterminated final line count. Normal operation keeps the
sketch and one line buffer. `--compare` also uses temporary files and runs
`LC_ALL=C sort -u` for the exact result and signed error. Output files
must be new. Use the same precision and seed for every sketch in a merge.
The CLI defaults to p = 12 and seed zero.

## Use the library

Compile [hll.c](hll.c) with your program, include [hll.h](hll.h) and link
with `-lm`. Create a sketch with `hll_create(p, seed)` for p from 6 to 16.
Pass bytes and length to `hll_add`. Read the unrounded `hll_estimate`.
`hll_merge(dst, src)` takes the maximum of corresponding registers. A key
seen by both sides makes the same update twice, so the result equals a
single pass over the union. Check return values and free sketches with
`hll_free`. If allocation fails during a merge, the destination may contain
partial updates. Retry the same merge after addressing the failure.

The hash folds bytes with FNV-1a, mixes in the seed and applies the SplitMix64
finalizer. The low p bits choose one of m = 2ᵖ buckets. The rest give the
position of the first one, starting at 1. Sorted 4-byte index/rank pairs grow
until the next allocation would cost m bytes or exceed 512 entries. Then the
sketch switches to one byte per bucket.

For persistence, allocate `hll_size(s)` bytes, pass that buffer and length
to `hll_save`, and use `hll_load` to create an independent copy. The [HLL1
format](FORMAT.md) always stores all m ranks plus 17 bytes of metadata and checksum.
The checksum catches accidental damage. Sketches omit raw keys but can
still reveal information about membership. Treat them as sensitive.

### Intersection and differences

Call `hll_compare(a, b, &result)` with an `hll_comparison result`. The
function leaves both inputs alone and returns false for incompatible inputs,
allocation failure or saturation. On success, read `intersection`, `a_only`
(A minus B) and `b_only` (B minus A). The library estimates the union U
from a merged copy and clamps U between the larger count and the sum.
Intersection is A + B − U. The differences are U − B and U − A.

**Small overlaps can disappear in the noise.** Even disjoint sets may
produce a positive estimate. Check `intersection_uncertain`,
`a_only_uncertain` and `b_only_uncertain` before using a result. Each
flag marks a value smaller than twice 1.04/√m times the sum of the counts
in its subtraction. These correlated estimates make this a rough warning,
not a confidence interval. Use exact data when a small difference matters.

C++ callers include the same header and link against the C object file.
See [the example](tests/client.cpp).

### Why empty buckets matter

The library and the two new views use the improved raw estimator from
Otmar Ertl, [*New cardinality estimation algorithms for HyperLogLog sketches*](https://arxiv.org/abs/1702.01284)
(2017). Let C[k] count registers at rank k and q = 64 − p. The estimate is

```text
Z = m σ(C[0]/m) + Σ(k=1..q) C[k] / 2ᵏ + m τ(1 − C[q+1]/m) / 2ᑫ
estimate = m² / (2 ln(2) Z)
```

The middle term gives small ranks more weight. Empty registers tell us how
much of the space has yet to be hit. Sigma uses that fraction to correct
the low end. Tau corrects the opposite extreme where all q bits were zero
and we cannot observe a higher rank. Both series stop when the next term
no longer changes the floating-point sum. This keeps one formula across
the old switch from linear counting to the harmonic estimate. An empty
sketch returns zero and a fully saturated one returns infinity.

### Error and speed

[Full benchmark and reproduction steps](BENCHMARK.md) · 32 seeds per row.
Errors are relative RMS percentages. Rates are millions of integer keys
hashed and added per CPU second. The original uses a specialized 32-bit
integer hash. The library reads eight bytes through its general byte API.

| p | Exact keys | Original RMS | Library RMS | Original M/s | Library M/s |
|--:|--:|--:|--:|--:|--:|
| 12 | 10,000 | 2.83% | 1.41% | 61.19 | 18.97 |
| 12 | 100,000 | 1.87% | 2.02% | 66.82 | 27.25 |
| 8 | 10,000,000 | 6.60% | 4.99% | 70.95 | 29.87 |
| 10 | 10,000,000 | 3.38% | 3.02% | 71.92 | 29.66 |
| 12 | 10,000,000 | 2.04% | 1.46% | 77.57 | 33.69 |
| 14 | 10,000,000 | 0.85% | 0.79% | 69.79 | 28.04 |

The library was slower throughout. It improved error near the old transition
at p = 12, but the original won at several other sizes. Hashes also changed,
so these measurements compare complete implementations.

[Apache DataSketches 5.2.0](BENCHMARK.md#apache-datasketches-520) had lower
RMS error and smaller saved sketches at all five sizes in our comparison.

## Original four-way comparison

- **Morris** counts events. A counter at level k advances with probability
  2⁻ᵏ and estimates 2ᵏ − 1. The coin demo uses the same rule in a wider integer.
- **Flajolet–Martin** uses stochastic averaging (PCSA). Hash bits pick a
  32-bit bitmap and the trailing zero count picks a bit. The average position
  of the first missing bit estimates the logarithm of the distinct count.
- **LogLog** keeps the largest one-based bit position per bucket and takes
  a scaled geometric mean of the corresponding powers of two.
- **HyperLogLog** uses the same registers with a scaled harmonic mean to
  reduce the influence of unusually high values.

The distinct counters use empty buckets for small counts. The memory budget
covers each sketch independently. Morris always uses one byte. LogLog and
HyperLogLog use one byte per register. The page draws the first 32 buckets
and up to 16 levels per bucket.

### Run

With Bash, GCC and a C11 toolchain, run `bash run_demos.sh` for all five demos
and logs, or build one with `gcc -std=c11 -Wall -Wextra hll_demo.c -lm -o hll_demo`
and run `./hll_demo`. The demos use seed 1.

Run `bash tests/check.sh` on Linux with GCC, AddressSanitizer, UBSan and
Node.js 18+ to reproduce the checks and table.
For the page suite install Python Playwright 1.62.0 and run
`python -m playwright install --with-deps chromium firefox webkit`, then
`python tests/browser.py`. Pass an engine name to run only that engine.
The suite serves two files from disk, rejects outside requests, and checks
all views at desktop size and 402×874 with touch.

### Measured relative error

Root mean square of (estimate / exact − 1) over seeds 1–512, each with
32,768 unique integer keys. Morris sees the same number of events in every row.

| Budget | Morris (1 B) | FM / PCSA | LogLog | HyperLogLog |
| ---: | ---: | ---: | ---: | ---: |
| 64 B | 65.14% | 20.18% | 16.12% | 13.49% |
| 256 B | 65.14% | 9.64% | 8.13% | 6.38% |
| 1,024 B | 65.14% | 4.85% | 3.71% | 3.21% |

The tests compare C and JavaScript at 0, 1, 100 and 32,768 keys.
They allow 15% relative variation around the published large-sample standard
errors of about 1/√2 for base-two Morris, 0.78/√b for b FM bitmaps,
and 1.30/√m and 1.04/√m for m LogLog and HyperLogLog registers.
This tolerance is a regression check. Individual streams can miss by much more.

Sources include Morris, *Counting Large Numbers of Events in Small Registers*
(1978), Flajolet and Martin, *Probabilistic Counting Algorithms for Data Base
Applications* (1985), Durand and Flajolet, *Loglog Counting of Large
Cardinalities* (2003), and Flajolet et al., *HyperLogLog* (2007).
