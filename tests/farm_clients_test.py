#!/usr/bin/env python3
"""Tests the programs that render on a farm besides raythrower: RayCore, and the editor's logic.

    farm_clients_test.py --rayengine <file> --editor-test <file> [--raycore-test <file>] --scenes <dir> --work <dir>

Starts a standing engine with a farm key and has each program's own test (raycore_test --farm,
editor_test --farm) render on it, stopping the engine when raycore_test asks. No file of a render
may be left. Uses only the standard library.
"""

import argparse
import os
import shutil
import subprocess

from serve_test import FARM, PATIENCE, Engine, fail, say


def main():
    parser = argparse.ArgumentParser()
    for name in ("rayengine", "editor-test", "scenes", "work"):
        parser.add_argument(f"--{name}", required=True)
    parser.add_argument("--raycore-test")
    options = parser.parse_args()

    shutil.rmtree(options.work, ignore_errors=True)
    os.makedirs(options.work)
    key = os.path.join(options.work, "farm.key")
    subprocess.run([options.rayengine, "--make-key", key], check=True, stdout=subprocess.DEVNULL)
    engine = Engine(options, "--farm-key", key)
    where = f"127.0.0.1:{engine.port}"
    still, moving = (os.path.join(options.scenes, name) for name in ("scan_test.ray", "animation_test.ray"))

    code = subprocess.run([options.editor_test, "--farm", still, where, FARM, key], timeout=PATIENCE).returncode
    if code:
        fail(f"the editor's test ended with code {code}")
    engine.check_clean("after the editor's render")
    say("The editor renders on the farm")

    if options.raycore_test:
        test = subprocess.Popen([options.raycore_test, "--farm", still, moving, where, FARM, key],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        for line in test.stdout:
            print(line, end="", flush=True)
            if line.startswith("stop the engine"):
                engine.stop()
                test.stdin.write("\n")
                test.stdin.flush()
        code = test.wait(PATIENCE)
        if code:
            fail(f"RayCore's test ended with code {code}")
        say("RayCore renders on the farm")
    else:
        engine.stop()
    say("Passed")


if __name__ == "__main__":
    main()
