#include "vectorbase/storage.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace vb;
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}
void near(double actual, double expected) {
    check(std::abs(actual-expected) < 1e-12, "wrong RRF score");
}
template<class F> void rejects(F run) {
    try { run(); } catch (const std::logic_error&) { return; }
    throw std::runtime_error("invalid input accepted");
}

int main() {
    // SDD section 4: A=1, B=2, C=3. Ranking, not score magnitude, is the input.
    const std::vector<KeywordHit> words{{1,999},{2,0.01}};
    const std::vector<Hit> vectors{{2,0.1},{3,0.2},{1,0.3}};
    auto hits = fuse_rrf(words, vectors);
    check(hits.size()==3 && hits[0].id==2 && hits[1].id==1 && hits[2].id==3,"SDD order");
    near(hits[0].score,1./62+1./61);
    near(hits[1].score,1./61+1./63);
    near(hits[2].score,1./62);
    check(!hits[2].keyword_rank && hits[2].vector_rank==2,"one-sided hit");
    check(fuse_rrf({},{}).empty(),"empty");
    near(fuse_rrf(words,{}).front().score,1./61);
    near(fuse_rrf({},vectors).front().score,1./61);
    auto tie=fuse_rrf({{12,20},{3,1}},{{3,0},{12,0.5}});
    check(tie[0].id==3 && tie[1].id==12,"stable tie break");
    auto dup=fuse_rrf({{9,2},{9,1},{7,1}},{{7,0},{7,0}});
    check(dup.size()==2 && dup[0].id==7 && dup[0].keyword_rank==2,"duplicate IDs");
    near(dup[0].score,1./62+1./61);
    near(dup[1].score,1./61);
    rejects([&]{fuse_rrf(words,vectors,0);});
    rejects([&]{fuse_rrf(words,vectors,21);});
    std::vector<KeywordHit> many;
    for(int i=1;i<=21;++i) many.push_back({i,1.});
    check(fuse_rrf(many,{{21,0}},1).front().id==1,"ignore rank 21");

    const Model model{"test","rev1",2};
    Library db(":memory:");
    check(db.hybrid(model,"CS301",{1,0}).fused.empty(),"empty library");
    const int paper=db.insert(model,"notes.pdf","pdf",{
        {"CS301 deadlock exam questions",{0,1},1},
        {"Deadlock prevention and avoidance",{4,1},2}});
    db.insert(model,"other.pdf","pdf",{
        {"Processes waiting for resources",{1,0},3},
        {"Paging and memory management",{1,1},4}});
    auto result=db.hybrid(model,"CS301 deadlock",{1,0},1);
    check(result.keywords.size()==2 && result.neighbors.size()==4 && result.fused.size()==1,"fuse before truncating");
    const auto& winner=result.fused.front();
    check(winner.id==2 && winner.keyword_rank==2 && winner.vector_rank==2,"second in both lists");
    near(winner.score,2./62);
    check(db.get(winner.id)->chunk.page==2,"citation by passage ID");
    rejects([&]{db.hybrid(model," \t",{1,0});});
    rejects([&]{db.hybrid(model,"word",{0,0});});
    rejects([&]{db.hybrid(model,"word",{1,0,1});});
    rejects([&]{db.hybrid({"test","wrong",2},"word",{1,0});});
    rejects([&]{db.hybrid(model,"word",{1,0},21);});
    Library wrong(":memory:",Metric::Manhattan);
    rejects([&]{wrong.hybrid(model,"word",{1,0});});
    check(db.erase(paper),"delete");
    auto after=db.hybrid(model,"CS301 deadlock",{1,0});
    check(after.keywords.empty() && after.fused.size()==2 && after.fused[0].id==3 &&
          after.fused[1].id==4,"stale ID or vector fallback failed");
    std::cout<<"RRF arithmetic, source ranks, ties, duplicates, candidate depth and storage passed.\n";
}
