#!/usr/bin/env python3
"""Tests a standing engine (rayengine --serve) as a master and a shop would use it.

    serve_test.py --rayengine <file> --raythrower <file> --scenes <dir> --work <dir> [--renders <n>]

Checks that renders by one standing engine match threads byte for byte, one after another and for
every frame of an animation; that it is found on the network, and can log to a file; that a second
master is turned away while the engine is busy and served once it is free; that a render survives
its worker being killed; that a master of another version, and a stranger, are turned away; and
that no file of a render is left, whether it ended, was killed or lost its master. Under a
sanitizer, a leak or error in the worker or the service makes it exit with a code, which the test
looks for. Uses only the standard library.

With --renders 100 or more it is a soak test, of ten scenes in turn: on Linux it then fails too if
the service holds over 4 MB more memory after the last render than after the first, or more than two
more files or threads.
"""

import argparse
import atexit
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import threading
import time

WINDOWS = os.name == "nt"
GREETING, REFUSED, HELLO = 0x0A, 0x0B, 0x07
MAGIC = 0x52415931
FARM = f"test-{os.getpid()}"        # one no engine but this test's belongs to
SOAK = 100                          # this many renders or more is a soak test: more scenes, and the service's memory watched
PATIENCE = 1200                     # seconds for a render: under ThreadSanitizer on a busy machine it takes minutes


class Engine:
    """A rayengine --serve on a port of its own, on loopback, and what it has logged."""

    every = []

    def __init__(self, options, *extra, log=None):
        self.scratch = os.path.join(options.work, f"scratch{len(Engine.every)}")
        Engine.every.append(self)
        self.lines = []
        self.wake = threading.Condition()
        flags = subprocess.CREATE_NEW_PROCESS_GROUP if WINDOWS else 0
        self.process = subprocess.Popen(
            [options.rayengine, "--serve", "0", "--bind", "127.0.0.1", "--threads", "3", "--nice", "0",
             "--scratch", self.scratch, "--farm", FARM, *extra, *(("--log", log) if log else ())],
            stdout=subprocess.PIPE, text=True, creationflags=flags)
        atexit.register(self.process.kill)      # if the test fails
        threading.Thread(target=self._read_log if log else self._read, args=(log,) if log else (), daemon=True).start()
        self.port = int(self.wait(r"Serving on port (\d+)").group(1))

    def _read(self):
        for line in self.process.stdout:
            with self.wake:
                self.lines.append(line.rstrip())
                self.wake.notify_all()
        with self.wake:
            self.lines.append("(ended)")
            self.wake.notify_all()

    def _read_log(self, log):
        ended = False
        while not ended:
            ended = self.process.poll() is not None
            if os.path.exists(log) and os.path.getsize(log) < 1000000:
                with open(log) as written:
                    lines = written.read().splitlines()
                with self.wake:
                    self.lines = lines
                    self.wake.notify_all()
            time.sleep(0.05)

    def mark(self):
        with self.wake:
            return len(self.lines)

    def wait(self, pattern, since=0, seconds=60):
        """The first line from line number since on that matches."""
        end = time.monotonic() + seconds
        with self.wake:
            while True:
                for line in self.lines[since:]:
                    found = re.search(pattern, line)
                    if found:
                        return found
                left = end - time.monotonic()
                if left <= 0 or not self.wake.wait(left):
                    fail(f"the engine never said {pattern!r}; it said:\n  " + "\n  ".join(self.lines))

    def files(self):
        """Every file and directory of a render there is."""
        found = []
        for folder, folders, files in os.walk(self.scratch):
            found += [os.path.join(folder, name) for name in folders + files if not name.startswith("rayengine-")]
        return found

    def check_clean(self, when, seconds=10):
        end = time.monotonic() + seconds
        while self.files():
            if time.monotonic() > end:
                fail(f"files left {when}: {self.files()}")
            time.sleep(0.05)

    def worker(self):
        """The process id of the render's worker (Linux only)."""
        for pid in filter(str.isdigit, os.listdir("/proc")):
            try:
                with open(f"/proc/{pid}/stat") as stat:
                    fields = stat.read().rsplit(")", 1)[1].split()
            except OSError:
                continue
            if int(fields[1]) == self.process.pid and fields[0] != "Z":
                return int(pid)
        return None

    def holds(self):
        """The service's own resident memory in MB, open files and threads (Linux only)."""
        with open(f"/proc/{self.process.pid}/status") as status:
            fields = dict(line.split(":", 1) for line in status)
        return (int(fields["VmRSS"].split()[0]) / 1024, len(os.listdir(f"/proc/{self.process.pid}/fd")),
                int(fields["Threads"]))

    def stop(self):
        self.process.send_signal(signal.CTRL_BREAK_EVENT if WINDOWS else signal.SIGTERM)
        code = self.process.wait(60)
        if code != 0:
            fail(f"the engine ended with code {code}")
        self.wait("Stopped")
        left = os.listdir(self.scratch)
        if left:
            fail(f"the engine left {left}")


def fail(why):
    print(f"FAILED: {why}", flush=True)
    sys.exit(1)


def say(what):
    print(what, flush=True)


def same(first, second, what):
    with open(first, "rb") as one, open(second, "rb") as other:
        if one.read() != other.read():
            fail(f"{what}: {first} isn't the same as {second}")


def frame(tag, payload):
    return struct.pack(">BI", tag, len(payload)) + payload


def ask(port, data):
    """Sends data to the engine; what it answers before it closes or two frames' time has passed."""
    with socket.create_connection(("127.0.0.1", port), 10) as line:
        line.settimeout(10)
        line.sendall(data)
        answer = b""
        try:
            while True:
                got = line.recv(4096)
                if not got:
                    break
                answer += got
        except ConnectionError:
            pass
        except socket.timeout:
            fail("the engine kept a stranger's connection open")
        return answer


def main():
    parser = argparse.ArgumentParser()
    for name in ("rayengine", "raythrower", "scenes", "work"):
        parser.add_argument("--" + name, required=True)
    parser.add_argument("--renders", type=int, default=3, help="how many renders one after another")
    options = parser.parse_args()
    options.work = os.path.abspath(options.work)

    shutil.rmtree(options.work, ignore_errors=True)
    os.makedirs(options.work)

    hosts = os.path.join(options.work, "engines.txt")

    def path(name):
        return os.path.join(options.work, name)

    def command(scene, output, *extra):
        return [options.raythrower, os.path.join(options.scenes, scene + ".ray"), "-o", path(output), *extra]

    def run(scene, output, *extra):
        done = subprocess.run(command(scene, output, *extra), capture_output=True, text=True, timeout=PATIENCE)
        if done.returncode != 0:
            fail(f"raythrower {scene} ended with code {done.returncode}:\n{done.stdout}{done.stderr}")
        return done.stdout

    engine = Engine(options)
    with open(hosts, "w") as listed:
        listed.write(f"# the farm\n\n127.0.0.1:{engine.port}   # this one\n")
    farm = ("--engines", hosts, "--timeout", "60")

    small = {"glow_test": "96x72", "text_test": "96x72"}
    if options.renders >= SOAK:
        for scene in ("shapes_test", "csg_test", "volume_test", "benchy_test", "maps_test", "instances_test", "smoke_test",
                      "materials_test"):
            small[scene] = "64x48"
    for scene, size in small.items():
        run(scene, scene + ".raw", "-N3", "--size", size)
    say(f"{options.renders} renders one after another, of {len(small)} scenes in turn")
    holds = []
    for number in range(options.renders):
        scene = list(small)[number % len(small)]
        since = engine.mark()
        run(scene, "served.raw", *farm, "--size", small[scene])
        same(path("served.raw"), path(scene + ".raw"), "a served render")
        engine.wait(r"Done for .*: \d+ tiles", since)
        engine.check_clean("after a render")
        if options.renders >= SOAK and sys.platform == "linux":
            holds.append(engine.holds())
            if len(holds) % 100 in (0, 1) or len(holds) == options.renders:
                say("  after {} renders the service holds {:.1f} MB, {} files and {} threads".format(len(holds), *holds[-1]))
    if holds:
        for what, most, first, last in zip(("MB", "files", "threads"), (4, 2, 2), holds[0], holds[-1]):
            if last > first + most:
                fail(f"after {options.renders} renders the service holds {last:.1f} {what}, and after the first {first:.1f}")

    say("An animation: one render, whose frames share the worker")
    run("animation_test", "film.raw", "-N3", "--frames", "0-3", "--size", "80x60")
    since = engine.mark()
    run("animation_test", "farmed.raw", *farm, "--frames", "0-3", "--size", "80x60")
    engine.wait("Done for", since)
    frames = sorted(name for name in os.listdir(options.work) if name.startswith("film") and name.endswith(".raw"))
    if len(frames) != 4:
        fail(f"the animation's frames are {frames}")
    for name in frames:
        same(path(name), path(name.replace("film", "farmed", 1)), "a served frame")
    traced = [line for line in engine.lines[since:] if "Tracing for" in line]
    if len(traced) != 1:
        fail(f"the animation took {len(traced)} workers, not one")

    say("Found on the local network")
    unlisted = {**os.environ, "RAY_ENGINES": ""}

    def listed(farm):
        done = subprocess.run([options.raythrower, "--farm-list", farm], capture_output=True, text=True, timeout=60)
        return done.returncode, [line for line in done.stdout.splitlines() if f" {FARM} " in line]

    code, engines = listed(FARM)
    if code != 0 or len(engines) != 1 or f":{engine.port} " not in engines[0] or not re.search(r" 3 free ", engines[0]):
        fail(f"--farm-list ended with code {code} and showed {engines}")
    if listed(FARM + "x") != (1, []):
        fail("--farm-list showed another farm's engine")
    since = engine.mark()
    render = subprocess.Popen(command("glow_test", "found.raw", "--farm", FARM, "--size", "240x180"),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=unlisted)
    engine.wait("Tracing for", since)
    late = Engine(options)      # one more, in the middle of the render
    late.wait("Tracing for")
    said = render.communicate(timeout=PATIENCE)[0]
    if render.returncode != 0:
        fail(f"the render on the farm failed:\n{said}")
    run("glow_test", "large.raw", "-N3", "--size", "240x180")
    same(path("found.raw"), path("large.raw"), "the farm's render")
    late.wait("Done for")
    late.stop()
    if len(listed(FARM)[1]) != 1:
        fail("an engine that stopped is still listed")
    log = path(os.path.join("logs", "engine.log"))
    os.makedirs(os.path.dirname(log))
    with open(log, "w") as old:
        old.write("x" * 1000001)
    hidden = Engine(options, "--no-announce", log=log)
    if len(listed(FARM)[1]) != 1:
        fail("an engine that isn't announced is listed")
    since = hidden.mark()
    named = {**os.environ, "RAY_ENGINES": f"127.0.0.1:{hidden.port}"}
    done = subprocess.run(command("glow_test", "named.raw", "--farm", FARM + "x", "--size", "96x72"),
                          capture_output=True, text=True, timeout=PATIENCE, env=named)
    if done.returncode != 0:
        fail(f"the render on RAY_ENGINES failed:\n{done.stdout}{done.stderr}")
    same(path("named.raw"), path("glow_test.raw"), "RAY_ENGINES' render")
    hidden.stop()
    with open(log) as written:
        lines = written.read().splitlines()
    if not re.search("Serving on port", lines[0]) or not re.search("Stopped", lines[-1]) or not os.path.exists(log + ".old"):
        fail(f"the log file holds {lines}")

    say("Strangers and other versions")
    if ask(engine.port, b"GET / HTTP/1.0\r\n\r\n"):
        fail("the engine answered a web browser")
    if ask(engine.port, struct.pack(">BI", GREETING, 0x7FFFFFFF)):
        fail("the engine answered a greeting of 2 GB")
    answer = ask(engine.port, frame(GREETING, struct.pack(">II", MAGIC, 9999) + b"tomorrow\x1b[2J"))
    if len(answer) != 17 or answer[0] != REFUSED or struct.unpack(">I", answer[13:])[0] != 2:
        fail(f"a master of version 9999 got {answer!r}")
    engine.wait(r"Turned away tomorrow\?\[2J ")

    say("A second master, turned away while the first has the engine")
    since = engine.mark()
    first = socket.create_connection(("127.0.0.1", engine.port), 10)
    first.sendall(frame(GREETING, struct.pack(">I", MAGIC) + version(options) + b"first"))
    engine.wait("Tracing for first", since)
    second = subprocess.Popen(command("glow_test", "second.raw", *farm, "--size", "96x72"),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(4.5)      # past the wait for the slot, so it is told the engine is busy
    if second.poll() is not None:
        fail(f"the second master didn't wait:\n{second.stdout.read()}")
    first.close()       # the first is lost, and the second gets its turn
    engine.wait("Lost first", since)
    said = second.communicate(timeout=PATIENCE)[0]
    if second.returncode != 0:
        fail(f"the second master failed:\n{said}")
    same(path("second.raw"), path("glow_test.raw"), "the second master's render")
    engine.check_clean("after a lost master")

    if sys.platform == "linux":
        say("A worker killed in the middle of a render, which another takes up")
        since = engine.mark()
        render = subprocess.Popen(command("glow_test", "killed.raw", *farm, "--size", "240x180"),
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        engine.wait("Tracing for", since)
        time.sleep(0.3)
        worker = engine.worker()
        if worker is None:
            fail("the render ended before its worker could be killed: use a larger one")
        os.kill(worker, signal.SIGKILL)
        engine.wait("Failed tracing .* signal 9", since)
        said = render.communicate(timeout=PATIENCE)[0]
        if render.returncode != 0:
            fail(f"the render whose worker was killed failed:\n{said}")
        same(path("killed.raw"), path("large.raw"), "the render whose worker was killed")
        engine.wait("Done for", since)
        engine.check_clean("after a worker was killed")

    say("Stopping the engine, with a render on it")
    first = socket.create_connection(("127.0.0.1", engine.port), 10)
    since = engine.mark()
    first.sendall(frame(GREETING, struct.pack(">I", MAGIC) + version(options) + b"last"))
    engine.wait("Tracing for last", since)
    engine.stop()
    first.close()
    failed = [line for line in engine.lines if re.search("Failed|Couldn't", line) and "signal 9" not in line]
    if failed:
        fail("the engine logged\n  " + "\n  ".join(failed))
    say("Passed")


def version(options):
    """This version's number, as four bytes, from the header beside the scenes."""
    header = os.path.join(options.scenes, "..", "core", "include", "WireProtocol.h")
    with open(header) as source:
        return struct.pack(">I", int(re.search(r"RAY_WIRE_VERSION\s+\(\(uint32_t\)(\d+)\)", source.read()).group(1)))


if __name__ == "__main__":
    main()
