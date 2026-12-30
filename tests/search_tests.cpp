#include "vectorbase/search.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

using namespace vb;
using M = Metric;
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class F> void rejects(F f) {
    try { f(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("invalid input was accepted");
}
void compare(const std::vector<Hit>& actual, const std::vector<Hit>& expected) {
    require(actual.size() == expected.size(), "hit count");
    for (std::size_t i = 0; i < actual.size(); ++i) {
        require(actual[i].id == expected[i].id, "wrong rank or tie order");
        require(std::abs(actual[i].distance - expected[i].distance) < 1e-10, "wrong distance");
    }
}
int main() {
    Vector a{3,4}, b{6,8};
    require(distance(a,b,M::Euclidean) == 5, "Euclidean");
    require(distance(a,b,M::Manhattan) == 7, "Manhattan");
    require(distance(a,b,M::Cosine) == 0, "same direction");
    require(distance({1,0},{0,1},M::Cosine) == 1, "orthogonal");
    require(distance({1,0},{-1,0},M::Cosine) == 2, "opposite");
    Search ties({{7,a},{1,a},{3,a}});
    compare(ties.kd_tree(a,M::Cosine,2), {{1,0},{3,0}});
    compare(ties.scan(a,M::Manhattan,20), {{1,0},{3,0},{7,0}});
    compare(Search({}).kd_tree(a,M::Cosine,1), {});
    rejects([&]{ties.scan(a,M::Euclidean,0);});
    rejects([&]{ties.kd_tree(a,M::Euclidean,21);});
    rejects([&]{ties.scan({1},M::Euclidean,1);});
    rejects([&]{ties.kd_tree({0,0},M::Cosine,1);});
    rejects([&]{Search bad({{1,a},{1,b}});});
    rejects([&]{Search bad({{1,a},{2,{}}});});
    rejects([&]{distance({NAN},{1},M::Manhattan);});
    rejects([&]{distance({1},{INFINITY},M::Euclidean);});
    std::mt19937 rng(42);
    int cases = 0;
    for (int d : {1, 2, 16, 768}) {
        auto sample = [&]() {
            Vector v(d);
            for (auto& x : v) x = static_cast<int>(rng() % 21) - 10;
            if (v.front() == 0) v.front() = 1;
            return v;
        };
        std::vector<Passage> rows;
        for (int id = 75; id >= 1; --id) rows.push_back({id,sample()});
        Search db(rows);
        for (int trial = 0; trial < 25; ++trial) {
            auto query = sample();
            for (M m : {M::Euclidean, M::Manhattan, M::Cosine}) {
                std::vector<Hit> sorted;
                for (const auto& row : rows)
                    sorted.push_back({row.id,distance(query,row.values,m)});
                std::sort(sorted.begin(), sorted.end(), [](Hit x, Hit y){
                    return x.distance < y.distance || (x.distance == y.distance && x.id < y.id);
                });
                for (std::size_t k : {1, 5, 20}) {
                    std::vector<Hit> expected(sorted.begin(), sorted.begin() + k);
                    compare(db.scan(query,m,k),expected);
                    compare(db.kd_tree(query,m,k),expected);
                    ++cases;
                }
            }
        }
    }
    std::cout << "Passed distance, edge and validation checks plus " << cases
              << " ranked queries checked against full sorting.\n";
}
