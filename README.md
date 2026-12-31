# Count Lab

Open [the demo](docs/index.html) with `counters.js` and `tables.js` beside it.
No build, external requests or third-party runtime code.

- **Compare** replays the same stream through four counters.
- **Your text** accepts pasted lines or a UTF-8 file up to 4 MiB.
- **Your file** streams a local CSV or TSV in 64 KiB slices. Select a column
  and watch the exact and estimated counts as the file loads.
- **Overlap** compares two columns in one file or a column from each of two
  files. Try 1% in the live example to see how the error can exceed the overlap.

### What counts as a value?

Columns start at 1. By default the first record supplies headers. Choose
**Data** or pass `--no-header` to include it. The delimiter guess counts
unquoted commas and tabs in the first record, looking at most 64 KiB ahead.
Ties favor comma. Override the guess if the preview looks wrong. The page
lists up to 128 columns and accepts a column number beyond the preview.

Both parsers accept UTF-8, remove a leading file BOM in table mode, and
normalize CRLF, CR and LF to LF, including within quoted fields. Enclose
a field in double quotes to include a delimiter or line break. Double a
quote inside a quoted field. Other characters after a closing quote cause
an error. Empty fields (including quoted empty strings) and missing columns
in short rows are skipped. Spaces, case and literal strings such as NULL
are significant. Invalid UTF-8 and malformed quoting fail the table scan.

There is no file-size cap in table mode. The page keeps exact values per
column until the next insertion would exceed 100,000 distinct strings or
4 MiB of unique UTF-8 bytes. A selected field longer than 1 MiB also stops
that exact count. The page releases the set, labels the last exact count
as partial, and continues hashing. These are payload limits, not limits on
total browser RAM. A single large field is hashed incrementally. The
running chart samples counts by input bytes. System and browser limits
still apply.

## CLI

Build on Linux with a C11 compiler and POSIX tools.

```sh
cc -std=c11 -O3 -Wall -Wextra cli.c hll.c -lm -o hll
./hll --help
./hll count --column 2 --compare visits.csv
./hll count --column 1 --delimiter tab --no-header < ids.tsv
./hll overlap --column 2 --column-b 3 visits.csv
./hll overlap --column 1 --column-b 2 - previous.tsv < current.csv
./hll overlap a.txt b.txt
printf 'red\nblue\nblue\n' | ./hll count --compare -o a.hll
printf 'blue\ngreen\n' | ./hll count -o b.hll
./hll overlap --sketches a.hll b.hll
./hll merge -o both.hll a.hll b.hll
```

Use `-` for stdin once. One input with two column numbers scans both in
one pass. Two inputs use the same column number unless `--column-b` is
given. Each file gets its own delimiter guess. Use `--delimiter comma` or
`--delimiter tab` and optionally `--delimiter-b` to override. The header
setting applies to both files. Without a column, each line is a key including
empty lines and an unterminated last line. Unlike table mode, plain line
mode keeps BOM bytes. CR and CRLF now match the browser's LF normalization.

The CLI and page use p = 12 and seed zero by default. Output files must
be new. With overlap, `-o` saves the union. For saved sketches use the same
precision and seed. Only `count --compare` spools keys to temporary files
and runs `LC_ALL=C sort -u` for an exact result. Table keys are hex encoded
for sorting so embedded line breaks stay inside one record. Exit status is
0 for success, 1 for input or system errors and 2 for invalid usage.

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

For a numerical range, `hll_intersection_se(a, b)` estimates the standard
error of A + B − U. The page and CLI show the nonnegative intersection
estimate plus or minus 1.96 times this error, clipped at zero and rounded
outward. The 64-group jackknife removes matching buckets from all three
estimates together to capture their correlation. The normal approximation
is rough, especially for tiny sets and near zero. A positive estimate with
a lower endpoint of zero is weak evidence of overlap. See the
[measured coverage](BENCHMARK.md#overlap-and-error-ranges).

C++ callers include the same header and link against the C object file.
See [the example](tests/client.cpp).

### Why empty buckets matter

The library and the data views use the improved raw estimator from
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
The suite serves three files from disk, rejects outside requests, and checks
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
