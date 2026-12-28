# Rendering

`raythrower` renders a scene into an image. This guide covers how to get a clean image in a
reasonable time: the sampler, the output files, the processor's threads, other machines, the GPU,
and long renders. `raythrower --help` lists every option, and
[`raythrower/README.md`](../../raythrower/README.md) describes each in full.

```sh
raythrower scene.ray --png out.png
```

Options on the command line change the render without changing the scene file: `--size 1920x1080`,
`--aa ...` for the sampler, `--color ...` for the color model, `--integrator ...`, `--device ...`.

## Clean images: the sampler

Each pixel's color is the average of the rays traced through it. Few rays give jagged edges and
grain (from soft shadows, rough reflections, the sky's light, bounce light and depth of field). More
rays give a cleaner image, and take longer. The camera's `sampler` (or `--aa`) decides how many:

| Sampler | Rays a pixel | Use it for |
|---------|-------------|------------|
| `none` | 1 | Quick previews |
| `corners` | about 2 | Smoothing edges in simple scenes |
| `stratified:grid=n` | n × n, evenly spread | Soft light and real lenses. Start at 4 and go up |
| `adaptive` | as many as each pixel needs | Final images: more rays only where they still disagree |

The adaptive sampler is the efficient choice for a final image. Ray's own test image uses:

```sh
raythrower scene.ray --aa adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb --png out.png
```

Each pixel gets at least `min` rays, then more until its color is known to within `threshold`, up
to `max`. A smaller threshold gives a cleaner image and a longer render. `--ray-count heat.png`
writes a map of where the rays went.

If grain remains, the camera's `denoise` (or `--denoise wavelet`, `oidn` or `optix`) smooths it,
and `clamp` removes lone bright specks. See [Cameras, lenses and film](cameras.md).

## Output files

| Option | Writes |
|--------|--------|
| `-o file` | Ray's own raw image (its name comes from the scene's `imageFile` otherwise) |
| `--png file` | A PNG, for viewing and sharing |
| `--ppm file` | A PPM |
| `--hdr file` | A Radiance HDR file of the linear, unclipped colors |
| `--exr file` | An OpenEXR file of the linear colors, with albedo, normal and depth layers for compositing |

For grading elsewhere, render with `--color hdr` and write `--exr`.

## The processor's threads

By default `raythrower` traces on one thread per processor, at a lowered priority (`nice` 10), so
the machine stays usable. `-N8` uses 8 threads instead, and `--nice 0` traces at normal priority.
The image is split into square tiles (`--tile`, 32 pixels) that the threads take one at a time, so
every thread stays busy to the end. However the work is split, the image is the same, byte for
byte.

## Other machines: engines

`rayengine` traces tiles for a `raythrower` on another machine. Start the master, then an engine
on each machine you want to help:

```sh
raythrower scene.ray --listen 7997 -N48 --png out.png   # on the master: wait for 48 tasks
rayengine master.example.com 7997 -N16                  # on each of three 16-core machines
```

Each engine traces on one thread per processor unless `-N` says otherwise, and the master counts
every engine thread as a task. The scene and every file it uses travel over the connection, so the
engines need no copy of the scene. The image is the same, byte for byte, as a render with threads,
as long as every machine runs the same build of Ray.

A farm that mixes Windows and Linux can differ in a few pixels, usually by a step or two of color,
because the two systems' math libraries sometimes round the last digit of a sine or cosine
differently. That shows most where two surfaces lie exactly on each other, such as a glass box whose
base is at the same height as the floor: rounding then decides which one a ray hits. Leaving a small
gap between them (0.01 in the torture test) avoids it. For an exact match, use one system for the
whole farm.

- **More engines can join at any time.** The master waits for `-N` tasks before it starts.
- **Engines that drop out** are noticed by their missing heartbeats (`--heartbeat`, 30 seconds),
  and their tiles go to the others. A tile that never comes back goes to another engine after
  `--tile-limit` seconds.
- **`--spawn`** starts the engines on the master's own machine, which is useful for testing.
- **`--status 30`** prints the progress and each engine's speed every 30 seconds.

### Engines that stay running

Rather than start an engine for each render, leave one running on each machine (1.6.0). The
machines of a farm share a key, so nobody else can send them work (1.7.0). Make one, and copy the
file it names to the same place on every machine:

```sh
rayengine --make-key                                    # on one machine, once
rayengine --serve                                       # on each machine, once
raythrower scene.ray --engines farm.txt --png out.png   # on any machine
```

`farm.txt` lists the machines, one a line, with a port if it isn't 7997:

```
# the render room
render1
render2.example.com
192.168.1.40:8000
```

The render starts with the engines that answer within a second. One that is switched on later, or
has no room for another render, joins when it can.

On one network you need no list (1.6.1):

```sh
raythrower --farm-list                          # which engines there are, and which are busy
raythrower scene.ray --farm --png out.png       # render on all of them
```

An engine started while the render is going joins it. To keep two sets of machines apart, give
each a name: `rayengine --serve --farm films`, then `raythrower scene.ray --farm films`. Machines
beyond a router aren't found; name them in `RAY_ENGINES`, such as `RAY_ENGINES="render5 render6"`,
and `--farm` uses them too. If engines on your network aren't listed, check that their firewalls let in UDP
port 7998 and TCP port 7997.

In a cluster or the cloud, run the engines as containers (1.8.8), which can be added and removed by
themselves as renders come and go: the
[container guide](https://github.com/jnaujok/Ray/blob/main/packaging/container/README.md) covers Docker,
Kubernetes and AWS.

To have an engine start with the machine (1.6.2), enable the service Ray installs, which is switched
off until you do:

```sh
sudo install -m 600 farm.key /etc/ray/farm.key  # the farm's key, for the service
sudo systemctl enable --now rayengine           # Linux, from the .deb or .rpm
```

[`rayengine/README.md`](https://github.com/jnaujok/Ray/blob/main/rayengine/README.md#as-a-service) has the commands for Windows and
macOS, and how to give it options.

- **Several people can use it at once** (1.7.1). An engine shares its threads among up to four
  renders. Give yours a `--priority` from 1 to 10 (5 if you don't): a preview at `--priority 10`
  gets most of the farm beside a long render at `--priority 2`, which takes it all back when the
  preview is done.
- **It stays out of the way.** A standing engine runs at the lowest priority. On a machine someone
  is using, `--max-load 30` has it take no more tiles while other work uses over 30% of the
  processors.
- **It keeps nothing.** Each render runs in a process of its own, which ends with the render. Its
  temporary files are deleted then too.
- **It takes work only from machines with its farm key.** Without a key it serves its own machine
  alone. The key doesn't hide a scene from someone who can read your network's traffic. [Where the
  key goes](https://github.com/jnaujok/Ray/blob/main/rayengine/README.md#the-farm-key) has the details.

## The GPU

On a machine with an NVIDIA GPU (an RTX card, with a driver of R570 or later), Ray can trace on the
GPU too:

| `--device` | Traces on |
|------------|-----------|
| `cpu` | The processor's threads (the default) |
| `cuda` | The GPU alone. Fails, saying why, if the GPU can't render the scene |
| `hybrid` | The GPU beside the processor's threads, sharing the tiles. Usually the fastest |
| `auto` | The GPU when it can render the scene, else the processor |

```sh
raythrower scene.ray --device hybrid --png out.png
```

The GPU needs a build made with CUDA: the `-cuda` downloads (from 1.0.0-rc3; see [Getting
started](getting-started.md#install-ray)), which need only NVIDIA's driver (R570 or later), or your
own build with `-DRAY_CUDA=ON` (see [Building](../../README.md#building)). The GPU's program
is compiled for what your scene has, so the first GPU render of a new mix of shapes, materials
and lights spends about 20 seconds on it (a few minutes for a scene that uses nearly
everything), and the driver keeps it for later renders.

The GPU renders nearly everything the processor does. [`docs/gpu.md`](../gpu.md) lists the few
things it doesn't yet (a panorama camera, camera filters and the polarizer, scenes inside scenes,
the random sampler, and a few others). For such a scene `auto` and `hybrid` fall back to the
processor and say why. The GPU works in single precision, so its images match the processor's
closely but not byte for byte.

How much the GPU helps depends on the card and the scene. On Ray's full-size test image (1024 ×
768, adaptive sampler) in 1.0.0-rc1:

| Machine | `cpu` | `cuda` | `hybrid` |
|---------|------:|-------:|---------:|
| Laptop, 16 threads, RTX 3050 Laptop | 659 s | 1,900 s | 586 s |
| Desktop, Ryzen 9 5950X (32 threads), RTX 3090 | 301 s | | 266 s |

On that scene the GPU adds about 13% to the processor. Its time goes into the teapot's Bezier
patches and other double-precision shapes, which a consumer GPU computes slowly, so `hybrid` gives
the tiles that show them to the processor's threads first. Simpler scenes gain more.
[`docs/performance.md`](../performance.md) has the measurements.

## Integrators: Ray's own and the path tracer

Ray's own integrator (the default, `whitted`) lights each point from the lights and the sky, follows
mirrors and glass, and adds bounce light and caustics when the scene's `indirect` and `caustics`
ask for them. It is fast and its noise is low.

A path tracer follows each ray from bounce to bounce at random, so it finds all the light there is
without being told where to look, but needs many more rays a pixel:

```sh
raythrower scene.ray --integrator path --aa stratified:grid=16 --png reference.png
```

Use it for reference images, and to check that Ray's own integrator looks right.

## Long renders

- **`--checkpoint file`** keeps finished tiles in a file as they come in. Run the same command
  again after a crash or a restart, and it picks up where it stopped. The file is deleted once the
  image is written.
- **`--frames 0-239`** renders an animation, each frame into its own file (`#` in a name becomes the
  frame number: `--png frames/shot_####.png`). **`--skip-done`** leaves out frames already written,
  to pick up an animation that was stopped.
- On Linux and macOS, start a long render with `nohup` (or in `tmux` or `screen`) so it keeps going
  after you log out.

## Speeding up a slow scene

1. Render small first: `--size 320x240` and `--aa none` show whether the scene is right.
2. Find what costs. `raythrower` prints the rays it cast by kind when it finishes (`--stats` with
   `--quiet`). Shadow rays toward area lights and the sky, and bounce rays, are usually most of
   them.
3. Lower `samples` on area lights and the sky, and on `indirect`, and let the sampler's rays do the
   smoothing instead. A stratified 6 × 6 sampler with 4 samples a light already gives 144 shadow rays
   a pixel.
4. In scenes with many lights, use `"lightSampling": { "method": "weighted", "picks": 2 }`.
5. Use the adaptive sampler, and a denoiser for the last of the grain.
6. Add machines (engines) or the GPU (`--device hybrid`).
