#!/usr/bin/env python3
"""Compare the small torture render's ray counts with the last release's.

    ray_cost.py [--stats FILE] [--raythrower PATH] [--baseline FILE]
                [--tolerance PERCENT] [--update --release NAME]

The rays a render casts, by kind, are the same on every run and with any
number of threads or engines (the ray_counts_* tests hold that), so they
measure what a change costs without the noise of timing it. This script
reads the counts raythrower --stats-json wrote for the torture test at
160x120 (the render_torture test's render, with the scene's own 5x5
stratified sampler), or renders it itself with --raythrower, and prints each
kind beside the last release's counts in tests/reference/torture_ray_counts.json.
It fails when the total grows by more than --tolerance percent (default 1),
so a change that costs more rays says so before it merges.

The render_torture test writes the counts and the ray_cost_torture test runs
this script on them. Both are labelled torture, so they run on pico-dev with
the full preset and never on the CI runners. When a release is cut, record
its counts as the new baseline:

    tools/ray_cost.py --stats build/tests/renders/torture_test_stats.json \\
                      --update --release 2026-alpha-0.25

Only the Python standard library is needed.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCENE = os.path.join(ROOT, "scenes", "torture_test.ray")
SIZE = "160x120"
DEFAULT_BASELINE = os.path.join(ROOT, "tests", "reference", "torture_ray_counts.json")


def render(raythrower):
    """Renders the torture test small and returns its --stats-json."""
    with tempfile.TemporaryDirectory() as scratch:
        stats = os.path.join(scratch, "stats.json")
        subprocess.run([raythrower, SCENE, "-q", "-o", os.path.join(scratch, "torture.raw"),
                        "--size", SIZE, "--stats-json", stats], check=True)
        with open(stats) as handle:
            return json.load(handle)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--stats", help="raythrower --stats-json output of the torture test at " + SIZE)
    parser.add_argument("--raythrower", help="render the torture test with this raythrower instead")
    parser.add_argument("--baseline", default=DEFAULT_BASELINE, help="the last release's counts")
    parser.add_argument("--tolerance", type=float, default=1.0,
                        help="how many percent more rays in all is still a pass (default 1)")
    parser.add_argument("--update", action="store_true", help="write these counts as the new baseline")
    parser.add_argument("--release", help="with --update, the release the counts are from")
    args = parser.parse_args()

    if bool(args.stats) == bool(args.raythrower):
        parser.error("give one of --stats and --raythrower")
    if args.update and not args.release:
        parser.error("--update needs --release")

    if args.stats:
        with open(args.stats) as handle:
            stats = json.load(handle)
    else:
        stats = render(args.raythrower)
    rays = stats["rays"]
    if stats.get("pixels") != 160 * 120:
        print("ray_cost: the counts are for %s pixels, not a %s render" % (stats.get("pixels"), SIZE))
        return 2

    if args.update:
        with open(args.baseline, "w") as handle:
            json.dump({"release": args.release, "scene": "scenes/torture_test.ray", "size": SIZE, "rays": rays},
                      handle, indent=2)
            handle.write("\n")
        print("ray_cost: wrote %s's counts (%d rays) to %s" % (args.release, rays["total"], args.baseline))
        return 0

    with open(args.baseline) as handle:
        baseline = json.load(handle)
    before = baseline["rays"]

    print("Rays cast by the torture test at %s, against %s:" % (SIZE, baseline["release"]))
    print("  %-12s %12s %12s %10s" % ("kind", baseline["release"].split("-")[-1], "now", "change"))
    for kind in list(before.keys()) + [k for k in rays if k not in before]:
        old = before.get(kind, 0)
        new = rays.get(kind, 0)
        if old == 0 and new == 0:
            continue
        change = ("%+9.2f%%" % (100.0 * (new - old) / old)) if old else "      new"
        print("  %-12s %12d %12d %10s" % (kind, old, new, change))

    growth = 100.0 * (rays["total"] - before["total"]) / before["total"]
    if growth > args.tolerance:
        print("ray_cost: the render casts %.2f%% more rays than %s (more than %.2f%%)"
              % (growth, baseline["release"], args.tolerance))
        return 1
    print("ray_cost: %+.2f%% rays against %s (within %.2f%%)" % (growth, baseline["release"], args.tolerance))
    return 0


if __name__ == "__main__":
    sys.exit(main())
