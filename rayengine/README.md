# rayengine

[![Build and test](https://github.com/jnaujok/Ray/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/jnaujok/Ray/actions/workflows/build.yml)
[![Platforms](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey.svg)](#)
[![License: Apache 2.0](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](../LICENSE)

The tracing task of the [Ray](../README.md) distributed ray tracer.

## Usage

```sh
rayengine <master-host> [port] [--retry <seconds>]
```

| Argument | Meaning |
|----------|---------|
| `master-host` | Host name or address of a `raythrower` started with `--listen` |
| `port` | The master's port (default 7997) |
| `--retry <seconds>` | Keep trying to connect for this long if the master isn't listening yet |

## What it does

1. Connects to the master and sends a hello with the protocol version. The master turns away an
   engine of a different version, so engines and masters must come from the same release
   (version 10: the scene as SJSON with its large files beside it, then tiles of the image, and
   heartbeats).
2. Receives the large files the scene uses (models, images, fonts) as raw data messages, keeping
   each for the connection's life by a hash of its bytes, so the master sends a file only once;
   then the scene, as SJSON, which names those files by their hashes; and asks for a tile.
3. Traces each tile it is given (making its own camera rays, through the lens if the camera has
   one, and sampling them as the camera says), sends the tile's pixels back, and asks for the next.
4. Sends the master a heartbeat whenever it has sent nothing for the master's heartbeat interval
   (which the master's own heartbeats carry), from a thread of its own, so the master knows a busy
   engine from a hung one. While it waits for work it gives up on a master it hears nothing from
   for six intervals (30 seconds by default), so an engine whose master has vanished exits.
5. Exits when the master tells it to stop, or goes away. An engine can connect at any time, even
   in the middle of a render: it gets the scene and starts asking for tiles.

The engine is a `CSocketTaskSlave` (`core/src/SocketTaskSlave.cpp`) running the shared
`CTaskSlave::RunEngine` loop; the code is in [`main.cpp`](main.cpp). It replaces the 1997 PVM
worker, which `pvm_spawn` started; `raythrower --spawn` now starts local engines instead.

## Building

Built with the rest of the project from the repository root:

```sh
cmake -S . -B build && cmake --build build --target rayengine
```
