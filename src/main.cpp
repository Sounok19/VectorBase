#include "vectorbase/search.hpp"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>

using namespace vb;

void show(const char* title, const std::vector<Hit>& hits) {
    std::cout << title;
    for (auto h : hits) std::cout << "  " << h.id << ":" << h.distance;
    std::cout << '\n';
}

void trace_path(const HnswTrace& trace) {
    for (const auto& layer : trace.layers) {
        std::cout << "  Layer " << layer.level << " expanded IDs:";
        for (int id : layer.expanded) std::cout << " " << id;
        std::cout << '\n';
    }
    std::cout << "  Distance evaluations across layers: " << trace.evaluations << '\n';
}

void experiment(std::size_t k, std::size_t ef) {
    // Use integer coordinates so the seeded data is repeatable across platforms.
    std::mt19937 rng(42);
    auto sample = [&]() {
        Vector v(8);
        for (auto& x : v) x = static_cast<int>(rng() % 201) - 100;
        return v;
    };
    std::vector<Passage> rows;
    for (int id = 1; id <= 200; ++id) rows.push_back({id, sample()});
    Search db(std::move(rows));
    db.build_hnsw(Metric::Euclidean);
    std::cout << "200 synthetic vectors, 8 dimensions, Euclidean distance, seed 42\n"
              << "k=" << k << ", efSearch=" << ef << ", M=12, efConstruction=100\n";
    std::size_t matched = 0, work = 0;
    for (int trial = 0; trial < 30; ++trial) {
        const auto q = sample();
        const auto exact = db.scan(q, Metric::Euclidean, k);
        HnswTrace trace;
        const auto approx = db.hnsw(q, k, ef, &trace);
        if (trial == 0) {
            std::cout << "First query\n";
            show("  Exact", exact);
            show("  HNSW ", approx);
            trace_path(trace);
        }
        for (const auto& h : approx)
            matched += std::any_of(exact.begin(), exact.end(), [&](Hit e){ return h.id == e.id; });
        work += trace.evaluations;
    }
    std::cout << std::fixed << std::setprecision(2)
              << "30 queries | Recall@" << k << " = " << matched << "/" << 30*k
              << " (" << 100.0 * matched / (30*k) << "%)"
              << " | Mean evaluations: " << work / 30.0 << " (scan: 200)\n";
}

int main(int argc, char** argv) {
    auto number = [](std::string s) -> std::size_t {
        if (s.empty() || s.size() > 3 || s.find_first_not_of("0123456789") != std::string::npos)
            return 0;
        return std::stoul(s);
    };
    const auto k = argc > 1 ? number(argv[1]) : 2;
    const auto ef = argc > 2 ? number(argv[2]) : 50;
    if (argc > 4 || !k || k > 20 || ef < k || ef > 500 ||
        (argc == 4 && std::string(argv[3]) != "--lab")) {
        std::cerr << "Usage: vector_demo [k from 1 to 20] [efSearch from k to 500] [--lab]\n";
        return 1;
    }
    if (argc == 4) {
        experiment(k, ef);
        return 0;
    }
    const Vector query{3, 4};
    Search index({{1, {6, 8}}, {2, {3, 5}}, {3, {5, 4}}, {4, {-3, -4}}});
    std::cout << "VectorBase | Exact and approximate neighbors\n"
              << "Query [3,4]   k=" << k << "   efSearch=" << ef << "\n"
              << "1 [6,8]   2 [3,5]   3 [5,4]   4 [-3,-4]\n"
              << "Each hit is ID:distance. Smaller is closer.\n\n"
              << std::fixed << std::setprecision(5);
    for (auto m : {Metric::Euclidean, Metric::Manhattan, Metric::Cosine}) {
        std::cout << (m == Metric::Euclidean ? "Euclidean" :
                      m == Metric::Manhattan ? "Manhattan" : "Cosine") << '\n';
        index.build_hnsw(m, {3, 100, 42});
        HnswTrace trace;
        show("  Brute force", index.scan(query, m, k));
        show("  KD-tree    ", index.kd_tree(query, m, k));
        show("  HNSW approx", index.hnsw(query, k, ef, &trace));
        trace_path(trace);
    }
    std::cout << "\nTry vector_demo 5 5 --lab and vector_demo 5 50 --lab to compare recall.\n";
}
