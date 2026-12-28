# What renders where: the CPU and the GPU

Ray traces on the processor's threads (`--device cpu`, the default), on an NVIDIA GPU
(`--device cuda`, in a build configured with `-DRAY_CUDA=ON`), or on both (`--device hybrid`).
`--device auto` picks the GPU when it can render the scene and the CPU when it can't. A scene
with something the GPU can't render goes to the CPU under `auto` and `hybrid`, and fails under
`cuda`. Either way the program says why ("the GPU can't render camera filters yet"). The editor's
progressive render and the Unreal pass's Device setting choose the same way.

Under `hybrid` the GPU is one task beside the CPU's threads. It takes the biggest tile left, from
the end of the image, and the threads cut theirs smaller from the start. A thread with nothing left
takes over the tile the GPU is still at, so the trace never waits for the GPU's last tile (1.2.0).
`auto` still picks the GPU alone: hybrid is the faster of the two where pixels are slow, and the
slower on scenes that take about a second or less.

If the GPU fails partway, most likely because another program took the memory it needed, the CPU's
threads finish the image under `hybrid`, and the render fails with an error under `cuda` and `auto`
(1.1.12).

The CPU renders everything. Its images stay byte for byte the same from one release to the next
unless a change means to alter them. The GPU works in float where the CPU works in double, so its
images match the CPU's closely but not byte for byte. `tools/gpu_check.py` holds them to the
tolerances in `tests/reference/gpu_tolerances.json`: 45 dB or better for most scenes, and 35 dB
for path traced ones, whose noise differs.

Hair and fur (1.8.7) are held another way. A hair is thinner than a pixel, so a float's rounding
moves which hairs a ray meets and single pixels differ as noise does (25 to 31 dB); what must
match is the light, so their cases hold the picture's brightness within 0.5% (they measure within
0.07%), and averaged over 8 by 8 pixels the pictures match at 43 to 50 dB. Light passes through
hair, so a ray that starts on a strand ignores its own strand until it is out of it: OptiX's
curve test reports false hits for a ray that starts inside a curve, which shadowed curled
strands lit from behind. The snapshot still sends every piece's points, so fur of millions of
hairs can outgrow the card; then use the CPU. Fur blurred by a moving skin (2.2.0) is sent once for
each of the pose's `steps`, so give such a pose few of them (4 to 6). More than 2.5 million pieces are
built into several of OptiX's trees, as building one takes several times the memory it does once built.

As of 2026-alpha-0.39.4, 115 of the 136 sample scenes render on the GPU. Ten of the rest are
McGuire's archive scenes, whose models aren't in the repository.

How fast each is depends on the scene: [docs/performance.md](performance.md) has the timings. On
the full-size torture test with Ray's own integrator (2026-alpha-0.39.5), the laptop RTX 3050
takes 1,899 s, 16 CPU threads 658 s, and both together 586 s.

To see where a GPU render's time goes, set `RAY_GPU_TIMES` in the environment (1.1.0): at the end
the program prints, on stderr, the seconds its launches ran on the GPU, the seconds its tiles took
and the seconds the processor spent on a real lens's rays. `tools/gpu_bench.py` compares builds
that way over 14 scenes.

The GPU's program is compiled for the scene (1.1.1): OptiX is told which kinds of shapes,
materials, lights and textures the scene has and which features it leaves off (haze, motion blur,
an environment, gathered light, caustics and so on), and leaves out the code for the rest. The
first render of each mix takes about 20 seconds to compile, or a few minutes for a scene that uses
nearly everything, and the driver keeps each one. Changing a number, a color or a position never
compiles again; adding the scene's first glass object does. `RAY_GPU_WHOLE_PROGRAM` in the
environment compiles everything in instead, to check one against the other.

To have it ready beforehand (1.1.4), run `raythrower <scene> --warm-up`, with the same `--aa` or
`--integrator` as the render; it compiles, on up to ten threads, and ends. `ray-editor` does the same in the
background as a scene gains new kinds of things (*Render > Compile for the GPU in the Background*).
An animation compiles once for all its frames.

Where pixels are slow (2 microseconds or more each in the last launch) a launch has fewer threads
than pixels, 16,384 at most, and a thread whose pixel is done takes the next one (1.3.0), so the
threads the GPU runs in step don't wait for the slowest of them. The images are the same.

The GPU traces a tile a launch at a time (1.1.2): 32,768 pixels to start with, and up to 131,072
while launches come back within a quarter of a second, so a heavy scene doesn't hold up the desktop
for longer than it did.

A photon map's lookups read the photons' places from an array of their own (1.1.3), since most
photons they read are too far off to count.

## Integrators

| Feature | CPU | GPU | Since |
|---|:---:|:---:|---|
| Path tracer (`settings.path`) | ✓ | ✓ | 0.38.2 |
| Ray's own integrator: lights' shadow rays and area samples, glowing objects, the sky, mirrors, glass, the ambient term | ✓ | ✓ | 0.39.1 |
| Gathered bounce light (`indirect`), `"objects"` and `"hemisphere"` | ✓ | ✓ | 0.39.2 |
| … more than 4 bounces, or gathering from more than 16 objects | ✓ | CPU only | |
| Photon mapped caustics (`caustics`; the photons are shot on the CPU) | ✓ | ✓ | 0.39.3 |
| The camera's sample clamp (`clamp`) | ✓ | ✓ | 0.38.2 |
| … on gathered bounce light | ✓ | ✓ | 0.39.4 |
| Weighted light sampling (`lightPicks`) | ✓ | ✓ | 0.38.4.22 |
| Spectral tracing and glass's dispersion | ✓ | ✓ | 0.38.4.23 |
| Characters whose poses play through an animation, with motion blur, blending and travel | ✓ | ✓ | 2.1.0–2 |
| Motion blur (moving objects, animation, a moving camera) | ✓ | ✓ | 0.38.4.23 |
| Haze and volumes, with the light they scatter | ✓ | ✓ | 0.38.4.9–10 |

## Shapes

| Feature | CPU | GPU | Since |
|---|:---:|:---:|---|
| Spheres, planes, boxes, triangles | ✓ | ✓ | 0.38.2 |
| Cones, cylinders, discs, annuli, paraboloids, hyperboloids, tori | ✓ | ✓ | 0.38.4, 0.38.4.12 |
| Rounded boxes, superquadrics | ✓ | ✓ | 0.38.4.14 |
| Lathes, fractals, blobs, implicit surfaces | ✓ | ✓ | 0.38.4.15–17 |
| Bezier patches and B-spline surfaces | ✓ | ✓ | 0.38.4.18 |
| Curves (round strands), as OptiX's own curves | ✓ | ✓ | 1.8.1 |
| … flat curves (ribbons), curves in a csg, glowing curves | ✓ | CPU only | |
| Fur, round, still or moving (sent as curves) | ✓ | ✓ | 1.8.7 |
| … fur textured by its skin (`"coords": "skin"`) | ✓ | ✓ | 1.8.7 |
| Meshes (parts, face colors, cut-outs, instances, glTF) | ✓ | ✓ | 0.38.4.3–4 |
| … bent into a pose, with textures that stay on the skin; morph targets | ✓ | ✓ | 2.0.0–1 |
| … fur on a skin that moves, blurred with it | ✓ | ✓ | 2.2.0 |
| Csgs of any of those, nested | ✓ | ✓ | 0.38.4.13 |
| … glowing csgs, unbounded csgs, very deep nesting | ✓ | CPU only | |
| Text objects inside a csg | ✓ | CPU only | |
| `Include` objects (scenes inside scenes) | ✓ | CPU only | |
| `LensElements` (a lens cut-away as an object) | ✓ | CPU only | |

## Materials and textures

| Feature | CPU | GPU | Since |
|---|:---:|:---:|---|
| Matte, mirror, glass, glow, metal, ambient, PBR | ✓ | ✓ | 0.38.2–3 |
| Layered materials (coats, films, sheens) | ✓ | ✓ | 0.38.4.5 |
| … layered within layered | ✓ | CPU only | |
| Printed, subsurface and regolith materials | ✓ | ✓ | 0.38.4.24 |
| `SpecularMaterial` (the 1997 highlight) | ✓ | CPU only | |
| Hair (`hair`), and the light aimed at an image's sun that it is lit with | ✓ | ✓ | 1.8.7 |
| Noise, marble, wood, cells, checker, image, face-color, combine and cavity textures | ✓ | ✓ | 0.38.3–4.22 |
| … combine or cavity textures nested inside each other | ✓ | CPU only | |
| Bump maps (height and normal) | ✓ | ✓ | 0.38.4.2 |
| Texture filtering | ✓ | ✓ | 0.38.4.22 |

## Lights and the camera

| Feature | CPU | GPU | Since |
|---|:---:|:---:|---|
| Point, sphere, rectangle, spot and directional lights, slides, mapped strength and tint | ✓ | ✓ | 0.38.3–4.21 |
| Environments and the sky | ✓ | ✓ | 0.38.3 |
| Pinhole camera | ✓ | ✓ | 0.38.2 |
| Real lenses (traced through their glass on the GPU) | ✓ | ✓ | 0.38.4.19 |
| A lens with ghosts (lens flare): the camera's rays made on the CPU, the scene traced on the GPU | ✓ | ✓ | 0.38.4.19 |
| Panorama camera | ✓ | CPU only | |
| Camera filters and the polarizer | ✓ | CPU only | |
| Stratified, none, corners and adaptive samplers | ✓ | ✓ | 0.38.4.6 |
| Random sampler | ✓ | CPU only | |
| Film stocks, color models, the denoisers (Ray's own, Open Image Denoise, OptiX) | ✓ | ✓ | (on the finished image) |
| The denoiser's passes (albedo, normal, depth) | ✓ | ✓ | 0.38.4.22 |

Anything not in these tables is the CPU's alone until a release says otherwise. The GPU's
snapshot names every class it can't carry (`SSceneSnapshot::Unsupported`) rather than
dropping it, so a scene never renders on the GPU with something missing.
