#!/usr/bin/env bash
# Build, test and benchmark on one machine. Run from the project folder in Git Bash:
#   bash run.sh areeba              full benchmark (takes a while)
#   bash run.sh areeba --reps 1     quick check first
# Any options after the name go to bench.py.
# Before the full run: plug in, set Windows power mode to "Best performance", close other apps.
set -euo pipefail
cd "$(dirname "$0")"
NAME=${1:?usage: bash run.sh <machine-name> [bench.py options]}
shift

echo "== checking tools"
g++ --version | head -1
python -c "import matplotlib, pandas" || { echo "run: python -m pip install matplotlib pandas"; exit 1; }

echo "== building"
F="graph.cpp sketch.cpp gain.cpp first_round.cpp celf.cpp"
FLAGS="-O3 -std=c++17 -fopenmp -static"  # -static: avoids loading another program's C++ runtime DLL
g++ $FLAGS $F main.cpp -o pacim -lpsapi
g++ $FLAGS $F tests.cpp -o tests
g++ $FLAGS generate.cpp -o generate

echo "== correctness tests"
./tests

echo "== data"
mkdir -p data
./generate 42 > data/clustered.txt
if [ ! -f data/ca-GrQc.txt ]; then
    curl -sSfL https://snap.stanford.edu/data/ca-GrQc.txt.gz -o data/ca-GrQc.txt.gz
    python -c "import gzip,shutil;shutil.copyfileobj(gzip.open('data/ca-GrQc.txt.gz'),open('data/ca-GrQc.txt','wb'))"
    rm data/ca-GrQc.txt.gz
fi

echo "== recording hardware in machine_$NAME.txt"
{
    date
    g++ --version | head -1
    echo "flags: $FLAGS"
    echo "OMP_PROC_BIND=${OMP_PROC_BIND:-unset} OMP_PLACES=${OMP_PLACES:-unset}"
    powershell -NoProfile -Command "Get-CimInstance Win32_Processor | Format-List Name,NumberOfCores,NumberOfLogicalProcessors,MaxClockSpeed; Get-CimInstance Win32_ComputerSystem | Format-List TotalPhysicalMemory; powercfg /getactivescheme"
} > "machine_$NAME.txt"
cat "machine_$NAME.txt"

echo
echo "== benchmark"
rm -f "results_$NAME.csv"
python bench.py --machine "$NAME" --out "results_$NAME.csv" "$@"

CORES=$(powershell -NoProfile -Command "(Get-CimInstance Win32_Processor | Measure-Object NumberOfCores -Sum).Sum" | tr -d '\r')
python plot.py "results_$NAME.csv" --cores "$NAME=$CORES" --out "figures_$NAME"
echo "== done. Send back: results_$NAME.csv and machine_$NAME.txt"
