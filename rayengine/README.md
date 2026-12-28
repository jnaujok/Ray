# rayengine

[![Build and test](https://github.com/jnaujok/Ray/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/jnaujok/Ray/actions/workflows/build.yml)
[![Platforms](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey.svg)](#)
[![License: Apache 2.0](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](../LICENSE)

The tracing task of the [Ray](../README.md) distributed ray tracer.

## Usage

```sh
rayengine <master-host> [port] [-N<threads>] [--retry <seconds>] [--nice <0-19>]
```

| Argument | Meaning |
|----------|---------|
| `master-host` | Host name or address of a `raythrower` started with `--listen` |
| `port` | The master's port (default 7997) |
| `-N<threads>`, `--threads <threads>` | Trace on this many threads (default: one for each CPU it may use), which share one copy of the scene; the master counts each as a task |
| `--retry <seconds>` | Keep trying to connect for this long if the master isn't listening yet |
| `--nice <0-19>` | Run at this priority, 0 (normal) to 19 (lowest), so the machine's other work comes first (default 10) |

## Standing engines

`rayengine --serve` stays running and waits for masters to connect to it (1.6.0), so render
machines need no one to start an engine for each render:

```sh
rayengine --serve [port] [-N<threads>] [--nice <0-19>] [--max-load <percent>]
          [--max-renders <count>] [--bind <address>] [--scratch <directory>] [--lock-memory]
          [--farm <name>] [--farm-key <file>] [--no-announce] [--log <file>]
rayengine --make-key [file]
```

| Option | Meaning |
|--------|---------|
| `--serve [port]` | Listen on this port (default 7997; 0 picks a free one, which the first line it prints names) |
| `-N<threads>`, `--threads <threads>` | As above |
| `--nice <0-19>` | As above, but 19, the lowest, by default |
| `--farm <name>` | The farm it belongs to (default `default`; up to 32 letters, digits, `-` and `_`). `raythrower --farm` finds only its own farm's engines |
| `--farm-key <file>` | The farm's key (1.7.0). [Below](#the-farm-key) is where it is looked for without this |
| `--no-announce` | Don't make it known on the network; masters then need its address |
| `--max-renders <count>` | Trace for at most this many masters at once (1.7.1; default 4, at most 64). With 1, each render has the whole engine and the others wait |
| `--max-load <percent>` | Finish the tiles it has and take no more while the machine's other work uses more than this much of all its CPUs together; go on when that has fallen 5 points below. Measured every second. By default it takes tiles whatever the load |
| `--bind <address>` | Listen on this address only (default: every one). `127.0.0.1` takes masters on this machine alone |
| `--scratch <directory>` | Where renders' temporary files go (default: the system's temporary directory) |
| `--log <file>` | Add the log to this file instead of printing it (1.6.2). If the file is over 1 MB when the engine starts, it is renamed to `<file>.old` first |
| `--lock-memory` | Keep a render's memory out of the swap file. Linux only, and the engine must be allowed to lock all it uses (`ulimit -l unlimited`, or root); otherwise it doesn't start |

It takes work only from masters that hold its [farm key](#the-farm-key). Without a key, it takes
masters on its own machine only.

- **It makes itself known** on the local network, so `raythrower --farm` needs no list of hosts
  (1.6.1). Every 5 seconds, and at once when a master asks, it sends its name, port, protocol
  version, threads, farm, memory and how many renders it has, in a UDP message on port 7998: to the
  multicast group 239.255.97.121, and by broadcast for networks that drop multicast. It is a
  DNS-SD service too, `_rayengine._tcp`. None of this passes a router. A firewall must let in UDP
  7998 as well as the TCP port. With `--bind`, it announces itself on that address's network only.
- **Masters prove they hold the farm key** before the engine does anything for them, and the log
  names any it turns away. The process that reads the scene has no key.
- **A few masters at once** (1.7.1). `raythrower --farm` or `--engines <file>` connects and greets
  it. Each render has a part of the engine's threads in proportion to its `--priority`, and one at
  least: beside a render of priority 5, one of 10 gets two threads in three. When renders come or
  end, or one has had nothing to trace for a second (its master is reading the next frame, say),
  the threads move over as their tiles finish.
- **Another render is taken only if its scene fits in memory** beside those there are, reckoned
  from what its master holds: half as much again, and 256 MB to spare. A master the engine has no
  room for is told so, and asks again every few seconds until it has. A master of another version
  is told so and stops asking. Anything that isn't a master is disconnected without an answer, after
  at most 256 bytes and 5 seconds.
- **Each render is a process of its own** (a worker), given the master's connection. It ends with
  the render, so nothing of the render stays in memory, whatever a bug forgot. An animation is one
  render: its worker lasts from the first frame to the last, and keeps the scene between them. If a
  worker crashes, the engine goes on, and the master connects again and gets a new one.
- **Nothing is left on disk.** A render's temporary files go into a directory of its own,
  `rayengine-<user>-<port>/render-<n>` in the scratch directory, readable only by the engine's user.
  The engine removes it once the worker has ended, however it ended. If the engine itself is killed
  or the power fails, the next engine started on that port removes what is there. Core dumps are off.
- **A scene can't read the machine's files.** Everything a scene uses comes with it from the
  master; if it names a file that didn't, the render is refused.
- **The log** (standard output, or `--log`) names each master and counts its tiles, rays, seconds and most
  memory. It says nothing of the scene.
- When the master stops the render, or is lost, threads have 2 seconds to finish tiles nobody waits
  for before the worker ends. `SIGTERM`, `SIGINT` or `SIGHUP` (on Windows, Ctrl+C or Ctrl+Break)
  stops the engine and the renders it has; their masters give the tiles to others.

### The farm key

A farm's machines share a secret, the farm key (1.7.0), in a small file. Make one on any machine, and
copy the file to each of the others:

```sh
rayengine --make-key                        # prints where it put the key
```

An engine and a master each look for the key here, and use the first they find:

| | Linux | Windows | macOS |
|---|---|---|---|
| Named | `--farm-key <file>` or `RAY_FARM_KEY` | the same | the same |
| The user's | `~/.config/ray/farm.key` | `%APPDATA%\Ray\farm.key` | `~/Library/Application Support/Ray/farm.key` |
| The machine's | `/etc/ray/farm.key` | `C:\ProgramData\Ray\farm.key` | `/Library/Application Support/Ray/farm.key` |

- **The machine's key is its service's.** The installers make one, which users can't read. For a
  farm of services, put one machine's key in that place on all of them, and a copy in the user's
  place for each person who renders on the farm.
- **Both sides prove they hold it,** each with an HMAC-SHA-256 of random numbers made for that
  connection. The key never crosses the network, and a proof someone overhears is no use again. A
  master with no key, or another, is turned away; and a master sends a scene to an engine on another
  machine only once it has proved it holds the key.
- **It doesn't encrypt.** Scenes and pixels cross the network as they are. Where someone may be
  reading the traffic, run the farm over a VPN.
- **Without a key** an engine serves masters on its own machine only, and any user of it. To the
  engine, what comes through a tunnel or proxy on its machine is from its machine.
- The file must not be one that every user of the machine can read (`chmod 600`), or it is refused; on
  Windows that isn't checked. Its first line is the key: 32 characters at least, 64 random ones as
  `--make-key` makes it. To change the key, replace the file everywhere and restart the engines.
- An engine that connects to a master itself (`rayengine <master-host>`) isn't asked for a key, and
  asks for none.

### In a container

[`packaging/container/`](../packaging/container/README.md) (1.8.8) has a Dockerfile for the engine and
what a farm of them needs on Kubernetes or AWS, where engines are added while there is work and taken
away after. Masters there find them by a DNS name: `dns:<name>` in `raythrower --engines` or
`RAY_ENGINES`. On Linux an engine held to part of a machine (a container's limits, or a systemd unit's
`CPUQuota` and `MemoryMax`) starts a thread for each CPU it may use, not each the machine has, and
reckons whether another render fits by the memory it may use.

### As a service

A standing engine can start with the machine (1.6.2). Ray installs the service **switched off**, and
(1.7.0) makes it a farm key of its own. First put the farm's [key](#the-farm-key) on the machine, in
place of the one the installer made.

**Linux, from the `.deb` or `.rpm`:**

```sh
sudo install -m 600 farm.key /etc/ray/farm.key      # the farm's key
sudo systemctl enable --now rayengine       # start it, now and with the machine
journalctl -u rayengine                     # its log
sudo systemctl disable --now rayengine      # stop it for good
```

Its options go in `/etc/default/rayengine`, which there is none of until you make it, and take
effect with `sudo systemctl restart rayengine`:

```sh
RAYENGINE_OPTIONS="--farm films --threads 12 --max-load 30"
```

It runs as a user of its own that exists only while it does, with no rights and no sight of
the machine's files beyond its scratch directory, `/var/lib/rayengine`. `--lock-memory` works in it.
A firewall must let in TCP 7997 and UDP 7998. From the Linux archive, copy `rayengine` to
`/usr/local/bin` and `rayengine.service` to `/etc/systemd/system`, and run
`sudo systemctl daemon-reload` first; without `/etc/ray/farm.key` the service doesn't start.
Removing the package leaves the key, and purging the `.deb` removes it.

**Windows, from the installer.** On the farm's first machine, make the key in the *Ray Command
Prompt* from the Start menu, as yourself and not as administrator, or you won't be able to read it:

```bat
rayengine --make-key
```

It goes in `%APPDATA%\Ray\farm.key`, where your own renders look for it. On the other machines, put
a copy of that file in the same place. Then, at a Command Prompt run as administrator (`cmd`, not
PowerShell, where `sc` and `>` can mean something else), hand it to the service. `type` writes into
the file the installer made, which keeps its rights. If another account gives the administrator's
approval, `%APPDATA%` is that account's: write out the path to your own.

```bat
type "%APPDATA%\Ray\farm.key" > C:\ProgramData\Ray\farm.key
sc config rayengine start= auto
netsh advfirewall firewall add rule name="Ray render engine" dir=in action=allow profile=private program="C:\Program Files\Ray\rayengine.exe"
sc start rayengine
```

`sc start` answers `START_PENDING`, as the engine is still starting; a moment later `sc query
rayengine` says `RUNNING`, and `raythrower --farm-list` lists it. The rule lets it be reached on
networks Windows has as private. Its log is `C:\ProgramData\Ray\rayengine.log`. To give it options,
put them after `--service`; they take effect when it next starts (`sc stop rayengine`, then
`sc start rayengine`):

```bat
sc config rayengine binPath= "\"C:\Program Files\Ray\rayengine.exe\" --serve --service --threads 12 --max-load 30"
```

`sc stop rayengine` and `sc config rayengine start= disabled` stop it for good. It runs as
`LocalService`, an account with few rights. Uninstalling Ray removes the service, the rule and the key.

**macOS**, from the archive or disk image: copy `rayengine` to `/usr/local/bin`, put the farm's key in
`~/Library/Application Support/Ray/farm.key`, then

```sh
cp io.github.jnaujok.rayengine.plist ~/Library/LaunchAgents/
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/io.github.jnaujok.rayengine.plist
```

It starts when you log in, and its log is `/tmp/rayengine.log`. Options are strings in the file's
`ProgramArguments`. `launchctl bootout gui/$(id -u)/io.github.jnaujok.rayengine` stops it, and
deleting the copied file keeps it stopped.

The service is [`Service.cpp`](Service.cpp) (and on Windows [`WindowsService.cpp`](WindowsService.cpp),
which speaks to the service manager), the worker [`Worker.cpp`](Worker.cpp), and what they
ask the system [`Machine.cpp`](Machine.cpp). Discovery is
[`Farm.cpp`](../core/src/Farm.cpp) and [`DnsSd.cpp`](../core/src/DnsSd.cpp), and the farm key
[`FarmKey.cpp`](../core/src/FarmKey.cpp).

## What it does

1. Connects to the master and sends a hello with the protocol version, how many tracing tasks
   (threads) it runs and its machine's name, which the master's table of engines shows. The
   master turns away an engine of a different version, so engines and masters must come from the
   same release (version 17: the scene as SJSON with its large files beside it, then tiles of the
   image, each for one of the engine's tasks, frame messages and heartbeats). A tile can be sparse,
   a progressive pass's: only its pixels on a grid of its step, less the coarser grid's, which the
   engine traces as runs of their own and sends back alone.
2. Receives the large files the scene uses (models, images, fonts) as raw data messages (each up to 2 GiB), keeping
   each for the connection's life by a hash of its bytes, so the master sends a file only once;
   then the scene, as SJSON, which names those files by their hashes. It reads the scene once,
   and each of its tasks asks for a tile. For the next frame of an animation the master sends
   only the frame's number: once each of the engine's tasks has finished its last tile, the last
   to stop moves the shared scene to that frame (its camera and `animated` objects), and they
   all go on, so an engine reads a scene once for a whole film.
3. Each task traces the tiles it is given (making its own camera rays, through the lens if the
   camera has one, and sampling them as the camera says), sends each tile's pixels back, and asks
   for the next. The tasks all trace the one copy of the scene, so an engine's memory doesn't grow
   with its thread count: one engine a machine uses every core, even for a scene of gigabytes.
   Images are byte for byte what threads or single-task engines make, when every machine runs the
   same build. A farm that mixes Windows and Linux can differ in a few pixels, since their math
   libraries sometimes round a sine or cosine differently in its last digit.
4. Sends the master a heartbeat whenever it has sent nothing for the master's heartbeat interval
   (which the master's own heartbeats carry), from a thread of its own, so the master knows a busy
   engine from a hung one. While it waits for work it gives up on a master it hears nothing from
   for six intervals (30 seconds by default), so an engine whose master has vanished exits. Each 4 MB
   of a large message as it arrives counts as hearing from the master, so an engine joining over a
   slow link doesn't give up while a big model is still on its way.
5. Exits when the master tells it to stop, or goes away. An engine can connect at any time, even
   in the middle of a render: it gets the scene and starts asking for tiles.

The engine is a `CSocketTaskSlave` (`core/src/SocketTaskSlave.cpp`): its thread reads what the
master sends and hands it to worker threads, each running the shared `CTaskSlave::RunEngine` loop
on the shared scene; the code is in [`main.cpp`](main.cpp). Before 2026-alpha-0.29.11 an engine
ran one task, so using every core of a machine took one engine, and one copy of the scene, per
core. It replaces the 1997 PVM
worker, which `pvm_spawn` started; `raythrower --spawn` now starts local engines instead.

## Building

Built with the rest of the project from the repository root:

```sh
cmake -S . -B build && cmake --build build --target rayengine
```
