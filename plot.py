"""Owner: Areeba. Turn bench.py output into figures and a summary table.

  python plot.py results_abeerah.csv results_areeba.csv --cores abeerah=10 areeba=4

--cores marks each machine's physical core count on the scaling plots.
Writes figures/*.png and figures/summary.csv.
"""
import argparse, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

p = argparse.ArgumentParser()
p.add_argument("csvs", nargs="+")
p.add_argument("--cores", nargs="*", default=[], help="machine=physical_cores")
p.add_argument("--out", default="figures")
a = p.parse_args()
os.makedirs(a.out, exist_ok=True)
cores = {k: int(v) for k, v in (c.split("=") for c in a.cores)}

df = pd.concat(pd.read_csv(f) for f in a.csvs)
df["graph"] = df["graph"].map(lambda s: os.path.splitext(os.path.basename(s))[0])
machines, graphs = sorted(df.machine.unique()), sorted(df.graph.unique())

SERIES = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300", "#6250d6", "#e34948"]
MACHINE_COLOR = {m: SERIES[i] for i, m in enumerate(machines)}       # fixed per machine
VERSION_COLOR = {"P (random)": SERIES[2], "H (degree)": SERIES[6]}  # distinct from machine colors
plt.rcParams.update({"axes.spines.top": False, "axes.spines.right": False, "axes.grid": True, "axes.axisbelow": True,
                     "grid.color": "#e6e5e0", "grid.linewidth": 0.8, "axes.edgecolor": "#8a8984",
                     "text.color": "#0b0b0b", "axes.labelcolor": "#52514e", "xtick.color": "#52514e",
                     "ytick.color": "#52514e", "font.size": 10, "lines.linewidth": 2, "lines.markersize": 6})

# ---- summary table: median over draws and reps, plus spread across random draws ----
keys = ["machine", "graph", "version", "threads"]
phases = ["t_centers", "t_sketch", "t_first", "t_celf_rest", "t_total", "peak_mb"]
work = ["lookups", "center_hits", "vertices", "edges"]
summ = df.groupby(keys)[phases + work].median()
per_draw = df.groupby(keys + ["draw_seed"]).t_total.median().groupby(keys)
summ["t_total_draw_spread"] = per_draw.max() - per_draw.min()
summ["center_hit_share"] = summ.center_hits / summ.lookups
summ = summ.reset_index()
serial = summ[summ.version == "S"].set_index(["machine", "graph"]).t_total
summ["speedup"] = [serial.get((m, g), float("nan")) / t for m, g, t in zip(summ.machine, summ.graph, summ.t_total)]
summ["efficiency"] = summ.speedup / summ.threads.where(summ.threads > 0, 1)
summ.loc[summ.version == "H", ["speedup", "efficiency"]] = float("nan")  # S uses random centers; compare H with P instead
summ.to_csv(os.path.join(a.out, "summary.csv"), index=False)


def mark_cores(ax, m):
    if m in cores:
        ax.axvline(cores[m], color=MACHINE_COLOR[m], linestyle=":", linewidth=1.2)


def threads_axis(ax):
    ts = sorted(summ[summ.threads > 0].threads.unique())
    ax.set_xticks(ts)
    ax.set_xlabel("OpenMP threads")


# ---- 1. speedup and efficiency of P over S, one panel per graph, one line per machine ----
for metric, ylabel in [("speedup", "Speedup (serial time / parallel time)"), ("efficiency", "Efficiency (speedup / threads)")]:
    fig, axes = plt.subplots(1, len(graphs), figsize=(5.5 * len(graphs), 4), squeeze=False)
    for ax, g in zip(axes[0], graphs):
        for m in machines:
            d = summ[(summ.machine == m) & (summ.graph == g) & (summ.version == "P")]
            ax.plot(d.threads, d[metric], marker="o", color=MACHINE_COLOR[m], label=m)
            mark_cores(ax, m)
        if metric == "speedup":
            ts = sorted(summ[summ.threads > 0].threads.unique())
            ax.plot(ts, ts, color="#b5b4ae", linestyle="--", linewidth=1, label="ideal")
            ax.set_ylim(0, None)
        ax.set_title(g)
        threads_axis(ax)
        ax.set_ylabel(ylabel)
    axes[0][0].legend(frameon=False, title="dotted line = physical cores" if cores else None)
    fig.tight_layout()
    fig.savefig(os.path.join(a.out, f"{metric}.png"), dpi=150)
    plt.close(fig)

# ---- 2. total time, random vs degree placement, one panel per machine x graph ----
fig, axes = plt.subplots(len(machines), len(graphs), figsize=(5.5 * len(graphs), 3.6 * len(machines)), squeeze=False)
for i, m in enumerate(machines):
    for j, g in enumerate(graphs):
        ax = axes[i][j]
        for v, name in [("P", "P (random)"), ("H", "H (degree)")]:
            d = summ[(summ.machine == m) & (summ.graph == g) & (summ.version == v)]
            ax.plot(d.threads, d.t_total, marker="o", color=VERSION_COLOR[name], label=name)
        mark_cores(ax, m)
        ax.set_ylim(0, None)
        ax.set_title(f"{g} on {m}")
        threads_axis(ax)
        ax.set_ylabel("Total time, median (s)")
axes[0][0].legend(frameon=False)
fig.tight_layout()
fig.savefig(os.path.join(a.out, "placement_time.png"), dpi=150)
plt.close(fig)

# ---- 3. search work, random vs degree (identical on every machine and thread count) ----
w = summ[summ.version.isin(["P", "H"])].groupby(["graph", "version"])[["vertices", "edges"]].median()
fig, axes = plt.subplots(1, 2, figsize=(10, 3.6))
for ax, col, label in [(axes[0], "vertices", "Vertices inspected"), (axes[1], "edges", "Edges checked")]:
    x = range(len(graphs))
    for k, (v, name) in enumerate([("P", "P (random)"), ("H", "H (degree)")]):
        vals = [w.loc[(g, v), col] if (g, v) in w.index else 0 for g in graphs]
        ax.bar([xi + (k - 0.5) * 0.38 for xi in x], vals, width=0.36, color=VERSION_COLOR[name], label=name)
    ax.set_xticks(list(x), graphs)
    ax.set_ylabel(label)
    ax.grid(axis="x", visible=False)
axes[0].legend(frameon=False)
fig.tight_layout()
fig.savefig(os.path.join(a.out, "placement_work.png"), dpi=150)
plt.close(fig)

print(summ.to_string(index=False, columns=keys + ["t_total", "speedup", "efficiency", "vertices", "center_hit_share", "peak_mb"]))
print(f"\nwrote {a.out}/speedup.png, efficiency.png, placement_time.png, placement_work.png, summary.csv")
