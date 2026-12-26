#!/usr/bin/env python3
"""Compares src/data/ with the level files of the tempest2032 Rust port.

    tools/crosscheck.py ../tempest2032

Two independent extractions that agree are good evidence that both are right."""

import re
import sys
import tomllib
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "src/data"
KINDS = ["flippers", "tankers", "spikers", "fuseballs", "pulsars", "fuse_tankers",
         "pulsar_tankers", "super_flippers", "mirrors", "aliens", "beasts", "spiral_flippers"]


def numbers(text):
    return [int(n) for n in re.findall(r"-?\d+", text)]


def load():
    text = (DATA / "webs.c").read_text()
    webs = []
    for m in re.finditer(r"\.lanes = (\d+), \.closed = (\d), \.first_lane = (\d+),\s*"
                         r"\.points = \{(.*?)\},\s*\.angles = \{(.*?)\},", text, re.S):
        points = numbers(m[4])
        webs.append(dict(closed=m[2] == "1", start_lane=int(m[3]),
                         vertices=[list(p) for p in zip(points[::2], points[1::2])],
                         orientations=numbers(m[5])))
    order = numbers(text[text.index("WEB_ORDER"):].split("{")[1])
    waves = []
    for line in (DATA / "waves.c").read_text().splitlines():
        if m := re.match(r"\s+\{(\d+), \d+, \{(.*)\}\}, /\*", line):
            n = numbers(m[2])
            waves.append((int(m[1]) + 1, list(zip(n[1::2], n[::2]))))
    speeds = {}
    for m in re.finditer(r"int32_t (\w+)\[56\] = \{(.*?)\}", (DATA / "tables.c").read_text(), re.S):
        speeds[m[1]] = numbers(m[2])
    return webs, order, waves, speeds


def reverse(web):
    """The same web with lanes numbered the other way. The port does this so
    that lanes always run in one screen direction."""
    v = web["vertices"]
    return dict(closed=web["closed"], start_lane=len(web["orientations"]) - 1 - web["start_lane"],
                vertices=v[:1] + v[:0:-1] if web["closed"] else v[::-1],
                orientations=[(128 - a) & 255 for a in web["orientations"][::-1]])


def main():
    levels = Path(sys.argv[1]) / "levels"
    webs, order, waves, speeds = load()
    problems = 0

    def compare(level, what, ours, theirs):
        nonlocal problems
        if ours != theirs:
            problems += 1
            print(f"level {level}: {what}: {ours} here, {theirs} in tempest2032")

    for level in range(1, 101):
        toml = tomllib.loads((levels / f"{level:02}.toml").read_text())
        web, theirs = webs[order[16 + (level - 1) % 32]], toml["web"]
        if web["vertices"] != theirs["vertices"]:
            web = reverse(web)
        compare(level, "vertices", web["vertices"], theirs["vertices"])
        if level != 1:  # the port documents a different lane here
            compare(level, "start lane", web["start_lane"], theirs["start_lane"])
        compare(level, "closed", web["closed"], theirs.get("closed", True))
        compare(level, "orientations", web["orientations"],
                [a & 255 for a in theirs["orientations"]])
        count, spawns = waves[level - 1]
        compare(level, "enemy count", count, toml["enemy_count"])
        theirs = [(kind, toml[name]["spawn_interval_ticks"] - 1)
                  for kind, name in [*enumerate(KINDS), (2, "extra_spikers")]
                  if name in toml and toml[name].get("enabled", True)]
        compare(level, "spawns", sorted(spawns), sorted(theirs))
        for name, key in (("flippers", "FLIPPER_SPEEDS"), ("tankers", "TANKER_SPEEDS"),
                          ("spikers", "SPIKER_SPEEDS"), ("fuseballs", "FUSEBALL_SPEEDS")):
            if name in toml:
                compare(level, f"{name} speed", speeds[key][(level - 1) // 2] / 65536,
                        toml[name]["climb_speed"])
    print(f"{problems} differences in 100 levels")
    return problems != 0


if __name__ == "__main__":
    sys.exit(main())
