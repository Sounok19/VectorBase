#include "metrics.hpp"
#include "vectorbase/search.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace vb {
using detail::check;
using detail::measure;
using detail::unit;
namespace {
class BestK {
    std::size_t k_;
    // The least useful of the retained hits is always at the top.
    std::priority_queue<Hit, std::vector<Hit>, decltype(&closer)> heap_{closer};
public:
    explicit BestK(std::size_t k) : k_(k) {}
    void offer(Hit h) {
        if (heap_.size() == k_) {
            if (!closer(h, heap_.top())) return;
            heap_.pop();
        }
        heap_.push(h);
    }
    bool can_improve(double lower_bound) const {
        return heap_.size() < k_ || lower_bound <= heap_.top().distance;
    }
    std::vector<Hit> finish() {
        std::vector<Hit> result;
        while (!heap_.empty()) {
            result.push_back(heap_.top());
            heap_.pop();
        }
        std::reverse(result.begin(), result.end());
        return result;
    }
};
} // namespace

bool closer(const Hit& a, const Hit& b) {
    return a.distance == b.distance ? a.id < b.id : a.distance < b.distance;
}

double distance(const Vector& a, const Vector& b, Metric m) {
    const auto la = check(a, a.size()), lb = check(b, a.size());
    if (m == Metric::Cosine) return measure(unit(a, la), unit(b, lb), m);
    return measure(a, b, m);
}

Search::Search(std::vector<Passage> data) : data_(std::move(data)) {
    if (data_.empty()) return;
    dims_ = data_.front().values.size();
    std::unordered_set<int> ids;
    for (const auto& row : data_) {
        if (!ids.insert(row.id).second) throw std::invalid_argument("Duplicate passage ID");
        units_.push_back(unit(row.values, check(row.values, dims_)));
    }
    raw_order_.resize(data_.size());
    std::iota(raw_order_.begin(), raw_order_.end(), std::size_t{0});
    unit_order_ = raw_order_;
    // Recursively put the median in the middle of each half-open range.
    auto build = [&](auto&& self, auto first, auto end, std::size_t axis, bool cosine) -> void {
        if (first == end) return;
        auto mid = first + (end - first) / 2;
        auto coord = [&](std::size_t i) {
            return cosine ? units_[i][axis] : data_[i].values[axis];
        };
        std::nth_element(first, mid, end, [&](auto a, auto b) {
            return coord(a) == coord(b) ? data_[a].id < data_[b].id : coord(a) < coord(b);
        });
        auto next = (axis + 1) % dims_;
        self(self, first, mid, next, cosine);
        self(self, mid + 1, end, next, cosine);
    };
    build(build, raw_order_.begin(), raw_order_.end(), 0, false);
    build(build, unit_order_.begin(), unit_order_.end(), 0, true);
}

void Search::validate(const Vector& q, std::size_t k) const {
    if (k == 0 || k > 20) throw std::invalid_argument("k must be between 1 and 20");
    if (check(q, data_.empty() ? q.size() : dims_) == 0)
        throw std::invalid_argument("Expected a nonzero query");
}

std::vector<Hit> Search::scan(const Vector& q, Metric m, std::size_t k) const {
    validate(q, k);
    BestK best(k);
    const bool cosine = m == Metric::Cosine;
    const auto u = cosine ? unit(q, check(q, q.size())) : std::vector<double>{};
    for (std::size_t i = 0; i < data_.size(); ++i) {
        const auto score = cosine ? measure(u, units_[i], m) : measure(q, data_[i].values, m);
        best.offer({data_[i].id, score});
    }
    return best.finish();
}

std::vector<Hit> Search::kd_tree(const Vector& q, Metric m, std::size_t k) const {
    validate(q, k);
    BestK best(k);
    const bool cosine = m == Metric::Cosine;
    const auto u = cosine ? unit(q, check(q, q.size())) : std::vector<double>{};
    const auto& order = cosine ? unit_order_ : raw_order_;
    auto visit = [&](auto&& self, std::size_t begin, std::size_t end, std::size_t axis) -> void {
        if (begin == end) return;
        const auto mid = begin + (end - begin) / 2;
        const auto i = order[mid];
        const auto& row = data_[i];
        best.offer({row.id, cosine ? measure(u, units_[i], m) : measure(q, row.values, m)});
        const double delta = cosine ? u[axis] - units_[i][axis]
                                    : static_cast<double>(q[axis]) - row.values[axis];
        const auto next = (axis + 1) % dims_;
        const bool left = delta < 0;
        self(self, left ? begin : mid + 1, left ? mid : end, next);
        // The far side cannot beat this one-axis lower bound. Keep ties for IDs.
        const double bound = cosine ? delta * delta / 2 : std::abs(delta);
        if (best.can_improve(bound))
            self(self, left ? mid + 1 : begin, left ? end : mid, next);
    };
    visit(visit, 0, order.size(), 0);
    return best.finish();
}
} // namespace vb

