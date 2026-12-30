#include "vectorbase/storage.hpp"
#include <sqlite3.h>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace vb;
void require(bool good, const char* reason) {
    if (!good) throw std::runtime_error(reason);
}
template<class F> void rejects(F fn) {
    try {fn();}
    catch (const std::exception&) {return;}
    throw std::runtime_error("Expected an error");
}
void sql(const std::string& file, const char* query) {
    sqlite3* db=nullptr;
    require(sqlite3_open_v2(file.c_str(),&db,SQLITE_OPEN_READWRITE,nullptr)==SQLITE_OK,"open fixture");
    int rc=sqlite3_exec(db,query,nullptr,nullptr,nullptr);
    sqlite3_close(db);
    require(rc==SQLITE_OK,"edit fixture");
}

int main() {
    const Model m{"sample","v1",2};
    const Chunk one{"Quoted 'word' and a newline\nsecond line",{1.25f,-0.125f},0,1,2};
    const Chunk two{"second",{2,5},0,3,3};
    const std::string filename="O'Brien's notes.txt";
    const std::string path="storage-"+std::to_string(std::random_device{}())+".sqlite";
    int first,second;
    {
        Library db(path);
        require(!db.model() && db.list().empty(),"empty library");
        // The second insert fails after metadata, parent and first chunk are written.
        rejects([&]{db.insert(m,filename,"txt",{one,{"bad",{1,2,3},0,3,3}});});
        require(!db.model() && db.list().empty() && !db.get(1),"rollback first import");
        first=db.insert(m,filename,"txt",{one,two});
        require(db.list().size()==1 && db.list()[0].passages==2,"passage count");
        rejects([&]{db.insert(m,"bad","txt",{one,{"bad",{0,0},0,3,3}});});
        rejects([&]{db.insert(m,"bad","txt",{one,{"bad",{NAN,1},0,3,3}});});
        rejects([&]{db.insert(m,"bad","txt",{one,{"bad",{1,1},0,3,1}});});
        rejects([&]{db.insert(m,"bad","pdf",{one});});
        rejects([&]{db.insert(m,"bad","txt",{});});
        require(db.list().size()==1 && !db.get(3),"no orphan chunks");
        for (auto bad : {Model{"other","v1",2},Model{"sample","v2",2},Model{"sample","v1",3}}) {
            rejects([&]{db.insert(bad,filename,"txt",{one});});
            rejects([&]{db.search(bad,one.vector,Algorithm::HNSW);});
        }
        require(db.search(m,one.vector,Algorithm::HNSW).size()==2,"live index after rollback");
        second=db.insert(m,filename,"txt",{two});
        require(second!=first && db.list().size()==2,"same name distinct IDs");
    }
    {
        Library db(path);
        auto s=db.get(1).value();
        require(s.filename==filename && s.chunk.text==one.text && s.chunk.vector==one.vector &&
                s.chunk.first_line==1 && s.chunk.last_line==2,"round trip");
        require(db.model()->revision==m.revision && db.list().size()==2,"stored metadata");
        for (auto a : {Algorithm::Scan,Algorithm::KDTree,Algorithm::HNSW})
            require(db.search(m,one.vector,a).front().id==1,"restart ranking");
        require(db.erase(first) && !db.erase(first) && !db.get(1) && !db.get(2),"cascade");
        for (auto a : {Algorithm::Scan,Algorithm::KDTree,Algorithm::HNSW}) {
            auto hits=db.search(m,one.vector,a);
            require(hits.size()==1 && hits[0].id==3,"delete removed from indexes");
        }
    }
    {
        Library db(path,Metric::Manhattan);
        require(db.list().size()==1 && db.get(3)->document_id==second && !db.get(1),"durable delete");
        require(db.erase(second) && db.search(m,one.vector,Algorithm::HNSW).empty(),"empty index");
        int id=db.insert(m,"source.pdf","pdf",{{"text",{5,4},7}});
        require(id>second && db.get(4)->chunk.page==7 && !db.get(1),"stable IDs");
    }
    sql(path,"UPDATE passages SET embedding=x'00000000'");
    rejects([&]{Library bad(path);});
    sql(path,"PRAGMA user_version=99");
    rejects([&]{Library bad(path);});
    std::remove(path.c_str());
    {
        Library db(":memory:");
        Vector v(768,0.25f);
        v[40]=-9.25f;
        Model wide{"fixture","r1",768};
        db.insert(wide,"wide.txt","txt",{{"wide",v,0,1,1}});
        require(db.get(1)->chunk.vector==v,"768D");
    }
    std::cout << "Storage round trips, atomic rollback, cascade, metadata and invalid data passed.\n";
}
