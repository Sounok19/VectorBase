#include "vectorbase/search.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <unordered_set>

using namespace vb;
void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}
template<class Error, class F> void rejects(F fn) {
    try { fn(); } catch (const Error&) { return; }
    throw std::runtime_error("expected rejection");
}
void same(const std::vector<Hit>& a, const std::vector<Hit>& b) {
    check(a.size() == b.size(), "result count");
    for (std::size_t i = 0; i < a.size(); ++i)
        check(a[i].id == b[i].id && a[i].distance == b[i].distance, "rank mismatch");
}

int main() {
    using M = Metric;
    Search empty({});
    rejects<std::logic_error>([&]{ empty.hnsw({1}, 1); });
    empty.build_hnsw(M::Cosine);
    check(empty.hnsw({1}, 1).empty(), "empty corpus");
    Search tiny({{99,{1,1}}, {-5,{1,1}}, {12,{1,1}}});
    tiny.build_hnsw(M::Euclidean);
    same(tiny.hnsw({1,1}, 20), {{-5,0},{12,0},{99,0}});
    same(tiny.hnsw({1,1}, 1, 1), {{-5,0}});
    using Bad = std::invalid_argument;
    rejects<Bad>([&]{ tiny.hnsw({1,1}, 0); });
    rejects<Bad>([&]{ tiny.hnsw({1,1}, 21); });
    rejects<Bad>([&]{ tiny.hnsw({1,1}, 5, 4); });
    rejects<Bad>([&]{ tiny.hnsw({1,1}, 5, 501); });
    rejects<Bad>([&]{ tiny.hnsw({1}, 1); });
    rejects<Bad>([&]{ tiny.hnsw({0,0}, 1); });
    rejects<Bad>([&]{ tiny.build_hnsw(M::Cosine, {2,50,42}); });
    rejects<Bad>([&]{ tiny.build_hnsw(M::Cosine, {12,5,42}); });

    std::mt19937 gen(17);
    int count = 0;
    for (int dims : {2,16,768}) {
        auto sample = [&]() {
            Vector v(dims);
            for (auto& x : v) x = static_cast<int>(gen() % 201) - 100;
            if (!v[0]) v[0] = 1;
            return v;
        };
        std::vector<Passage> rows;
        for (int i = 0; i < 80; ++i) rows.push_back({500 - 3*i, sample()});
        Search db(rows);
        for (auto metric : {M::Euclidean, M::Cosine, M::Manhattan}) {
            db.build_hnsw(metric, {6,30,42});
            for (int n = 0; n < 10; ++n) {
                auto q = sample();
                auto reference = db.scan(q, metric, 20);
                HnswTrace trace;
                // A full base-layer search should reach all connected rows.
                same(db.hnsw(q,20,80,&trace), reference);
                check(trace.layers.back().expanded.size() == rows.size(), "disconnected base");
                auto narrow = db.hnsw(q,5,5,&trace);
                check(narrow.size() == 5 && std::is_sorted(narrow.begin(), narrow.end(), closer), "order");
                check(trace.layers.size() > 1 && trace.layers.back().level == 0, "layers");
                std::unordered_set<int> ids;
                for (auto hit : narrow) {
                    check(ids.insert(hit.id).second, "duplicate");
                    auto it = std::find_if(rows.begin(), rows.end(), [&](auto& p){return p.id == hit.id;});
                    check(it != rows.end() && distance(q,it->values,metric) == hit.distance, "metric");
                }
                same(db.hnsw(q,5,5), narrow);
                ++count;
            }
        }
    }
    std::cout << count << " full-width and narrow HNSW query pairs passed plus edge cases.\n";
}
