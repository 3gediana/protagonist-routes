#!/usr/bin/env python3
"""Aggregate dense-vs-GRU protagonist ecology A/B runs."""

import csv
import glob
import json
import os
import re
import sys
from datetime import datetime


def read_rows(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def unique_by_generation(rows):
    out = {}
    for row in rows:
        out[int(row["generation"])] = row
    return [out[k] for k in sorted(out)]


def f(row, key):
    return float(row[key])


def parse_log_seconds(log_path):
    if not os.path.exists(log_path):
        return None
    first = None
    last = None
    pattern = re.compile(r"^\[(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})\.")
    with open(log_path, errors="ignore") as handle:
        for line in handle:
            match = pattern.match(line)
            if match and first is None:
                first = match.group(1)
            if match:
                last = match.group(1)
    if first is None or last is None:
        return None
    fmt = "%Y-%m-%d %H:%M:%S"
    return (datetime.strptime(last, fmt) - datetime.strptime(first, fmt)).total_seconds()


def summarize(run_dir, run_name, logs_dir):
    fitness_path = os.path.join(run_dir, "fitness.csv")
    behavior_path = os.path.join(run_dir, "protagonist_behaviors.csv")
    if not os.path.exists(fitness_path) or not os.path.exists(behavior_path):
        return None
    fit = unique_by_generation(read_rows(fitness_path))
    beh = unique_by_generation(read_rows(behavior_path))
    if not fit or not beh:
        return None
    last5 = beh[-5:]
    total_survivors = sum(f(r, "survived_protagonists") for r in beh)
    total_possible = sum(f(r, "total_protagonists") for r in beh)
    time_file = os.path.join(logs_dir, f"{run_name}.time")
    wall_seconds = None
    if os.path.exists(time_file):
        text = open(time_file).read()
        match = re.search(r"elapsed=([0-9.]+)", text)
        if match:
            wall_seconds = float(match.group(1))
    if wall_seconds is None:
        wall_seconds = parse_log_seconds(os.path.join(logs_dir, f"{run_name}.log"))
    return {
        "run": run_name,
        "run_dir": run_dir,
        "generations": len(fit),
        "highest_generation": int(fit[-1]["generation"]),
        "best_max": max(f(r, "best_fitness") for r in fit),
        "best_final": f(fit[-1], "best_fitness"),
        "avg_final": f(fit[-1], "avg_fitness"),
        "survival_sum": total_survivors,
        "survival_rate": total_survivors / total_possible if total_possible else 0.0,
        "survival_last5": sum(f(r, "survived_protagonists") for r in last5) / len(last5),
        "deposits": sum(f(r, "deposits_total") for r in beh),
        "stone_deposits": sum(f(r, "deposits_stone") for r in beh),
        "worksites": sum(f(r, "worksite_completion_events") for r in beh),
        "active_fires_avg": sum(f(r, "active_fires") for r in beh) / len(beh),
        "craft_successes": sum(f(r, "craft_successes") for r in beh),
        "chop_successes": sum(f(r, "chop_successes") for r in beh),
        "hunt_successes": sum(f(r, "hunt_successes") for r in beh),
        "throw_hits": sum(f(r, "throw_hits") for r in beh),
        "coop_last5": sum(f(r, "cooperative_co_presence_seconds") for r in last5) / len(last5),
        "signal_last5": sum(f(r, "signal_co_attendance") for r in last5) / len(last5),
        "wall_seconds": wall_seconds,
        "end_to_end_agent_ticks_per_s": (49 * 3000 * len(fit) / wall_seconds) if wall_seconds else None,
    }


def main():
    repo = sys.argv[1] if len(sys.argv) > 1 else os.getcwd()
    logs_dir = os.path.join(repo, "logs")
    rows = []
    pattern = re.compile(r"exp_gru_(dense_control|recurrent)(_long)?_s(\d+)$")
    for run_dir in sorted(glob.glob(os.path.join(repo, "data/runs/exp_gru_*/*"))):
        run_name = os.path.basename(os.path.dirname(run_dir))
        match = pattern.match(run_name)
        if not match or not os.path.exists(os.path.join(run_dir, "fitness.csv")):
            continue
        row = summarize(run_dir, run_name, logs_dir)
        if row is None:
            continue
        row["architecture"] = "dense" if match.group(1) == "dense_control" else "gru"
        row["phase"] = "long" if match.group(2) else "short"
        row["seed"] = int(match.group(3))
        rows.append(row)

    print("run arch seed gens best_max avg_final surv_rate surv_last5 deposits stone sites craft coop_last5 wall_s e2e_agent_ticks_s")
    for r in sorted(rows, key=lambda x: (x["seed"], x["phase"], x["architecture"])):
        print(
            f"{r['run']} {r['architecture']} {r['seed']} {r['generations']} "
            f"{r['best_max']:.1f} {r['avg_final']:.1f} {r['survival_rate']:.3f} "
            f"{r['survival_last5']:.2f} {r['deposits']:.0f} {r['stone_deposits']:.0f} "
            f"{r['worksites']:.0f} {r['craft_successes']:.0f} {r['coop_last5']:.1f} "
            f"{r['wall_seconds'] if r['wall_seconds'] is not None else -1:.1f} "
            f"{r['end_to_end_agent_ticks_per_s'] if r['end_to_end_agent_ticks_per_s'] is not None else -1:.0f}"
        )

    pairs = []
    by_seed_arch = {(r["seed"], r["architecture"], r["phase"]): r for r in rows}
    for seed, phase in sorted({(r["seed"], r["phase"]) for r in rows}):
        dense = by_seed_arch.get((seed, "dense", phase))
        gru = by_seed_arch.get((seed, "gru", phase))
        expected_generations = 60 if phase == "long" else 20
        if dense and gru and dense["highest_generation"] + 1 >= expected_generations and gru["highest_generation"] + 1 >= expected_generations:
            pairs.append({
                "seed": seed,
                "phase": phase,
                "gru_minus_dense_best_max": gru["best_max"] - dense["best_max"],
                "gru_minus_dense_survival": gru["survival_sum"] - dense["survival_sum"],
                "gru_minus_dense_deposits": gru["deposits"] - dense["deposits"],
                "gru_minus_dense_worksites": gru["worksites"] - dense["worksites"],
                "gru_wall_ratio": (gru["wall_seconds"] / dense["wall_seconds"]) if dense["wall_seconds"] and gru["wall_seconds"] else None,
            })
    print("\npaired complete-seed deltas (GRU - dense):")
    print(json.dumps(pairs, indent=2))


if __name__ == "__main__":
    main()
