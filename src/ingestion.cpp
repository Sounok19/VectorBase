#include "vectorbase/ingestion.hpp"
#include <algorithm>
#include <deque>
#include <stdexcept>

namespace vb {
Ingestion split_document(const std::vector<std::string>& blocks, bool pdf, Window window) {
    if (window.overlap >= window.words)
        throw std::invalid_argument("Require 0 <= overlap < words");
    if (!pdf && blocks.size()!=1) throw std::invalid_argument("Expected a single TXT block");
    Ingestion out;
    struct Word { std::size_t start, end; int line; };
    for (std::size_t page=0; page<blocks.size(); ++page) {
        const auto& text = blocks[page];
        std::deque<Word> words;
        auto emit = [&] {
            const auto& first = words.front();
            const auto& last = words.back();
            Chunk c;
            c.text = text.substr(first.start,last.end-first.start);
            if (pdf) c.page = static_cast<int>(page+1);
            else { c.first_line=first.line; c.last_line=last.line; }
            out.chunks.push_back(std::move(c));
        };
        int line = 1;
        auto space = [](char c) { return c==' ' || (c>='\t' && c<='\r'); };
        for (std::size_t i=0; i<text.size();) {
            if (space(text[i])) {
                if (text[i]=='\n') ++line;
                ++i;
                continue;
            }
            // Slide only when the next word exists. No trailing overlap-only chunk.
            if (words.size()==window.words) {
                emit();
                while (words.size()>window.overlap) words.pop_front();
            }
            const auto begin = i;
            while (i<text.size() && !space(text[i])) ++i;
            words.push_back({begin,i,line});
            ++out.source_words;
        }
        if (!words.empty()) emit();
        else if (pdf) out.skipped_pages.push_back(static_cast<int>(page+1));
    }
    if (out.chunks.empty())
        throw std::invalid_argument(pdf ? "No selectable text. Use a text PDF or run OCR first."
                                        : "Empty TXT. Choose a file containing text.");
    return out;
}
} // namespace vb
