#!/usr/bin/env python3
"""Summarize species spatial use from protagonist ecology agent traces."""
import argparse
import csv
import json
import math
from collections import defaultdict
from pathlib import Path

ARCHETYPES = {
    0: "protagonist",
    1: "large_herbivore",
    2: "small_forager",
    3: "apex_predator",
    4: "pack_hunter",
    5: "ambush_predator",
    6: "scavenger",
    7: "omnivore",
}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("agent_trace")
    parser.add_argument("--world-size", type=float, default=None)
    parser.add_argument("--grid", type=int, default=4)
    args = parser.parse_args()

    world_size = args.world_size
    if world_size is None:
        manifest = Path(args.agent_trace).with_name("replay_manifest.json")
        if manifest.exists():
            data = json.loads(manifest.read_text())
            sizes = data.get("world_size") or []
            if sizes and sizes[0] == sizes[1]:
                world_size = float(sizes[0])
        if world_size is None:
            raise SystemExit("world size unknown; pass --world-size")

    with open(args.agent_trace, newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise SystemExit("empty trace")
    last_step = max(int(r["step_index"]) for r in rows)
    current = [r for r in rows if int(r["step_index"]) == last_step and r["alive"] == "1"]
    grouped = defaultdict(list)
    for row in current:
        if row.get("archetype_tag"):
            grouped[int(row["archetype_tag"])].append(row)
        elif int(row["genome_id"]) < 1000000:
            grouped[0].append(row)
        else:
            grouped[-1].append(row)

    print("archetype,n,center_x,center_y,spatial_spread,occupied_cells,corner_fraction,x_range,y_range,mean_speed,mean_health,mean_hydration")
    outer = world_size / 4.0
    cell = world_size / args.grid
    for tag in sorted(grouped):
        rs = grouped[tag]
        xs = [float(r["x"]) for r in rs]
        ys = [float(r["y"]) for r in rs]
        cx = sum(xs) / len(xs)
        cy = sum(ys) / len(ys)
        spread = math.sqrt(sum((x - cx) ** 2 + (y - cy) ** 2 for x, y in zip(xs, ys)) / len(xs))
        cells = {(min(args.grid - 1, int(x / cell)), min(args.grid - 1, int(y / cell))) for x, y in zip(xs, ys)}
        corners = sum((x < outer or x > world_size - outer) and (y < outer or y > world_size - outer) for x, y in zip(xs, ys)) / len(xs)
        speed = sum(math.hypot(float(r["vx"]), float(r["vy"])) for r in rs) / len(rs)
        health = sum(float(r["health_ratio"]) for r in rs) / len(rs)
        hydration = sum(float(r["hydration_ratio"]) for r in rs) / len(rs)
        name = ARCHETYPES.get(tag, "background_unknown" if tag == -1 else f"tag{tag}")
        print(f"{name},{len(rs)},{cx:.1f},{cy:.1f},{spread:.1f},{len(cells)}/{args.grid*args.grid},{corners:.2f},{min(xs):.1f}-{max(xs):.1f},{min(ys):.1f}-{max(ys):.1f},{speed:.2f},{health:.2f},{hydration:.2f}")

if __name__ == "__main__":
    main()
