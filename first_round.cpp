// Owner: Abeerah
#include "common.h"
#include <algorithm>

std::vector<int64_t> first_round(const Graph& g, const Centers& centers,
                                 const std::vector<Sketch>& sketches,
                                 const Params& par, Counters& total) {
    const int n = g.n, R = par.samples;
    std::vector<int64_t> gains(n);
    const std::vector<char> no_seeds(n, 0);

    // Vertices are independent here; dynamic chunks balance cheap center hits
    // against long searches in centerless components.
    #pragma omp parallel num_threads(std::max(1, par.threads)) if (par.threads > 0)
    {
        Workspace ws(n);
        Counters cnt;
        #pragma omp for schedule(dynamic, 64)
        for (int v = 0; v < n; v++) {
            int64_t sum = 0;
            for (int r = 0; r < R; r++)
                sum += gain(g, centers, sketches[r], r, par, no_seeds, v, ws, cnt);
            gains[v] = sum;
        }
        #pragma omp critical
        total += cnt;
    }
    return gains;
}
