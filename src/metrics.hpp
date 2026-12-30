#pragma once
#include "vectorbase/search.hpp"
#include <cmath>
#include <stdexcept>

namespace vb::detail {
inline double check(const Vector& v, std::size_t expected) {
    if (v.empty() || v.size() != expected)
        throw std::invalid_argument("Expected a nonempty vector of matching dimension");
    double squared = 0;
    for (double x : v) {
        if (!std::isfinite(x)) throw std::invalid_argument("Coordinates must be finite");
        squared += x * x;
    }
    return std::sqrt(squared);
}

inline std::vector<double> unit(const Vector& v, double length) {
    if (length == 0) throw std::invalid_argument("A zero vector has no direction");
    std::vector<double> result;
    result.reserve(v.size());
    for (double x : v) result.push_back(x / length);
    return result;
}

// For unit vectors, half the squared Euclidean distance equals 1 - cosine.
template<class V>
double measure(const V& a, const V& b, Metric metric) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const double delta = static_cast<double>(a[i]) - b[i];
        sum += metric == Metric::Manhattan ? std::abs(delta) : delta * delta;
    }
    if (metric == Metric::Cosine) return sum / 2;
    return metric == Metric::Euclidean ? std::sqrt(sum) : sum;
}

} // namespace vb::detail
