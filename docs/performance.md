# Performance

Where Ray spends its time, as measured for 2026-alpha-0.21, and what was done about it. Every
change below leaves every image byte for byte the same (the reference renders and the network tests
check it), except the one marked as a render change.

## Meshes: shared points kept once (3.2.0)

The GPU used to be given each triangle whole: its three corners, their normals, their surface coordinates and, for a
mesh that was bent or pushed out, twelve numbers that say where it was. Neighbors share their corners, so a point went
six times over. Now a triangle is three numbers of points, and each point is kept once. On the CPU a mesh
that is cut (`subdivision`) or pushed out (`displacement`) no longer keeps its faces, normals and coordinates both as they were made and
as they are used, and only the four-way tree that rays walk is kept, not the two-way one it is made from.

A cobbled wall, 640×480 with 256 samples a pixel, on an RTX 3050 with 4 GB (Core i7-11800H, 16 threads), 3.1.0 and 3.2.0:

| Triangles | | 3.1.0 | 3.2.0 |
|---|---|---|---|
| 2.1 million | main memory, at the most | 1.81 GB | 0.93 GB |
| | GPU memory, at the most | 732 MB | 520 MB |
| | tracing | 4.40 s | 4.24 s |
| 8.4 million | main memory, at the most | 6.2 GB | 2.2 GB |
| | GPU memory, at the most | ran out | 1.3 GB |
| | tracing | (failed) | 6.22 s |

Five of the test scenes come out the same to the last bit on the GPU, and the wall differs by at most 1 in 255.

And fewer are needed. Cut evenly 10 times, the wall is 2.1 million triangles and still coarse up close. With `"size": 4` it renders on the CPU with 352 MB in place of 575 MB, in less time,
with finer stones near the camera.

## Fur on the GPU: only the hairs' points, and rays from close by (2.3.1)

On pico-dev's RTX 3050 (4 GB), old against new:

| Render | Before | After |
|--------|-------:|------:|
| 1,000,000 hairs, 300×200 | 204 s | 5.0 s |
| 300,000 hairs, 60×40 | 22 s | 0.95 s |
| `fur_test`, 600×400 | 63.8 s | 7.2 s |
| `hair_test` | 10.7 s | 9.0 s |
| `curves_round_test` | 0.34 s | 0.31 s |
| `monster_test` | 4.77 s | 5.12 s |
| 3,000,000 hairs | out of memory | 12.5 s, 3,521 MiB at the peak |

OptiX widens a curve's box by the rounding error at the ray's start, which grows with how far off that is:
from tens of units away the boxes of thin hairs all overlapped and a ray was tested against nearly every one. A
ray from far off now looks for everything but hairs first, then for hairs from a start close to them.
`hair_test` and `curves_round_test` came out byte for byte as before.

A hair's sixteen numbers a piece became its points at 12 bytes each, and a piece is worked out when a ray
meets it. What is left is OptiX's tree, about 185 bytes a piece while it is built. When a tree doesn't fit,
trees of half as many pieces are tried, down to 100,000.

## Millions of hairs (1.8.5)

The Stanford bunny in 1.6 million hairs of 7 points (Ray's own `fur`), 240×180 with 4 rays a pixel,
path traced, 12 threads, Windows, MSVC Release. Peak memory is the process's peak working set, read
after it ends. Every row's image is byte for byte the first's.

| Version | Peak memory | Whole run |
|---|---|---|
| 1.8.4: pieces, parts and end planes stored, median splits, on one thread | 18.8 GB | 211 s |
| Points only, the rest worked out again a ray; surface-area cost tree | 4.0 GB | 74 s |
| Each branch of the tree built in a list of its own | 3.5 GB | 78 s |
| One tree shared by the scene's copies; its top split on every core | 2.2 GB | 22 s |

- With median splits, working the pieces out again cost a quarter of the speed (`hair_test`: 2,104
  pixels a second to 1,520). The better tree gave that back.
- What is held after loading is 1.29 GB, about 850 bytes a hair: 170 of points, 110 of parts (14 a
  hair) and 560 of tree nodes.
- Points in float instead of double would save 84 bytes a hair more, but change every fur image's
  noise, so they stay double.
- Another program was rendering at low priority during these runs, in every row alike.

## How it was measured

- **Profiles:** `perf` isn't allowed on the machine used (`perf_event_paranoid` is 4), so the
  profiles come from `gprof` on the original code and from a small sampling profiler (a preloaded
  library that records a backtrace every 2 ms of CPU) on Release builds with symbols.
- **Timings:** `tools/bench.py` renders six fixed cases with 16 threads and reports wall time, CPU
  time (user + system), peak memory and an MD5 of the image. The machine was shared with other work
  (load 6 to 19 on 16 hardware threads), so CPU times carry a few percent of noise and wall times
  more; each figure is the faster of two runs, and before and after were run back to back.

## Before: where the time went

- **The torture test** (240×180, the full-size adaptive settings): 40% of all CPU was one function,
  `CLocalShape::PolynomialRoots`, nearly all of it for the two lathes (the goblet and the queen).
  Most of that came through shadow rays: the floor's area-light shadow rays pass near the lathes,
  and each one solved a degree-6 polynomial for every profile piece it came near, bisecting each
  root to neighboring doubles (about 52 steps a root, 20 million roots at 80×60). Then the Bézier
  teapot (13%), the scene tree's box tests (4%), the mesh tree's node tests (3%) and noise and cell
  textures (5%).
- **The tail of a frame:** at 240×180 there are 48 tiles of 32 pixels; the last few, over the
  lathes, kept one or two threads busy while the rest sat idle, so 16 threads ran only 7.5 times
  faster than one.
- **The chessboard:** 31% of its CPU was reading the scene, not tracing it. Each of the 16 worker
  threads gets its own copy of the scene as JSON text, with the chess set's glTF buffers in it as
  base64, and each decoded them again (IASLib's decoder pushes one byte at a time): 18% of all CPU.
  Hashing the decoded model for the shared-geometry cache, a byte at a time, was another 4%.
- **Networked engines:** the master spent 48% of its time in IASLib's SJSON bit writer, encoding
  the scene once for every engine (each connection was its own SJSON stream, so each needed its own
  encoding). With Benchy that is about 2.4 s an engine.

## What changed

| Change | Effect | Images |
|---|---|---|
| End-of-frame tile splitting: once fewer tiles are waiting than twice the tasks, the next tiles are split into quarters, down to 8 pixels | torture test wall time −30% (153 s to 108 s at 240×180); a pixel is traced the same in any tile | identical |
| Decoded file data shared between the scene copies (`RayJson::BinaryValue`: the last few decoded blobs kept by a hash of their text) | chessboard CPU −21% (122 s to 96 s), wall −20% | identical |
| A word-at-a-time hash for the model and file caches (`RayJson::HashBytes`) | part of the chessboard's gain | identical |
| The scene's SJSON packet encoded once a trace and sent to every engine: each scene now starts a fresh stream (sequence 0), so the packet depends only on the scene. Wire version 5 | networked render wall −33% (8.5 s to 5.6 s), master CPU −36% | identical |
| Lathe shadow rays stop at the first hit (`CLathe::Occludes`, as Bézier patches already did), except for a ray leaving the lathe itself, where the nearest hit decides | about 2% of the torture test | identical |
| A lathe's nearest-point search (for normals and surface coordinates) remembers its last answer and skips pieces whose control-point box is farther than the best so far, with room for rounding | about 1% | identical |
| The root finder first checks, in the Bernstein basis, whether a polynomial is certainly clear of zero over the whole range (then it can have no root, and rounding can't fake one); and once a bracket is small, it certifies (derivative of one sign, values well clear of zero at points either side of the root) which way most of the remaining bisection steps go, so only the last dozen evaluate the polynomial | evaluations down from about 52 to 18 a root, but the function got only 8% faster: the bisection is bound by its chain of dependent steps, not by evaluating | identical |
| Link-time optimization (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`) | 2–3% CPU, within noise; not kept, as it lengthens every build | identical |
| Objects-method bounce light: an object whose bounds hold the shading point is gathered over the whole half above it, and now gets four times `samples` rays there | fixes the speckles on the AS11 suit with the objects method; costs the torture test about 22% more CPU, since its big boxes' bounding spheres hold much of the scene | **render change** |

## After

Six cases, 16 threads, the faster of two runs, 2026-alpha-0.20.2 against 0.21 back to back:

| Case | Wall before | Wall after | CPU before | CPU after | Peak memory before / after |
|---|---|---|---|---|---|
| Torture test, 240×180, adaptive | 153.4 s | 108.0 s | 1,134 s | 1,387 s ¹ | 1,031 / 1,144 MB |
| Benchy, 320×240 | 2.16 s | 2.11 s | 19.0 s | 18.8 s | 811 / 887 MB |
| Chessboard, 480×360 | 10.05 s | 8.04 s | 121.7 s | 95.7 s | 1,336 / 1,358 MB |
| Fractals, 320×240 | 0.49 s | 0.51 s | 3.05 s | 3.08 s | 7 / 7 MB |
| AS11-40-5903, 256×256 | 4.72 s | 4.38 s | 48.5 s | 47.9 s | 331 / 381 MB |
| Benchy over 3 engines, 160×120 | 8.47 s | 5.64 s | 12.5 s | 8.0 s | 285 / 224 MB |

¹ All of the torture test's extra CPU is the bounce-light change; before it, the same build took
1,113–1,125 s (and gave the old image byte for byte).

The full-size torture image (1024×768, adaptive, the command in `CLAUDE.md`) took 24,137 CPU
seconds and 34 minutes 35 seconds of wall time on the shared machine, against 19,329 CPU seconds for
2026-alpha-0.20.1: the bounce-light change's cost, plus the load on the machine.

## What's left

- The lathe root finder is still the largest single cost in the torture test. The bisection could
  stop earlier only by changing the roots it returns (and so the images), which this release didn't
  do. *(2026-alpha-0.24 did, and the images didn't change after all; see below.)*
- Shading points inside a large object's bounding sphere count that object as being all around
  them; a bounding box would be a tighter test for long objects like the mirror wall, and would cut
  most of the bounce-light change's cost. It changes images, so it's left for a release that may.
  *(Done in 2026-alpha-0.24; see below.)*
- The master still encodes the scene with IASLib's SJSON bit writer, about 2.4 s for Benchy; large
  embedded files could travel outside SJSON. *(Done in 2026-alpha-0.29; see below.)*

## `--fast`: fewer rays and a denoiser (1.5.0)

`raythrower --fast` is where roadmap 1.5's faster, inexact images live; without it nothing
changes. Its first step sends about a quarter of the rays a pixel and denoises the image.

Seconds to trace (`raythrower`, pico-dev, RTX 3050 Laptop with another program sharing it, 16
threads; the CPU build here has no Open Image Denoise, so its denoiser is Ray's own):

| Render | As the scene says | `--fast` | |
|---|---:|---:|---:|
| `cornell_path`, 1280×960, GPU | 4.30 s | 2.32 s | 1.9× |
| `cornell_path`, 1280×960, 16 threads | 15.31 s | 5.03 s | 3.0× |
| `cornell_spheres`, GPU | 4.61 s | 1.51 s | 3.1× |
| `benchy_test`, 1280×960, GPU | 0.64 s | 0.99 s | 0.6× |

A quarter of the rays is not a quarter of the time: a pixel's set-up and the denoiser's passes
(albedo, normal and depth for every pixel) stay. Where pixels are quick, as in `benchy_test`,
the passes cost more than the rays saved, and `--fast` is slower. With one ray a pixel there is
no anti-aliasing left but the denoiser's, so edges are a little rougher.

How close the image is depends on the denoiser. Against the full render at 96×72, with Ray's
own denoiser (the least of the three), the mean difference of a channel is 3.6 to 4.7 of 255 on
`cornell_box`, `bounce_test` and `glow_test`; the `render_fast_*` tests allow 8.

### Four lights picked a point (1.5.1)

In a scene with more than four lights `--fast` also turns on the scene's weighted light picking
with four picks. Seconds to trace at 640×480 on 16 threads (the machine busy with other work, so
compare along a row), and rays cast:

| Scene | Full | `--fast`, every light | `--fast`, four picked | |
|---|---:|---:|---:|---:|
| `lamps_test` (6 lights, a neon tube) | 15.0 s, 133.7 M | 5.0 s, 33.4 M | 2.8 s, 15.0 M | 1.8× |
| `showcase_lantern` (5 lights) | 71.0 s, 542 M | 28.4 s, 224 M | 24.8 s, 185 M | 1.15× |

Two picks were tried first: 3.1 s on `lamps_test` against 3.2 s for four, with dark speckles by
the lamps that Ray's own denoiser leaves in; four come out nearly clean. Against the full render
the mean difference of a channel is 3.9 of 255 with four picks and 3.8 without.

A light tree was not built. It makes choosing among very many lights cheap; the most lights in a
scene of Ray's is eight, where weighing every one costs nothing that shows.

What `--fast` cost on the CPU after that was mostly Ray's own denoiser, which ran on one thread:
about a second at 640×480, and four at 1280×960.

### The denoiser on every core (1.5.2)

Ray's own denoiser (the wavelet filter) makes `levels` rounds over the image, and in a round a
pixel reads only the round before. Each round now runs a row a job on every core
(`RayParallel::For`), so the image is byte for byte what one thread made. Seconds to trace, best
of three, 16 threads, on a machine busy with other work (a load of 26 before Ray started), so the
gain on a quiet machine is larger:

| Render | 1.5.1 | 1.5.2 | |
|---|---:|---:|---:|
| `denoise_test`, 1280×960 | 17.4 s | 8.2 s | 2.1× |
| `cornell_path --fast`, 1280×960 | 8.2 s | 5.4 s | 1.5× |
| `benchy_test --fast`, 1280×960 | 9.5 s | 5.8 s | 1.6× |
| `lamps_test --fast`, 640×480 | 6.4 s | 3.1 s | 2.1× |

### Multiple importance sampling on matte surfaces: tried, not kept (1.5.3)

On a path, a matte surface's bounce ray that meets a glowing object leaves its glow out: the rays
aimed at the object (its `samples`) have already counted it. Multiple importance sampling counts
both and weighs each by its chance (the balance heuristic), which wins where one way of sampling
is poor. A trial did that for matte surfaces (the bounce's chance the cosine over pi, the aimed
ray's one over the solid angle it stands for).

First, how much of the noise is direct light at all. The error (root mean square, of 255) of a
4-ray render against a 256-ray one, 160×120, with the path integrator:

| Scene | Direct light only (`bounces` 0) | All of it (`bounces` 8) | Direct light's share of the variance |
|---|---:|---:|---:|
| `cornell_path` | 7.9 | 26.6 | 9% |
| `glow_test` | 5.1 | 7.7 | 44% |

Then the trial, the same way:

| Scene | As it is | With the trial |
|---|---:|---:|
| `cornell_path` | 26.6 | 26.8 |
| `glow_test` | 7.7 | 7.8 |

No gain. The aimed rays already sample a glowing object's light on a matte surface about as well
as can be done (a cone over a sphere; a mesh's faces by area and its cone, themselves weighed
against each other), so the bounce has nothing to add, and the rest of the noise is bounce light.
The trial was not kept.

Where it could win is glossy surfaces under large lights. Ray lights those with a highlight from
each light and, apart from that, a traced reflection; weighing the two against each other needs
each glossy material to report the chance of a direction, on both backends. That is not built.

## Tried for 1.4 on the CPU, and left out

Roadmap 1.4 was the CPU's own speed-ups. Faster noise had already come in 1.1.6. What was left
was the scene's tree:

- **A node's box tested by multiplying with the ray's inverse direction**, not dividing six times
  a step, was measured on 1.1's code on four scenes: 0.93 to 1.09 times as fast, run to run,
  which is noise. The images were the same. It was not kept.
- **Float nodes** were then not built. The scene's tree holds a scene's objects, not a mesh's
  triangles (a mesh has its own tree, walked four boxes at a time since 1.1.8), so it is small,
  and if a cheaper test of its boxes gains nothing, smaller boxes won't.

So 1.4 has no release of its own.

## What a wavefront path tracer could win (1.3.1, not built)

A wavefront path tracer advances every path one bounce at a time, in batches sorted by what each
does next, so the GPU's 32 threads in step all do the same work. The most it could win is the gap
between the rays a second the GPU traces where pixels are quick and even and where they are slow
and uneven. With 1.3.0's program on a quiet GPU (pico-dev, RTX 3050 Laptop, `--device cuda`):

| Scene | Rays a second | Time to trace |
|---|---:|---:|
| `benchy_test` | 60.3 M | 0.55 s |
| `cornell_path` | 43.9 M | 2.96 s |
| `naujok_box` | 26.3 M | 11.84 s |
| `cornell_spheres` | 25.6 M | 9.18 s |

So at best about twice on the heavy scenes, and likely 1.2 to 1.5 times once the cost of keeping
each path's state in memory and sorting the batches is paid; nothing on quick scenes. Against
that stands a second GPU integrator (the first is about 5,200 lines) to keep matching the CPU on
all 114 check scenes. It was not built in Ray (Jeffrey, 2026-12-24); the design is written up as
a possible project of its own, "Wave": https://github.com/jnaujok/Wave (private for now)

## Threads that take the next pixel, on the GPU (1.3.0)

The GPU runs a launch's threads 32 in step. With a thread for each pixel, a thread whose pixel is
done waits for the slowest of its 32, and at the end the whole launch waits for its slowest few
pixels. Where pixels differ a lot in cost (glass beside a plain wall, an adaptive sampler) most of
the GPU's threads spend most of a launch waiting.

A launch may now have fewer threads than pixels. A thread traces its own pixels first, every
*n*-th from its index where *n* is the number of threads, so the 32 in step keep to one 8×4 block
of pixels after another; then it takes any pixel still waiting, from the end of the launch, where
the slowest threads' last pixels are. A flag for each pixel, set atomically, says it is taken.
Each pixel is traced once, by one thread, exactly as before, so the images are the same byte for
byte.

It doesn't pay everywhere. Threads that start new pixels on their own drift out of step, and on a
scene of quick, even pixels that costs more than the waiting did (`materials_test` 0.48 s to
0.65 s, `chess_dof_test` 1.44 s to 1.57 s with it forced on). So a launch goes this way only
when the last launch's pixels took 2 microseconds or more each, and never for an adaptive
sampler's rounds through a lens, whose pixels are already handed out again each round. Such a
launch has 16,384 threads at most, and at least two pixels a thread. It takes as many pixels as
a second traces, and no fewer than a launch had before: a launch is no longer than it was, for
the display's watchdog (one launch of a whole tile was faster still, `cornell_spheres` 11.2 s to
8.8 s, but could run for half a minute).

Wall seconds to trace, best of five, with it off and on in turn (`raythrower --device cuda`;
pico-dev, RTX 3050 Laptop, while another program was using the GPU, so every time is longer
than in the tables above and only these compare):

| Scene | Off | On | |
|---|---:|---:|---:|
| `cornell_path`, 1280×960 | 5.21 s | 4.43 s | 1.17× |
| `cornell_spheres`, 320×240 | 15.76 s | 11.28 s | 1.13× |
| `naujok_box`, 240×180 | 21.18 s | 19.39 s | 1.10× |
| `chess_dof_test`, 640×480 (through a lens) | 2.30 s | 2.32 s | 0.99× |
| `benchy_test`, 1280×960 | 0.90 s | 0.90 s | 1.00× |
| `materials_test`, 1280×960 | 0.66 s | 0.67 s | 0.94× |
| `torture_test`, 160×120 | 41.29 s | 41.44 s | 1.00× |

The ratios are the medians of the pairs (the torture test's is of two pairs). A second run of
`cornell_path` gave 1.19, and `materials_test` 1.00: its launches never go the new way, so its
0.94 is noise. The torture test has too few pixels at this size for a launch of the new kind to
do much. The program's one loop around a pixel costs 2% at most when it is off: against 1.2.0's
program, 1.00 on `cornell_path`, 0.99 on `benchy_test` and `materials_test`, 0.98 on
`chess_dof_test`.

Tried on the way: taking pixels from one counter with no pixels of a thread's own (the same
gain, and no faster where pixels are even, so the loss there is not the order of the pixels);
and the pixel's code called from three places (the torture test's program was still compiling
after twenty minutes, since each call is compiled in whole).

## The GPU's last tiles, and the tiles it shares with the threads (1.2.0)

A tile takes the GPU as long as its slowest pixel: every pixel of a launch has a thread of its
own, and the launch ends when the last one does. So a small tile costs it nearly what a big one
does, where a CPU thread's cost follows the pixels. Two things followed from not allowing for
that.

**The GPU alone.** Near the end of a trace the tiles still waiting are cut into quarters, down to
8 pixels, so that no task waits while another finishes a big one. With one task (`--device cuda`,
or `-N1`) nobody waits, and the cutting only made launches: a 320×240 image, one tile, went out
as 17. They now go out whole.

**The GPU beside the threads** (`--device hybrid`). The tiles wait at the GPU's size and a thread
cuts the one it takes down to its own, leaving the other pieces in its place. The GPU took the
first tile bigger than a thread's, which was usually one of those pieces while whole tiles
waited behind it: 126 tiles for the GPU in `cornell_path` at 1280×960, 53 now. It now takes the
biggest tile left, from the end of the image, and the pieces only when nothing else is left.
What to give it at the end can't be worked out from how fast it has gone (in `cornell_spheres`
the threads' pixels a second fell to a third once the cheap pixels were done), so nothing is
worked out: a thread with nothing left takes over the tile the GPU is still at. The tile goes
out again in the threads' pieces, whichever traces a pixel first has it, and the trace ends when
the image is whole.

Wall seconds to trace, best of five, the old and new binaries taking turns (pico-dev, RTX 3050
Laptop, 16 threads, another project's builds running beside them; `raythrower --device cuda`
and `--device hybrid`, the scenes as they are):

| Scene | GPU, 1.1.15 | GPU, 1.2.0 | | Hybrid, 1.1.15 | Hybrid, 1.2.0 | |
|---|---:|---:|---:|---:|---:|---:|
| `naujok_box`, 240×180 | 30.96 s | 13.13 s | 2.34× | 10.26 s | 9.43 s | 1.07× |
| `cornell_spheres`, 320×240 | 15.19 s | 10.63 s | 1.41× | 7.93 s | 7.88 s | 1.05× |
| `chess_dof_test`, 640×480 | 1.63 s | 1.37 s | 1.17× | 1.66 s | 1.63 s | 1.11× |
| `cornell_path`, 1280×960 | 3.18 s | 3.18 s | 0.99× | 3.38 s | 3.01 s | 1.06× |
| `benchy_test`, 1280×960 | 0.57 s | 0.56 s | 1.02× | 0.99 s | 0.98 s | 1.04× |
| `materials_test`, 1280×960 | 0.44 s | 0.43 s | 1.00× | 0.61 s | 0.53 s | 1.19× |
| `torture_test`, 96×72 | 46.16 s | 17.69 s | 2.56× | 8.98 s | 8.77 s | 0.98× |

The GPU's ratios are the medians of the five pairs; the hybrid's set its two medians against
the same rounds' GPU renders. (At 96×72 the torture test has no tile big enough to be worth the
GPU's while, and the threads trace nearly all of a hybrid render.) The images of `--device cuda` are the same, byte
for byte; a hybrid image depends on which tiles the GPU took, as before.

Hybrid against the GPU alone, both 1.2.0: ahead where pixels are slow (`naujok_box` 1.39 times
as fast, `cornell_spheres` 1.35), level on `cornell_path`, and behind on the scenes that take
about a second or less (`chess_dof_test` 0.84, `materials_test` 0.81, `benchy_test` 0.57).
There the GPU spends 3 ms on a tile and waits 10 ms for the next: its 128-pixel tiles are too
small for a scene it would finish in half a second, and 15 busy threads leave no core for the thread
that feeds it. So `--device auto` still picks the GPU alone.

Tried and left out: sizing the GPU's tiles from the pixels a second each side had done (the GPU
took too much or too little wherever the pixels' cost was uneven: `cornell_spheres` 14.2 s
against 10.7 s), and queueing 512-pixel tiles for the GPU beside the threads (the same, and the
patch probe lost its aim: `naujok_box` 20.4 s against 14.5 s).

## Rays that miss a torus, on the GPU (1.1.15)

A torus is met at a root of a quartic, which has to be solved in double, and the GPU does doubles far
slower than floats. Many rays that enter a torus's box miss its tube, through the hole or past
the rim. Those are now found in float first (`TorusMisses`): the part of the ray between the two planes
that hold the ring must come within its outer radius and reach past its inner one. A margin past float's
error keeps it on the safe side. Over 20 million random rays that meet a torus it turned none away, and
it passed 73% of the 10 million that miss.

| Scene, 640×480 | Pairs | Before (median) | After (median) | Median of the pairs |
|---|---:|---:|---:|---:|
| `gpu_torus_test` | 12 | 0.915 s | 0.743 s | 1.23× |
| `shapes_test` | 12 | 0.117 s | 0.114 s | 1.02× |

The images are the same byte for byte. The CPU gained nothing from the same check (3.01 s of CPU time
either way on `gpu_torus_test`), as its own root finder already gives up early on a miss, so it
doesn't make it.

1.1's plan also had an intersection program for each kind of shape. It isn't done: the GPU's
program has been compiled for just the kinds a scene has since 1.1.1, and all the shape tests of the torture
test, which has every kind, are at most 8% of its time.

## Less local memory for each GPU thread (1.1.14)

Each GPU thread traces a pixel and every ray it leads to, and keeps the rays still to trace on a
stack in its local memory. That stack had room for 32 rays of 144 bytes, most of the ray program's 7.4 KB.
A ray is now 128 bytes, a thread keeps 8 of its own, and a pixel that needs more takes
one of the launch's shared blocks of 24 and gives it back when it is done. There is a block for every
thread the GPU can run at once, so one is always free. The ray program's own memory goes from 7,408
bytes to 3,824, and the stack OptiX sets aside for each thread from 10,880 to 7,296.

Seconds on the GPU (RTX 3050 Laptop), 1.1.4's code with and without the change, taking turns. Another
program was using the card, so the last column, the median over pairs of runs made one after the other, is
the one to read.

| Scene | Pairs | Before (median) | After (median) | Median of the pairs |
|---|---:|---:|---:|---:|
| `chess_dof_test` 320×240 | 10 | 1.726 | 1.542 | 1.03× |
| `cornell_path` 320×320 | 8 | 1.301 | 1.198 | 1.08× |
| `cornell_spheres` 160×120 | 11 | 20.122 | 18.996 | 1.06× |
| `materials_test` 640×480 | 15 | 0.181 | 0.180 | 1.02× |
| `csg_test` 640×480 | 15 | 0.631 | 0.612 | 1.03× |
| `benchy_test` 640×480 | 15 | 0.144 | 0.139 | 1.04× |
| `naujok_box` 160×120 | 15 | 53.491 | 49.712 | 1.07× |
| `torture_test` 96×72 | 5 | 98.093 | 97.138 | 1.01× |

The images are the same. The check that a scene fits on the GPU now counts what the threads keep, about
180 MB on this card, which the driver takes at the first launch; before, a scene could pass the
check and then fail there.

## Compacted trees on the GPU (1.1.13)

OptiX builds a tree in a buffer sized for the worst case, then says how much it really took. Each tree is
now copied into a buffer of that size (`optixAccelCompact`) and the first one freed. The memory
matters on a small card, or one shared with another program: a GPU that runs out partway fails the
tile (1.1.12). While it is being built a scene still needs the larger buffer.

| Scene | Triangles' tree, before | After | |
|---|---:|---:|---:|
| `benchy_test` | 15.8 MB | 6.7 MB | 43% |
| `chess_dof_test` | 5.2 MB | 2.3 MB | 44% |
| `instances_test` | 0.89 MB | 0.41 MB | 46% |

Seconds on the GPU (RTX 3050 Laptop), the two taking turns, while another program was using the card, so
only the medians mean much: `benchy_test` 640×480 0.143 and 0.144 (3 and 4 runs), `chess_dof_test`
320×240 1.516 and 1.520, `instances_test` 640×480 0.107 and 0.104 (12 runs each). That is no difference.
The images are the same.

## Shadow rays toward glowing objects (1.1.11)

A shadow ray toward a glowing object isn't a plain shadow ray: the object itself is what it should meet,
and where. It was a full search for the closest hit, compared with the lamp afterward.
`CScene::HitsFirst` answers the question directly. It tries the lamp first, so the ray is cut to the lamp's distance
before the tree is walked, then what blocked the thread's last such ray, and it stops at the first
object nearer than the lamp. Ties go to the object that comes first in the scene, as before. The haze's
rays toward glowing objects use it too.

User CPU time with four threads, the two builds taking turns (4 or 5 runs each), on a busy machine:

| Render | 1.1.10, best / median | 1.1.11, best / median | Speed-up |
|---|---:|---:|---:|
| `cornell_path`, 96×96 | 1.86 / 1.98 s | 1.69 / 1.74 s | 1.10× / 1.14× |
| `cornell_caustic`, 80×60 | 22.51 / 23.71 s | 18.68 / 20.43 s | 1.21× / 1.16× |
| `cornell_spheres`, 60×45 | 11.67 / 12.43 s | 11.55 / 11.59 s | 1.01× / 1.07× |
| `chess_dof_test`, 160×120 | 8.05 / 8.37 s | 7.55 / 8.17 s | 1.07× / 1.02× |
| `torture_test`, 64×48 | 99.0 / 100.6 s | 95.4 / 96.9 s | 1.04× / 1.04× |

An earlier set of runs had `cornell_spheres` at 1.14× / 1.15×. Every image is the same byte for byte.

## Rays read in place (1.1.10)

`CRay`'s getters had been virtual since 1997. Nothing overrides them, but each `GetX` was a call through
a table that the compiler couldn't see past, a dozen of them for every object a ray is tested
against. They are plain inline functions now, as are `SetT`, the check for hit records to free, and
`GetAt` of the lists of objects, lights and materials.

User CPU time with four threads, the two builds taking turns (7 runs each of the first three, 4 of the
others), on a busy machine:

| Render | 1.1.9, best / median | 1.1.10, best / median | Speed-up |
|---|---:|---:|---:|
| `cornell_spheres`, 60×45 | 11.71 / 13.75 s | 10.56 / 12.19 s | 1.11× / 1.13× |
| `cornell_path`, 96×96 | 1.65 / 1.89 s | 1.37 / 1.63 s | 1.21× / 1.16× |
| `chess_dof_test`, 160×120 | 6.58 / 7.82 s | 5.67 / 7.44 s | 1.16× / 1.05× |
| `benchy_test`, 240×180 | 1.02 / 1.24 s | 1.08 / 1.11 s | 0.95× / 1.11× |
| `torture_test`, 64×48 | 91.0 / 93.4 s | 84.4 / 91.5 s | 1.08× / 1.02× |

Every image is the same byte for byte. Tried in the same step and not kept: visiting the nearer child
of the scene's tree first (2% to 5% slower on three of four scenes, which have few objects), and
putting back only a ray's distance and records between objects, not the whole ray (no difference).

## Loading a big scan (1.1.9)

`classic_nefertiti` spends most of a small render reading its model. The sampling profiler put over a
quarter of that in one ordered map: `CreaseNormals` files every corner of every triangle under the
place it is at, each place with a list of its own, to sum the normals of the faces that meet there.
`CPlaceIndex`, a hash table that numbers places in the order they are first asked for, does it with
three flat arrays, and the corners of a place still come in the order of the faces, so the sums are the
same to the last bit. The places are then shared among the cores. The OBJ reader's map from (position,
coordinates, normal) to a vertex uses the same table, and no longer writes "line 12345" for each line in case it
holds an error.

`classic_nefertiti` at 8×6 pixels, almost all of it loading, best of 2, on a busy machine:

| | 1.1.8 | 1.1.9 |
|---|---:|---:|
| Wall time | 51.0 s | 28.9 s |
| User CPU time | 53.1 s | 32.1 s |

The other model scenes tried (`classic_scans`, `classic_revit_house`, `benchy_test`,
`as11_40_5927_test`, `showcase_tranquility`), which have no `creaseAngle`, load as fast as before.

## A tree of four for meshes on the CPU (1.1.8)

A mesh's tree is still built two children at a time, by the surface area heuristic. It is then folded
into nodes of up to four children (`CMesh::BuildWide`), the largest child giving way to its own two
until four places are taken, and a ray tests the four boxes together with SSE (or one after another
where there is none). The boxes are floats, a node in 128 bytes, so three things keep them from ever
leaving a hit out:

- they are measured from the mesh's middle, and the ray from where it enters the mesh's box (worked
  out in double), so distance from the scene's origin costs no precision;
- they are 4 millionths of the mesh's size larger all round, several times what rounding moves; and
- a hit's distance has the same slack before a box is passed over for lying beyond it.

The triangles are tested in double as before, and of two at the same distance the first in the mesh
wins, so the walk finds exactly what testing every face finds. `format_test` compares the two on 48
meshes from a thousandth to ten thousand across, at the origin and far from it, with 72,000 rays,
some along the axes, some starting inside.

User CPU time with four threads, the two builds taking turns (15 runs each of the first three, 4 of
the others):

| Render | 1.1.7, best / median | 1.1.8, best / median | Speed-up |
|---|---:|---:|---:|
| `benchy_test`, 240×180 | 1.05 / 1.11 s | 0.91 / 0.96 s | 1.15× / 1.16× |
| `chess_dof_test`, 160×120 | 4.57 / 4.84 s | 4.39 / 4.83 s | 1.04× / 1.00× |
| `cornell_path` (no mesh), 96×96 | 0.87 / 0.94 s | 0.83 / 0.97 s | 1.05× / 0.97× |
| `cornell_spheres`, 60×45 | 6.41 / 6.61 s | 6.55 / 6.76 s | 0.98× / 0.98× |
| `torture_test`, 64×48 | 90.2 / 93.1 s | 89.6 / 93.4 s | 1.01× / 1.00× |

Only Benchy's gain is clear of the noise, which `cornell_path`, with no mesh in it, shows to be a few
percent. Every image is the same byte for byte.

## Triangle hits, pictures and the closest hit on the CPU (1.1.7)

A preloaded library that counts calls into the math library, and who makes them, showed three places
paying for answers they could have more cheaply:

- **A triangle's hit test** summed the angles its corners make at the point: three square roots and
  three arc cosines for each hit. Points plainly outside have been turned away first since
  2026-alpha-0.34; points plainly inside (more than 1% of the longest edge from every edge) are now
  kept the same way, and only those near an edge sum the angles. On 8 million random triangles of all
  sizes, slivers among them, none is judged differently; `format_test` checks 200,000.
- **A picture's lookup** blends four pixels of three bytes, and decoded each from sRGB with a power.
  There are 256 answers, kept in a table (the GPU keeps the formula).
- **The scene's closest-hit search** asked `std::nextafter` for the next distance up for every object
  it tried: 33 million calls on an 80×60 torture test. It is worked out once for each nearer hit, by
  adding one to the number's bits.

User CPU time with four threads, the two builds taking turns (15 runs each of the first two, 4 of the
others):

| Render | 1.1.6, best / median | 1.1.7, best / median | Speed-up |
|---|---:|---:|---:|
| `chess_dof_test`, 160×120 | 4.97 / 5.22 s | 4.57 / 4.84 s | 1.09× / 1.08× |
| `benchy_test`, 240×180 | 1.05 / 1.16 s | 1.05 / 1.11 s | 1.00× / 1.04× |
| `cornell_spheres`, 60×45 | 6.67 / 7.51 s | 6.41 / 6.61 s | 1.04× / 1.14× |
| `torture_test`, 64×48 | 89.9 / 92.0 s | 90.2 / 93.1 s | 1.00× / 0.99× |

Every image is the same byte for byte.

## Noise, photon lookups and tube lights on the CPU (1.1.6)

A preloaded sampling profiler (a timer signal every 2 ms of CPU time) found the torture test's
time spread thin, with three places that could do the same arithmetic with less work:

- **Perlin noise** called the library's `floor` three times and chose each corner's gradient by
  branches that guess wrong half the time. `RayShared::Noise<double>` now floors by converting to an
  integer and back, and takes the gradients from a table: 169 ns a call became 64. `format_test` holds
  it to the plain formula bit for bit. The GPU keeps the plain formula.
- **A caustic lookup** searched all 27 cells round the point in the photon map's hash table. A cell
  whose nearest corner is past the radius, or that lies wholly in front of the surface or behind
  it, is no longer looked up.
- **Picking a point on a round tube light** (`CSweep::AimAt`) worked out each piece's share of the
  light, then worked them out again to find the piece. The shares are kept, and each point's distance
  serves the pieces on both sides of it.

User CPU time, best of 2 (torture) or 6, the two builds taking turns, on a busy machine:

| Render | 1.1.5 | 1.1.6 | Speed-up |
|---|---:|---:|---:|
| `torture_test`, 160×120 | 181.0 s | 171.5 s | 1.06× |
| `solid_textures_test`, 320×240 | 0.41 s | 0.37 s | 1.12× |
| `cornell_caustic`, 80×60 | 13.2 s | 12.4 s | 1.07× (1.00× by the median) |

Every image is the same byte for byte. Tried in the same step and not kept: the polynomial root finder
compiled once for each degree (no clear difference on lathes and blobs), and a build guided by a
profile (4% faster on the torture test, but slower on `benchy_test`).

## Almost no allocations while tracing (1.1.5)

A preloaded library that counts `malloc` calls, and records the callers of one in a thousand,
found the tracer allocating for nearly every ray it shaded: three times for the triangle that
stands in for a mesh's face (its list of materials, copied from the mesh's), and again for the
working lists of blobs, csgs, light picking, gathered bounce light and lenses, `std::stable_sort`'s
own buffer among them. The stand-in now wears the mesh's own list, and each thread keeps its working
lists for the next ray (`TScratch`; a ray traced while shading another gets lists of its own).

| Render | Allocations before | After |
|---|---:|---:|
| `torture_test`, 80×60 | 31.7 million | 0.64 million |
| `cornell_spheres`, 80×60 | 22.5 million | 14 thousand |
| `chess_dof_test`, 160×120 | 6.2 million | 0.84 million |

Most of what is left is reading the scene. User CPU time with four threads, best of 5 with the two
builds taking turns, on a busy machine:

| Render | 1.1.4 | 1.1.5 | Speed-up |
|---|---:|---:|---:|
| `torture_test`, 64×48 | 96.7 s | 90.9 s | 1.06× |
| `cornell_spheres`, 60×45 | 12.8 s | 11.9 s | 1.08× |
| `benchy_test`, 240×180 | 1.81 s | 1.78 s | 1.02× |
| `chess_dof_test`, 160×120 | 8.08 s | 8.05 s | 1.00× |

## Compiling the GPU's program ahead, and on more threads (1.1.4)

OptiX can hand a compile out as tasks (`optixModuleCreateWithTasks`). The first, which reads and
prepares the program, has to run alone; it then gives ten more that can run side by side, and Ray
runs them on up to ten threads. On pico-dev, busy with other work, with an empty cache:

| Scene | One thread | Threads | First task | Longest of the rest |
|---|---:|---:|---:|---:|
| `cornell_path` | 47 s | 27 s | 18 s | 9 s |
| `torture_test` | about 540 s (its tasks added up) | 374 s | 20 s | 354 s |

The torture test's longest task is one function with nearly everything in it, which only splitting
the program could shorten.

`raythrower cornell_path.ray --warm-up` took 29 seconds with an empty cache, and the render after it
had its program in 0.1 second. A camera that holds still for four frames and then moves rendered
all seven frames tried with one program, where the fifth used to wait 27 seconds for another.

## The photons' places packed together (1.1.3)

A lookup in the photon map reads every photon in the cells round a point to find those near enough
to count, and only then the way and power of those few. In `caustics_test` a photon's cell holds
9,466 photons on average (weighted by photon), and in `cornell_caustic` 1,505. All three parts sat
together, 48 bytes a photon, so most of what the GPU fetched it never used. The places are now in
an array of their own, 16 bytes each.

`RAY_GPU_TIMES`, seconds on the GPU, best of 2, pico-dev's laptop RTX 3050 (hot and on a busy
machine, so about twice the times it shows when cool; the two builds took turns):

| Case | 1.1.2 | 1.1.3 | Speed-up |
|---|---:|---:|---:|
| `torture_test`, 160×120 | 127.81 s | 123.41 s | 1.04× |
| `cornell_caustic`, 320×240 | 37.59 s | 35.69 s | 1.05× |
| `cornell_spheres`, 320×240 | 36.74 s | 34.87 s | 1.05× |
| `naujok_box`, 320×240 | 93.41 s | 89.74 s | 1.04× |
| `picks_test`, 320×240 | 10.36 s | 10.62 s | 0.98× |
| `caustics_test`, 640×480 | 4.97 s | 5.02 s | 0.99× |

The last two swing by more than that from run to run. Every image is the same byte for byte.

**Dropped: finer cells.** Cells half the lookup's radius across, looked through five by five by five
rather than three by three by three, pass over more of the photons that are too far. The torture
test, whose photons are spread thin, gained 5%; `cornell_caustic`, `cornell_spheres` and
`naujok_box`, whose lookups then visit more cells, lost 8 to 22% against the packing alone.

## Pixels in blocks, and bigger launches (1.1.2)

A map of the GPU's clock pixel by pixel showed how uneven the work is: in the torture test the
slowest pixel takes 7 times the average. The GPU runs 32 threads in step, so a group takes as long
as its slowest, and at the end of each launch it idles until the last pixels are done. Two changes:

- **Pixels in blocks of 8 by 4**, not runs of 32 along a row, so a group's rays go much the same way.
- **Launches that grow.** They start at 32,768 pixels, as before, and double up to 131,072 while a
  full one takes under a quarter of a second, halving again when one takes over a second. A launch
  that runs long can freeze the desktop, so slow scenes keep the small ones.

`tools/gpu_bench.py`, seconds on the GPU, best of 2, pico-dev's laptop RTX 3050:

| Case | 1.1.1 | 1.1.2 | Speed-up |
|---|---:|---:|---:|
| `cornell_path`, 512×512, adaptive | 24.39 s | 24.11 s | 1.01× |
| `chess_dof_test`, path, 640×480 | 4.73 s | 4.32 s | 1.10× |
| `gpu_gltf_test`, 640×480 | 1.62 s | 1.30 s | 1.25× |
| `benchy_test`, path, 640×480 | 0.32 s | 0.30 s | 1.07× |
| `tranquility_test`, path, 640×480 | 2.31 s | 1.91 s | 1.21× |
| `gpu_torus_test`, 640×480 | 0.90 s | 0.78 s | 1.16× |
| `gpu_csg_test`, 640×480 | 1.07 s | 1.03 s | 1.04× |
| `gpu_shapes_test`, 640×480 | 0.33 s | 0.29 s | 1.14× |
| `gpu_beams_test`, 320×240 | 2.81 s | 2.76 s | 1.02× |
| `glow_test`, 320×240 | 3.90 s | 3.89 s | 1.00× |
| `lens_test`, 640×480 | 1.59 s | 1.39 s | 1.15× |
| `spectral_lens_test`, path | 0.68 s | 0.68 s | 1.00× |
| `cutout_path`, path, 640×480 | 0.07 s | 0.07 s | 1.00× |
| `torture_test`, 160×120 | 60.97 s | 61.00 s | 1.00× |

All 14 images are the same byte for byte. The blocks are off for scenes with photon mapped caustics,
which they slow: `cornell_caustic` ran at 0.82× with them and the torture test at 0.91×, while the
14 other scenes tried with Ray's own integrator ran at 1.00× to 1.21×. (Why the photon lookup
does worse isn't known.)

What the torture test spends its 64 s on, by taking things out one at a time (the whole program
compiled in, 160×120): gathered bounce light 24 s, photon mapped caustics 17 s, the lights and
their shadows 15 s, the neon and the glowing objects 8 s, and every torus, csg, lathe, blob, patch
and other shape in a frame of its own together 5 s. So faster shape tests could save at most 8% of it.

## The GPU's program compiled for the scene (1.1.1)

The path tracer's program had grown to carry every shape, material, light and texture Ray has, all
inlined into two OptiX programs, so a Cornell box paid for lathes, B-spline patches, glTF and haze it
doesn't have (most likely in registers and stack kept around every ray, and in the size of the code
the GPU's threads fetch). Now the backend passes OptiX the kinds the scene has (a mask each for shapes, local
shapes, materials, lights and textures) and the features it leaves off as bound values of the
launch parameters, constants its compiler folds, so the code behind them is dropped. A feature the
scene does use is still read as the program runs, so changing its settings doesn't compile again.

`tools/gpu_bench.py`, seconds on the GPU, best of 2, the two builds' renders taken in turn, on pico-dev's
laptop RTX 3050:

| Case | 1.1.0 | 1.1.1 | Speed-up | First compile |
|---|---:|---:|---:|---:|
| `cornell_path`, 512×512, adaptive | 47.24 s | 24.49 s | 1.93× | 20 s |
| `chess_dof_test`, path, 640×480 | 8.48 s | 4.71 s | 1.80× | 21 s |
| `gpu_gltf_test`, 640×480 | 2.53 s | 1.62 s | 1.56× | 23 s |
| `benchy_test`, path, 640×480 | 0.67 s | 0.32 s | 2.07× | 18 s |
| `tranquility_test`, path, 640×480 | 3.60 s | 2.32 s | 1.56× | 20 s |
| `gpu_torus_test`, 640×480 | 1.02 s | 0.90 s | 1.14× | 19 s |
| `gpu_csg_test`, 640×480 | 2.20 s | 1.07 s | 2.06× | 21 s |
| `gpu_shapes_test`, 640×480 | 0.79 s | 0.33 s | 2.38× | 18 s |
| `gpu_beams_test`, 320×240 | 3.42 s | 2.80 s | 1.22× | 29 s |
| `glow_test`, 320×240 | 4.16 s | 3.90 s | 1.07× | 29 s |
| `lens_test`, 640×480 | 2.72 s | 1.60 s | 1.70× | 20 s |
| `spectral_lens_test`, path | 0.97 s | 0.69 s | 1.41× | 18 s |
| `cutout_path`, path, 640×480 | 0.16 s | 0.07 s | 2.37× | 18 s |
| `torture_test`, 160×120 | 61.75 s | 61.11 s | 1.01× | 238 s |

The whole program took 11 minutes to compile (with 1.1.0's code, on one busy core); the first compile
is now 18 to 29 seconds, and about 4 minutes for the torture test. Thirteen of the 14 images are the
same byte for byte; `gpu_gltf_test` differs in 14 pixels by at most 6 levels of 255. The torture
test has nearly every kind there is, so there is next to nothing to leave out: its gain
has to come from the shapes' own tests.

## Where the GPU's time goes (1.1.0)

The first step of the 1.1 to 1.5 speed push measures before changing anything. With
`RAY_GPU_TIMES` set in the environment the CUDA backend says, at the end of a render, how long its
launches ran by the GPU's own clock (CUDA events either side of each `optixLaunch`), how long its
tiles took, and how long the host spent on a real lens's rays. `tools/gpu_bench.py` renders 14
scenes with one or more programs in turn and tabulates the best of each. pico-dev's laptop RTX 3050,
best of 2:

| Case | On the GPU | Its tiles | Launches | GPU busy |
|---|---:|---:|---:|---:|
| `cornell_path`, 512×512, adaptive | 47.24 s | 47.25 s | 22 | 100.0% |
| `chess_dof_test`, path, 640×480 | 8.49 s | 8.50 s | 23 | 99.9% |
| `gpu_gltf_test`, 640×480 | 2.53 s | 2.54 s | 23 | 99.5% |
| `benchy_test`, path, 640×480 | 0.67 s | 0.68 s | 23 | 98.4% |
| `tranquility_test`, path, 640×480 | 3.60 s | 3.62 s | 23 | 99.6% |
| `gpu_torus_test`, 640×480 | 1.02 s | 1.04 s | 23 | 98.6% |
| `gpu_csg_test`, 640×480 | 2.20 s | 2.22 s | 23 | 99.4% |
| `gpu_shapes_test`, 640×480 | 0.79 s | 0.81 s | 23 | 98.3% |
| `gpu_beams_test`, 320×240 | 3.42 s | 3.43 s | 17 | 99.8% |
| `glow_test`, 320×240 | 4.16 s | 4.17 s | 17 | 99.8% |
| `lens_test`, 640×480 | 2.72 s | 2.73 s | 23 | 99.6% |
| `spectral_lens_test`, path | 0.98 s | 1.10 s | 16 | 88.9% |
| `cutout_path`, path, 640×480 | 0.16 s | 0.17 s | 23 | 93.0% |
| `torture_test`, 160×120 | 61.75 s | 62.00 s | 14 | 99.6% |

- **Waiting between launches costs almost nothing.** The research that planned 1.1 guessed 10 to
  30% from overlapping the host's work with the GPU's. The GPU is already busy for 99% or more of
  the time its tiles take on the scenes that take any time; only `spectral_lens_test`, whose
  four-wavelength lens rays are made on the host, leaves it idle for a tenth. So the gains have to
  come from the program itself.
- **Turning any-hit programs off for plain triangles: measured, dropped.** The plan's next step
  gave triangles without cut-outs `OPTIX_GEOMETRY_FLAG_DISABLE_ANYHIT`, so the RT cores walk the
  tree on their own, and traced a ray again with the any-hit programs on when what it met was a
  triangle it passes over (the one it leaves, or a one-sided face from behind). The images were
  the same byte for byte, and 13 of the 14 scenes were slower: chess 0.59× as fast, the Benchy
  0.62×, glTF 0.67×, the torture test 0.94×, the Cornell box 0.93×; `glow_test` was level. Too many
  rays need the second trace.

## The torture test on the GPU with Ray's own integrator (2026-alpha-0.39.5)

The full-size torture test, as `CLAUDE.md` renders it (1024×768, `--aa
adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`), Ray's own integrator, on
pico-dev with nothing else running (load under 1 at the start of each), one after another:

| Render | Time to trace | Wall | CPU seconds | Against the CPU |
|---|---:|---:|---:|---:|
| `--device cuda` (laptop RTX 3050) | 1,898.7 s | 1,899.5 s | 595 | 0.35× |
| `--device cpu` (16 threads) | 658.4 s | 658.6 s | 9,964 | 1 |
| `--device hybrid` (the GPU and 15 threads) | 584.6 s | 585.5 s | 8,576 | 1.13× |

0.37's CPU render took 24 minutes (19,768 CPU seconds); the GPU's path-traced render 46 minutes
(0.38.4.25). The CPU's image is byte for byte `docs/images/torture_test.png`; the GPU's matches it
at 56.6 dB, the hybrid's at 61.7 dB. In the hybrid render the GPU took 31 of its big tiles, the
threads 3,827 small ones. The GPU's CPU seconds are the lens's rays, made on the host each round
of the adaptive sampler.

The torture test at 160×120 with the scene's own 5×5 stratified sampler: the CPU 11.5 s, the GPU
66.6 s (the first GPU render after a build also compiles its program).

## The torture test on a desktop RTX 3090 (1.0.0-rc1)

A one-time run on Eratosthenes (AMD Ryzen 9 5950X, 16 cores / 32 threads, desktop RTX 3090 with
24 GB) on 2026-12-20: the same full-size render as above (1024×768, the adaptive sampler, Ray's own
integrator), `--device hybrid` with 32 tasks (the GPU and 31 threads), then `--device cpu` with 32 threads. The binary was 1.0.0-rc1
built with CUDA on pico-dev (Eratosthenes has no CUDA toolkit) and copied over; the OptiX program
was compiled by a small render first. Load was about 3 at the start.

| Render | Time to trace | Wall | CPU seconds | Against pico-dev's hybrid |
|---|---:|---:|---:|---:|
| pico-dev, `--device cuda` (laptop RTX 3050) | 1,898.7 s | 1,899.5 s | 595 | 0.31× |
| pico-dev, `--device cpu` (16 threads) | 658.4 s | 658.6 s | 9,964 | 0.89× |
| pico-dev, `--device hybrid` (the GPU and 15 threads) | 584.6 s | 585.5 s | 8,576 | 1 |
| Eratosthenes, `--device cpu` (32 threads) | 300.8 s | 301.1 s | 8,275 | 1.94× |
| Eratosthenes, `--device hybrid` (RTX 3090 and 31 threads) | 264.4 s | 265.5 s | 6,314 | 2.2× |

The CPU render (run right after, load about 3 at its start) is byte for byte
`docs/images/torture_test.png`; on Eratosthenes the 3090 makes the render 1.13× faster than its
32 threads alone, the same gain the laptop GPU gives pico-dev. The hybrid image matches the
reference at 61.7 dB, as pico-dev's hybrid does. The
3090 took 21 of its big tiles (1.9 M rays/s), the 31 threads 7,221 small ones (7.3 M rays/s
together), so most of the gain is the twice-as-many cores; the GPU still waits on the patch
surfaces' tiles, which go to the threads. The card is shared with other work there: a language
model server holding 21.6 GB of it left under 0.5 GB, and every GPU tile failed ("unspecified
launch failure") until it was stopped for the render.

## Ray's own integrator on the GPU (2026-alpha-0.39.1)

`raythrower --device cpu|cuda|hybrid` on the scenes as they are (Ray's own integrator, each
scene's own sampler), 640×480, time to trace, pico-dev in its performance profile, with other
work on the machine (load 10 to 20), so the times are rough:

| Scene | 16 CPU threads | GPU | GPU and CPU |
|---|---:|---:|---:|
| `teapot` | 0.07 s | 0.23 s | 0.24 s |
| `benchy_test` | 0.70 s | 0.40 s | 0.46 s |
| `csg_test` | 0.85 s | 0.89 s | 0.61 s |
| `gpu_materials_test` | 1.45 s | 1.71 s | 0.96 s |
| `gltf_materials_test` | 1.44 s | 0.87 s | 0.70 s |
| `lens_test` | 5.77 s | 2.74 s | 2.21 s |
| `prism_test` | 1.99 s | 1.74 s | 1.23 s |
| `shapes_test` | 0.47 s | 0.40 s | 0.40 s |
| `subsurface_test` | 2.16 s | 3.02 s | 1.44 s |
| `glow_test` | 38.12 s | 11.02 s | 10.05 s |
| `tranquility_test` | 3.71 s | 2.09 s | 1.83 s |
| `patches_test` | 0.18 s | 0.50 s | 0.35 s |
| The Unreal level test, a frame (320×240, 16 rays a pixel) | 1.19 s | 1.15 s | 0.66 s |

The GPU wins where many rays are cast a pixel (the glow test's glowing objects, 3.5 times; the
lens test, 2.1 times; the Benchy and the glTF materials) and loses on scenes the threads finish in
a fraction of a second, where launching the GPU costs more than the work. The GPU beside the
threads is the fastest on all but the smallest.

## Gathered bounce light on the GPU (2026-alpha-0.39.2)

`raythrower --device cpu|cuda|hybrid` on the scenes that gather bounce light, as they are,
time to trace, pico-dev in its performance profile with other work on the machine (load 10 to
18), so the times are rough:

| Scene | Size | 16 CPU threads | GPU | GPU and CPU |
|---|---|---:|---:|---:|
| `cornell_box` (two bounces, 16 rays an object) | 640×480 | 104.0 s | 64.0 s | 43.5 s |
| `classic_revit_house` | 640×360 | 12.8 s | 7.1 s | 5.4 s |
| `as11_40_5903_test` | 640×480 | 6.7 s | 4.6 s | 3.1 s |
| `bounce_test` | 640×480 | 6.6 s | 11.3 s | 4.4 s |
| `bounce_hemisphere_test` | 640×480 | 14.7 s | 18.1 s | 8.5 s |
| `classic_test` | 640×480 | 14.9 s | 23.5 s | 9.5 s |
| `studies/bounce_cluttered` | 640×480 | 4.6 s | 5.9 s | 2.8 s |

The GPU is 1.6 to 1.8 times the threads where many gather rays go a pixel through simple
geometry (the Cornell box, the house) and slower where they are few or the scene is meshes and
patches the threads handle well; each gathering point's rays go one after another on the GPU's
stack, so a pixel's work is long and uneven. The GPU beside the threads is the fastest on all of
them, 1.7 to 2.4 times the threads. Making the gather itself faster (rays of a point in parallel,
sorting gathers) is left for the speed releases after 1.0.

## Photon mapped caustics on the GPU (2026-alpha-0.39.3)

`raythrower --device cpu|cuda|hybrid` on the scenes that map caustics with photons, as they are,
640×480, time to trace (the photons are shot on the CPU in every case), pico-dev in its
performance profile with other work on the machine (load 4 to 13), so the times are rough:

| Scene | 16 CPU threads | GPU | GPU and CPU |
|---|---:|---:|---:|
| `cornell_spheres` | 91.2 s | 72.0 s | 44.9 s |
| `cornell_caustic` | 76.6 s | 68.9 s | 47.8 s |
| `naujok_box` | 214.4 s | 164.0 s | 104.7 s |
| `caustics_test` | 1.09 s | 3.59 s | 0.71 s |
| `underwater_test` | 0.24 s | 0.38 s | 0.39 s |

Looking the photons up was first about 30 times slower a lookup on the GPU than on the threads:
the cells' table spread its keys with a multiply that left a cell's neighbours along x in the
same slot, so they piled up; a mixed hash (splitmix64's finish) and passing over the cells no
photon in could count from (beyond the radius, or off the surface's slab) took the caustics' cost
at 160×120 from 7 s to 5 s, the same images. What is left is the photon loop in the dense cells
under the glass, uneven from one pixel to the next; gathering photons a warp at a time, or caching
irradiance, is for the speed releases after 1.0.

## A single-precision CPU build (2026-alpha-0.38.6, dropped)

The whole CPU tracer compiled with `FLT` as `float` (`-DRAY_FLOAT`, `fabsf` and the like; the
shared code's double-only calls, the haze and sweep guides and the lens lanes bridged to double),
against the usual double build, path traced at 640×480 with 64 rays a pixel, pico-dev in its
performance profile, two runs each (the faster shown):

| Scene | double | float | float's image against double's |
|---|---:|---:|---:|
| `cornell_path` | 56.3 s | 55.2 s | 21.4 dB |
| `gpu_materials_test` | 11.9 s | 12.0 s | 35.9 dB |
| `csg_test` | 13.1 s | 96.5 s | 19.6 dB |
| `patches_test` | 7.2 s | 8.1 s | 29.8 dB |
| `tranquility_test` | 29.0 s | 35.2 s | 50.3 dB |
| `benchy_test` | 11.1 s | 10.7 s | 20.7 dB |

No faster, and wrong where geometry is fine (the csg's shells and bevels, the Benchy's mesh): on
x86-64 a scalar float costs what a double does, conversions are added where double-only code is
met, and the tracer's epsilons are double's. Kept out, as the roadmap said it would be unless it
measured faster; the GPU stays the single-precision path.

## CPU against GPU (2026-alpha-0.38.5.4)

`raythrower --device cpu|cuda|hybrid`, path traced (`--integrator path` where the scene isn't),
time to trace, on pico-dev (i7-11800H, 16 threads; a laptop RTX 3050); the Unreal row is a Movie
Render Queue frame through RayCore.

**At full power** (the performance profile, measured the same day after the first table; the
torture test's row with the machine otherwise idle):

| Scene | Size, rays a pixel | 16 CPU threads | GPU | GPU and CPU |
|---|---|---:|---:|---:|
| `cornell_path` | 640×480, 64 | 49.9 s | 24.9 s | 18.8 s |
| `teapot` | 640×480, 64 | 5.1 s | 2.4 s | 1.9 s |
| `gpu_materials_test` | 640×480, 64 | 12.5 s | 13.3 s | 6.7 s |
| `gltf_materials_test` | 640×480, 64 | 14.6 s | 16.8 s | 11.8 s |
| `lens_test` | 640×480, 64 | 203.0 s | 235.1 s | 150.1 s |
| `haze_test` | 640×480, 16 | 1.6 s | 1.6 s | 1.1 s |
| `csg_test` | 640×480, 64 | 17.1 s | 21.1 s | 10.7 s |
| `patches_test` | 640×480, 64 | 7.9 s | 7.2 s | 4.2 s |
| `benchy_test` | 640×480, 64 | 13.8 s | 5.8 s | 4.6 s |
| `tranquility_test` | 640×480, 16 | 9.6 s | 6.8 s | 5.0 s |
| `torture_test` | 320×240, adaptive 16 to 100 | 100.8 s | 323.6 s | 99.3 s |
| The Unreal level test, a frame | 320×240, 16 | 2.1 s | 2.0 s | 1.2 s |

At full power the threads gain far more than the GPU (the Cornell box 1.7 times faster, the GPU
1.1 times), so the GPU alone beats the threads only on simple scenes (twice as fast on the
Cornell box, the teapot and the Benchy), and loses on the lens, materials and csg tests and
three to one on the torture test. The GPU beside the threads is still the fastest everywhere,
1.2 to 3.0 times the threads, but no faster on the torture test, whose patch tiles the threads
trace anyway.

**In the power-saving profile** (the GPU held to 30 W, the CPU slowed too):

| Scene | Size, rays a pixel | 16 CPU threads | GPU | GPU and CPU |
|---|---|---:|---:|---:|
| `cornell_path` | 640×480, 64 | 83.8 s | 27.0 s | 22.1 s |
| `teapot` | 640×480, 64 | 7.2 s | 3.0 s | 2.5 s |
| `gpu_materials_test` | 640×480, 64 | 17.7 s | 13.5 s | 8.0 s |
| `gltf_materials_test` | 640×480, 64 | 20.6 s | 18.2 s | 10.5 s |
| `lens_test` | 640×480, 64 | 260.6 s | 238.7 s | 123.7 s |
| `haze_test` | 640×480, 16 | 1.9 s | 2.0 s | 1.4 s |
| `csg_test` | 640×480, 64 | 22.4 s | 22.3 s | 13.1 s |
| `patches_test` | 640×480, 64 | 9.2 s | 8.0 s | 4.9 s |
| `benchy_test` | 640×480, 64 | 16.9 s | 6.0 s | 4.9 s |
| `tranquility_test` | 640×480, 16 | 12.6 s | 9.0 s | 6.0 s |
| `torture_test` | 320×240, adaptive 16 to 100 | 166.5 s | 333.3 s | 131.0 s |
| The Unreal level test, a frame | 320×240, 16 | 2.7 s | 2.0 s | 1.2 s |

## The editor's progressive render on the GPU (2026-alpha-0.38.5.3)

`cornell_path` at 640×480, traced progressively (five passes, as ray-editor's *Render View*
does; `raythrower --progressive` takes the same path). At full power: 4.1 s on 16 threads, 2.4 s
on the GPU, 2.0 s on both. In the power-saver profile:

| Device | Time to trace |
|---|---:|
| 16 CPU threads | 6.2 s |
| GPU (`--device cuda`) | 2.8 s |
| GPU and 15 threads (`--device hybrid`) | 2.5 s |

## The GPU beside the CPU's threads (2026-alpha-0.38.5.1)

`--device hybrid` makes one of the 16 tasks a GPU task. Measured with the torture test at 320×240
(`--integrator path`, the adaptive sampler at 16 to 100 rays), pico-dev in its power-saver profile
(the GPU capped at 30 W; the CPU slower too), so only these runs compare with one another:

| Render | Time to trace | GPU rays/s | threads' rays/s |
|---|---:|---:|---:|
| 16 CPU threads | 166 s | | 1.75 M |
| hybrid, GPU tiles of 64 | 138 s | 0.73 M | 1.58 M |
| hybrid, GPU tiles of 128, no patch probe | 158 s | 0.96 M | 1.76 M |
| hybrid, GPU tiles of 128 | 130 s | 0.70 M | 1.64 M |

Without the probe the GPU's three tiles took in the teapot, where it is slowest, and the threads
did most of the image; with it the threads take the teapot's tiles first and the GPU did eight
plain tiles.
At 0.7 M rays a second the GPU did about what six threads do, so the mix's best is about 125 s.

## The torture test on the GPU (2026-alpha-0.38.4.25)

Measured on pico-dev (16 threads; the laptop RTX 3050), with the path tracer, wall times.

**Finding the cost.** Rendering each of the torture test's 37 objects alone, then the scene built
up an object at a time (at 80×60, the GPU against the CPU), showed one jump: the Utah teapot (a
`bezier` patch surface) took the GPU from 7.6 s to 40.3 s and the CPU from 5.2 s to 6.8 s. The
same teapot as 36,864 triangles took the GPU 10.3 s. Each suspect was then tried alone (each try
costs the GPU's 8 to 9 minute first-start compile):

| Change at 80×60 (scene up to the teapot) | GPU |
|---|---:|
| as it was | 40.3 s |
| hit test in float only (no double steps) | 36.3 s |
| each patch piece a box of its own in the hardware's tree | 40.0 s |
| rays leaving the teapot not testing it again (wrong image) | 32.9 s |
| no normal search (wrong image) | 33.5 s |
| bicubic math in registers | 31.1 s |
| plus texture filtering's surface-coordinate widths only when asked | 19.6 s |

The ray counts matched the CPU's within 5%, so the GPU did as much work, only slower. Texture
filtering found the footprint's widths in the patch's coordinates by a search of its pieces at the
hit and four points around it, off the surface, for every hit, though only checker and image
textures read them; and the patch math kept arrays sized for degree 15, indexed by the degree at
run time, in local memory. Both fixes, the boxes per piece, float steps onto the surface and the
hit's patch carried to the normal took the torture test at 160×120 from 126 s to 67 s on the GPU
(the CPU 29 s), the image unchanged (51.9 dB against the CPU).

**Full size** (1024×768, `--aa adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`,
`--integrator path`): the GPU 2,786 s, the CPU 1,756 s, 225.6 million rays each; 0.37's CPU render
with Ray's own integrator took 24 minutes. Other jobs loaded the machine near the end of both runs.
What keeps the GPU behind is the list for 1.1: double math in the analytic shapes' tests, a 3 KB
stack of pending rays in each thread, one thread for a pixel's samples, and a sync after each
launch.

## The GPU program's size (2026-alpha-0.38.4)

With 0.38.4's shapes the path tracer's PTX had grown to 4.3 MB, every caller of a material's color
carrying its own copy of the texture lookup (noise, marble, wood, cells, checker, image), and the
driver took 4.5 minutes to compile it on a new build's first run (OptiX caches it afterwards).
Kept out of line (`__noinline__`), the lookup leaves 0.96 MB, compiled in 14 seconds. Keeping the
direct light and the path's bounce out of line too (0.85 MB, 9 seconds) made `cornell_path` at
512×512, 64 samples a pixel, 15% slower (13.0 s against 11.3), so only the texture lookup is.

## Textures, highlights and environments on the GPU (2026-alpha-0.38.3)

`scenes/gpu_materials_test.ray` (procedural, checker textures, highlights, metals, three lights) at
720×480, 64 samples a pixel, wall seconds: the CPU on 16 threads 18.6, pico-dev's RTX 3050 6.4
(about three times as fast; `cornell_path`, with plain materials, was nine times). Each texture
lookup and highlight runs per shadow ray on the GPU as on the CPU (not profiled yet).

## The path tracer on the GPU (2026-alpha-0.38.2)

`raythrower --device cuda` on pico-dev's RTX 3050 Laptop (4 GB, 2048 CUDA cores, OptiX 9.0 on
driver 580) against the CPU on 16 threads (i7-11800H, AVX2), `cornell_path` with the stratified
sampler (wall seconds; the GPU's first run after a build adds about 8 s compiling its program):

| size, samples a pixel | CPU | GPU | rays (GPU) |
|------|----:|----:|----:|
| 128×128, 4 | 0.45 | 0.57 | 2.3 million |
| 512×512, 64 | 97.5 | 11.0 | 585 million |

Small images are mostly setup (the scene's trees and pipeline, about half a second). The GPU
traces in float with one thread a pixel; each thread's stack of rays to trace lives in its local
memory. Glowing objects' shadow rays are 82% of the rays in this scene, as on the CPU.

## Mesh trees without divisions, and triangles by reference (2026-alpha-0.37.3)

Sampled on one thread with gdb (`perf` isn't allowed here), the Benchy at 1024×768 spent 33% of its
time in `CMesh::Occludes` itself (the tree walk for shadow rays, its box tests inlined), 12% in
`CTriangle::HitFace` and 11% in `CMesh::Intersect`. Testing the face that blocked a thread's last
shadow ray first gave nothing measurable (most of the Benchy's shadow rays aren't blocked). Two
changes did:

- The box tests multiply by `1 / direction`, worked out once a ray, instead of dividing at each
  node. Products and quotients differ in their last bit, which moves a box's ends by about 1e-16 of
  the distance; every box is the mesh's margin (1e-6 of its size) larger than its faces, so no hit
  face is left out and every image is the same. Benchy 46.8 to 44.7 CPU s.
- `HitFace` takes its corners and normal by reference: by value, each call copied four vectors
  through memory. 44.7 to 42.8.

Chess and AS11 gained 1%; the torture test is mostly procedural textures (noise, cells,
turbulence: a third of its time), left as they are.

## The camera's rays through a lens, and what didn't pay (2026-alpha-0.37.2)

0.37.1's lanes sped up the lens tables, but a full render's camera rays still went through the
lens one at a time. A ray is first aimed at a point of its ring's exit pupil; about 38% of those
first tries through the anamorphic are blocked, and each further try was a whole scalar trace. Now
a pixel's samples have their first tries traced together (`CCamera::PrepareLensRays`, from the
stratified sampler), and a blocked ray's next tries go a lane each, the first that gets through
taken as in order. At 1280×960 (CPU seconds, 16 threads, the machine shared at load 14 to 17):

| scene | off | avx2 | avx512 |
|-------|----:|-----:|-------:|
| anamorphic | 910.7 | 649.9 | 717.9 |
| Kollmorgen | 471.9 | 459.7 | 572.9 |
| Apollo lenses | 228.0 | 229.5 | 265.5 |

The pixel batches alone gave 3 to 10% (the anamorphic 673.8 to 649.5 CPU s with AVX2); the
retries gave the rest. AVX-512 was slower than AVX2 in every whole render: the CPU lowers its
clock for 512-bit work, which slows everything around the kernels. The default is now AVX2.

Tried and not kept, both byte-identical (`tools/bench.py`, Benchy, 16 threads, CPU s):

- **Wide trees** (the experiment branches are deleted): each mesh's binary tree collapsed four or eight to a node, a node's children
  tested in one kernel call, pushed nearest first. 46.0 with the binary tree, 48.6 with 4-wide AVX2
  nodes, 53.7 with 8-wide AVX-512 nodes, and 58.7 with 4-wide nodes tested one box at a time. The
  binary tree already tests both children at once in SSE2 (0.34) and prunes by the nearer child.
- **Triangle blocks**: a leaf's triangles gathered into a block and turned away (plane, distance,
  the 0.34 edge test) in lanes, the rest tested by `HitFace`. 46.4 scalar, 51.5 SSE2, 54.8 AVX2,
  59.9 AVX-512: gathering the corners costs more than the lanes save, and most faces are turned
  away cheaply by the plane test already.

With one ray at a time and every answer held to the scalar code's, lanes across boxes or triangles
cost about what they save; they pay where many rays do the same work, as through a lens.

## Rays through a lens in SIMD lanes (2026-alpha-0.37.1)

The first of the SIMD steps. Sampled with gdb on the 0.37.0 build, the anamorphic test spent most
of its CPU before its first pixel: building the lens's tables (each ring's or cell's exit pupil, and
the share of light that gets through at each ring edge or cell corner) traces about 60 million
rays from the film through every element, and `CLens::Meet` and `CLens::Step` were nearly all of
it. These rays come in large sets aimed from one film point (a 128×128 grid over the rear element,
then a finer one), so they are traced together now: `CLens::TraceMany` hands a set to a lane kernel
(`core/src/simd/LensKernel.inl`) that steps 2 (SSE2), 4 (AVX2) or 8 (AVX-512) rays through each
surface at once. The level is picked at run time from the CPU (`RaySimd::Supported`), and
`raythrower --simd` or `RAY_SIMD` forces one.

Each lane makes exactly the operations `Meet` and `Step` make, in their order, in doubles: the same
products and sums, IEEE square roots and divisions, and ordered comparisons (NaN fails as in C).
The kernels are compiled with contraction into fused multiply-adds off and share no inline code
with the rest of Ray. So every level traces every ray bit for bit as one ray at a time does, and
the images are the same. `format_test` checks it (rays from across the film, along the axis, at
the rear element's edge and with no direction, through spheres and the Kowa's cylinders, in RGB
channels and a single wavelength, at every level the CPU runs), and `tools/bench.py --simd`
compares the images' MD5s across levels. A lens with an aspheric surface, or whose stop the blades
shape, is traced one ray at a time as before.

`tools/bench.py --simd off,sse2,avx2,avx512` on pico-dev (i7-11800H, which runs AVX-512), 16
threads, CPU seconds, each image the same at every level:

| case | off | sse2 | avx2 | avx512 |
|------|----:|-----:|-----:|-------:|
| anamorphic (Speed Panchro behind the Kowa) | 107.0 | 64.9 | 47.1 | 42.9 |
| Apollo lenses (Zeiss prescriptions) | 10.1 | 7.6 | 6.6 | 6.2 |
| Kollmorgen 0.73x on the Planar f/0.7 | 20.8 | 18.1 | 16.9 | 16.5 |
| benchy (pinhole) | 45.8 | 45.6 | 46.0 | 45.7 |
| chessboard (thin lens) | 94.8 | 90.4 | 90.9 | 89.9 |

The camera's own rays still go through the lens one at a time, one for each sample; ray packets
(0.37.4) will trace a pixel's samples through the lens together.

## The core as a shared library (2026-alpha-0.36.1)

`RayCore` is linked from `ray_core`'s own objects, so building it compiles `ray_core` and IASLib
position-independent (`-fPIC`) with hidden symbols, and the programs use those same objects. Hidden
symbols keep calls inside the library direct (no lookup through the symbol table, no semantic
interposition stopping inlining), and nothing reorders arithmetic. `tools/bench.py`, two runs each,
back to back on pico-dev's 16 threads (load about 1 before, 5 after):

| Case | Before, CPU s | After, CPU s | MD5 |
|------|-------------:|------------:|-----|
| torture (240×180, adaptive) | 1,317.1 | 1,328.8 | `0c86dbf5…` both |
| benchy | 6.94 | 7.42 | `9cac2cf9…` both |
| chess (480×360) | 91.60 | 91.31 | `62f9568f…` both |

Every image is byte for byte the same; the differences are within what the load moved them by
(benchy takes under a second of wall time, so its CPU time is mostly starting threads).

## Progressive passes, and the image file's seeks (2026-alpha-0.35.2)

A progressive trace (`CTaskMaster::SetProgressive`) traces each pixel once, as a top-down one does,
but the master paints most pixels several times (a 16×16 block, then finer ones, then its own),
and the tasks trace a coarse pass's pixels one at a time. Measured on pico-dev with `scan_test`
at 800×600, 16 threads, two runs each (wall, then CPU seconds), every progressive image byte for
byte its top-down twin:

| Sampler | Top-down | Progressive |
|---------|---------:|------------:|
| one ray a pixel (`none`) | 0.27 s, 2.3 s | 0.6–1.0 s, 3.3–4.4 s |
| stratified 3×3 | 1.5 s, 21.5 s | 2.0 s, 24.1 s |
| corners | 0.4–0.5 s, 5.0–5.6 s | 1.1 s, 11.5 s |

The corner sampler costs most: a pixel traced alone casts all four of its corner rays, where a
tile shares each corner with its neighbors. The full-size torture test (1024×768, adaptive
sampler) took 19,551 CPU seconds progressive, against 0.34.1's 19,813 top-down.

The first progressive version took 5.9 s wall on the corner sampler, the master the bottleneck:
`CImageFile::PutRGB` sought to every pixel before writing it, and a seek flushes the file's
buffer, so every pixel was a write of its own, and painting blocks made millions of them. A
pixel that follows the last one written now skips the seek, so a tile goes out a row at a time,
and a progressive trace holds the file's pixels in memory (`CImageFile::HoldInMemory`) and writes
them once at the end. The seek fix helps top-down renders too: `scan_test` at 800×600 with the
corner sampler went from 1.5 s to 0.4–0.5 s wall, one ray a pixel to 0.27 s.

## Two boxes at once, and a cheaper triangle miss (2026-alpha-0.34)

Two changes to the trees and the faces in them, both leaving every image byte for byte the same.

- **SIMD box tests** (`core/include/Simd.h`). The scene's tree and the meshes' trees are binary;
  each node's two children are now tested against the ray together, the left child in one lane of
  a 128-bit register and the right in the other (SSE2 on x86-64, where every 64-bit build has it;
  NEON on 64-bit ARM; plain code elsewhere). Each lane does the one-box test's arithmetic in the same
  order: the same subtraction and division (not a multiplication by a reciprocal, which rounds
  differently), and each choice as the plain test makes it, `MINPD`/`MAXPD` being exactly "a < b ? a
  : b" and "a > b ? a : b" and NEON selecting by its comparisons. The trees used to test a node's box
  when it came off the stack; now the children are tested when their parent is reached and go on
  the stack with their entry distances, and a child whose entry is past the closest hit by the time
  it comes off is skipped, which is exactly what its box test then would decide. The objects and
  faces are tried in the same order.
- **A cheaper miss for mesh faces.** `CTriangle::HitFace` still decides a hit as it did in 1997, by
  summing the angles between the lines to the three corners (three normalizations, three arc
  cosines) and accepting a point within 10⁻⁶ of 2π. Most points the plane test lets through are
  plainly outside the face, so a point more than 1% of the longest edge outside one edge's line (the
  edge's outward normal in the face's plane, all in squared lengths, no square roots) is turned away
  first. From such a point the three corners lie within a cone narrower than 2 atan(100), so the
  angles' sum falls short of 2π by more than 3 × 10⁻⁴, three hundred times the test's own tolerance:
  the angles would have turned it away too. A face with no area is never turned away early.

`tools/bench.py`, 16 threads, CPU seconds, 0.33.4 and 0.34 back to back at load 30 to 45 (the same
MD5 in every row):

| Case | 0.33.4 | box tests only | 0.34 |
|---|---:|---:|---:|
| Benchy | 9.15 | 8.43 | 7.68 (−16%) |
| Chessboard 480×360 | 112.9 | 104.4 | 102.2 (−9%) |
| AS11 256×256 | 49.4 | 47.5 | 43.0 (−13%) |

The full-size torture test, which has few meshes, came out byte for byte as 0.33.3's in 19,784 CPU
seconds against 20,968 (load varied between the two). What's left in the trees: a four-wide tree
(four children a node, tested in two registers or one AVX register) would halve the depth, and the
faces' angle test itself could become a barycentric one, but that would change which rays graze a
face's edge, so it would be a render change.

## Skipping shadow rays a light can't use (2026-alpha-0.23)

A shaded point used to cast a shadow ray at every light, then let the materials find the light
added nothing. Now it asks first, and casts no shadow ray when:

- **no material there takes light from that side.** Each material says, with
  `CMaterial::LitFrom`, whether a light along a direction could add anything through its lit
  `GetColor`, worked out with the same arithmetic (the diffuse, specular and regolith materials
  share a helper with their `GetColor`, so the two can't drift apart). A light behind the side the
  viewer sees adds nothing to diffuse, specular or regolith, and mirrors, metals, glass, glows and
  ambient take no light at all, so a mirror or a glass ball casts no shadow rays;
- **the light is black there** (`CLight::ShadeAt`): outside a spot light's cone, or where a filter
  or tint is black. The haze's shadow rays toward a light skip this case too;
- **for the sky** (an environment with samples), no material there is lit by the sky.

The light is now worked out once a light rather than once a material, which gives the same
numbers. Every image is byte for byte the same: `tools/bench.py`'s six MD5s, `glow_test.ray`, and
every reference render match 0.22.1.

The torture test at 240×180 with the full-size adaptive command, 16 threads, the two builds back to
back on the shared machine (load 11 to 17): 1,667 CPU-seconds and 128 s before, 1,195 CPU-seconds
and 88 s after, 28% less CPU. A third of its rays are gone:

| Kind | 0.22.1 | Now | Change | Share now | Per pixel now |
|------|-------:|----:|-------:|----------:|--------------:|
| camera | 12,563,332 | 12,563,332 | | 6.9% | 291 |
| shadow (point light) | 28,916,986 | 16,734,613 | −42% | 9.2% | 387 |
| shadow (spot light) | 28,916,986 | 4,571,384 | −84% | 2.5% | 106 |
| shadow (sphere and rectangle lights) | 57,833,972 | 31,881,127 | −45% | 17.6% | 738 |
| shadow (sun) | 28,916,986 | 13,088,470 | −55% | 7.2% | 303 |
| shadow (sky) | 28,916,986 | 19,056,350 | −34% | 10.5% | 441 |
| shadow (glowing objects) | 31,290,685 | 31,290,685 | | 17.3% | 724 |
| indirect (bounce) | 34,832,315 | 34,832,315 | | 19.2% | 806 |
| reflection | 12,950,998 | 12,950,998 | | 7.1% | 300 |
| refraction | 4,243,597 | 4,243,597 | | 2.3% | 98 |
| total | 269,382,843 | 181,212,871 | −33% | | 4,195 |

The glowing objects' shadow rays already skipped directions behind the surface, and the bounce
light, reflections and refraction don't involve lights, so those counts stay. `glow_test.ray`
barely changes (its rays go to glowing objects and into the haze); many-light sampling is the step
for that.

## Weighted light sampling (2026-alpha-0.23)

`settings.lightSampling` with `"method": "weighted"` lights each shaded point from `picks` of the
scene's lights and glowing objects, picked by a guess at what each adds there (its unshadowed light
toward its middle times the cosine; a glowing object's glow times its solid angle over pi), with a
tenth of each pick shared evenly, and divides each picked one's light by its chance. Lights that
can add nothing (above) are left out of the pick. A light picked twice is shaded once and counted
twice, since its light at a point doesn't depend on the pick. It changes images (noise moves;
brightness stays the same on average), so only the torture test uses it.

The torture test at 240×180, adaptive, 16 threads, `--stats`, with picks 1 to 3 and every light,
the same build, back to back (load 18 to 27):

| Picks | Rays | CPU-seconds | Wall |
|------:|-----:|------------:|-----:|
| every light | 181.2 M | 1,222 | 100 s |
| 1 | 107.5 M | 897 | 73 s |
| 2 | 118.3 M | 974 | 80 s |
| 3 | 127.7 M | 1,035 | 86 s |

(Picks 1 was measured before a light picked twice was shaded once; it is if anything a little
cheaper now.) The adaptive sampler spends only about 1% more camera rays on the extra noise. Two
picks were kept: the difference from every light, RMS over the 8-bit image, is 3.3 levels with one
pick, 2.5 with two and 1.7 with three, and two is where the image stopped showing noise. The
full-size image took 16,420 CPU-seconds and 2.06 billion rays, against 31,127 and 4.66 billion
for 0.22.1 (which ran on a busier machine).

Ray counts at 240×180: 2026-alpha-0.22.1, with the shadow-ray skipping alone, and with two
picks:

| Kind | 0.22.1 | Skipping (every light) | 0.23 (two picks) | Change | Per pixel |
|------|-------:|-----:|-----:|-----:|-----:|
| camera | 12,563,332 | 12,563,332 | 12,681,664 |  | 294 |
| shadow (point light) | 28,916,986 | 16,734,613 | 8,042,311 | −72% | 186 |
| shadow (spot light) | 28,916,986 | 4,571,384 | 1,385,016 | −95% | 32 |
| shadow (sphere and rectangle lights) | 57,833,972 | 31,881,127 | 17,909,273 | −69% | 415 |
| shadow (sun) | 28,916,986 | 13,088,470 | 3,467,645 | −88% | 80 |
| shadow (sky) | 28,916,986 | 19,056,350 | 19,309,713 | −33% | 447 |
| shadow (glowing objects) | 31,290,685 | 31,290,685 | 2,611,115 | −92% | 60 |
| indirect (bounce) | 34,832,315 | 34,832,315 | 35,558,189 | +2% | 823 |
| reflection | 12,950,998 | 12,950,998 | 13,036,566 |  | 302 |
| refraction | 4,243,597 | 4,243,597 | 4,285,521 |  | 99 |
| total | 269,382,843 | 181,212,871 | 118,287,013 | −56% | 2,738 |

What's left is mostly bounce light (30% of the rays), the sky's shadow rays (16%) and the camera
rays through the spectral lens. Haze scattering still asks every light; `glow_test.ray`, where
most rays go toward glowing objects and into the haze, stays on every light, as does every scene
but the torture test.

## Bounce light by bounding boxes, and an earlier stop for lathes (2026-alpha-0.24)

**Bounce light.** The objects method sized up each nearby object by its bounding sphere: a point
inside the sphere gathered from the object over the whole half above it, with four times
`samples` rays. The torture test's mirror wall is 15 by 5 by 0.3, so its sphere (radius 7.9) holds
most of the floor in front of it, the plinths and the frame; counting targets at 80×60, the wall
and its frame were gathered "from inside" about 100,000 times, each with four rays. Now an object
is sized up by its bounding box: the narrowest cone about the line to the box's middle that holds
its eight corners (never wider than the sphere's cone), skipped when all eight are below the
point's horizon. Only a point inside the box gets the four times the rays. A point outside whose
cone would be half the view or more (close beside a long box, where the wall really does fill half
the sky) gathers over the half above it with `samples` rays.

The first try, with cones of half the view or more still treated as inside, cut the bounce rays
by only 9%: most of the wall's "inside" points were just in front of it, where it fills half the
view anyway. Giving those `samples` rays, not four times, made the 31%. Brightness is unchanged
(the mean of each channel of the bounce test and two bounce studies at 320×240 is the same to
0.1 level); the RMS difference is under one level in 255, the noise moving.

**Lathes.** Each root of a piece's polynomial was bisected to neighboring doubles, about 18
evaluations and a certification a root (see the table above), and then `CLathe::PieceHit` polished
it with up to six Newton steps on the ray and the profile together, which stop at 1e-15. The
polishing doubles the digits each step, so it only needs a close start. `PolynomialRoots` takes a
tolerance now; with one it runs Newton's method from the middle of each monotone stretch, kept
inside the bracket (a step that would leave it bisects instead) and shrinking the bracket by each
value's sign, and stops once the bracket or a step is within the tolerance. Lathe hits use 1e-10,
and the polishing lands on the same doubles as before: every image is byte for byte the same.
A tolerance of 1e-6 was no faster. The torus and blob, which don't polish, and the lathe's
nearest-point search (for normals) still bisect to rounding.

The torture test at 240×180, adaptive, 16 threads, the same machine at a load of 105 to 150
(other projects' test suites), CPU-seconds (user and system) as the mean of two, one and three runs:

| Build | CPU-seconds | Rays | Image |
|---|---:|---:|---|
| 2026-alpha-0.23 | 1,118 | 118,287,012 | |
| Lathe change only | 1,032 (−8%) | 118,287,012 | identical |
| Both (0.24) | 991 (−11%) | 106,661,710 (−10%) | noise moves |

The lathe test (320×240, 4 threads) went from 5.2 to 3.0 CPU-seconds, the same image.

Ray counts at 240×180, 0.23 and 0.24:

| Kind | 0.23 | 0.24 | Change |
|------|-----:|-----:|-----:|
| camera | 12,681,664 | 12,687,432 |  |
| shadow (point light) | 8,042,311 | 7,979,086 | −1% |
| shadow (spot light) | 1,385,016 | 1,357,742 | −2% |
| shadow (sphere and rectangle lights) | 17,909,273 | 17,818,627 | −1% |
| shadow (sun) | 3,467,645 | 3,404,164 | −2% |
| shadow (sky) | 19,309,712 | 18,977,267 | −2% |
| shadow (glowing objects) | 2,611,115 | 2,566,683 | −2% |
| indirect (bounce) | 35,558,189 | 24,541,142 | −31% |
| reflection | 13,036,566 | 13,044,919 |  |
| refraction | 4,285,521 | 4,284,648 |  |
| total | 118,287,012 | 106,661,710 | −10% |

Bounce light is still the largest share (23%), then the sky's shadow rays (18%) and the area
lights' (17%).

The full-size image took 15,301 CPU-seconds (28 minutes 35 seconds, load 14 to 37) and 1.86 billion
rays, against 16,420 and 2.06 billion for 0.23. A first full-size render, while other projects'
test suites held the load at 85 to 110, took 16,711 CPU-seconds for the same image: on a machine
that busy, hyperthreads sharing cores inflate CPU time as well as wall time.

## Texture filtering and the ray-cost check (2026-alpha-0.25)

**Texture filtering** (`settings.textureFiltering`) adds work at each textured lookup only: the
rays a render casts don't change, except that weighted light picks follow the shaded colors and
move a little. Measuring a footprint means stepping across it in two directions each way, four
calls to the object's surface coordinates and four to its texture space, plus the box filter or
two bilinear mipmap lookups. The first version measured it in every `TextureAt`, for every texture
and every texture-driven setting, and the torture test at 160×120 (16 threads, load about 10)
took 17% longer (12.8 to 14.9 s). Measuring it only when a checker or image texture asks
(`STexturePoint::Widths`) brought that to about 1.5% (13.1 to 13.3 s), within the machine's noise.
Every scene that leaves the setting off renders byte for byte as before (every reference render
matches).

The torture test at 160×120, its own 5×5 stratified sampler, without and with the setting:

| Kind | Off (as 0.24) | On (0.25) | Change |
|------|-----:|-----:|-----:|
| camera | 1,920,000 | 1,920,000 |  |
| shadow (point light) | 1,401,548 | 1,401,715 | +0.01% |
| shadow (spot light) | 222,482 | 222,855 | +0.17% |
| shadow (sphere and rectangle lights) | 3,056,243 | 3,055,609 | −0.02% |
| shadow (sun) | 566,208 | 566,801 | +0.10% |
| shadow (sky) | 3,264,050 | 3,263,988 |  |
| shadow (glowing objects) | 429,926 | 430,790 | +0.20% |
| indirect (bounce) | 4,337,417 | 4,338,784 | +0.03% |
| reflection | 2,165,367 | 2,165,367 |  |
| refraction | 771,508 | 771,508 |  |
| total | 18,134,749 | 18,137,417 | +0.01% |

**The ray-cost check.** These counts are the same on every run and with any number of threads or
engines, so they measure what a change costs without the noise of timing on a shared machine.
`render_torture` writes them (`--stats-json`) and `ray_cost_torture` runs `tools/ray_cost.py`,
which compares them with the last release's in `tests/reference/torture_ray_counts.json` and fails
when the total grows by more than 1%. Both are labelled `torture`, so they run with the `full`
preset on pico-dev and never on the CI runners. 

The full-size image took 15,023 CPU-seconds (22 minutes 42 seconds, load 10 to 30) and 1.84
billion rays, against 15,301 and 1.86 billion for 0.24. The lookups' cost doesn't show at this
size; the 1% fewer rays likely come from the adaptive sampler stopping a little sooner on the
smoother distant floor (the CPU time also varies with the shared machine's load).

## Large files beside the scene (2026-alpha-0.29)

A task's copy of the scene carried every file it uses (models, images, fonts, lens tables) inside
its JSON: base64 text for threads, and for engines that text again through IASLib's SJSON bit
writer, which is what made Benchy's 11 MB STL cost the master about 2.4 s before any engine
started. Now any file of 4 KB or more goes beside the copy (`RayJson::SDataSet`), named in the
JSON by a key made from a hash of its bytes and its size (`ray-data:…`). Threads share the bytes
straight from memory; the socket master sends each file as a raw `MESSAGE_DATA` frame ahead of the
scene, once per engine for the connection's life (an engine works out the key itself and keeps the
file), so a second trace on the same engines sends no files at all. Wire version 10.

Benchy at 160×120 (3 tasks), on pico-dev at a load of 3 to 8, best of two runs:

| Case | Time to trace before | after | Wall before | after | Master CPU before | after |
|---|---|---|---|---|---|---|
| 3 networked engines | 4.97 s | 2.10 s | 6.4 s | 3.5 s | 7.2 s | 3.7 s |
| 3 threads | 1.00 s | 0.55 s | | | | |

Every image is byte for byte the same, over engines and threads alike (the reference renders and
all the `network_*` tests). What an engine still spends before its first tile is reading the STL
and building its tree, which each engine process does for itself. A checkpoint's scene key is
worked out from the scene with its files inside, as before, so checkpoints from 0.27 on still
resume.

## A parallel scene build (2026-alpha-0.29.12)

Loading the Maroon Bells (two terrain meshes of about a million faces each, 250,000 tree instances)
ran on one core. Sampled with gdb on the 0.29.11.2 build, raythrower's 45 seconds to its first
pixel went: parsing the JSON 3.7 s; the two terrain meshes one after the other, 8.4 and 10.3 s
(decoding their PNG textures 1.8 to 3 s, reading the glTF 0.9 s, building each tree 3 to 4 s);
the instances 1.3 s; freeing the parse tree 2 s; and making the threads' shared copy about 20 s, of
which writing the scene as JSON text took 8.6 s (most of it formatting doubles), then parsing it
back, reading it and freeing it again.

What changed:

- The meshes are read at once, each on a core. Everything a mesh reads (its model file, its
  textures through the shared image cache) was already safe to read from several threads; the
  reader's per-thread state (where in the file, the scene's folder and archive) is handed to each
  worker, and reading the archive is locked.
- A mesh of 65,536 faces or more builds its tree in parallel: one thread splits the faces by SAH
  down to subtrees of max(faces / (8 x cores), 4096), the subtrees are built at once, and they are
  spliced into the node array in preorder, so the array is exactly what one thread builds.
- The threads' copy is read from the scene's JSON tree rather than from its text, which skips
  formatting and parsing the numbers.
- IASLib's double formatting starts at 15 digits instead of 1 (a double that reads back from
  fewer digits also rounds to them at 15, padded with zeros; subnormals still start at 1), and its
  SJSON stream coder compares field names and simple values without building strings, and keeps a
  cached value it already has rather than cloning it. Encoding the scene for engines went from
  19.6 to 14.0 s and decoding from 11.8 to 9.8 s, the packets byte for byte the same.

Tried and dropped: freeing the JSON tree on several threads, or on a thread in the background,
made it slower (glibc's allocator contends: deletes went from 2 to 3 s, and a background deleter
more than doubled the main thread's own allocation-heavy parse); and sending the scene in SJSON's
stateless mode made a 28 MB packet that was no quicker to encode.

Measured on pico-dev (i7-11800H, 16 threads), Release builds, the Maroon Bells at 4x3 pixels so the
time is nearly all loading, wall-clock seconds, means of three interleaved runs, the same images:

| Run | 0.29.11.2 | 0.29.12 |
|---|---:|---:|
| raythrower, 16 threads | 45.1 | 22.8 |
| raythrower with one spawned 16-thread engine | 80.6 | 55.6 |
| peak memory, 16 threads | 3.9 GB | 4.4 GB |

Memory rises because the two meshes and their textures are built at the same time. What is left is
mostly the JSON parse, the SJSON coding for engines and the PNG decodes, each on one thread.

## A pooled hit stack (2026-alpha-0.29.11.2)

The ray's fixed table of 8 hit records became one pointer to a singly linked stack, each record a
block of the thread's `CMemoryFixedHeap`, made for one thread (no lock, one free list, blocks taken
and given back inline). A ray went from about 790 bytes to 208; a record is 80 bytes.

The first version used IASLib's doubly linked `TList`, and was far slower on 16 threads: csg_test
2.7 times and the lens cutaway 3.7 times. The list is an IASLib `CObject`, and every `CObject` took
its ID from one shared atomic counter, so every thread making a ray (a csg makes one for each part
it probes) wrote the same cache line. IASLib now hands each thread IDs 1024 at a time, and making
the csg's probe and the lens cutaway's try once per search instead of once per part took off most
of what was left, leaving csg 7% and the lens cutaway 4% slower. A bare pointer instead of the
list (no object to make or destroy with each ray, one link instead of two) brought csg to 3%, and
taking blocks inline instead of calling the heap's `Allocate` took a little more. The heap's
statistics, kept with plain stores, made no measurable difference.

Measured on pico-dev (i7-11800H, 16 threads), Release builds, CPU-seconds, means of three
interleaved runs, the same images:

| Scene | 0.29.11.1 | 0.29.11.2 |
|---|---:|---:|
| chess 480x360 | 103.0 | 104.1 |
| as11 256x256 | 44.6 | 44.6 |
| benchy | 7.9 | 7.7 |
| csg_test 480x360 | 11.9 | 12.4 |
| lens_cutaway_test 320x240 | 57.7 | 60.0 |
| patches_test 480x360 | 1.3 | 1.34 |
| lathe_test 480x360 | 4.96 | 4.92 |
| instances_test 480x360 | 5.5 | 5.7 |
| motion_test 320x240 | 1.49 | 1.59 |

The machine was busy with other work (load 10 to 25), so runs of one build differ by 2 to 5%. Csg,
motion and lathe are means of five interleaved pairs. What remains on csg (4%), the lens cutaway
(4%) and motion is the cost of taking a block for each record a part's own ray keeps and
following pointers, where the table wrote in place.

## Hit records on the ray (2026-alpha-0.29.11.1)

Moving what objects remember between `Intersect` and `Shade` from per-thread slots onto the ray
first made csg and mesh scenes slower on many threads, for three reasons, each fixed:

- **The ray's size.** A table of 16 records made a ray 1.2 KB bigger, and rays are made on the
  stack at every level of the trace; the lens cutaway was 10% slower on one thread. 8 records are
  enough (a ray's nearest hit needs one for each level of nesting) and cost nothing measurable.
- **A csg's crossings.** Each crossing carried up to four records while the crossings were
  sorted; now the records sit beside them in a small fixed buffer (the heap only past 16), and a
  crossing is 32 bytes again.
- **memmove.** GCC turned the loops that copy a few records into calls of the C library's
  `memmove`, which made the chess scene 10% slower on 16 threads (2% on one) although the calls
  were few. Kept as plain loops (`RAY_PLAIN_COPY` in `Rays.cpp`), the difference is gone.

Measured on pico-dev (i7-11800H, 16 threads), Release builds, CPU-seconds, the same images:

| Scene | 0.29.11 | 0.29.11.1 |
|---|---:|---:|
| torture 240x180, adaptive (`bench.py`) | 910 | 928 |
| chess 480x360 | 101.0 | 103.5 |
| as11 256x256 | 44.2 | 45.3 |
| benchy | 8.4 | 8.4 |
| csg_test 480x360 | 11.5 | 12.2 |
| lens_cutaway_test 320x240 | 56.4 | 57.7 |
| patches_test 480x360 | 2.4 | 1.6 |
| lathe_test 480x360 | 4.9 | 4.8 |

Runs of the same build differ by 2 to 5% on a busy machine; interleaved runs of chess put the two
releases within 1%. The patches are faster because a ray's own hit replaces the Bezier surface's
search of its four most recent hits.

## One copy of the scene for every task (2026-alpha-0.29.11)

Until 0.29.11 every task read its own copy of the scene: each of `raythrower`'s threads, and each
`rayengine` (one task an engine). For the Maroon Bells (about 250,000 tree instances) a copy is
about 1.9 GB, so a 32-core machine could not run an engine a core. Now the tasks of a trace share
one copy, and an engine runs a task a CPU. Measured with `/usr/bin/time -v`, Release builds,
images byte for byte the same in every row:

| Run | 0.29.10 peak memory | 0.29.11 peak memory | CPU-seconds |
|---|---|---|---|
| Maroon Bells 90x60, `raythrower -N4` (pico-dev) | 9.49 GB | 3.92 GB | 120.2 → 90.3 |
| Maroon Bells 90x60, `raythrower -N16` (pico-dev) | about 31.8 GB (worked out) | 4.05 GB | 94.6 |
| Maroon Bells 1800x1200, one `rayengine -N32` (Eratosthenes) | about 155 GB for 32 engines (worked out) | 4.84 GB | 7,233 |

The CPU time at 90x60 is mostly reading the scene, which is now done once instead of four times.
The full-size render ran across two machines: a master on pico-dev, a 32-thread engine on
Eratosthenes and a 16-thread engine on pico-dev that joined part way, 361 seconds of tracing for
739 million rays (2.0 million a second). Its JPEG is bit for bit the 0.29.9.1 gallery image.

## Ray counts (2026-alpha-0.21.1)

`raythrower` now counts every ray it casts, by kind (`--stats`, `--stats-json`). The torture test at
240×180 with the full-size adaptive command (1,389 CPU-seconds, 110 s on 16 threads):

| Kind | Rays | Share | Per pixel |
|------|-----:|------:|----------:|
| camera | 12,363,096 | 5.3% | 286 |
| shadow (point light) | 28,490,826 | 12.2% | 660 |
| shadow (spot light) | 28,490,826 | 12.2% | 660 |
| shadow (sphere and rectangle lights) | 56,981,652 | 24.4% | 1,319 |
| shadow (sun) | 28,490,826 | 12.2% | 660 |
| shadow (sky) | 28,490,826 | 12.2% | 660 |
| indirect (bounce) | 33,402,215 | 14.3% | 773 |
| reflection | 12,910,932 | 5.5% | 299 |
| refraction | 4,229,247 | 1.8% | 98 |
| total | 233,850,446 | | 5,413 |

Seven rays in ten are shadow rays: every shaded point asks each of the six lights, sky included,
whether or not the light can reach it (a point outside the spot's cone, or facing away from a
light, still casts its shadow ray). Skipping the shadow ray when the light's contribution is zero
would leave every image the same and is the obvious next step; so is the camera's share, four
wavelengths a sample through the spectral lens.

