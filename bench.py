"""Owner: Abeerah. Run every configuration and append one CSV row per run.

  python bench.py --machine abeerah --out results_abeerah.csv
  python bench.py --machine areeba --out results_areeba.csv --graphs data/ca-GrQc.txt --reps 1   (quick check)
  python bench.py ... --extra "--samples 256"                                                     (larger workload)

Close other apps and stay plugged in. Rows are appended, so an interrupted run keeps what it finished.
"""
import argparse, csv, os, platform, shlex, subprocess

p = argparse.ArgumentParser()
p.add_argument("--exe", default="./pacim.exe" if os.name == "nt" else "./pacim")
p.add_argument("--machine", required=True)
p.add_argument("--out", required=True)
p.add_argument("--graphs", nargs="+", default=["data/ca-GrQc.txt", "data/clustered.txt"])
p.add_argument("--threads", nargs="+", type=int, default=[1, 2, 4, 6, 8, 12, 16])
p.add_argument("--draws", type=int, default=5, help="random center draws (S and P)")
p.add_argument("--reps", type=int, default=5, help="timing runs per configuration")
p.add_argument("--extra", default="", help="extra pacim options, e.g. '--samples 256'")
a = p.parse_args()

configs = []
for g in a.graphs:
    configs += [(g, "S", 0, d) for d in range(1, a.draws + 1)]
    configs += [(g, "P", t, d) for t in a.threads for d in range(1, a.draws + 1)]
    configs += [(g, "H", t, 0) for t in a.threads]

env_cols = {"machine": a.machine, "cpu": platform.processor(), "logical_cpus": os.cpu_count(),
            "omp_proc_bind": os.environ.get("OMP_PROC_BIND", ""), "omp_places": os.environ.get("OMP_PLACES", "")}
new_file = not os.path.exists(a.out)
total, done = len(configs) * a.reps, 0
with open(a.out, "a", newline="") as f:
    w = None
    for rep in range(1, a.reps + 1):  # reps outermost, so slow drift (heat, background load) spreads over all configs
        for g, v, t, d in configs:
            cmd = [a.exe, "--graph", g, "--version", v, "--threads", str(max(t, 1)), "--draw-seed", str(max(d, 1))]
            lines = subprocess.run(cmd + shlex.split(a.extra), capture_output=True, text=True, check=True).stdout.splitlines()
            row = {**env_cols, "rep": rep, **dict(zip(lines[0].split(","), lines[1].split(",")))}
            if w is None:
                w = csv.DictWriter(f, fieldnames=list(row))
                if new_file:
                    w.writeheader()
            w.writerow(row)
            f.flush()
            done += 1
            print(f"[{done}/{total}] {os.path.basename(g)} {v} t={t} draw={d} rep={rep}: {row['t_total']} s")
