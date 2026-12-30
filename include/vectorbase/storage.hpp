#pragma once
#include "vectorbase/hybrid.hpp"
#include <memory>
#include <optional>
#include <string>

namespace vb {
struct Model {
    std::string name, revision;
    int dimensions;
};
struct Chunk {
    std::string text;
    Vector vector;
    int page = 0;        // PDF only, one-based
    int first_line = 0;  // TXT only, inclusive
    int last_line = 0;
};
struct EmbeddingUpdate {
    int id;
    std::string original_text;
    Vector vector;
};
struct Document {
    int id;
    std::string filename, type, created_at;
    int passages;
};
struct Source {
    int id, document_id, ordinal;
    std::string filename;
    Chunk chunk;
};
enum class Algorithm { Scan, KDTree, HNSW };

// One owner per file. The in-memory index is derived from committed rows.
class Library {
public:
    explicit Library(const std::string& file, Metric metric = Metric::Cosine);
    ~Library();
    std::optional<Model> model() const;
    std::vector<Document> list() const;
    std::optional<Source> get(int passage_id) const;
    int insert(const Model& model, const std::string& filename, const std::string& type,
               const std::vector<Chunk>& chunks);
    int insert_text(const std::string& filename, const std::string& type,
                    const std::vector<Chunk>& chunks);
    std::size_t pending_vectors() const;
    void attach_embeddings(const Model& model, const std::vector<EmbeddingUpdate>& updates);
    bool erase(int document_id);
    std::vector<KeywordHit> keyword(const std::string& query, std::size_t k = 5,
                                    KeywordTrace* trace = nullptr) const;
    std::vector<Hit> search(const Model& model, const Vector& query, Algorithm algorithm,
                            std::size_t k = 5, std::size_t ef = 50) const;

    HybridResult hybrid(const Model& model, const std::string& text,
                        const Vector& query, std::size_t k = 5) const;

private:
    int save(const Model* model, const std::string& filename, const std::string& type,
             const std::vector<Chunk>& chunks);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace vb
