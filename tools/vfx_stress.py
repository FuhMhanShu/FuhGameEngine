#!/usr/bin/env python3
"""Measures a scene full of effects with every amount of particles (VFX-E).

  python3 tools/vfx_stress.py PLAYER [PROJECT] [--effects 48] [--frames 60] [--size 960x540]
                              [--quality standard|high]

Starts PLAYER with a grid of the recipes of PROJECT (examples/vfx_demo), once
without particles, then with 100, 60 and 30 percent, and prints the median and
the slowest 5 % of the pictures. The numbers belong to the machine they were
measured on; a software renderer says nothing about a graphics card.
"""
import argparse
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TIMES = re.compile(r"^Benchmark .*?, median ([\d.]+) ms, slowest [\d.]+ ms, 95 % within ([\d.]+) ms", re.M)


def grid(recipes, count, middle):
    """`count` effects in rows of 8, 3 m apart, nearest first."""
    for number in range(count):
        yield recipes[number % len(recipes)], middle[0] + (number % 8 - 3.5) * 3.0, middle[1], middle[2] - (number // 8) * 3.0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("player")
    parser.add_argument("project", nargs="?", default=str(ROOT / "examples/vfx_demo"))
    parser.add_argument("--effects", type=int, default=48)
    parser.add_argument("--frames", type=int, default=60)
    parser.add_argument("--size", default="960x540")
    parser.add_argument("--quality", default="standard")
    parser.add_argument("--middle", type=float, nargs=3, default=[0.0, 0.5, 0.0], help="front row of the grid")
    options = parser.parse_args()
    manifest = json.loads((pathlib.Path(options.project) / "project.json").read_text(encoding="utf-8"))
    recipes = [asset["id"] for asset in manifest["assets"] if asset["path"].endswith(".vfx.json")]
    if not recipes:
        sys.exit("No effects in " + options.project)
    previews = [str(part) for place in grid(recipes, options.effects, options.middle) for part in ("--effect", *place)]
    print(f"{options.effects} effects, {options.quality}, {options.size}, {options.frames} pictures each")
    print("| Particles | Median | 95 % within |\n| --- | --- | --- |")
    for name, graphics in (("off", "particles=off"), ("100 %", "effects=100"), ("60 %", "effects=60"), ("30 %", "effects=30")):
        run = subprocess.run([options.player, options.project, "--quality", options.quality, "--size", options.size, "--no-hud",
                              "--graphics", "automatic=off," + graphics, "--benchmark", str(options.frames), *previews],
                             capture_output=True, text=True)
        times = TIMES.search(run.stdout)
        if run.returncode or not times:
            sys.exit(f"The player failed with {graphics}:\n{run.stdout[-800:]}{run.stderr[-800:]}")
        print(f"| {name} | {times[1]} ms | {times[2]} ms |", flush=True)


if __name__ == "__main__":
    main()
