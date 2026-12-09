"""Run the branch patterns at width 1 and print measured predictor accuracy."""

import argparse
import json
import subprocess
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--front-end-flush", action="store_true")
    args = parser.parse_args()
    predictors = ("static", "bimodal", "gshare")
    branch_count = 10_000
    print("| Pattern | Static taken | 2-bit bimodal | Gshare |")
    print("|---------|-------------:|--------------:|-------:|")
    for pattern in ("loop", "alternating", "correlated", "random"):
        cells = []
        for predictor in predictors:
            command = [
                str(args.exe.resolve()), "--workload", "branch", "--branch-pattern", pattern,
                "--branch-count", str(branch_count), "--bp-predictor", predictor,
                "--bp-penalty", "15", "--issue-width", "1", "--json",
            ]
            if args.front_end_flush:
                command.append("--front-end-flush")
            result = subprocess.run(command, capture_output=True, text=True, check=True)
            data = json.loads(result.stdout)
            predictions = data["branch_predictions"]
            if predictions != branch_count or data["instructions_retired"] != 2 * branch_count:
                raise RuntimeError(f"incomplete {predictor} simulation for {pattern}")
            correct = predictions - data["branch_mispredicts"]
            cells.append(f"{correct / predictions:.2%}")
        print(f"| {pattern.capitalize()} | {' | '.join(cells)} |")


if __name__ == "__main__":
    main()
