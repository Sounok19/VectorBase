#include "vectorbase/storage.hpp"
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <stdexcept>

using namespace vb;
namespace {
const Model demo{"manual-2d","lesson-04",2};
void usage() {
    std::cerr << "Usage: storage_demo FILE.sqlite COMMAND\n"
              << "  seed                       Create two sample documents in a fresh library\n"
              << "  list                       Show model and document IDs\n"
              << "  show PASSAGE_ID            Read one stored passage\n"
              << "  add FILENAME X Y TEXT      Add one line with a manual vector\n"
              << "  keyword QUERY [K]          Rank words and explain each BM25 score\n"
              << "  hybrid QUERY X Y [K]       Fuse BM25 and cosine HNSW (manual query vector)\n"
              << "  Or run storage_demo --hybrid-demo for a temporary example.\n"
              << "  search X Y                 Compare all three indexes (Euclidean)\n"
              << "  delete DOCUMENT_ID --yes   Delete a document with all its passages\n";
}
int positive(const std::string& s) {
    std::size_t used = 0;
    int n = std::stoi(s,&used);
    if (n < 1 || used!=s.size()) throw std::invalid_argument("Expected a positive ID");
    return n;
}
float coordinate(const std::string& s) {
    std::size_t used = 0;
    float x = std::stof(s,&used);
    if (used!=s.size()) throw std::invalid_argument("Invalid coordinate");
    return x;
}
void print(const Source& r) {
    std::cout << "passage=" << r.id << " document=" << r.document_id << " " << r.filename;
    if (r.chunk.page) std::cout << " page " << r.chunk.page;
    else std::cout << " lines " << r.chunk.first_line << '-' << r.chunk.last_line;
    std::cout << " | " << r.chunk.text << '\n';
}

void compare(const Library& db, const std::string& text, const Vector& query, std::size_t k) {
    const auto result = db.hybrid(demo,text,query,k);
    std::cout << "Query: " << text << " | manual vector [" << query[0] << ", " << query[1]
              << "] | cosine HNSW | RRF offset " << rrf_offset << '\n'
              << "Rank    BM25 ID    HNSW ID    RRF ID\n";
    auto at = [](const auto& hits, std::size_t i) {
        return i < hits.size() ? std::to_string(hits[i].id) : "-";
    };
    for (std::size_t i=0; i<result.keywords.size() || i<result.neighbors.size() || i<result.fused.size(); ++i) {
        std::cout << std::left << std::setw(8) << i+1 << std::setw(11) << at(result.keywords,i)
                  << std::setw(11) << at(result.neighbors,i) << at(result.fused,i) << '\n';
    }
    if (result.fused.empty()) std::cout << "No passages found.\n";
    auto rank = [](std::size_t r) { return r ? std::to_string(r) : "-"; };
    std::cout << std::fixed << std::setprecision(8);
    for (const auto& hit : result.fused) {
        std::cout << "RRF=" << hit.score << " BM25 rank=" << rank(hit.keyword_rank)
                  << " HNSW rank=" << rank(hit.vector_rank) << " ";
        print(db.get(hit.id).value());
    }
}
}

int main(int argc, char** argv) try {
    if (argc==2 && std::string(argv[1])=="--hybrid-demo") {
        Library db(":memory:",Metric::Cosine);
        db.insert(demo,"exam.txt","txt",{{"CS301 deadlock exam questions",{0,1},0,1,1}});
        db.insert(demo,"notes.txt","txt",{{"Deadlock prevention and avoidance",{4,1},0,1,1}});
        db.insert(demo,"processes.txt","txt",{{"Processes waiting for resources",{1,0},0,1,1}});
        db.insert(demo,"memory.txt","txt",{{"Paging and memory management",{1,1},0,1,1}});
        compare(db,"CS301 deadlock",{1,0},4);
        return 0;
    }
    if (argc<3) { usage(); return 1; }
    const std::string file=argv[1], cmd=argv[2];
    if (cmd!="seed" && cmd!="add" && !std::filesystem::exists(file))
        throw std::invalid_argument("Library does not exist. Start with seed or add.");
    Library db(file,cmd=="hybrid" ? Metric::Cosine : Metric::Euclidean);
    if (db.pending_vectors() && (cmd=="list" || cmd=="hybrid" || cmd=="search"))
        std::cout << "Awaiting embeddings: " << db.pending_vectors()
                  << " passages (keyword only, excluded from vector rankings).\n";
    if (cmd=="seed" && argc==3) {
        if (db.model() || db.pending_vectors()) throw std::invalid_argument("Use a fresh file for the sample");
        db.insert(demo,"OS.pdf","pdf",{
            {"A process is a running program.",{6,8},1},
            {"Deadlock can involve a circular wait.",{3,5},2}});
        db.insert(demo,"Networks.txt","txt",{
            {"A router forwards packets.",{5,4},0,1,1},
            {"TCP provides a byte stream.",{-3,-4},0,2,2}});
        std::cout << "Saved 2 sample documents and 4 manual vectors. Run list or search in a new process.\n";
    } else if (cmd=="add" && argc==7) {
        int id = db.insert(demo,argv[3],"txt",{{argv[6],{coordinate(argv[4]),coordinate(argv[5])},0,1,1}});
        std::cout << "Saved document=" << id << '\n';
    } else if (cmd=="list" && argc==3) {
        if (auto m=db.model())
            std::cout << m->name << " revision=" << m->revision << " dimensions=" << m->dimensions << '\n';
        auto docs=db.list();
        std::cout << "Documents: " << docs.size() << '\n';
        for (const auto& doc : docs)
            std::cout << "document=" << doc.id << " " << doc.filename << " passages=" << doc.passages
                      << " created=" << doc.created_at << " UTC\n";
    } else if (cmd=="show" && argc==4) {
        auto r=db.get(positive(argv[3]));
        if (!r) throw std::invalid_argument("Passage not found");
        print(*r);
        if (r->chunk.vector.empty()) {
            std::cout << "Awaiting embedding. Keyword search is available.\n";
            return 0;
        }
        std::cout << "Stored vector:";
        for (auto x : r->chunk.vector) std::cout << ' ' << x;
        std::cout << '\n';
    } else if (cmd=="keyword" && (argc==4 || argc==5)) {
        KeywordTrace trace;
        auto hits=db.keyword(argv[3],argc==5 ? positive(argv[4]) : 5,&trace);
        std::cout << std::fixed << std::setprecision(4)
                  << "BM25 | passages=" << trace.passages << " average words=" << trace.average_length
                  << " postings read=" << trace.postings_read << " hits=" << hits.size() << '\n';
        if (hits.empty()) std::cout << "No matching terms.\n";
        for (const auto& hit : hits) {
            std::cout << "score=" << hit.score << " ";
            print(db.get(hit.id).value());
            for (const auto& t : trace.terms.at(hit.id))
                std::cout << "  " << t.term << " tf=" << t.frequency << " df=" << t.passage_count
                          << " idf=" << t.idf << " points=" << t.points << '\n';
        }
    } else if (cmd=="hybrid" && (argc==6 || argc==7)) {
        compare(db,argv[3],{coordinate(argv[4]),coordinate(argv[5])},argc==7 ? positive(argv[6]) : 5);
    } else if (cmd=="search" && argc==5) {
        Vector q{coordinate(argv[3]),coordinate(argv[4])};
        std::cout << "Euclidean distance, top 5 | manual coordinates\n";
        for (auto algo : {Algorithm::Scan,Algorithm::KDTree,Algorithm::HNSW}) {
            auto hits=db.search(demo,q,algo);
            std::cout << (algo==Algorithm::Scan?"Scan":algo==Algorithm::KDTree?"KD-tree":"HNSW")
                      << " hits=" << hits.size() << '\n';
            for (auto hit : hits) {
                std::cout << "  distance=" << std::setprecision(6) << hit.distance << " ";
                print(db.get(hit.id).value());
            }
        }
    } else if (cmd=="delete" && argc==5 && std::string(argv[4])=="--yes") {
        int id=positive(argv[3]);
        if (!db.erase(id)) throw std::invalid_argument("Document not found");
        std::cout << "Removed document=" << id << " and its passages.\n";
    } else { usage(); return 1; }
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Storage error: " << e.what() << '\n';
    return 2;
}
