#pragma once
#include "vectorbase/search.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bench {
// Nearest-rank percentile. With 11 trials p50 is the sixth sorted time.
inline double percentile(std::vector<double> values, int p) {
    if (values.empty() || p < 1 || p > 100) throw std::invalid_argument("invalid percentile");
    std::sort(values.begin(), values.end());
    return values[(values.size() * p + 99) / 100 - 1];
}

inline std::size_t shared(const std::vector<vb::Hit>& truth, const std::vector<vb::Hit>& hits) {
    std::size_t count = 0;
    for (const auto& t : truth)
        if (std::any_of(hits.begin(), hits.end(), [&](const auto& h){ return t.id == h.id; }))
            ++count;
    return count;
}
} // namespace bench
