#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
inline int thread_id() { return omp_get_thread_num(); }
#else
inline int thread_id() { return 0; }
#endif

// sorted by ID. eid[i] is the undirected edge ID of adj[i], same in both directions.
struct Graph {
    int n = 0;  // vertices, IDs 0..n-1
    int m = 0;  
    std::vector<int64_t> offset;  // n+1
    std::vector<int> adj, eid;    // 2m each
};

struct Centers {
    std::vector<int> index;  // n entries: center number 0..c-1, or -1
    std::vector<int> vertex; 
};

struct Sketch {
    std::vector<int> label; // center i -> representative center in its component
    std::vector<int> size;  // at the representative: component size, 0 once covered
};

// alignas(64): one cache line each, so threads don't false-share in a vector.
struct alignas(64) Workspace {
    std::vector<uint32_t> visited; // n entries, visited[v] == stamp means seen
    std::vector<int> queue;
    uint32_t stamp = 0;            // clear visited if this wraps to 0
    explicit Workspace(int n) : visited(n, 0) { queue.reserve(n); }
};

// One per thread, summed at the end.
struct alignas(64) Counters {
    uint64_t lookups = 0;     // searches, one per (vertex, sample)
    uint64_t center_hits = 0; // searches answered at a center
    uint64_t vertices = 0;    // distinct vertices inspected for a center or seed
    uint64_t edges = 0;       // adjacency entries checked, live or not
    Counters& operator+=(const Counters& o) {
        lookups += o.lookups; center_hits += o.center_hits;
        vertices += o.vertices; edges += o.edges;
        return *this;
    }
    bool operator==(const Counters& o) const {
        return lookups == o.lookups && center_hits == o.center_hits &&
               vertices == o.vertices && edges == o.edges;
    }
};

struct Params {
    int k = 5;                // seeds to select
    int samples = 64;         // R
    double p = 0.2;           // edge activation probability
    uint64_t sample_seed = 1; // controls live edges only
    int threads = 0;          // 0 = serial version S
};

struct Result {
    std::vector<int> seeds;
    std::vector<int64_t> gains; // summed over samples, per round
    std::vector<int> rechecks;  // CELF re-checks, per round
    Counters counters;
    double first_round_sec = 0; // part of run_celf's time
};

inline uint64_t mix64(uint64_t x) { // splitmix64
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

// Pure function of its arguments: identical samples on every version, thread count
// and machine. Use this everywhere; no std:: random distributions.
inline bool edge_live(int edge, int sample, uint64_t seed, double p) {
    uint64_t h = mix64(mix64(mix64(seed) ^ uint64_t(sample)) ^ uint64_t(edge));
    return double(h >> 11) * 0x1.0p-53 < p;
}

inline int center_count(int n) { // 5% rounded down, at least 1
    int c = n / 20;
    return c > 0 ? c : 1;
}

// graph.cpp (A)
// Drops self-loops and duplicate/reverse edges. build_graph expects IDs in 0..n-1.
Graph build_graph(int n, std::vector<std::pair<int, int>> edges);
// Reads a SNAP edge list ('#' comments), renumbering IDs to 0..n-1 in ascending order.
Graph load_graph(const std::string& path);

// sketch.cpp (A)
Centers random_centers(int n, int c, uint64_t draw_seed); // without replacement
std::vector<Sketch> build_sketches(const Graph& g, const Centers& centers, const Params& par);

// celf.cpp (B)
Centers degree_centers(const Graph& g, int c); // ties: smallest vertex ID
Result run_celf(const Graph& g, const Centers& centers, std::vector<Sketch>& sketches,
                const Params& par);

// gain.cpp (B)
// New vertices v would reach in one sample.
int gain(const Graph& g, const Centers& centers, const Sketch& sk, int sample,
         const Params& par, const std::vector<char>& is_seed, int v,
         Workspace& ws, Counters& cnt);
// Mark v's component covered in one sample (does not touch is_seed).
void cover(const Graph& g, const Centers& centers, Sketch& sk, int sample,
           const Params& par, int v, Workspace& ws);

// first_round.cpp (A)
// Gain of every vertex with no seeds, summed over samples. Adds its work to total.
std::vector<int64_t> first_round(const Graph& g, const Centers& centers,
                                 const std::vector<Sketch>& sketches,
                                 const Params& par, Counters& total);
