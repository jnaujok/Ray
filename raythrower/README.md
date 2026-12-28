# raythrower

[![Build and test](https://github.com/jnaujok/Ray/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/jnaujok/Ray/actions/workflows/build.yml)
[![Platforms](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey.svg)](#)
[![License: Apache 2.0](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](../LICENSE)

The command-line master of the [Ray](../README.md) distributed ray tracer. It traces a `.ray`
scene without the Windows scene editor, with threads or with networked
[`rayengine`](../rayengine) processes.

## Usage

```sh
raythrower <FileToTrace> [options]
```

| Option | Meaning |
|--------|---------|
| `-N<count>`, `--tasks <count>` | Number of tracing tasks (default: one per CPU) |
| `-o`, `--output <file>` | Image file to write (default: the one named in the scene) |
| `--ppm <file>` | Also write the image as a PPM file |
| `--png <file>` | Also write the image as a PNG file |
| `--hdr <file>` | Also write the linear, unclipped colors as a Radiance HDR (`.hdr`) file, for high dynamic range |
| `--exr <file>` | Also write the linear colors as an OpenEXR (`.exr`) file: 32-bit float `R`, `G` and `B`, and layers of what each pixel's camera rays first meet, averaged over its samples: `albedo.R`, `.G`, `.B` (the surface's color, 0 to 1), `normal.X`, `.Y`, `.Z` (its normal, in the scene's coordinates) and `depth.Z` (how far from the camera; 1e10 where nothing was met). Works with threads and networked engines alike |
| `--checkpoint <file>` | Keep every finished tile in this file as it comes in (flushed, its exact colors, passes and ray counts), and pick up from it if it is there: a render that crashes or is stopped, run again with the same file, traces only the tiles it lacks and comes out byte for byte as one traced in one go. A checkpoint of another scene (its JSON and files) or image size is refused, not used; delete it to start afresh. The file is deleted once every image is written |
| `--progressive <file>` | Trace coarse to fine, as a window watching the render would: first one pixel in every 16×16 block, drawn as the whole block, then the pixels of the 8×8, 4×4 and 2×2 grids not traced yet, then the rest, rewriting this PNG after each pass (written beside it and moved over it, so a viewer never reads half a file) and printing a line as each pass is in. Each pixel is traced once with the camera's whole sampler, so the image is the same, byte for byte, as a top-down render's; works with threads, engines and `--checkpoint` alike. Without it a render fills top-down |
| `--frame <n>` | Render frame n of the scene's `animation` (its keyed camera and `animated` objects placed for that frame), into the files given |
| `--frames <first>-<last>` | Render these frames, stepping by the animation's `step`, each into its own files: a run of `#` in a file name is replaced by the frame, padded to the run's length (`ray_####.png` gives `ray_0012.png`), and a name without one gets `_0001` before its extension. With neither option a scene renders its animation's `frame` (or, if its range holds more than one frame, every frame, numbered). The scene is read and sent to engines once: from the second frame on the master sends only the frame's number, each engine moves its own copy of the scene, and the checkpoint is per frame too |
| `--skip-done` | With frames, leave out the frames whose files are all there already, to pick up a long run |
| `--status <seconds>` | Every so many seconds print how far the trace is and each engine's tiles and rays a second |
| `--stop-after <tiles>` | Stop the trace after this many tiles have come in, as if it crashed, leaving the checkpoint (to test `--checkpoint`) |
| `--listen [port]` | Trace with engines that connect on this port (default 7997; 0 picks a free port) |
| `--engines <file>` | Trace with the standing engines (`rayengine --serve`) a file lists, one `host` or `host:port` a line (default port 7997; `[address]:port` for IPv6; `#` starts a comment) (1.6.0). `dns:name` or `dns:name:port` is the engine at every address the name has, looked up every 3 seconds, so engines that come and go in a cluster are used while they are there (1.8.8). It gives each a second to answer and starts with those that have, or waits up to `--timeout` for the first; the others join when they answer or come free, and one that is lost is connected to again. With `-N`, it waits for that many tasks before it starts. Add `--listen` to take engines that connect themselves too |
| `--farm [name]` | Trace with every standing engine on the local network that belongs to this farm (default `default`), and with those the `RAY_ENGINES` environment variable names (addresses as in `--engines`, with spaces or commas between them), for machines beyond a router (1.6.1). It looks for a second, starts with the engines there are, and goes on looking to the end. An engine both found and named can show as busy, with this same render |
| `--farm-key <file>` | With `--farm` or `--engines`, the key those engines ask for (1.7.0). By default the file `RAY_FARM_KEY` names, else this user's, else this machine's: [`rayengine/README.md`](../rayengine/README.md#the-farm-key) says where they are |
| `--priority <1-10>` | With `--farm` or `--engines`, this render's share of each engine that has other renders too (1.7.1): one of 10 gets twice the threads of one of 5, the default |
| `--farm-list [name]` | List the standing engines on the local network, of this farm or of all: name, address, farm, threads, state (`free`, `1 of 4` renders, or `busy` when it takes no more), memory and protocol version. Needs no scene. The exit code is 1 if there are none |
| `--spawn` | With `--listen` (on any free port without it), start the engines on this machine: enough for `-N` tasks, `--engine-threads` each |
| `--engine-threads <count>` | With `--spawn`, how many threads (tasks) each engine runs, sharing one copy of the scene (default 1) |
| `--engine <path>` | The `rayengine` to start (default: next to `raythrower`) |
| `--nice <0-19>` | Trace at this priority, 0 (normal) to 19 (lowest), so the machine's other work, yours included, comes first (default 10; engines it spawns too) |
| `--timeout <seconds>` | How long to wait for each engine to connect (default 60) |
| `--tile <pixels>` | Size of the square tiles tasks ask for (default 32). With `--listen`, engines with `-N` tasks between them (each of an engine's threads is a task) must connect before tracing starts; more can join at any time |
| `--fast` | Trade an exact image for speed (1.5.0): about a quarter of the scene's rays a pixel (a stratified grid of half the side, rounded up; an adaptive sampler's fewest and most quartered, no fewer than 4) and the image denoised as `--denoise optix` does (NVIDIA's denoiser on the GPU, else Open Image Denoise, else Ray's own). In a scene with more than four lights, each point is lit by four picked by what they add there (the scene's `lightSampling`, `weighted`; 1.5.1). `--aa`, `--denoise` and a scene's own denoiser and light picks are kept as given, and a scene with no rays to save is not denoised. It pays where pixels are slow (bounce light, glass, soft shadows); a scene of quick pixels gains nothing. Without it images are exactly as before. |
| `--denoise <method>[:<strength>]` | Denoise the image once it is traced (2026-alpha-0.38.5.2): `wavelet` (Ray's own), `oidn` (Open Image Denoise, in a build with `RAY_OIDN`), `optix` (NVIDIA's OptiX AI denoiser on the GPU, in a build with `RAY_CUDA`) or `off`; the strength, 0 to 1, defaults to the scene's `denoise` strength, else 1. A method this build or machine lacks falls back to `oidn`, then `wavelet` |
| `--warm-up` | Compile the GPU's program for the scene and end, tracing nothing (1.1.4), so the first render of it with `--device cuda` or `hybrid` needn't wait. Give it the same `--aa`, `--integrator` and other settings as the render. Fails, saying why, if there is no GPU or the scene has something it can't render |
| `--gpu-tile <pixels>` | With `--device hybrid`, the side of the GPU's tiles (default 128, 2026-alpha-0.38.5.1); the CPU's threads split those they take down to `--tile` |
| `--heartbeat <seconds>` | With `--listen` or `--engines`, how long an engine may say nothing before it is dropped and its tiles go to the others (default 30). The master sends each engine a heartbeat whenever the line has been quiet for a sixth of that, and engines send their own as often, even while tracing, so only an engine that has hung or whose machine has left the network goes quiet |
| `--tile-limit <seconds>` | With `--listen` or `--engines`, how long a tile may be out before it goes to another engine: this (default 60), or 10 times what the slowest tile so far took for its size if that is longer; 0 for no limit. For an engine that still answers but never sends its tile back. If the first engine's pixels come before the other's they are used, and the tile counts once |
| `--aa <sampler>` | Pixel sampler, instead of the scene's: `none`, `corners`, `box`, `random`, `stratified`, or `adaptive`, with any settings after a colon (`random:samples=9,seed=2`, `stratified:grid=8`, `adaptive:min=16,max=100,threshold=0.005`) |
| `--integrator <method>` | How light is gathered, instead of the scene's `settings.integrator` (2026-alpha-0.34): `whitted` (Ray's own) or `path` (a path tracer for reference renders), with any settings after a colon (`path:bounces=12,roulette=4`). Give a path tracer many samples a pixel (`--aa stratified:grid=16`) |
| `--color <model>` | Color model, instead of the scene's: `clip`, `gamma`, `srgb`, `reinhard`, or `hdr`, with settings as for `--aa` (`reinhard:exposure=1.5`, `hdr:exposure=2`) |
| `--film <settings>` | Change the film settings of the scene's `film` color model (or `--color film:...`'s), as key=value pairs, keeping the rest (2026-alpha-0.38.4.22.1): a color print's layers `cyan`, `magenta`, `yellow` and `key` (0 to 4, 1 the stock's own), the lab's processes `flash`, `printerRed`, `printerGreen`, `printerBlue`, `bleachBypass`, `enr` and `cross` (2026-alpha-0.38.4.22.2), or any other film setting (`development=1.3`, `grain=0`). Fails if the camera doesn't use film |
| `--size <w>x<h>` | Image size, instead of the scene's |
| `--device <device>` | Where to trace (2026-alpha-0.38.1): `cpu` (the default, or the scene's `settings.device`), `cuda` (an NVIDIA GPU, in a build configured with `-DRAY_CUDA=ON`, 2026-alpha-0.38.2; fails, saying why, if there is no GPU or the scene has something the GPU can't render yet), `hybrid` (2026-alpha-0.38.5.1: the GPU as one of the `--tasks` beside CPU threads, taking big tiles, `--gpu-tile`, while the threads split the rest to `--tile`; since 1.2.0 the GPU takes the biggest tile left, from the end of the image, and a thread with nothing left takes over the tile the GPU is still at, so the trace never waits for it; a ray through the middle of each 8×8 block finds where a Bezier patch or B-spline surface shows, and those tiles go to the CPU first; the CPU alone if the GPU can't render the scene, and the CPU finishes the image if the GPU fails partway, 1.1.12) or `auto` (the GPU when it can render the scene, else the CPU). The GPU traces with Ray's own integrator (2026-alpha-0.39.1: every light's shadow rays and area samples, glowing objects, the sky, mirrors, glass and the ambient term, as the CPU does; its gathered bounce light, `indirect`, by either method, since 2026-alpha-0.39.2, with the camera's `clamp` since 2026-alpha-0.39.4, but not more than 4 bounces or more than 16 objects; its photon mapped caustics, `caustics`, since 2026-alpha-0.39.3, from the photon map the scene builds on the CPU) or the path tracer (`path`, 2026-alpha-0.38.2), and so far carries analytic spheres, planes, boxes, cones, cylinders, discs, annuli, paraboloids, hyperboloids and tori (2026-alpha-0.38.4.12), csgs of those and of other csgs (2026-alpha-0.38.4.13), rounded boxes, superquadrics and single triangles (2026-alpha-0.38.4.14), lathes (2026-alpha-0.38.4.15), fractals and blobs (2026-alpha-0.38.4.16), implicit surfaces (2026-alpha-0.38.4.17), Bezier patches and B-spline surfaces (2026-alpha-0.38.4.18), meshes (with parts, face colors, cut-outs and instances), the matte, mirror, glass, glow, specular, metal, ambient, PBR and layered materials (PBR's numbers and each material's influence textured or not, 2026-alpha-0.38.4.8) with noise, marble, wood, cells, checker, image, face-color (with glTF images) or combine textures (unfiltered), point, sphere, rectangle, spot and directional lights, glowing objects (a neon tube aimed at along its middle line, 2026-alpha-0.38.4.11), bump maps (height and normal), environments, haze and volumes (even, thinning with height, boxed, ellipsoids and textured smoke; 2026-alpha-0.38.4.9, with the light they scatter, 0.38.4.10), a pinhole camera or a real lens (its rays traced through the glass on the GPU in float by the CPU's own lens code, 2026-alpha-0.38.4.19; made on the CPU for a lens with ghosts) and the stratified, none, corners or adaptive sampler (2026-alpha-0.38.4.6; through a lens, 0.38.4.7); its images match the CPU's closely, not byte for byte. The GPU program is compiled for the kinds of things the scene has (1.1.1), so the first render of a new mix of them spends about 20 seconds compiling (a few minutes for a scene that uses nearly everything), and the driver then caches it. [docs/gpu.md](../docs/gpu.md) lists what renders where |
| `--simd <level>` | The SIMD lanes the lane kernels run in: `off`, `sse2`, `avx2`, `avx512` or `auto` (the default: the widest the CPU runs, up to `avx2`, since AVX-512's lower clock made whole renders slower; the `RAY_SIMD` environment variable too). Every level makes the same image, byte for byte (2026-alpha-0.37.1) |
| `--save <file>` | Save the scene, with any `--aa`, `--color`, `--film` or `--size` applied, as a scene archive (with its texture images inside), and exit without tracing |
| `--save-json <file>` | Save it as plain JSON for editing by hand, writing the files it uses beside it, and exit |
| `-q`, `--quiet` | Print only errors |

Without `--listen`, `--engines` or `--farm` it traces with one thread per task, the threads sharing one copy of the scene
(before 2026-alpha-0.29.11 each thread read a copy of its own). When the trace finishes it prints the pixel
count, the rays traced, the elapsed time, and the pixels per second.

With `--aa corners` each pixel is the average of five rays: one at each corner and one at the
center. A corner is traced once and shared with the neighboring pixels, so this costs about two rays
per pixel. The engines don't need to know: the camera's sampler (`CCornerSampler`) labels the rays with
their position on a doubled sample grid and does the averaging in the master.

`--aa box` traces four rays per pixel, each halfway from the pixel's center to one of its corners,
and averages them equally.

`--aa random:samples=N` traces one ray through the center, which counts for half the pixel, and N
rays at random points in the pixel, which share the other half: N + 1 rays a pixel (N from 1 to
1024, default 4). The points come from a hash of the pixel, the ray's number and `seed` (default 0),
so the same scene always gives the same image, however the work is split between tasks.

`--aa adaptive` gives each pixel at least `min` rays (default 9), then more, one at a time, until the
standard error of its brightness is under `threshold` (default 0.01) or it has `max` (default 64):
flat areas stop early and edges, textures and blur get the most. With a real lens it gives less
noise than `stratified` for the same number of rays.

`--aa stratified:grid=n` cuts each pixel into an n×n grid and traces one ray at a random point in
each cell, all weighted equally (n from 1 to 32, default 4). It is the sampler to use with a real
lens, where every ray takes its own path through the glass.

When the scene's camera has a lens, `raythrower` prints its focal length, f-number, focus distance
and where the sensor sits before it traces, and, for a lens with chromatic aberration, its focal
length in red, green and blue. Such a lens traces three rays per sample.

`--color` picks how pixel colors become bytes. `clip`, the default, is the 1997 look. `gamma` and
`srgb` encode for today's displays, which makes the 1997 scenes, lit for a screen without gamma
encoding, look washed out. `reinhard` tone maps, bringing back highlights that `clip` turns white. `hdr`
scales colors by its `exposure` and keeps them unclipped for `--hdr`, which writes a Radiance HDR
file of the linear colors (8-bit files get them clipped and sRGB-encoded). `--png` and `--hdr` can
be given together, and with `--ppm`; the raw image is always written too.
Settings such as a Reinhard exposure are given in the scene file (see
[`scenes/README.md`](../scenes/README.md)). `--help` lists every sampler and color model.

## Examples

```sh
# Threads on this machine
raythrower scenes/scan_test.ray -o scan.raw --png scan.png

# High dynamic range: the unclipped colors as a Radiance HDR file
raythrower scenes/scan_test.ray --color hdr:exposure=1.5 --png scan.png --hdr scan.hdr

# The same, anti-aliased and tone mapped
raythrower scenes/scan_test.ray --aa corners --color reinhard -o scan.raw --ppm scan.ppm

# Save a copy of a scene with anti-aliasing turned on in it
raythrower scenes/scan_test.ray --aa corners --save scan_test_aa.ray

# Four local engines over TCP
raythrower scenes/scan_test.ray --listen --spawn -N4

# Two local engines of four threads each
raythrower scenes/scan_test.ray --listen --spawn -N8 --engine-threads 4

# Engines on other machines: start this, then `rayengine <this-host> -N16` on each of three
# sixteen-core machines (-N counts tasks, and each engine thread is one)
raythrower scenes/scan_test.ray --listen 7997 -N48

# Standing engines (`rayengine --serve` on each machine), listed one a line in farm.txt
raythrower scenes/scan_test.ray --engines farm.txt

# Or every one there is on the local network
raythrower scenes/scan_test.ray --farm

# An animation's 24 frames as anim_0000.png to anim_0023.png, then a film of them
raythrower scenes/animation_test.ray --frames 0-23 -o anim_####.raw --png anim_####.png
ffmpeg -framerate 12 -i anim_%04d.png -pix_fmt yuv420p anim.mp4
```

At the end of a render `raythrower` prints a table of what each engine did (the threads count as
one engine named `threads`; a networked engine is named by its machine and address): its tasks
(`12/16` if it could use 12 of them, beside other renders), tiles, pixels and rays, the seconds it was busy, and its tiles and rays a second. `--stats-json`
writes the same list as its `engines`.

## How it works

`raythrower` loads the scene with `CScene::Load` and traces it with the shared `CTaskMaster::TraceScene` loop through a `CThreadTaskMaster` or a
`CSocketTaskMaster`. The code is in [`main.cpp`](main.cpp).

## Building

Built with the rest of the project from the repository root:

```sh
cmake -S . -B build && cmake --build build --target raythrower
```
