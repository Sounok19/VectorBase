#include "vectorbase/bm25.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vb {
std::vector<std::string> BM25::tokenize(const std::string& text) {
    // English ASCII words and numbers. The same rules apply to queries and passages.
    std::vector<std::string> tokens;
    std::string word;
    for (unsigned char c : text) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            word.push_back(static_cast<char>(c));
        } else if (!word.empty()) {
            tokens.push_back(word);
            word.clear();
        }
    }
    if (!word.empty()) tokens.push_back(word);
    return tokens;
}

void BM25::add(int id, const std::string& text) {
    const auto words = tokenize(text);
    if (!lengths_.emplace(id, words.size()).second)
        throw std::invalid_argument("Duplicate passage ID in BM25");
    total_tokens_ += words.size();
    // One posting per (word, passage). Repeated occurrences raise tf, not df.
    for (const auto& word : words) {
        auto& list = index_[word];
        if (list.empty() || list.back().id != id) list.push_back({id,0});
        ++list.back().frequency;
    }
}

std::vector<KeywordHit> BM25::search(const std::string& query, std::size_t k,
                                      KeywordTrace* trace) const {
    if (k < 1 || k > 20) throw std::invalid_argument("k must be between 1 and 20");
    const double n = static_cast<double>(lengths_.size());
    const double average = n ? total_tokens_ / n : 0;
    if (trace) *trace = {lengths_.size(), 0, average, {}};
    if (average == 0) return {};

    // Deduplicate the query and sum terms in a stable order.
    auto terms = tokenize(query);
    std::sort(terms.begin(), terms.end());
    terms.erase(std::unique(terms.begin(),terms.end()),terms.end());
    constexpr double k1 = 1.2, b = 0.75;
    std::unordered_map<int,double> scores;
    for (const auto& term : terms) {
        const auto found = index_.find(term);
        if (found == index_.end()) continue;
        const auto& list = found->second;
        const double df = static_cast<double>(list.size());
        const double idf = std::log1p((n - df + 0.5) / (df + 0.5));
        if (trace) trace->postings_read += list.size();
        for (const auto& posting : list) {
            const double tf = static_cast<double>(posting.frequency);
            const double length_ratio = lengths_.at(posting.id) / average;
            const double penalty = k1 * (1 - b + b * length_ratio);
            const double points = idf * (k1 + 1) * tf / (tf + penalty);
            scores[posting.id] += points;
            if (trace) trace->terms[posting.id].push_back(
                {term,posting.frequency,list.size(),idf,points});
        }
    }
    std::vector<KeywordHit> hits;
    hits.reserve(scores.size());
    for (const auto& [id,score] : scores) hits.push_back({id,score});
    k = std::min(k,hits.size());
    std::partial_sort(hits.begin(),hits.begin()+k,hits.end(),[](auto a, auto b) {
        return a.score == b.score ? a.id < b.id : a.score > b.score;
    });
    hits.resize(k);
    return hits;
}
} // namespace vb
