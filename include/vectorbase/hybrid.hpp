#pragma once
#include "vectorbase/bm25.hpp"
#include "vectorbase/search.hpp"

namespace vb {
inline constexpr std::size_t candidate_limit = 20;
inline constexpr double rrf_offset = 60.0;

struct FusedHit {
    int id;
    // One-based ranks. Zero is reserved for "absent from this list".
    std::size_t keyword_rank = 0, vector_rank = 0;
    double score = 0;
};
struct HybridResult {
    std::vector<KeywordHit> keywords;
    std::vector<Hit> neighbors;
    std::vector<FusedHit> fused;
};

// Inputs must already be ranked best first. Scores and distances are not mixed.
std::vector<FusedHit> fuse_rrf(const std::vector<KeywordHit>& keywords,
                               const std::vector<Hit>& neighbors,
                               std::size_t k = 5);
} // namespace vb
