#include "vectorbase/hybrid.hpp"
#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace vb {
std::vector<FusedHit> fuse_rrf(const std::vector<KeywordHit>& keywords,
                               const std::vector<Hit>& neighbors, std::size_t k) {
    if (k == 0 || k > candidate_limit)
        throw std::invalid_argument("k must be between 1 and 20");

    std::unordered_map<int,FusedHit> by_id;
    auto add_list = [&](const auto& list, bool is_keyword) {
        std::size_t rank = 0;
        for (const auto& item : list) {
            auto& hit = by_id[item.id];
            hit.id = item.id;
            auto& source_rank = is_keyword ? hit.keyword_rank : hit.vector_rank;
            // Count the first appearance only. Duplicates do not consume a rank.
            if (source_rank != 0) continue;
            source_rank = ++rank;
            hit.score += 1.0 / (rrf_offset + rank);
            if (rank == candidate_limit) break;
        }
    };
    add_list(keywords, true);
    add_list(neighbors, false);

    std::vector<FusedHit> result;
    result.reserve(by_id.size());
    for (const auto& entry : by_id) result.push_back(entry.second);
    std::sort(result.begin(),result.end(),[](const auto& a, const auto& b) {
        return a.score == b.score ? a.id < b.id : a.score > b.score;
    });
    if (result.size() > k) result.resize(k);
    return result;
}
} // namespace vb

