#include "../hll.h"
#include <cassert>
#include <memory>
#include <vector>

int main()
{
    using sketch = std::unique_ptr<hll, decltype(&hll_free)>;
    sketch a(hll_create(12, 0), hll_free);
    assert(a && hll_add(a.get(), "test", 4));
    std::vector<unsigned char> bytes(hll_size(a.get()));
    assert(hll_save(a.get(), bytes.data(), bytes.size()));
    sketch b(hll_load(bytes.data(), bytes.size()), hll_free);
    hll_comparison result{};
    assert(b && hll_compare(a.get(), b.get(), &result));
    assert(result.intersection == hll_estimate(a.get()));
    assert(hll_merge(a.get(), b.get()));
}
