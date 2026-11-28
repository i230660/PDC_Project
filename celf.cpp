// Owner: Areeba
#include "common.h"
#include <algorithm>
#include <chrono>
#include <numeric>
#include <queue>
#include <stdexcept>

Centers degree_centers(const Graph& g, int c) {
    if (c < 1 || c > g.n) throw std::invalid_argument("center count out of range");
    auto deg = [&](int v) { return g.offset[v + 1] - g.offset[v]; };
    std::vector<int> order(g.n);
    std::iota(order.begin(), order.end(), 0);
    std::partial_sort(order.begin(), order.begin() + c, order.end(), [&](int a, int b) {
        return deg(a) != deg(b) ? deg(a) > deg(b) : a < b;
    });
    order.resize(c);
    std::sort(order.begin(), order.end());

    Centers ct;
    ct.vertex = order;
    ct.index.assign(g.n, -1);
    for (int i = 0; i < c; i++) ct.index[order[i]] = i;
    return ct;
}

Result run_celf(const Graph& g, const Centers& centers, std::vector<Sketch>& sketches,
                const Params& par) {
    const int n = g.n, R = par.samples, nt = std::max(1, par.threads);
    Result res;

    auto t0 = std::chrono::steady_clock::now();
    std::vector<int64_t> g0 = first_round(g, centers, sketches, par, res.counters);
    res.first_round_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    // Max-heap on (gain, smaller vertex ID). An entry is exact when its round is
    // the current round; otherwise its gain is an upper bound (submodularity).
    // Exact entries beat every bound below them, so this picks the same seeds as
    // a full greedy scan with the same tie rule.
    struct Entry { int64_t gain; int v; int round; };
    auto worse = [](const Entry& a, const Entry& b) {
        return a.gain != b.gain ? a.gain < b.gain : a.v > b.v;
    };
    std::vector<Entry> init(n);
    for (int v = 0; v < n; v++) init[v] = {g0[v], v, 0};
    std::priority_queue<Entry, std::vector<Entry>, decltype(worse)> pq(worse, std::move(init));

    std::vector<char> is_seed(n, 0);
    std::vector<Workspace> ws(nt, Workspace(n));
    std::vector<Counters> cnt(nt);

    for (int round = 0; round < par.k && !pq.empty(); round++) {
        int rechecks = 0;
        Entry top;
        for (;;) {
            top = pq.top();
            pq.pop();
            if (top.round == round) break;
            // Re-check: split this candidate's samples among threads.
            int64_t sum = 0;
            const int v = top.v;
            #pragma omp parallel for num_threads(nt) if (par.threads > 0) reduction(+ : sum) schedule(static)
            for (int r = 0; r < R; r++) {
                int t = thread_id();
                sum += gain(g, centers, sketches[r], r, par, is_seed, v, ws[t], cnt[t]);
            }
            top.gain = sum;
            top.round = round;
            rechecks++;
            pq.push(top);
        }
        res.seeds.push_back(top.v);
        res.gains.push_back(top.gain);
        res.rechecks.push_back(rechecks);

        #pragma omp parallel for num_threads(nt) if (par.threads > 0) schedule(static)
        for (int r = 0; r < R; r++)
            cover(g, centers, sketches[r], r, par, top.v, ws[thread_id()]);
        is_seed[top.v] = 1;
    }
    for (const auto& c : cnt) res.counters += c;
    return res;
}
