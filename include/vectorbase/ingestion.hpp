#pragma once
#include "vectorbase/storage.hpp"

namespace vb {
struct Window {
    std::size_t words = 500;
    std::size_t overlap = 50;
};
struct Ingestion {
    std::vector<Chunk> chunks;
    std::vector<int> skipped_pages;
    std::size_t source_words = 0;
};
// Input is UTF-8 with normalized whitespace and LF line endings.
// TXT has one block. PDF has one block per physical page, including blank pages.
Ingestion split_document(const std::vector<std::string>& blocks, bool pdf, Window window = {});
} // namespace vb
