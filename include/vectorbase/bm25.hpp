#pragma once
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace vb {
struct KeywordHit {
    int id;       // passage ID, same key used by vector search
    double score; // larger is better
};

struct TermContribution {
    std::string term;
    std::size_t frequency, passage_count;
    double idf, points;
};
struct KeywordTrace {
    std::size_t passages = 0, postings_read = 0;
    double average_length = 0;
    std::unordered_map<int,std::vector<TermContribution>> terms;
};

class BM25 {
public:
    static std::vector<std::string> tokenize(const std::string& text);
    void add(int id, const std::string& text);
    std::vector<KeywordHit> search(const std::string& query, std::size_t k = 5,
                                   KeywordTrace* trace = nullptr) const;
private:
    struct Posting { int id; std::size_t frequency; };
    std::unordered_map<std::string,std::vector<Posting>> index_;
    std::unordered_map<int,std::size_t> lengths_;
    std::size_t total_tokens_ = 0;
};
} // namespace vb
