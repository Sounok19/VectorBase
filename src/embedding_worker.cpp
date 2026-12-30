#include "vectorbase/storage.hpp"
#include "pipe_fields.hpp"
#include <iomanip>
#include <stdexcept>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace vb;
namespace {
Vector read_vector() {
    Vector v(768);
    for (auto& x : v)
        if (!(std::cin>>x)) throw std::invalid_argument("Incomplete vector");
    if (std::cin.get()!='\n') throw std::invalid_argument("Unexpected vector length");
    return v;
}
void end_input() {
    if (std::cin.peek()!=EOF) throw std::invalid_argument("Trailing input");
}
}

int main() try {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    std::size_t remaining=256*1024*1024;
    auto action=wire::field(remaining);
    auto path=wire::field(remaining);
    Model model{"nomic-embed-text:latest",wire::field(remaining),768};
    if (action=="index") {
        std::vector<EmbeddingUpdate> updates;
        const auto n=wire::number(1000000);
        for (std::size_t i=0;i<n;++i) {
            int id=static_cast<int>(wire::number(2147483647));
            auto text=wire::field(remaining);
            updates.push_back({id,std::move(text),read_vector()});
        }
        end_input();
        Library db(path);
        db.attach_embeddings(model,updates);
        std::cout<<"Saved "<<n<<" embeddings (768D). Pending: "<<db.pending_vectors()<<"\n";
    } else {
        int k=static_cast<int>(wire::number(20));
        auto text=wire::field(remaining);
        auto q=read_vector();
        end_input();
        Library db(path);
        if (db.pending_vectors()) throw std::runtime_error("Run index first to cover all passages.");
        auto show=[&](int id) {
            auto s=db.get(id).value();
            std::cout<<" | passage "<<id<<" | "<<s.filename;
            if (s.chunk.page) std::cout<<" page "<<s.chunk.page;
            else std::cout<<" lines "<<s.chunk.first_line<<"-"<<s.chunk.last_line;
            std::cout<<"\n"<<s.chunk.text<<"\n\n";
        };
        std::cout<<std::fixed<<std::setprecision(6);
        if (action=="context" || action=="semantic_context") {
#ifdef _WIN32
            _setmode(_fileno(stdout),_O_BINARY);
#endif
            // Byte counts keep arbitrary UTF-8 filenames and multiline chunks intact.
            auto write_hit=[&](int id) {
                const auto s=db.get(id).value();
                std::cout<<id<<" "<<s.chunk.page<<" "<<s.chunk.first_line<<" "
                         <<s.chunk.last_line<<" "<<s.filename.size()<<" "<<s.chunk.text.size()<<'\n'
                         <<s.filename<<s.chunk.text;
            };
            if (action=="context") {
                for (const auto& h:db.hybrid(model,text,q,k).fused) write_hit(h.id);
            } else {
                for (const auto& h:db.search(model,q,Algorithm::HNSW,k,50)) write_hit(h.id);
            }
        } else if (action=="hybrid") {
            for (const auto& h:db.hybrid(model,text,q,k).fused) {
                std::cout<<"RRF="<<h.score<<" BM25 rank="<<(h.keyword_rank?std::to_string(h.keyword_rank):"-")
                         <<" HNSW rank="<<(h.vector_rank?std::to_string(h.vector_rank):"-");
                show(h.id);
            }
        } else if (action=="scan" || action=="semantic") {
            auto method=action=="scan"?Algorithm::Scan:Algorithm::HNSW;
            for (const auto& h:db.search(model,q,method,k,50)) {
                std::cout<<"Cosine similarity="<<1-h.distance;
                show(h.id);
            }
        } else throw std::invalid_argument("Unknown query mode");
    }
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}

