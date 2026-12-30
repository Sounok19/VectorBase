#include "vectorbase/storage.hpp"
#include "metrics.hpp"
#include "schema.hpp"
#include <sqlite3.h>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

namespace vb {
namespace {
using DB = std::unique_ptr<sqlite3, decltype(&sqlite3_close_v2)>;
void ok(sqlite3* db, int rc) {
    if (rc != SQLITE_OK)
        throw std::runtime_error(db ? sqlite3_errmsg(db) : sqlite3_errstr(rc));
}
void exec(sqlite3* db, const char* sql) {
    ok(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}
struct Transaction {
    sqlite3* db;
    bool active = true;
    explicit Transaction(sqlite3* db) : db(db) { exec(db, "BEGIN IMMEDIATE"); }
    void commit() { exec(db, "COMMIT"); active = false; }
    ~Transaction() {
        if (active) sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
};

// SQL contains placeholders. Bind user input as data, including quoted filenames.
class Statement {
    sqlite3* db;
    sqlite3_stmt* stmt = nullptr;
public:
    Statement(sqlite3* db, const char* sql) : db(db) {
        ok(db, sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr));
    }
    ~Statement() { sqlite3_finalize(stmt); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    void bind(int pos, int value) { ok(db, sqlite3_bind_int(stmt,pos,value)); }
    void bind(int pos, const std::string& text) {
        ok(db, sqlite3_bind_text64(stmt,pos,text.data(),text.size(),SQLITE_TRANSIENT,SQLITE_UTF8));
    }
    void bind_null(int pos) { ok(db,sqlite3_bind_null(stmt,pos)); }
    bool is_null(int col) const { return sqlite3_column_type(stmt,col)==SQLITE_NULL; }
    void blob(int pos, const std::vector<unsigned char>& bytes) {
        ok(db, sqlite3_bind_blob64(stmt,pos,bytes.data(),bytes.size(),SQLITE_TRANSIENT));
    }
    bool next() {
        int rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) return true;
        if (rc != SQLITE_DONE) ok(db, rc);
        return false;
    }
    void write() {
        if (next()) throw std::logic_error("Unexpected result from write");
        ok(db, sqlite3_reset(stmt));
    }
    int number(int col) const { return sqlite3_column_int(stmt,col); }
    std::string text(int col) const {
        auto data = reinterpret_cast<const char*>(sqlite3_column_text(stmt,col));
        if (!data) throw std::runtime_error("Missing text");
        return {data, static_cast<std::size_t>(sqlite3_column_bytes(stmt,col))};
    }
    Vector decode(int col, int dims) const {
        if (dims < 1 || dims > 1000000 || sqlite3_column_bytes(stmt,col) != 4*dims)
            throw std::runtime_error("Stored vector width does not match library");
        auto bytes = static_cast<const unsigned char*>(sqlite3_column_blob(stmt,col));
        if (!bytes) throw std::runtime_error("Missing embedding");
        Vector v(dims);
        for (float& value : v) {
            std::uint32_t bits = 0;
            for (int b=0; b<4; ++b) bits |= std::uint32_t(*bytes++) << (8*b);
            std::memcpy(&value,&bits,4);
        }
        if (!detail::check(v,dims)) throw std::runtime_error("Stored vector has zero length");
        return v;
    }
};

std::vector<unsigned char> encode(const Vector& v, int dims) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    if (!detail::check(v,dims)) throw std::invalid_argument("Zero embedding");
    std::vector<unsigned char> bytes;
    bytes.reserve(v.size()*4);
    for (float value : v) {
        std::uint32_t bits;
        std::memcpy(&bits,&value,4);
        for (int b=0; b<4; ++b) bytes.push_back(static_cast<unsigned char>(bits >> (8*b)));
    }
    return bytes;
}

int scalar(sqlite3* db, const char* sql) {
    Statement st(db,sql);
    if (!st.next()) throw std::runtime_error("Expected one row");
    return st.number(0);
}
void compatible(const Model& m, const std::optional<Model>& saved) {
    if (m.name.empty() || m.revision.empty() || m.dimensions<1 || m.dimensions>1000000)
        throw std::invalid_argument("Provide model name, revision and valid dimensions");
    if (saved && (m.name!=saved->name || m.revision!=saved->revision ||
                  m.dimensions!=saved->dimensions))
        throw std::invalid_argument("Model mismatch: use the original model and revision or a new file");
}
} // namespace

struct Library::Impl {
    DB handle{nullptr,sqlite3_close_v2};
    Metric metric;
    struct Indexes {
        BM25 words;
        std::size_t pending = 0;
        std::unique_ptr<Search> vectors;
    };
    std::unique_ptr<Indexes> index;
    explicit Impl(const std::string& file, Metric metric) : metric(metric) {
        if (file.empty()) throw std::invalid_argument("Missing database filename");
        sqlite3* db = nullptr;
        int rc = sqlite3_open_v2(file.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
        handle.reset(db);
        ok(db,rc);
        ok(db,sqlite3_busy_timeout(db,3000));
        exec(db,"PRAGMA foreign_keys=ON");
        if (!scalar(db,"PRAGMA foreign_keys")) throw std::runtime_error("Foreign keys unavailable");
        Transaction init(db);
        const int version = scalar(db,"PRAGMA user_version");
        const int app = scalar(db,"PRAGMA application_id");
        if (!version && !app && !scalar(db,"SELECT count(*) FROM sqlite_schema")) {
            exec(db,detail::schema);
            exec(db,"PRAGMA application_id=0x56424331; PRAGMA user_version=2");
        } else if (app!=0x56424331 || (version!=1 && version!=2)) {
            throw std::runtime_error("Not a supported VectorBase database (schema v1/v2)");
        }
        init.commit();
        index = rebuild();
    }
    std::optional<Model> model() const {
        Statement st(handle.get(),"SELECT model,revision,dimensions FROM library WHERE singleton=1");
        if (!st.next()) return std::nullopt;
        return Model{st.text(0),st.text(1),st.number(2)};
    }
    std::unique_ptr<Indexes> rebuild() const {
        auto next = std::make_unique<Indexes>();
        const auto saved = model();
        Statement rows(handle.get(),"SELECT id,embedding,text FROM passages ORDER BY id");
        std::vector<Passage> data;
        while (rows.next()) {
            next->words.add(rows.number(0),rows.text(2));
            if (rows.is_null(1)) {
                ++next->pending;
                continue;
            }
            if (!saved) throw std::runtime_error("Library metadata missing");
            data.push_back({rows.number(0),rows.decode(1,saved->dimensions)});
        }
        next->vectors = std::make_unique<Search>(std::move(data));
        next->vectors->build_hnsw(metric);
        return next;
    }
    void publish(Transaction& tx) {
        // This connection sees its pending edits. Keep the live index until commit succeeds.
        auto staged = rebuild();
        tx.commit();
        index.swap(staged);
    }
};

Library::Library(const std::string& file, Metric metric)
    : impl_(std::make_unique<Impl>(file,metric)) {}
Library::~Library() = default;
std::optional<Model> Library::model() const { return impl_->model(); }

int Library::insert(const Model& m, const std::string& filename, const std::string& type,
                    const std::vector<Chunk>& chunks) {
    return save(&m,filename,type,chunks);
}

int Library::insert_text(const std::string& filename, const std::string& type,
                         const std::vector<Chunk>& chunks) {
    return save(nullptr,filename,type,chunks);
}

std::size_t Library::pending_vectors() const { return impl_->index->pending; }

void Library::attach_embeddings(const Model& m, const std::vector<EmbeddingUpdate>& updates) {
    if (updates.empty()) return;
    auto db=impl_->handle.get();
    Transaction tx(db);
    const auto current=model();
    compatible(m,current);
    if (!current) {
        Statement meta(db,"INSERT INTO library(singleton,model,revision,dimensions) VALUES(1,?,?,?)");
        meta.bind(1,m.name); meta.bind(2,m.revision); meta.bind(3,m.dimensions); meta.write();
    }
    // Inference happens outside the write lock. Reject stale rows or a second writer.
    Statement patch(db,"UPDATE passages SET embedding=? WHERE id=? AND text=? AND embedding IS NULL");
    for (const auto& u : updates) {
        patch.blob(1,encode(u.vector,m.dimensions));
        patch.bind(2,u.id); patch.bind(3,u.original_text); patch.write();
        if (sqlite3_changes(db)!=1) throw std::runtime_error("Passage changed during embedding. Retry indexing.");
    }
    impl_->publish(tx);
}

int Library::save(const Model* supplied, const std::string& filename, const std::string& type,
                  const std::vector<Chunk>& chunks) {
    if (filename.empty() || chunks.empty() || (type!="txt" && type!="pdf"))
        throw std::invalid_argument("Expected filename, txt/pdf and at least one passage");
    auto db = impl_->handle.get();
    Transaction tx(db);
    const auto current = model();
    if (supplied) compatible(*supplied,current);
    // Upgrade a v1 library only on its first text-only write, in the same transaction.
    if (!supplied && scalar(db,"PRAGMA user_version")==1) {
        exec(db,"ALTER TABLE passages ALTER COLUMN embedding DROP NOT NULL");
        exec(db,"PRAGMA user_version=2");
    }
    if (supplied && !current) {
        const Model& m = *supplied;
        Statement meta(db,"INSERT INTO library(singleton,model,revision,dimensions) VALUES(1,?,?,?)");
        meta.bind(1,m.name); meta.bind(2,m.revision); meta.bind(3,m.dimensions); meta.write();
    }
    Statement doc(db,"INSERT INTO documents(filename,type) VALUES(?,?)");
    doc.bind(1,filename); doc.bind(2,type); doc.write();
    int id = static_cast<int>(sqlite3_last_insert_rowid(db));
    Statement add(db,"INSERT INTO passages(document_id,ordinal,text,page,first_line,last_line,embedding)"
                     " VALUES(?,?,?,?,?,?,?)");
    int ordinal = 0;
    for (const auto& c : chunks) {
        if (c.text.empty() || (type=="pdf" ? c.page<=0 : c.page!=0))
            throw std::invalid_argument("Missing text or incorrect source location");
        add.bind(1,id); add.bind(2,++ordinal); add.bind(3,c.text);
        add.bind(4,c.page); add.bind(5,c.first_line); add.bind(6,c.last_line);
        if (supplied) add.blob(7,encode(c.vector,supplied->dimensions));
        else {
            if (!c.vector.empty()) throw std::invalid_argument("Text-only insert cannot discard a vector");
            add.bind_null(7);
        }
        add.write();
    }
    impl_->publish(tx);
    return id;
}

bool Library::erase(int id) {
    auto db = impl_->handle.get();
    Transaction tx(db);
    Statement del(db,"DELETE FROM documents WHERE id=?");
    del.bind(1,id); del.write();
    if (!sqlite3_changes(db)) return false;
    impl_->publish(tx);
    return true;
}

std::vector<Document> Library::list() const {
    Statement st(impl_->handle.get(),
        "SELECT d.id,d.filename,d.type,d.created_at,count(p.id) FROM documents d "
        "LEFT JOIN passages p ON p.document_id=d.id GROUP BY d.id ORDER BY d.id");
    std::vector<Document> docs;
    while (st.next()) docs.push_back({st.number(0),st.text(1),st.text(2),st.text(3),st.number(4)});
    return docs;
}

std::optional<Source> Library::get(int id) const {
    Statement st(impl_->handle.get(),
        "SELECT p.document_id,p.ordinal,d.filename,p.text,p.page,p.first_line,p.last_line,p.embedding "
        "FROM passages p JOIN documents d ON p.document_id=d.id WHERE p.id=?");
    st.bind(1,id);
    if (!st.next()) return std::nullopt;
    Vector vector;
    if (!st.is_null(7)) {
        const auto saved = model();
        if (!saved) throw std::runtime_error("Library metadata missing");
        vector=st.decode(7,saved->dimensions);
    }
    return Source{id,st.number(0),st.number(1),st.text(2),
                  {st.text(3),std::move(vector),st.number(4),st.number(5),st.number(6)}};
}

std::vector<KeywordHit> Library::keyword(const std::string& query, std::size_t k,
                                          KeywordTrace* trace) const {
    return impl_->index->words.search(query,k,trace);
}

std::vector<Hit> Library::search(const Model& m, const Vector& q, Algorithm algo,
                                  std::size_t k, std::size_t ef) const {
    compatible(m,model());
    detail::check(q,m.dimensions);
    if (algo==Algorithm::Scan) return impl_->index->vectors->scan(q,impl_->metric,k);
    if (algo==Algorithm::KDTree) return impl_->index->vectors->kd_tree(q,impl_->metric,k);
    return impl_->index->vectors->hnsw(q,k,ef);
}

HybridResult Library::hybrid(const Model& model, const std::string& text,
                             const Vector& query, std::size_t k) const {
    if (k == 0 || k > candidate_limit)
        throw std::invalid_argument("k must be between 1 and 20");
    if (text.find_first_not_of(" \t\r\n\f\v") == std::string::npos)
        throw std::invalid_argument("Provide a nonblank query");
    // The graph was built with this library's metric. Never silently mix metrics.
    if (impl_->metric != Metric::Cosine)
        throw std::logic_error("Open the library with cosine distance for hybrid search");
    HybridResult result;
    result.keywords = keyword(text, candidate_limit);
    result.neighbors = search(model, query, Algorithm::HNSW, candidate_limit, 50);
    result.fused = fuse_rrf(result.keywords, result.neighbors, k);
    return result;
}
} // namespace vb
