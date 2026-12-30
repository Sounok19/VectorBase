#include "stats.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace vb;
using Clock = std::chrono::steady_clock;
using Hits = std::vector<Hit>;
constexpr int k = 5, queries = 20, trials = 11;
constexpr unsigned seed = 42;
constexpr HnswConfig graph{12,100,seed};

struct Method { const char* name; int ef; };
constexpr std::array<Method,5> methods{{
    {"Scan",0}, {"KD-tree",0}, {"HNSW-5",5}, {"HNSW-15",15}, {"HNSW-50",50}
}};
struct Scenario { int n, d; Metric metric; };
const char* label(Metric m) {
    if (m == Metric::Cosine) return "cosine";
    return m == Metric::Manhattan ? "manhattan" : "euclidean";
}
std::ofstream output(const fs::path& file) {
    std::ofstream stream;
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    stream.open(file);
    stream << std::fixed << std::setprecision(6);
    return stream;
}
struct Files {
    std::ofstream raw, summary, builds, per_query, inputs;
    explicit Files(const fs::path& folder)
        : raw(output(folder/"trials.csv")), summary(output(folder/"summary.csv")),
          builds(output(folder/"build.csv")), per_query(output(folder/"queries.csv")),
          inputs(output(folder/"inputs.csv")) {
        const std::string prefix = "n,d,metric,";
        raw << prefix << "query,trial,position,method,us,matched,ids\n";
        summary << prefix << "method,p50_us,p95_us,speedup,recall_pct,matched,total\n";
        builds << prefix << "shared_and_kd_ms,hnsw_ms\n";
        per_query << prefix << "query,method,median_us,speedup,matched,ids\n";
        inputs << "d,kind,id,coordinates\n";
    }
    void finish() {
        raw.close(); summary.close(); builds.close(); per_query.close(); inputs.close();
    }
};

void metadata(const fs::path& folder, bool real) {
    auto log = output(folder/"config.txt");
    log << (real ? "VectorBase lesson 8, build " : "VectorBase lesson 3, build ") << __DATE__ << " " << __TIME__
        << "\nCompiler: " << VB_COMPILER << "\nCMake profile: " << VB_PROFILE
        << "\nLogical CPU threads: " << std::thread::hardware_concurrency();
#ifdef _WIN32
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        log << "\nVisible physical memory (MiB): " << status.ullTotalPhys / (1024*1024);
    char cpu[256]{};
    DWORD length = sizeof(cpu);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     "ProcessorNameString", RRF_RT_REG_SZ, nullptr, cpu, &length) == ERROR_SUCCESS)
        log << "\nWindows CPU: " << cpu;
#endif
    log << (real ? "\nNomic embeddings, 1000 CPython docstrings, 20 separate questions. See embedding.json." :
                 "\nSeed: 42, mt19937, data seed 42, query seed 43, integer coordinates [-100,100]")
        << "\nGraph seed: " << graph.seed << ", M=" << graph.links << ", efConstruction=" << graph.construction
        << ", efSearch=5/15/50\nk=" << k << ", queries=" << queries << ", trials=" << trials
        << "\nOne untimed warmup per method per query. Rotating order. Single caller."
        << "\nP50/P95 nearest rank across all timed calls per scenario and method."
        << "\nRecall counts each query once. Speedup = scan p50 / method p50."
        << "\nEach size uses the first n data IDs for its dimension in inputs.csv.\n";
    log.close();
}

// Independent streams ensure larger collections share both the same prefix and queries.
std::vector<Passage> generate(int n, int d, bool is_query, Files& files) {
    std::mt19937 rng(seed + (is_query ? 1 : 0));
    std::vector<Passage> rows;
    for (int id = 1; id <= n; ++id) {
        Vector v(d);
        do {
            for (float& x : v) x = static_cast<int>(rng() % 201) - 100;
        } while (std::all_of(v.begin(), v.end(), [](float x){return x == 0;}));
        files.inputs << d << ',' << (is_query ? "query" : "data") << ',' << id << ',';
        for (int i = 0; i < d; ++i) files.inputs << (i ? " " : "") << static_cast<int>(v[i]);
        files.inputs << '\n';
        rows.push_back({id,std::move(v)});
    }
    return rows;
}

std::string ids(const Hits& hits) {
    std::ostringstream out;
    for (const auto& hit : hits) out << hit.id << ' ';
    const auto text = out.str();
    return text.substr(0,text.size()-1);
}

std::string speedup(double base, double value) {
    if (value <= 0 || base <= 0) return "N/A";
    std::ostringstream s;
    s << std::fixed << std::setprecision(3) << base/value;
    return s.str();
}

void run(Scenario s, std::vector<Passage> data, const std::vector<Passage>& questions, Files& files) {
    const auto prefix = std::to_string(s.n)+","+std::to_string(s.d)+","+label(s.metric)+",";
    std::cout << "\n" << s.n << " rows x " << s.d << " dimensions, " << label(s.metric) << std::endl;
    const auto start = Clock::now();
    Search index(std::move(data));
    const auto ready = Clock::now();
    index.build_hnsw(s.metric,graph);
    const auto built = Clock::now();
    using Ms = std::chrono::duration<double,std::milli>;
    files.builds << prefix << Ms(ready-start).count() << ',' << Ms(built-ready).count() << '\n';

    struct Stats { std::vector<double> samples; std::size_t matches = 0; };
    std::array<Stats,methods.size()> all{};
    for (const auto& q : questions) {
        auto search = [&](std::size_t i) {
            if (i == 0) return index.scan(q.values,s.metric,k);
            if (i == 1) return index.kd_tree(q.values,s.metric,k);
            return index.hnsw(q.values,k,methods[i].ef);
        };
        std::array<Hits,methods.size()> warm;
        std::array<std::vector<double>,methods.size()> times;
        std::array<std::size_t,methods.size()> matches{};
        for (std::size_t i = 0; i < methods.size(); ++i) {
            warm[i] = search(i);
            matches[i] = bench::shared(warm[0],warm[i]);
            if (warm[i].size()!=k || (i==1 && ids(warm[i])!=ids(warm[0])))
                throw std::runtime_error("Unexpected result count or KD-tree mismatch");
            all[i].matches += matches[i];
        }
        for (int trial = 0; trial < trials; ++trial) {
            for (std::size_t pos = 0; pos < methods.size(); ++pos) {
                auto i = (pos + trial + q.id - 1) % methods.size();
                // Only the lookup and ordered result creation are inside this interval.
                const auto before = Clock::now();
                const auto hits = search(i);
                const auto after = Clock::now();
                double us = std::chrono::duration<double,std::micro>(after-before).count();
                if (ids(hits)!=ids(warm[i])) throw std::runtime_error("Unstable ranking");
                all[i].samples.push_back(us);
                times[i].push_back(us);
                files.raw << prefix << q.id << ',' << trial+1 << ',' << pos+1 << ','
                          << methods[i].name << ',' << us << ',' << matches[i] << ',' << ids(hits) << '\n';
            }
        }
        for (std::size_t i=0; i<methods.size(); ++i) {
            double median = bench::percentile(times[i],50);
            files.per_query << prefix << q.id << ',' << methods[i].name << ',' << median << ','
                            << speedup(bench::percentile(times[0],50),median) << ',' << matches[i]
                            << ',' << ids(warm[i]) << '\n';
        }
    }
    const auto base = bench::percentile(all[0].samples,50);
    for (std::size_t i=0; i<methods.size(); ++i) {
        const auto& a = all[i];
        double p50 = bench::percentile(a.samples,50), p95 = bench::percentile(a.samples,95);
        double recall = 100.0 * a.matches / (queries*k);
        files.summary << prefix << methods[i].name << ',' << p50 << ',' << p95 << ','
                      << speedup(base,p50) << ',' << recall << ',' << a.matches << ',' << queries*k << '\n';
        std::cout << std::setw(9) << methods[i].name << "  p50 " << std::fixed << std::setprecision(2)
                  << p50 << " us  p95 " << p95 << " us  speedup " << speedup(base,p50)
                  << "  recall " << recall << "%\n";
    }
}

int main(int argc,char** argv) try {
    if (argc != 2 && argc != 3)
        throw std::invalid_argument("Usage: vector_bench NEW_RESULT_FOLDER [NOMIC_INPUT_DIR]");
    fs::path folder(argv[1]);
    if (!fs::create_directories(folder)) throw std::runtime_error("Choose a new folder to preserve earlier runs.");
    metadata(folder, argc==3);
    Files files(folder);
    if (argc==3) {
        fs::path source(argv[2]);
        auto read = [&](const char* file, const char* kind, int count) {
            std::ifstream stream(source/file);
            std::vector<Passage> rows;
            files.inputs << std::defaultfloat << std::setprecision(9);
            for (int id=1;id<=count;++id) {
                Vector v(768);
                files.inputs<<"768,"<<kind<<','<<id<<',';
                for (int j=0;j<768;++j) {
                    if (!(stream>>v[j])) throw std::runtime_error("Missing or malformed embedding input");
                    files.inputs<<(j ? " " : "")<<v[j];
                }
                files.inputs<<'\n';
                rows.push_back({id,std::move(v)});
            }
            stream>>std::ws;
            if (!stream.eof()) throw std::runtime_error("Unexpected extra vector data");
            return rows;
        };
        for (auto file : {"labels.csv","embedding.json","corpus.txt"})
            fs::copy_file(source/file,folder/file);
        auto data=read("passages.txt","data",1000);
        auto qs=read("questions.txt","query",queries);
        run({1000,768,Metric::Cosine},std::move(data),qs,files);
    } else for (int d : {2,16,128,768}) {
        int max_n = (d == 16 || d == 128) ? 5000 : 1000;
        const auto data = generate(max_n,d,false,files);
        const auto qs = generate(queries,d,true,files);
        for (int n : {1000,5000}) {
            if (n > max_n) continue;
            run({n,d,Metric::Euclidean},{data.begin(),data.begin()+n},qs,files);
        }
        if (d==16) run({1000,d,Metric::Manhattan},{data.begin(),data.begin()+1000},qs,files);
        if (d==768) run({1000,d,Metric::Cosine},data,qs,files);
    }
    files.finish();
    std::cout << "\nSaved results to " << folder << '\n';
} catch (const std::exception& e) {
    std::cerr << "Benchmark failed: " << e.what() << '\n';
    return 1;
}
