#include "vectorbase/ingestion.hpp"
#include <iostream>
#include <stdexcept>
using namespace vb;
void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
template<class F> void reject(F run) {
    try {run();} catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("invalid input accepted");
}
int main() {
    std::string lines;
    for (int n=1; n<=951; ++n) {
        lines += "word"+std::to_string(n)+"\n";
        if (n!=1 && n!=499 && n!=500 && n!=501 && n!=950 && n!=951) continue;
        auto r=split_document({lines},false);
        check(r.source_words==static_cast<std::size_t>(n),"word count");
        check(r.chunks.size()==(n<=500?1u:n<=950?2u:3u),"boundary count");
        int first=1;
        for (const auto& c : r.chunks) {
            check(c.first_line==first && c.last_line==std::min(n,first+499),"line range");
            check(c.page==0 && c.vector.empty(),"text metadata");
            std::string expected;
            for (int i=first;i<=c.last_line;++i)
                expected+=(i==first?"":"\n")+std::string("word")+std::to_string(i);
            check(c.text==expected,"exact source text");
            first+=450;
        }
    }
    auto sample=split_document({"a b c d e"," ","f g h"},true,{3,1});
    check(sample.chunks.size()==3 && sample.chunks[1].text=="c d e" &&
          sample.chunks[2].text=="f g h" && sample.chunks[2].page==3 &&
          sample.skipped_pages==std::vector<int>{2},"PDF boundary");
    check(split_document({"1 2 3 4"},false,{2,0}).chunks[1].text=="3 4","zero overlap");
    check(split_document({"1 2 3 4"},false,{3,2}).chunks[1].text=="2 3 4","stride one");
    reject([]{split_document({"  \t\n"},false);});
    reject([]{split_document({""," "},true);});
    reject([]{split_document({"x"},false,{10,10});});
    reject([]{split_document({"x"},false,{0,0});});

    Library db(":memory:");
    Model m{"example","r1",2};
    int doc=db.insert_text("real.txt","txt",{{"unique deadlock",{},0,1,1}});
    check(!db.model() && db.pending_vectors()==1 && db.get(1)->chunk.vector.empty(),"no fake vector");
    check(db.keyword("unique").size()==1 && db.search(m,{1,2},Algorithm::Scan).empty(),"text only");
    reject([&]{db.insert_text("bad.txt","txt",{{"ghost",{},0,1,1},{"oops",{1,1},0,2,2}});});
    check(db.keyword("ghost").empty() && db.list().size()==1,"partial write");
    db.insert(m,"a.pdf","pdf",{{"manual deadlock",{3,4},2}});
    check(db.keyword("deadlock").size()==2,"mixed keyword index");
    for (auto method : {Algorithm::Scan,Algorithm::KDTree,Algorithm::HNSW}) {
        auto v=db.search(m,{3,4},method);
        check(v.size()==1 && v[0].id==2,"pending vector exclusion");
    }
    check(db.erase(doc) && db.pending_vectors()==0 && db.keyword("unique").empty(),"deletion");
    std::cout<<"Window boundaries, page references and mixed vector states passed.\n";
}
