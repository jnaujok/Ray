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
| `-N<threads>` | Trace on this many threads (default: one for each CPU), which share one copy of the scene; the master counts each as a task |
| `--retry <seconds>` | Keep trying to connect for this long if the master isn't listening yet |
| `--nice <0-19>` | Run at this priority, 0 (normal) to 19 (lowest), so the machine's other work comes first (default 10) |

## What it does

1. Connects to the master and sends a hello with the protocol version, how many tracing tasks
   (threads) it runs and its machine's name, which the master's table of engines shows. The
   master turns away an engine of a different version, so engines and masters must come from the
   same release (version 15: the scene as SJSON with its large files beside it, then tiles of the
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
   Images are byte for byte what threads or single-task engines make.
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
