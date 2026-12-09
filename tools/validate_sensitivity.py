"""Sweep L1 cache capacity and plot the simulator's reported misses."""

import argparse
import csv
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default_exe = (
        ROOT
        / "build"
        / ("Release/cpu-sim.exe" if sys.platform == "win32" else "cpu-sim")
    )
    parser.add_argument(
        "--exe", type=Path, default=default_exe, help="simulator executable"
    )
    parser.add_argument("--output", type=Path, default=ROOT / "results/sensitivity_curve.png")
    parser.add_argument("--csv", type=Path, default=ROOT / "results/cache_sensitivity.csv")
    parser.add_argument(
        "--no-plot", action="store_true", help="run the sweep without Matplotlib"
    )
    args = parser.parse_args()

    if not args.exe.is_file():
        parser.error(f"executable not found: {args.exe}")

    cache_sizes = [1024 * 2**step for step in range(11)]
    rows = []
    for size in cache_sizes:
        result = subprocess.run(
            [str(args.exe.resolve()), "--workload", "matmul", "--matmul-n", "64",
             "--cache-size", str(size), "--cache-line-size", "64", "--cache-assoc", "8",
             "--cache-hit-latency", "4", "--cache-miss-latency", "100", "--issue-width", "1",
             "--json"],
            check=True,
            capture_output=True,
            text=True,
        )
        data = json.loads(result.stdout)
        if (data["l1_cache_size"] != size or data["instructions_retired"] != 794_624
                or data["truncated"] or data["cache_accesses"] != 532_480):
            raise RuntimeError(f"invalid simulator result at cache size {size}")
        rows.append({
            "l1_kib": size // 1024,
            "instructions_retired": data["instructions_retired"],
            "cache_accesses": data["cache_accesses"],
            "cache_misses": data["cache_misses"],
            "miss_rate_pct": f'{100 * data["cache_misses"] / data["cache_accesses"]:.6f}',
            "total_cycles": data["total_cycles"],
        })
        print(f'Size: {size // 1024:4d} KiB -> Misses: {data["cache_misses"]}')

    args.csv.parent.mkdir(parents=True, exist_ok=True)
    with args.csv.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)

    if not args.no_plot:
        plot_sweep(rows, args.output)


def plot_sweep(rows, output):
    import matplotlib.pyplot as plt
    from matplotlib.ticker import FormatStrFormatter, StrMethodFormatter

    fig, ax = plt.subplots(figsize=(9, 4.5), layout="constrained")
    ax.plot([row["l1_kib"] for row in rows], [row["cache_misses"] for row in rows],
            marker="o", color="#006b64", linewidth=2)
    ax.set_xscale("log", base=2)
    ax.set_xticks([row["l1_kib"] for row in rows])
    ax.xaxis.set_major_formatter(FormatStrFormatter("%d"))
    ax.yaxis.set_major_formatter(StrMethodFormatter("{x:,.0f}"))
    ax.set(xlabel="L1 capacity (KiB)", ylabel="L1 misses")
    ax.set_title("L1 capacity sweep · 64 × 64 matrix multiplication", loc="left")
    ax.grid(axis="y", alpha=0.3)
    ax.axvline(x=48, color="#a14127", linestyle="--", label="48 KiB of matrix data")
    minimum = min(row["cache_misses"] for row in rows)
    lowest = [row["l1_kib"] for row in rows if row["cache_misses"] == minimum]
    ax.annotate(f"{minimum:,} misses", (lowest[len(lowest) // 2], minimum),
                ha="center", xytext=(0, 10), textcoords="offset points", color="#006b64")
    ax.legend(frameon=False)
    output.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(output, dpi=160)
    print(f"Saved plot to {output}")


if __name__ == "__main__":
    main()
