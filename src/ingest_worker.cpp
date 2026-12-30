#include "vectorbase/ingestion.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "pipe_fields.hpp"
using wire::number;
using wire::field;
int main() try {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    std::size_t remaining=64*1024*1024;
    const bool preview=number(1);
    const bool pdf=number(1);
    const vb::Window window{number(100000),number(100000)};
    const auto dbfile=field(remaining), filename=field(remaining);
    const auto count=number(100000);
    std::vector<std::string> blocks;
    for (std::size_t i=0;i<count;++i) blocks.push_back(field(remaining));
    if (std::cin.peek()!=EOF) throw std::invalid_argument("Unexpected trailing input");
    const auto result=vb::split_document(blocks,pdf,window);
    for (int p : result.skipped_pages)
        std::cout << "Warning: skipped page " << p << " (no extractable text).\n";
    std::cout << filename << " | source words=" << result.source_words
              << " passages=" << result.chunks.size() << '\n';
    if (preview) {
        int ordinal=0;
        for (const auto& c : result.chunks) {
            std::cout << "Passage " << ++ordinal;
            if (pdf) std::cout << " | page " << c.page;
            else std::cout << " | lines " << c.first_line << "-" << c.last_line;
            std::cout << "\n" << c.text << "\n\n";
        }
    } else {
        vb::Library db(dbfile);
        int id=db.insert_text(filename,pdf?"pdf":"txt",result.chunks);
        std::cout << "Saved document=" << id << ". BM25 ready. Embeddings pending.\n";
    }
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
