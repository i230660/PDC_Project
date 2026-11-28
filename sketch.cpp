// Owner: Abeerah
#include "common.h"
#include <algorithm>
#include <numeric>
#include <stdexcept>

Centers random_centers(int n, int c, uint64_t draw_seed) {
    if (c < 1 || c > n) throw std::invalid_argument("center count out of range");
    // Partial Fisher-Yates driven by mix64, so a draw seed picks the same
    // centers on every compiler and machine.
    std::vector<int> perm(n);
    std::iota(perm.begin(), perm.end(), 0);
    for (int i = 0; i < c; i++) {
        int j = i + int(mix64(draw_seed ^ mix64(uint64_t(i))) % uint64_t(n - i));
        std::swap(perm[i], perm[j]);
    }
    perm.resize(c);
    std::sort(perm.begin(), perm.end());

    Centers ct;
    ct.vertex = perm;
    ct.index.assign(n, -1);
    for (int i = 0; i < c; i++) ct.index[perm[i]] = i;
    return ct;
}

static int find(std::vector<int>& parent, int x) {
    while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; } // path halving
    return x;
}

std::vector<Sketch> build_sketches(const Graph& g, const Centers& centers, const Params& par) {
    const int n = g.n, c = int(centers.vertex.size()), R = par.samples;
    std::vector<Sketch> sketches(R);

    // Samples are independent: each thread owns one union-find and builds whole samples.
    #pragma omp parallel num_threads(std::max(1, par.threads)) if (par.threads > 0)
    {
        std::vector<int> parent(n), sz(n), first(n, -1);
        #pragma omp for schedule(dynamic, 1)
        for (int r = 0; r < R; r++) {
            std::iota(parent.begin(), parent.end(), 0);
            std::fill(sz.begin(), sz.end(), 1);
            for (int u = 0; u < n; u++)
                for (int64_t e = g.offset[u]; e < g.offset[u + 1]; e++) {
                    int v = g.adj[e];
                    if (v <= u || !edge_live(g.eid[e], r, par.sample_seed, par.p)) continue;
                    int a = find(parent, u), b = find(parent, v);
                    if (a == b) continue;
                    if (sz[a] < sz[b]) std::swap(a, b);
                    parent[b] = a;
                    sz[a] += sz[b];
                }
            // The lowest-numbered center in a component is its representative.
            Sketch& s = sketches[r];
            s.label.resize(c);
            s.size.assign(c, 0);
            for (int i = 0; i < c; i++) {
                int root = find(parent, centers.vertex[i]);
                if (first[root] < 0) { first[root] = i; s.size[i] = sz[root]; }
                s.label[i] = first[root];
            }
            for (int i = 0; i < c; i++) first[find(parent, centers.vertex[i])] = -1;
        }
    }
    return sketches;
}
