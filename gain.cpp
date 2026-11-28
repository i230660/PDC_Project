// Owner: Areeba
#include "common.h"
#include <algorithm>

static void next_stamp(Workspace& ws) {
    if (++ws.stamp == 0) {
        std::fill(ws.visited.begin(), ws.visited.end(), 0);
        ws.stamp = 1;
    }
}

// BFS along live edges, stopping at the first seed or center.
// A covered component either contains a seed or has size 0 at its
// representative center, so both stops give the exact new reach.
int gain(const Graph& g, const Centers& centers, const Sketch& sk, int sample,
         const Params& par, const std::vector<char>& is_seed, int v,
         Workspace& ws, Counters& cnt) {
    next_stamp(ws);
    cnt.lookups++;
    auto& q = ws.queue;
    q.clear();
    q.push_back(v);
    ws.visited[v] = ws.stamp;
    for (size_t head = 0; head < q.size(); head++) {
        int u = q[head];
        cnt.vertices++;
        if (is_seed[u]) return 0;
        int ci = centers.index[u];
        if (ci >= 0) {
            cnt.center_hits++;
            return sk.size[sk.label[ci]];
        }
        for (int64_t e = g.offset[u]; e < g.offset[u + 1]; e++) {
            cnt.edges++;
            int w = g.adj[e];
            if (ws.visited[w] == ws.stamp || !edge_live(g.eid[e], sample, par.sample_seed, par.p)) continue;
            ws.visited[w] = ws.stamp;
            q.push_back(w);
        }
    }
    return int(q.size()); // no center or seed: the whole component is new
}

// Components without a center need no mark: the new seed itself stops later searches.
void cover(const Graph& g, const Centers& centers, Sketch& sk, int sample,
           const Params& par, int v, Workspace& ws) {
    next_stamp(ws);
    auto& q = ws.queue;
    q.clear();
    q.push_back(v);
    ws.visited[v] = ws.stamp;
    for (size_t head = 0; head < q.size(); head++) {
        int u = q[head];
        int ci = centers.index[u];
        if (ci >= 0) {
            sk.size[sk.label[ci]] = 0;
            return;
        }
        for (int64_t e = g.offset[u]; e < g.offset[u + 1]; e++) {
            int w = g.adj[e];
            if (ws.visited[w] == ws.stamp || !edge_live(g.eid[e], sample, par.sample_seed, par.p)) continue;
            ws.visited[w] = ws.stamp;
            q.push_back(w);
        }
    }
}
