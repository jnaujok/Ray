#!/usr/bin/env python3
"""Tests a standing engine (rayengine --serve) as a master and a shop would use it.

    serve_test.py --rayengine <file> --raythrower <file> --scenes <dir> --work <dir> [--renders <n>]

Checks that renders by one standing engine match threads byte for byte, one after another and for
every frame of an animation; that it is found on the network, and can log to a file; that it traces
for several masters at once, sharing its threads by their priorities; that one master too many is
turned away while the engine is busy and served once it is free; that a render survives
its worker being killed; that a master of another version, and a stranger, are turned away; that the
engine and the master each want proof that the other holds the farm's key; and
that no file of a render is left, whether it ended, was killed or lost its master. Under a
sanitizer, a leak or error in the worker or the service makes it exit with a code, which the test
looks for. Uses only the standard library.

With --renders 100 or more it is a soak test, of ten scenes in turn: on Linux it then fails too if
the service holds over 4 MB more memory after the last render than after the first, or more than two
more files or threads.
"""

import argparse
import atexit
import hashlib
import hmac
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
HELLO, GREETING, REFUSED, CHALLENGE, ANSWER, PROOF, SHARE = 0x04, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
MAGIC = 0x52415931
FARM = f"test-{os.getpid()}"        # one no engine but this test's belongs to
SOAK = 100                          # this many renders or more is a soak test: more scenes, and the service's memory watched
PATIENCE = 1200                     # seconds for a render: under ThreadSanitizer on a busy machine it takes minutes


class Engine:
    """A rayengine --serve on a port of its own, on loopback, and what it has logged."""

    every = []

    def __init__(self, options, *extra, log=None, bind="127.0.0.1"):
        self.scratch = os.path.join(options.work, f"scratch{len(Engine.every)}")
        Engine.every.append(self)
        self.lines = []
        self.wake = threading.Condition()
        flags = subprocess.CREATE_NEW_PROCESS_GROUP if WINDOWS else 0
        self.process = subprocess.Popen(
            [options.rayengine, "--serve", "0", "--bind", bind, "--threads", "3", "--nice", "0",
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


def receive(line):
    """The next message on a connection: its tag and payload; (None, b"") if it was closed."""
    def exactly(size):
        data = b""
        while len(data) < size:
            got = line.recv(size - len(data))
            if not got:
                return None
            data += got
        return data
    try:
        head = exactly(5)
        if head is None:
            return None, b""
        tag, size = struct.unpack(">BI", head)
        return tag, exactly(size) or b""
    except ConnectionError:
        return None, b""


def prove(key, side, number, engine, master, more=b""):
    """The proof that side holds the key (CFarmKey::Prove)."""
    said = f"ray farm {side} {number}\n".encode() + engine + master + more
    return hmac.new(key, said, hashlib.sha256).digest()


def join(options, port, name, key=None, source=None, answer=None, priority=5, memory=0):
    """Connects as a master of this version; the connection, what the engine last said, and the answer
    sent. With a key it proves it holds it; answer is one overheard, sent again; and memory is what
    its scene is said to take."""
    line = socket.create_connection(("127.0.0.1", port) if source is None else (source[1], port), 10,
                                    source_address=None if source is None else (source[0], 0))
    line.settimeout(30)
    line.sendall(frame(GREETING, struct.pack(">I", MAGIC) + version(options) + name))
    tag, said = receive(line)
    if tag != CHALLENGE:
        return line, tag, said, None
    wants, engine = struct.unpack(">I", said[:4])[0], said[4:]
    if len(engine) != 32 or wants != (key is not None):
        fail(f"the engine's challenge was {said!r}")
    master = os.urandom(32)
    number = struct.unpack(">I", version(options))[0]
    terms = struct.pack(">IQ", priority, memory)
    answer = answer or master + (prove(key, "master", number, engine, master, terms) if key else bytes(32)) + terms
    line.sendall(frame(ANSWER, answer))
    tag, said = receive(line)
    if key and tag == PROOF:
        if said != prove(key, "engine", number, engine, answer[:32]):
            fail("the engine's proof is wrong")
        tag, said = receive(line)
    return line, tag, said, answer


def wait_share(line, wanted):
    """Reads what the engine says until it gives this master wanted threads."""
    end = time.monotonic() + 60
    shares = []
    while time.monotonic() < end:
        tag, said = receive(line)
        if tag is None:
            break
        if tag == SHARE:
            shares.append(struct.unpack(">I", said)[0])
            if shares[-1] == wanted:
                return
    fail(f"a master waited for {wanted} threads, and was given {shares}")


def false_engine():
    """An engine that doesn't hold the key: its port, and a list of what a master sent it."""
    server = socket.create_server(("127.0.0.1", 0))
    got = []

    def serve():
        while True:
            line = server.accept()[0]
            line.settimeout(10)
            try:
                got.append(receive(line)[0])
                line.sendall(frame(CHALLENGE, struct.pack(">I", 1) + bytes(32)))
                got.append(receive(line)[0])
                line.sendall(frame(PROOF, os.urandom(32)) + frame(HELLO, struct.pack(">I", MAGIC) + bytes(8)))
                got.append(receive(line)[0])
            except OSError:
                got.append(None)
            line.close()
    threading.Thread(target=serve, daemon=True).start()
    return server.getsockname()[1], got


def two_addresses():
    """Two addresses of this machine that aren't loopback, on Linux, or None."""
    if not sys.platform.startswith("linux"):
        return None
    try:
        found = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()
    except OSError:
        return None
    found = [address for address in found if ":" not in address]
    return found[:2] if len(found) >= 2 else None


def main():
    parser = argparse.ArgumentParser()
    for name in ("rayengine", "raythrower", "scenes", "work"):
        parser.add_argument("--" + name, required=True)
    parser.add_argument("--renders", type=int, default=3, help="how many renders one after another")
    options = parser.parse_args()
    options.work = os.path.abspath(options.work)
    os.environ["RAY_FARM_KEY"] = ""         # not one this machine may have

    shutil.rmtree(options.work, ignore_errors=True)
    os.makedirs(options.work)
    if WINDOWS:
            # There a variable set to nothing is removed, except for a program
            # given a copy of these: some would find this machine's key and
            # some not. So the places it is looked for in are empty ones.
        os.environ["APPDATA"] = os.environ["PROGRAMDATA"] = os.path.join(options.work, "nokey")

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

    engine = Engine(options, "--max-renders", "1")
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
    hidden.wait("Done for", since)
    since = hidden.mark()
    named["RAY_ENGINES"] = f"dns:localhost:{hidden.port}"
    done = subprocess.run(command("glow_test", "resolved.raw", "--farm", FARM + "x", "--size", "96x72"),
                          capture_output=True, text=True, timeout=PATIENCE, env=named)
    if done.returncode != 0:
        fail(f"the render on the engines of a name failed:\n{done.stdout}{done.stderr}")
    same(path("resolved.raw"), path("glow_test.raw"), "the render on the engines of a name")
    hidden.wait("Done for", since)
    if len([line for line in hidden.lines[since:] if "Tracing for" in line]) != 1:
        fail("a name's engine was connected to more than once")
    named["RAY_ENGINES"] = "dns:no-such-farm.invalid"
    done = subprocess.run(command("glow_test", "nowhere.raw", "--farm", FARM + "x", "--timeout", "2"),
                          capture_output=True, text=True, timeout=PATIENCE, env=named)
    if done.returncode == 0 or "dns:no-such-farm.invalid: the name has no address" not in done.stderr:
        fail(f"a name with no engines got code {done.returncode}:\n{done.stdout}{done.stderr}")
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

    say("The farm key")
    keys = [path("farm.key"), path("other.key")]
    for key in keys:
        subprocess.run([options.rayengine, "--make-key", key], check=True, stdout=subprocess.DEVNULL)
    if subprocess.run([options.rayengine, "--make-key", keys[0]], capture_output=True).returncode != 1:
        fail("--make-key made a key over another")
    with open(keys[0]) as made:
        secret = made.read().strip().encode()
    if len(secret) != 64:
        fail(f"the key made has {len(secret)} characters")
    if not WINDOWS:
        if os.stat(keys[0]).st_mode & 0o077:
            fail("others can read the key made")
        shutil.copy(keys[0], path("open.key"))
        os.chmod(path("open.key"), 0o644)
        done = subprocess.run([options.rayengine, "--serve", "0", "--farm-key", path("open.key")],
                              capture_output=True, text=True, timeout=60)
        if done.returncode != 1 or "chmod" not in done.stderr:
            fail(f"an engine took a key everyone can read: {done.stdout}{done.stderr}")
    locked = Engine(options, "--farm-key", keys[0])
    locked.wait("farm key in ")
    with open(path("locked.txt"), "w") as listed_file:
        listed_file.write(f"127.0.0.1:{locked.port}\n")

    def try_key(port_file, *extra):
        done = subprocess.run(command("glow_test", "keyed.raw", "--engines", port_file, "--timeout", "30", "--size", "96x72", *extra),
                              capture_output=True, text=True, timeout=PATIENCE)
        return done.returncode, done.stdout + done.stderr

    code, said = try_key(path("locked.txt"), "--farm-key", keys[0])
    if code != 0:
        fail(f"a master with the farm's key was turned away:\n{said}")
    same(path("keyed.raw"), path("glow_test.raw"), "the render with a key")
    if secret.decode() in said or secret.decode() in "".join(locked.lines):
        fail("the key was printed")
    locked.wait("Done for")
    since = locked.mark()
    for extra, why in (("--farm-key", keys[1]), "isn't the one here"), ((), "wants its farm's key"):
        code, said = try_key(path("locked.txt"), *extra)
        if code == 0 or why not in said:
            fail(f"a master with {extra or 'no key'} got code {code}:\n{said}")
    line, tag, said, overheard = join(options, locked.port, b"keyed", secret)
    if tag != HELLO:
        fail(f"a master with the key got {tag}: {said!r}")
    line.close()
    locked.wait("Lost keyed", since)
    line, tag, said, _ = join(options, locked.port, b"thief", secret, answer=overheard)
    if tag != REFUSED or struct.unpack(">I", said[8:12])[0] != 3:
        fail(f"an answer overheard and sent again got {tag}: {said!r}")
    line.close()
    locked.wait("Turned away thief", since)
    if any("Tracing for thief" in line for line in locked.lines):
        fail("the engine traced for a master without its key")
    locked.stop()

    port, got = false_engine()
    with open(path("false.txt"), "w") as listed_file:
        listed_file.write(f"127.0.0.1:{port}\n")
    code, said = try_key(path("false.txt"), "--farm-key", keys[0])
    if code == 0 or "didn't prove" not in said or got[:3] != [GREETING, ANSWER, None]:
        fail(f"a false engine was sent {got}, and the master said (code {code}):\n{said}")

    addresses = two_addresses()
    if addresses:
        say("  and an engine without one, from another address")
        wide = Engine(options, bind="0.0.0.0")
        line, tag, said, _ = join(options, wide.port, b"afar", source=addresses)
        if tag != REFUSED or struct.unpack(">I", said[8:12])[0] != 4:
            fail(f"an engine with no key answered a master elsewhere with {tag}: {said!r}")
        line.close()
        line, tag, said, _ = join(options, wide.port, b"near", source=(addresses[0], addresses[0]))
        if tag != HELLO:
            fail(f"an engine with no key answered a master on its own machine with {tag}: {said!r}")
        line.close()
        wide.wait("Lost near")
        wide.stop()

    say("Several masters at once, sharing the engine by their priorities")
    shared = Engine(options, "--threads", "8", "--max-renders", "3")
    with open(path("shared.txt"), "w") as listed_file:
        listed_file.write(f"127.0.0.1:{shared.port}\n")
    long = subprocess.Popen(command("glow_test", "long.raw", "--engines", path("shared.txt"), "--priority", "2", "--size", "240x180"),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    shared.wait("Tracing for")
    run("animation_test", "beside.raw", "--engines", path("shared.txt"), "--priority", "6", "--frames", "0-3", "--size", "80x60")
    shared.wait(r"Tracing for .*, priority 6, beside 1 other\(s\): 6 of 8 thread")
    for name in frames:
        same(path(name), path(name.replace("film", "beside", 1)), "a frame rendered beside another render")
    one, tag, said, _ = join(options, shared.port, b"one", priority=6)
    if tag != HELLO:
        fail(f"an engine with room answered a second master with {tag}: {said!r}")
    wait_share(one, 6)
    wait_share(one, 1)          # it has sent no scene, so the other render has the engine
    if long.poll() is not None:
        fail("the long render ended too soon to test sharing: use a larger one")
    said = long.communicate(timeout=PATIENCE)[0]
    if long.returncode != 0:
        fail(f"the render beside others failed:\n{said}")
    same(path("long.raw"), path("large.raw"), "the render beside others")
    one.close()                 # which the engine may have given up on, by now
    many = [join(options, shared.port, b"first")[0]]
    line, tag, said, _ = join(options, shared.port, b"huge", memory=1 << 50)
    if tag != REFUSED or struct.unpack(">I", said[8:12])[0] != 5:
        fail(f"a master whose scene can't fit got {tag}: {said!r}")
    line.close()
    many += [join(options, shared.port, name)[0] for name in (b"second", b"third")]
    line, tag, said, _ = join(options, shared.port, b"fourth")
    if tag != REFUSED or struct.unpack(">I", said[8:12])[0] != 1:
        fail(f"the fourth master of an engine that takes three got {tag}: {said!r}")
    line.close()
    state = [line for line in listed(FARM)[1] if f":{shared.port} " in line]
    if len(state) != 1 or " busy " not in state[0]:
        fail(f"--farm-list showed an engine with all the masters it takes as {state}")
    for line in many:
        line.close()
    shared.check_clean("after several renders at once")
    shared.stop()

    say("A master too many, turned away while the first has the engine")
    since = engine.mark()
    first, tag, said, _ = join(options, engine.port, b"first")
    if tag != HELLO:
        fail(f"the engine answered its first master with {tag}: {said!r}")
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
    since = engine.mark()
    first = join(options, engine.port, b"last")[0]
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
