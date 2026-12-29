# Count Lab

Open [docs/index.html](docs/index.html) locally with `counters.js` beside it.
No build, dependencies or external requests. Try changing the duplicate share
while keeping the seed fixed. Replay shows the same stream again.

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

## Run

With Bash, GCC and a C11 toolchain, run `bash run_demos.sh` for all five demos
and logs, or build one with `gcc -std=c11 -Wall -Wextra hll_demo.c -lm -o hll_demo`
and run `./hll_demo`. The demos use seed 1.

Run `bash tests/check.sh` on Linux with GCC, AddressSanitizer, UBSan and
Node.js 18+ to reproduce the checks and table.

## Measured relative error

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
