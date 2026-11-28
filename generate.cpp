// Owner: Areeba
// Clustered test graph: 4 groups of 128 vertices. Edge probability 0.12 inside
// group 0, 0.03 inside the others, 0.002 between groups.
// Build: g++ -O2 -std=c++17 generate.cpp -o generate
// Run:   generate 42 > data/clustered.txt
// Isolated vertices are not written, so load_graph reports n after cleaning.
#include "common.h"
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    const uint64_t seed = argc > 1 ? std::stoull(argv[1]) : 42;
    const int groups = 4, size = 128, n = groups * size;
    std::printf("# clustered: %d groups of %d, p_in0=0.12 p_in=0.03 p_out=0.002 seed=%llu\n",
                groups, size, (unsigned long long)seed);
    for (int u = 0; u < n; u++)
        for (int v = u + 1; v < n; v++) {
            int gu = u / size, gv = v / size;
            double q = gu != gv ? 0.002 : gu == 0 ? 0.12 : 0.03;
            double x = double(mix64(seed ^ mix64(uint64_t(u) * n + v)) >> 11) * 0x1.0p-53;
            if (x < q) std::printf("%d\t%d\n", u, v);
        }
}
