#include "metrics.hpp"
#include <algorithm>
#include <queue>
#include <random>
#include <unordered_set>
#include <utility>

namespace vb {
namespace {
using Row = std::size_t;
using Links = std::vector<std::vector<std::vector<Row>>>;
struct Candidate {
    Row row;
    Hit hit;
};
bool nearer(const Candidate& a, const Candidate& b) {
    return closer(a.hit, b.hit);
}

// The same traversal serves insertion and lookup. Width 1 gives greedy descent.
template<class Score>
std::vector<Candidate> explore(const Links& links, Row start, int level,
                               std::size_t width, Score score, HnswTrace* trace = nullptr) {
    auto farther = [](const Candidate& a, const Candidate& b) { return nearer(b, a); };
    std::priority_queue<Candidate, std::vector<Candidate>, decltype(farther)> todo(farther);
    std::priority_queue<Candidate, std::vector<Candidate>, decltype(&nearer)> best(nearer);
    std::unordered_set<Row> seen;
    if (trace) trace->layers.push_back({level, {}});
    auto consider = [&](Row i) {
        if (!seen.insert(i).second) return;
        Candidate c{i, score(i)};
        if (trace) ++trace->evaluations;
        if (best.size() == width && !nearer(c, best.top())) return;
        todo.push(c);
        best.push(c);
        if (best.size() > width) best.pop();
    };
    consider(start);
    while (!todo.empty()) {
        const auto current = todo.top();
        todo.pop();
        // This is a heuristic. An unpromising node could still lead to a better one.
        if (best.size() == width && current.hit.distance > best.top().hit.distance) break;
        if (trace) trace->layers.back().expanded.push_back(current.hit.id);
        for (Row neighbor : links[current.row][level]) consider(neighbor);
    }
    std::vector<Candidate> sorted;
    while (!best.empty()) {
        sorted.push_back(best.top());
        best.pop();
    }
    std::reverse(sorted.begin(), sorted.end());
    return sorted;
}
} // namespace

void Search::build_hnsw(Metric metric, HnswConfig config) {
    if (config.links < 3 || config.construction < config.links)
        throw std::invalid_argument("Use M >= 3 and efConstruction >= M");
    Graph g;
    g.metric = metric;
    g.links.resize(data_.size());
    std::mt19937 rng(config.seed);
    auto between = [&](Row a, Row b) {
        return metric == Metric::Cosine
            ? detail::measure(units_[a], units_[b], metric)
            : detail::measure(data_[a].values, data_[b].values, metric);
    };
    // Teaching variant: keep consecutive insertion rows connected on layer 0.
    // This costs at most two edge slots and prevents an isolated cluster.
    auto connect = [&](Row a, Row b, int layer) {
        auto& edges = g.links[a][layer];
        if (std::find(edges.begin(), edges.end(), b) != edges.end()) return;
        edges.push_back(b);
        if (edges.size() <= config.links) return;
        auto protected_edge = [&](Row i) {
            return layer == 0 && (i + 1 == a || a + 1 == i);
        };
        auto preferred = [&](Row x, Row y) {
            if (protected_edge(x) != protected_edge(y)) return protected_edge(x);
            return closer({data_[x].id, between(a, x)}, {data_[y].id, between(a, y)});
        };
        edges.erase(std::max_element(edges.begin(), edges.end(), preferred));
    };
    for (Row i = 0; i < data_.size(); ++i) {
        int height = 0;
        while (height < 32 && rng() % config.links == 0) ++height;
        g.links[i].resize(height + 1);
        auto score = [&](Row j) { return Hit{data_[j].id, between(i, j)}; };
        Row entry = g.entry;
        for (int level = g.top; level >= 0; --level) {
            const auto width = level > height ? 1 : config.construction;
            const auto candidates = explore(g.links, entry, level, width, score);
            entry = candidates.front().row;
            if (level > height) continue;
            for (std::size_t j = 0; j < std::min(config.links, candidates.size()); ++j) {
                Row other = candidates[j].row;
                connect(i, other, level);
                connect(other, i, level);
            }
        }
        if (i > 0) {
            connect(i, i - 1, 0);
            connect(i - 1, i, 0);
        }
        if (height > g.top) {
            g.entry = i;
            g.top = height;
        }
    }
    g.ready = true;
    graph_ = std::move(g);
}

std::vector<Hit> Search::hnsw(const Vector& q, std::size_t k, std::size_t efSearch,
                               HnswTrace* trace) const {
    if (trace) *trace = {};
    if (!graph_.ready) throw std::logic_error("Call build_hnsw before querying");
    validate(q, k);
    if (efSearch < k || efSearch > 500)
        throw std::invalid_argument("efSearch must be between k and 500");
    if (data_.empty()) return {};
    const auto m = graph_.metric;
    const bool cosine = m == Metric::Cosine;
    const auto u = cosine ? detail::unit(q, detail::check(q, dims_)) : std::vector<double>{};
    auto score = [&](Row i) {
        return Hit{data_[i].id, cosine ? detail::measure(u, units_[i], m)
                                      : detail::measure(q, data_[i].values, m)};
    };
    Row entry = graph_.entry;
    for (int level = graph_.top; level > 0; --level)
        entry = explore(graph_.links, entry, level, 1, score, trace).front().row;
    auto candidates = explore(graph_.links, entry, 0, efSearch, score, trace);
    std::vector<Hit> out;
    for (const auto& c : candidates) {
        out.push_back(c.hit);
        if (out.size() == k) break;
    }
    return out;
}
} // namespace vb
