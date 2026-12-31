"""Compare equal input bytes and precision using the public serialization APIs."""
import ctypes as c
from importlib.metadata import version
from math import sqrt
from statistics import mean
import sys

from datasketches import hll_sketch, tgt_hll_type

assert version("datasketches") == "5.2.0"
lib = c.CDLL(sys.argv[1])


def bind(name, result, *args):
    function = getattr(lib, name)
    function.argtypes = args
    function.restype = result
    return function


ptr = c.c_void_p
create = bind("hll_create", ptr, c.c_uint, c.c_uint64)
add = bind("hll_add", c.c_bool, ptr, ptr, c.c_size_t)
size = bind("hll_size", c.c_size_t, ptr)
save = bind("hll_save", c.c_bool, ptr, ptr, c.c_size_t)
estimate = bind("hll_estimate", c.c_double, ptr)
release = bind("hll_free", None, ptr)

rows = {n: [] for n in (10, 100, 1000, 10000, 100000)}
for trial in range(32):
    ours = create(12, 0)
    other = hll_sketch(12, tgt_hll_type.HLL_4)
    try:
        for n in range(1, max(rows) + 1):
            text = f"{trial}/{n}"
            key = text.encode("ascii")
            if not add(ours, key, len(key)):
                raise MemoryError()
            other.update(text)
            if n in rows:
                image = c.create_string_buffer(size(ours))
                if not save(ours, image, len(image)):
                    raise RuntimeError("save failed")
                rows[n].append(((estimate(ours)/n-1)**2, (other.get_estimate()/n-1)**2,
                                len(image), len(other.serialize_compact())))
    finally:
        release(ours)

print("Keys   RMS % (ours, Apache)    Mean bytes (ours, Apache)")
for n, results in rows.items():
    a, b, x, y = map(mean, zip(*results))
    print(f"{n:6} {100*sqrt(a):9.4f} {100*sqrt(b):9.4f} {x:8.1f} {y:8.1f}")
