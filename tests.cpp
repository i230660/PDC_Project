// Owner: Areeba
// Build: g++ -O2 -std=c++17 -fopenmp graph.cpp sketch.cpp gain.cpp first_round.cpp celf.cpp tests.cpp -o tests
// Run:   tests        (prints PASS lines, exits 1 on the first failure)
#include "common.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

// ---------- graphs ----------
static Graph chain(int n) {
    std::vector<std::pair<int, int>> e;
    for (int i = 0; i + 1 < n; i++) e.push_back({i, i + 1});
    return build_graph(n, e);
}
static Graph star(int leaves) { // hub is vertex 0
    std::vector<std::pair<int, int>> e;
    for (int i = 1; i <= leaves; i++) e.push_back({0, i});
    return build_graph(leaves + 1, e);
}
static Graph disconnected() { // chain 0-9, star 10-15, isolated 16-19, triangle 20-22
    std::vector<std::pair<int, int>> e;
    for (int i = 0; i < 9; i++) e.push_back({i, i + 1});
    for (int i = 11; i <= 15; i++) e.push_back({10, i});
    e.push_back({20, 21}); e.push_back({21, 22}); e.push_back({20, 22});
    return build_graph(23, e);
}
static Graph random_graph(int n, int m, uint64_t seed) {
    std::vector<std::pair<int, int>> e;
    for (int i = 0; i < m; i++)
        e.push_back({int(mix64(seed + 2 * i) % n), int(mix64(seed + 2 * i + 1) % n)});
    return build_graph(n, e);
}

// ---------- full-BFS reference ----------
// New vertices v reaches in one sample: its whole live component, or 0 if it holds a seed.
static int ref_gain(const Graph& g, int r, const Params& par, const std::vector<char>& is_seed, int v) {
    std::vector<char> seen(g.n, 0);
    std::vector<int> q{v};
    seen[v] = 1;
    bool has_seed = false;
    for (size_t h = 0; h < q.size(); h++) {
        int u = q[h];
        has_seed |= is_seed[u] != 0;
        for (int64_t e = g.offset[u]; e < g.offset[u + 1]; e++)
            if (!seen[g.adj[e]] && edge_live(g.eid[e], r, par.sample_seed, par.p)) {
                seen[g.adj[e]] = 1;
                q.push_back(g.adj[e]);
            }
    }
    return has_seed ? 0 : int(q.size());
}

// Plain greedy scan. Every gain() call is checked against the full BFS.
static Result checked_greedy(const Graph& g, const Centers& ct, const Params& par) {
    auto sk = build_sketches(g, ct, par);
    std::vector<char> is_seed(g.n, 0);
    Workspace ws(g.n);
    Counters cnt;
    Result res;
    for (int round = 0; round < par.k && round < g.n; round++) {
        int best = -1;
        int64_t best_gain = -1;
        for (int v = 0; v < g.n; v++) {
            int64_t s = 0;
            for (int r = 0; r < par.samples; r++) {
                int a = ref_gain(g, r, par, is_seed, v);
                CHECK(gain(g, ct, sk[r], r, par, is_seed, v, ws, cnt) == a);
                s += a;
            }
            if (!is_seed[v] && s > best_gain) { best_gain = s; best = v; } // ties: smallest ID
        }
        res.seeds.push_back(best);
        res.gains.push_back(best_gain);
        for (int r = 0; r < par.samples; r++) cover(g, ct, sk[r], r, par, best, ws);
        is_seed[best] = 1;
    }
    return res;
}

static Result celf(const Graph& g, const Centers& ct, const Params& par) {
    auto sk = build_sketches(g, ct, par);
    return run_celf(g, ct, sk, par);
}

// ---------- tests ----------
static void test_load() {
    const char* path = "test_graph.tmp";
    {
        std::ofstream f(path);
        f << "# comment\n100 200\n200 100\n100 100\n300 200\n\n100 200\n";
    }
    Graph g = load_graph(path);
    std::remove(path);
    CHECK(g.n == 3 && g.m == 2); // ids 100,200,300; edges {0,1},{1,2}
    CHECK(g.adj[g.offset[1]] == 0 && g.adj[g.offset[1] + 1] == 2);
    CHECK(g.eid[g.offset[0]] == g.eid[g.offset[1]]); // same ID both directions
    std::puts("PASS load and clean");
}

static void test_reference() {
    struct Case { const char* name; Graph g; };
    Case cases[] = {{"chain", chain(12)}, {"star", star(8)}, {"disconnected", disconnected()},
                    {"random", random_graph(60, 90, 7)}};
    int checked = 0;
    for (auto& [name, g] : cases)
        for (double p : {0.3, 0.7, 1.0}) {
            Params par;
            par.k = 4; par.samples = 8; par.p = p; par.threads = 0;
            std::vector<Centers> configs = {random_centers(g.n, 1, 3),        // one center: others have none
                                            random_centers(g.n, g.n / 4 + 1, 5), // several per component
                                            random_centers(g.n, g.n, 1),      // every vertex a center
                                            degree_centers(g, 2)};
            for (const auto& ct : configs) {
                Result ref = checked_greedy(g, ct, par);
                Result got = celf(g, ct, par);
                CHECK(got.seeds == ref.seeds);
                CHECK(got.gains == ref.gains);
                checked++;
            }
        }
    std::printf("PASS full-BFS reference and CELF = greedy (%d configurations)\n", checked);
}

static void test_exact_spread() {
    // Four-leaf star, hub as only seed, p = 0.5. Find one sample for each of the
    // 16 live-edge patterns; gain must be 1 + live leaves, averaging exactly 3.
    Graph g = star(4);
    Params par;
    par.p = 0.5; par.samples = 1; par.threads = 0;
    std::vector<int> sample_of(16, -1);
    int found = 0;
    for (int r = 0; found < 16; r++) {
        int mask = 0;
        for (int e = 0; e < 4; e++) mask |= edge_live(e, r, par.sample_seed, par.p) << e;
        if (sample_of[mask] < 0) { sample_of[mask] = r; found++; }
    }
    int last = 0;
    for (int r : sample_of) last = std::max(last, r);
    par.samples = last + 1;
    for (const Centers& ct : {random_centers(5, 1, 9), degree_centers(g, 1)}) {
        auto sk = build_sketches(g, ct, par);
        std::vector<char> none(5, 0);
        Workspace ws(5);
        Counters cnt;
        int total = 0;
        for (int mask = 0; mask < 16; mask++) {
            int r = sample_of[mask];
            int got = gain(g, ct, sk[r], r, par, none, 0, ws, cnt);
            CHECK(got == 1 + __builtin_popcount(mask));
            total += got;
        }
        CHECK(total == 3 * 16);
    }
    // And the sampler's probability is right: mean over many samples is near 3.
    par.samples = 20000;
    Centers ct = random_centers(5, 1, 9);
    auto sk = build_sketches(g, ct, par);
    Counters cnt;
    double mean = double(first_round(g, ct, sk, par, cnt)[0]) / par.samples;
    CHECK(std::fabs(mean - 3.0) < 0.05); // standard error is about 0.007
    std::printf("PASS exact spread (16 patterns give 3; sampled mean %.3f)\n", mean);
}

static void test_threads() {
    Graph g = random_graph(3000, 9000, 11);
    Params par;
    par.k = 5; par.samples = 64; par.p = 0.2;
    const int c = center_count(g.n);
    for (const Centers& ct : {random_centers(g.n, c, 1), degree_centers(g, c)}) {
        par.threads = 0;
        auto base_sk = build_sketches(g, ct, par);
        Result base = run_celf(g, ct, base_sk, par);
        for (int t : {1, 2, 4, 6, 8, 12, 16}) {
            par.threads = t;
            auto sk = build_sketches(g, ct, par);
            for (int r = 0; r < par.samples; r++)
                CHECK(sk[r].label == base_sk[r].label);
            Result got = run_celf(g, ct, sk, par);
            CHECK(got.seeds == base.seeds);
            CHECK(got.gains == base.gains);
            CHECK(got.rechecks == base.rechecks);
            CHECK(got.counters == base.counters);
        }
    }
    std::puts("PASS same seeds, gains, re-checks and work counts at 1-16 threads");
}

int main() {
    test_load();
    test_reference();
    test_exact_spread();
    test_threads();
    std::puts("ALL TESTS PASSED");
}
