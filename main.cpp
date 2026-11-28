// Owner: Abeerah
// Build: g++ -O3 -std=c++17 -fopenmp graph.cpp sketch.cpp gain.cpp first_round.cpp celf.cpp main.cpp -o pacim -lpsapi
// Run:   pacim --graph data/ca-GrQc.txt --version P --threads 4
// Prints a CSV header line and one data line.
#include "common.h"
#include <chrono>
#include <cstdio>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

static double peak_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc;
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc);
    return pmc.PeakWorkingSetSize / 1048576.0;
#else
    rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    return ru.ru_maxrss / 1024.0; // Linux reports KB
#endif
}

template <class T> static std::string join(const std::vector<T>& xs) {
    std::string s;
    for (size_t i = 0; i < xs.size(); i++) s += (i ? ";" : "") + std::to_string(xs[i]);
    return s;
}

static int usage() {
    std::fprintf(stderr,
        "usage: pacim --graph FILE [--version S|P|H] [--threads T] [--k 5] [--samples 64]\n"
        "             [--p 0.2] [--sample-seed 1] [--draw-seed 1]\n"
        "  S = serial, random centers; P = OpenMP, random centers; H = OpenMP, degree centers\n");
    return 2;
}

int main(int argc, char** argv) {
    std::string path, version = "P";
    Params par;
    par.threads = 1;
    uint64_t draw_seed = 1;
    try {
        if (argc % 2 == 0) return usage();
        for (int i = 1; i < argc; i += 2) {
            std::string k = argv[i], v = argv[i + 1];
            if (k == "--graph") path = v;
            else if (k == "--version") version = v;
            else if (k == "--threads") par.threads = std::stoi(v);
            else if (k == "--k") par.k = std::stoi(v);
            else if (k == "--samples") par.samples = std::stoi(v);
            else if (k == "--p") par.p = std::stod(v);
            else if (k == "--sample-seed") par.sample_seed = std::stoull(v);
            else if (k == "--draw-seed") draw_seed = std::stoull(v);
            else return usage();
        }
        if (path.empty() || (version != "S" && version != "P" && version != "H")) return usage();
        if (version == "S") par.threads = 0;
        else if (par.threads < 1) return usage();
        if (par.k < 1 || par.samples < 1 || par.p < 0 || par.p > 1) return usage();

        Graph g = load_graph(path); // file I/O, not timed
        const int c = center_count(g.n);

        using clk = std::chrono::steady_clock;
        auto secs = [](clk::time_point a, clk::time_point b) { return std::chrono::duration<double>(b - a).count(); };
        auto t0 = clk::now();
        Centers ct = version == "H" ? degree_centers(g, c) : random_centers(g.n, c, draw_seed);
        auto t1 = clk::now();
        std::vector<Sketch> sk = build_sketches(g, ct, par);
        auto t2 = clk::now();
        Result res = run_celf(g, ct, sk, par);
        auto t3 = clk::now();

        const Counters& k = res.counters;
        std::printf("graph,version,threads,k,samples,p,sample_seed,draw_seed,n,m,c,"
                    "t_centers,t_sketch,t_first,t_celf_rest,t_total,peak_mb,"
                    "lookups,center_hits,vertices,edges,rechecks,gains,seeds\n");
        std::printf("%s,%s,%d,%d,%d,%g,%llu,%llu,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.1f,"
                    "%llu,%llu,%llu,%llu,%s,%s,%s\n",
                    path.c_str(), version.c_str(), par.threads, par.k, par.samples, par.p,
                    (unsigned long long)par.sample_seed,
                    (unsigned long long)(version == "H" ? 0 : draw_seed),
                    g.n, g.m, c, secs(t0, t1), secs(t1, t2), res.first_round_sec,
                    secs(t2, t3) - res.first_round_sec, secs(t0, t3), peak_mb(),
                    (unsigned long long)k.lookups, (unsigned long long)k.center_hits,
                    (unsigned long long)k.vertices, (unsigned long long)k.edges,
                    join(res.rechecks).c_str(), join(res.gains).c_str(), join(res.seeds).c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
