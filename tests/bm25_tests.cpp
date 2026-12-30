#include "vectorbase/storage.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace vb;
void check(bool condition, const char* name) {
    if (!condition) throw std::runtime_error(name);
}
template<class F> void rejects(F fn) {
    try { fn(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected validation error");
}
int main() {
    check(BM25::tokenize("  CS301, DEADLOCK! co-op...42") ==
          std::vector<std::string>{"cs301","deadlock","co","op","42"}, "tokenize");
    BM25 words;
    KeywordTrace trace;
    check(words.search("hi",5,&trace).empty() && trace.passages==0,"empty corpus");
    words.add(8,"CS301 deadlock prevention notes");
    words.add(2,"Deadlock detection deadlock recovery");
    words.add(5,"CS302 network routing notes");
    rejects([&]{words.add(8,"duplicate");});
    rejects([&]{words.search("notes",0);});
    rejects([&]{words.search("notes",21);});
    auto hits=words.search("CS301, deadlock!",5,&trace);
    check(hits.size()==2 && hits[0].id==8 && hits[1].id==2,"OR ranking");
    // Equal lengths reduce the BM25 length penalty to k1.
    check(std::abs(hits[0].score-(std::log(4./1.5)+std::log(4./2.5))) < 1e-12,"two terms");
    check(std::abs(hits[1].score-std::log(4./2.5)*1.375) < 1e-12,"saturation");
    check(trace.average_length==4 && trace.postings_read==3 && trace.terms.at(2)[0].frequency==2,
          "trace");
    check(words.search("deadlock DEADLOCK cs301",1).at(0).score==hits[0].score,"query repetition");
    check(words.search("notes").front().id==5,"ties by ID");
    check(words.search("cs30").empty() && words.search("...").empty(),"exact tokens only");
    check(words.search("missing",5,&trace).empty() && trace.terms.empty() && trace.postings_read==0,
          "clear trace");
    BM25 lengths;
    lengths.add(10,"alpha");
    lengths.add(9,"alpha beta gamma delta");
    check(lengths.search("alpha")[0].id==10,"length normalization");
    BM25 blank;
    blank.add(42,"---");
    check(blank.search("notes").empty(),"zero token corpus");

    Library db(":memory:");
    const Model model{"fixture","r1",2};
    int first=db.insert(model,"one.txt","txt",{{"CS301 deadlock",{1,1},0,1,1}});
    db.insert(model,"two.txt","txt",{{"deadlock",{2,2},0,1,1}});
    auto before=db.keyword("deadlock").front().score;
    rejects([&]{ db.insert(model,"broken.txt","txt",{{"ghost",{1,1},0,1,1},{"bad",{2},0,2,2}}); });
    check(db.keyword("ghost").empty() && db.keyword("deadlock").front().score==before,"rollback");
    check(db.erase(first) && db.keyword("cs301").empty(),"removed keyword");
    auto left=db.keyword("deadlock");
    check(left.size()==1 && left[0].id==2 && std::abs(left[0].score-std::log(4./3))<1e-12,
          "recalculated collection statistics");
    std::cout << "BM25 formula, ranking, limits, tokenizer, deletion and rollback passed.\n";
}
