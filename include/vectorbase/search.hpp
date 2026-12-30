#pragma once
#include <cstddef>
#include <vector>

namespace vb {
using Vector = std::vector<float>;
struct Passage {
    int id;
    Vector values;
};
struct Hit {
    int id;
    double distance;
};
enum class Metric { Euclidean, Manhattan, Cosine };

// Smaller is better. Equal distances are ordered by passage ID.
bool closer(const Hit& a, const Hit& b);
double distance(const Vector& a, const Vector& b, Metric metric);

struct HnswConfig {
    std::size_t links = 12;             // M, maximum outgoing edges per layer
    std::size_t construction = 100;     // efConstruction
    unsigned seed = 42;
};
struct LayerTrace {
    int level;
    std::vector<int> expanded;          // passage IDs, in visit order
};
struct HnswTrace {
    std::size_t evaluations = 0;
    std::vector<LayerTrace> layers;
};

class Search {
public:
    explicit Search(std::vector<Passage> data);
    std::vector<Hit> scan(const Vector& query, Metric metric, std::size_t k) const;
    std::vector<Hit> kd_tree(const Vector& query, Metric metric, std::size_t k) const;

    // Build once per metric, outside the timed query path.
    void build_hnsw(Metric metric, HnswConfig config = {});
    std::vector<Hit> hnsw(const Vector& query, std::size_t k,
                          std::size_t efSearch = 50, HnswTrace* trace = nullptr) const;

private:
    using Edges = std::vector<std::size_t>;
    struct Graph {
        Metric metric = Metric::Euclidean;
        std::vector<std::vector<Edges>> links; // [row][layer] -> neighboring rows
        std::size_t entry = 0;
        int top = -1;
        bool ready = false;
    };
    Graph graph_;
    std::vector<Passage> data_;
    // Each tree stores row offsets in median order, without copying the records.
    std::vector<std::size_t> raw_order_, unit_order_;
    std::vector<std::vector<double>> units_;
    std::size_t dims_ = 0;
    void validate(const Vector& query, std::size_t k) const;
};
} // namespace vb

