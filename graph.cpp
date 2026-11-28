// Owner: Abeerah
#include "common.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

Graph build_graph(int n, std::vector<std::pair<int, int>> edges) {
    for (auto& [u, v] : edges) {
        if (u < 0 || v < 0 || u >= n || v >= n) throw std::runtime_error("edge endpoint out of range");
        if (u > v) std::swap(u, v);
    }
    edges.erase(std::remove_if(edges.begin(), edges.end(),
                               [](const auto& e) { return e.first == e.second; }),
                edges.end());
    std::sort(edges.begin(), edges.end());
    edges.erase(std::unique(edges.begin(), edges.end()), edges.end());

    Graph g;
    g.n = n;
    g.m = int(edges.size());
    g.offset.assign(n + 1, 0);
    for (auto [u, v] : edges) { g.offset[u + 1]++; g.offset[v + 1]++; }
    for (int i = 0; i < n; i++) g.offset[i + 1] += g.offset[i];
    g.adj.resize(2 * size_t(g.m));
    g.eid.resize(2 * size_t(g.m));
    // Edges are sorted by (u, v) with u < v, so filling in edge order leaves
    // every adjacency list sorted.
    std::vector<int64_t> pos(g.offset.begin(), g.offset.end() - 1);
    for (int id = 0; id < g.m; id++) {
        auto [u, v] = edges[id];
        g.adj[pos[u]] = v; g.eid[pos[u]++] = id;
        g.adj[pos[v]] = u; g.eid[pos[v]++] = id;
    }
    return g;
}

Graph load_graph(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<std::pair<long long, long long>> raw;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#' || line[0] == '\r') continue;
        std::istringstream ss(line);
        long long a, b;
        if (!(ss >> a >> b)) throw std::runtime_error("bad line in " + path + ": " + line);
        raw.emplace_back(a, b);
    }
    std::vector<long long> ids;
    ids.reserve(2 * raw.size());
    for (auto [a, b] : raw) { ids.push_back(a); ids.push_back(b); }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    auto id = [&](long long x) { return int(std::lower_bound(ids.begin(), ids.end(), x) - ids.begin()); };

    std::vector<std::pair<int, int>> edges;
    edges.reserve(raw.size());
    for (auto [a, b] : raw) edges.emplace_back(id(a), id(b));
    return build_graph(int(ids.size()), std::move(edges));
}
