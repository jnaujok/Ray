# Ray in Unreal Engine: the Movie Render Queue pass

`RayRenderer/` is an Unreal Engine 5 plugin, **Ray Path Tracer**, that adds Ray as a render pass in
the Movie Render Queue (MRQ). As MRQ steps through a Sequencer shot, the pass has Ray render each
output frame on the CPU, blocking until it's done, and hands the pixels to MRQ's own output
builder, so MRQ's image and video writers, file naming, burn-ins and render farm support all work
as they do for Unreal's own passes. There's no live viewport: it's an offline renderer.

It is built in steps (the plan is [issue #22](https://github.com/jnaujok/Ray/issues/22); see the
[roadmap](../../docs/roadmap.md)):

| Release | Step | State |
|---------|------|-------|
| 0.36.1 | RayCore, the core as a shared library with a C interface | Done |
| 0.36.2 | This plugin: the pass, its settings, and frames into MRQ's outputs | Done |
| 0.36.3 | The scene from each evaluated frame: meshes, instances, the camera, motion blur | Done |
| 0.36.4 | Lights, sky and materials | Done |
| 0.36.5 | Open Image Denoise and multi-layer EXR | Done |
| 0.36.6 | The Ray Camera: Ray's camera bodies, real lenses and films on Unreal's cameras | Done |

![Unreal's own render and Ray's of the same level, through the Movie Render Queue](../../docs/images/unreal/mrq_lit.jpg)

*A test level rendered by the Movie Render Queue with Unreal's own deferred pass (left) and the Ray
pass (right) in the same job, 640×480, 64 rays a pixel for Ray (33 seconds a frame on 16 threads).
Ray builds its scene from the level as each frame is evaluated: the meshes, the cine camera, the
sun (10 lux), a warm point light, a spot light on the cone and the sky light, and the materials
(red plastic, gold, blue, an emissive cube, the floor) baked by Unreal's material baker, all at
the level's own exposure (EV100 2). Ray traces what Unreal's raster leaves out: the glowing cube
and the gold ball reflected in the floor. In frame 2 the camera dollies in and the sphere slides
behind the box while the shutter is open (MRQ's four temporal samples), and Ray blurs both.*

![The Ray pass and its AOV passes, written by the Movie Render Queue](../../docs/images/unreal/mrq_passes.jpg)

*`scenes/scan_test.ray` rendered through the Movie Render Queue at 480×360, 16 rays a pixel, with
the AOVs on: the beauty pass through Ray's color model, then albedo, world normal and depth (the
depth shown scaled; MRQ's PNG writer clips it at 1, its EXR writer keeps it).*

## Settings

Add **Ray Path Tracer** to a job's settings (under Rendering). It needs no other render pass.

| Setting | Default | What it does |
|---------|:-------:|--------------|
| Scene Source | Level | **Level**: Ray's scene is built from the level as each frame is evaluated (below). **Ray Scene File**: a Ray scene, with its own camera |
| Scene File | | The Ray scene (`.ray`) to render with Ray Scene File; relative paths are from the project's folder |
| Default Lighting | on | With Level: a sun and a pale sky of Ray's own when nothing in the level gives light (or Translate Lights is off) |
| Translate Lights, Translate Materials | on, on | Bring over the level's lights and sky light, and the meshes' materials (off: a plain grey) |
| Emissive Light Samples | 0 | Shadow rays a point sends to each emissive mesh, so it lights the level as a lamp of its own shape, with soft shadows (Ray's `glow` with `samples`); 0: it glows but lights nothing |
| Indirect Bounces, Indirect Samples, Indirect Objects, Indirect Distance | 0, 4, 4, 500 cm | Light bounced between surfaces (Ray's `indirect`, the `"objects"` method): colors bleed from one surface onto another and shadows get fill light. Each point gathers from the Indirect Objects nearby objects that fill the most of its view, within Indirect Distance, with Indirect Samples rays each at the first bounce (one after); 0 bounces is off. The GPU gathers it too (2026-alpha-0.39.2), up to 4 bounces and 16 objects |
| Material Bake Size | 256 | Pixels a side materials are baked at |
| Auto Exposure, Exposure EV100 | on, 10 | Ray has no exposure of its own, so every light, the sky and emissive surfaces are scaled by one: auto puts a white surface square to the brightest light at about 0.7; off, a pixel is luminance / (1.2 × 2^EV100), Unreal's manual exposure |
| Light Samples, Sky Samples | 4, 8 | Shadow rays a point sends to each area light (rect lights, and lights with a source radius or angle), and to the sky light's sky (0: the sky is only seen) |
| Samples Per Pixel | 16 | Camera rays a pixel, as a stratified grid (the nearest square); 0 keeps the scene's own sampler |
| Max Bounces | 0 | The deepest a ray is traced (and, path tracing, a path's bounces); 0 keeps the scene's |
| Path Tracer | off | Trace the level with Ray's path tracer (2026-alpha-0.38.5.4): light bounces everywhere, Max Bounces times (else 4), the lights and sky sampled along each path, in place of Light Samples, Sky Samples and Indirect Bounces. The GPU traces either integrator (Ray's own since 2026-alpha-0.39.1, with Indirect Bounces since 0.39.2) |
| Device | CPU | What traces the frames (2026-alpha-0.38.5.4): the processor's threads, an NVIDIA GPU, the GPU and CPU together, or a render farm. The GPU needs RayCore staged with `RAY_CUDA=ON` and a scene it can trace: Ray's own integrator (2026-alpha-0.39.1; with Indirect Bounces since 0.39.2), or Path Tracer; otherwise the frame is traced on the CPU and the log says why. The level test's frame at 320×240 and 16 rays a pixel, path traced: 2.1 s on 16 threads, 2.0 s on a laptop RTX 3050, 1.2 s on both; with Ray's own integrator: 1.2 s, 1.2 s and 0.7 s; with it and one Indirect Bounce (2026-alpha-0.39.2): 3.3 s, 6.2 s and 2.3 s |
| Farm Name, Farm Priority, Farm Engines | `default`, 5, none | With Device at Render Farm (1.7.2): every standing engine (`rayengine --serve`) on the local network with this farm name traces the frames, along with those Farm Engines names (`host` or `host:port`, spaces between); Farm Priority, 1 to 10, is this render's share of engines that have others. The key is this user's or machine's ([where it goes](../../rayengine/README.md#the-farm-key)). The engines keep the scene from frame to frame; with none to be found within two seconds, or if all are lost, the CPU traces the frame, the log says why, and the farm is tried again half a minute later |
| Denoise, Denoiser, Denoise Strength | off, Open Image Denoise, 1 | Smooth the grain once the frame is traced (before Ray's color model): Intel's Open Image Denoise (a neural network, on the beauty with albedo and normal beside it), Ray's own edge-avoiding wavelet filter, or NVIDIA's OptiX denoiser on the GPU (2026-alpha-0.38.5.2); a RayCore built without Open Image Denoise uses Ray's own, and one built without CUDA (`stage_raycore.sh` without `RAY_CUDA=ON`) uses Open Image Denoise, else Ray's own, for OptiX |
| Apply Ray Color Model | off | Write the picture through the scene's own color model (gamma, tone mapping, film, sensor), as `raythrower` does; an 8-bit output then gets `raythrower`'s bytes exactly. Off, the pass writes linear scene light, which Unreal's outputs encode as they do every pass: best for EXR |
| Export AOVs | off | Also write albedo, world normal and depth as passes of their own: `Ray_Albedo`, `Ray_Normal`, `Ray_Depth`. With MRQ's EXR output and its Multilayer option, they become 32-bit float layers of one file beside the beauty (the default RGBA layer, or `Ray` beside other passes), ready for Nuke or Resolve |
| Threads (advanced) | 0 | Threads Ray traces with; 0 is one a processor |

## The level as Ray's scene

With Scene Source set to Level, on each output frame the pass reads the world MRQ has evaluated:

- **Meshes.** Every visible static mesh component, and each instance of an instanced (or
  hierarchical instanced) static mesh, from its mesh's LOD 0: positions, normals and UV 0. Each mesh
  is written once a shot as a binary PLY file in Ray's space (under `Saved/RayRenderer/`, removed
  at the end of the shot) and placed as a Ray `instance` each frame, so Ray reads each mesh's faces
  and builds its tree once however many times it's placed. Skeletal and other skinned meshes are
  skinned on the CPU (`GetCPUSkinnedVertices`) and written each frame. Hidden actors and
  components, editor-only ones and ones hidden in game are left out. Nanite meshes come over as their
  fallback mesh. In a cooked build a mesh needs Allow CPU Access to be read.
- **Units and axes.** Unreal is left-handed with z up, in centimeters; Ray is left-handed with y up,
  here in meters. A point goes over as Ray (x, y, z) = Unreal (y, z, x) / 100: a cyclic swap of the
  axes keeps the handedness, so turns and the faces' winding carry over unchanged. Scale goes along
  the mesh's own axes; a turn becomes Ray's rotation (degrees about x, then y, then z).
- **The camera.** Where MRQ renders from (its view location and rotation for the sample, as Unreal's
  own passes use) and the camera's field of view, which Unreal gives across the image.
- **Motion blur.** The pass notes where everything is on MRQ's first temporal sample of the frame
  (the shutter opening) and builds the scene on the last (closing). A mesh that moved goes in a Ray
  `moving` object, moving and turning from where it was to where it is, and a camera that moved gets
  the camera's `move`, so Ray blurs them over its own shutter. Set the Anti-aliasing setting's
  Temporal Sample Count above 1 for blur; with 1, nothing moves within a frame.
- **Lights.** Directional lights in lux (with their source angle as Ray's `angle`, for soft
  shadows), point, spot and rect lights in candelas (Unreal's units converted), as Ray lights of
  that strength at 1 m falling off with the square of distance: a point light with a source radius
  becomes a `sphereLight`, a spot keeps its cones (outer angle, and the inner one as its falloff)
  and radius, a rect light becomes a `rectangleLight` of its size facing its way. Color and
  temperature carry over. The sky light becomes Ray's `sky`, its zenith, horizon and ground colors
  read from the sky light's captured irradiance, lighting the scene with Sky Samples shadow rays.
  Ray's lights are given as what a surface square to them receives, so every light, the sky and
  emissive materials are scaled by the exposure: a pixel is luminance × 1 / (1.2 × 2^EV100), a white
  diffuse surface's luminance its illuminance / π. With Emissive Light Samples, an emissive mesh's
  `glow` gets that many `samples`, so it lights the level from its own faces; with Indirect
  Bounces, the scene's `settings.indirect` bounces light between surfaces (colors bleeding from one
  onto another), at every diffuse point a ray finds.
- **Materials.** Each material a mesh section wears is baked once a shot by Unreal's own material
  baker (the `MaterialBaking` module, editor builds) over UV 0: base color, metallic, roughness,
  a tangent-space normal and emissive, into textures in the shot's folder (a property the graph
  keeps constant bakes to one value). It becomes a Ray `pbr` (glTF's metallic-roughness model, which
  Unreal's default lit shading also follows) with those as texture maps, a `glow` for emissive, and
  a normal-map `bump` (green turned over: Unreal's maps are DirectX's). Each mesh section is its own
  PLY, so each slot wears its own material, and a component's override materials are used. Without
  the baker (a cooked game), a material instance's BaseColor (or Color), Metallic and Roughness
  parameters are read instead.
- **Not yet.** Masked and translucent materials come over as opaque; world-position or
  vertex-color driven graphs bake only as UV 0 shows them; a camera's turn while the shutter is
  open, its depth of field, and deformation within a frame (skinned meshes are posed as at the
  shutter's close) aren't carried over; lights' IES profiles and light functions are left out. Each frame's scene is saved as `frame.ray` beside the meshes while the shot
  renders, to look at with `raythrower` or `ray-editor`.

## The Ray Camera

![Unreal's Cine Camera, and the Ray Camera with a Summicron on Kodachrome and as the BBC's Pye Mk III](../../docs/images/unreal/ray_camera.jpg)

*The test level at 720×480: Unreal's own render through its Cine Camera (35 mm at f/2.8 on a 36 ×
24 mm filmback), then the Ray pass with a Ray Camera on that Cine Camera, Leica's 1958 Summicron 35
mm traced element by element at f/2.8 on Kodachrome 25 (two stops over its own exposure), which
frames as the Cine Camera does but with the real lens's falloff and Kodachrome's colors, and the
BBC's Pye Mk III studio camera of 1963, its image orthicon on 405 lines behind a Cooke Ortal 50
mm, with the tube's dark halos round the bright floor.*

Add a **Ray Camera** component to a Cine Camera actor (or any camera a shot cuts to), and the Ray
pass sees through Ray's own camera instead of an ideal pinhole into linear light. Its choices are
filled from RayCore's catalogs (`ray_catalog_*`), so they are always what the staged RayCore has:

| Setting | What it does |
|---------|--------------|
| Body | One of Ray's camera bodies: the Apollo Hasselblads (HEC, HDC with its Réseau plate, SWC), the Mitchell BNC (and the *Barry Lyndon* one), the Leica M3, the Nikon F2, the 4×5 and 8×10 view cameras, the Giroux daguerreotype, the studio image orthicon, the Pye Mk III and the Polaroids. It brings its lens, film format and medium unless they're set below |
| Lens, Attachment | A lens prescription traced surface by surface (the Zeiss Apollo lenses, the historic and cine lenses: Speed Panchro, Super Baltar, Helios, the Noctiluxes, the Planar f/0.7, the K35s, …), and an afocal attachment (the Kowa 2× anamorphic, the Kollmorgen 0.73×). With no body, the film is the Cine Camera's filmback width |
| Follow Cine Camera, F Number, Focus Distance | Focus distance and aperture follow the Cine Camera's current ones (so Sequencer's focus pulls and iris moves carry over), or are set here |
| Blades, Coating, Ghosts, Flare | The iris's blades (the shape of out-of-focus highlights stopped down), the glass's coating (none, uncoated, single, multi), the share of rays traced as ghosts, and lens flare traced from the lights through the glass |
| Medium, Film Stock, Sensor, Tube, Exposure Stops | Record on a film stock or plate (Ektachrome, Kodachrome 25, Velvia, Tri-X, Polaroid, daguerreotype, collodion, …), a digital sensor (CCD, CMOS) or a camera tube (image orthicon, vidicon, Plumbicon), each with its own exposure (its f-stop, not the lens's, so opening the lens only changes the depth of field), moved by Exposure Stops. Default: the body's medium, or with no body plain sRGB |
| Print Layers: Cyan, Magenta, Yellow, Silver Key | With a film stock, a remix of its print's layers (2026-alpha-0.38.4.22.1): each a share of the stock's own (1), from 0 (the layer left out) to 4. Less cyan warms the print toward red; Silver Key is Technicolor's key image, 0 lifting its shadows and more deepening them (no effect on other stocks). Default: 1, the stock as it is |
| Lab: Pre-Flash, Printer Light Red, Green and Blue, Bleach Bypass, ENR, Cross-Process | With a film stock, the lab's processes (2026-alpha-0.38.4.22.2): a faint even exposure before the picture (lifting the shadows), print timing in printer points (25 neutral, 12 a stop; more red prints cooler, more blue warmer), silver left in the print (bleach bypass: dense blacks, more contrast, muted colors; ENR: in the shadows only) and a slide film developed as a negative (steep, yellow-green highlights, blue shadows). Default: all off, the printer lights at 25 |
| Filters | Kodak Wratten gelatins and Schott glasses over the lens, in order |

A real lens frames by its own focal length on the film, not by the Cine Camera's field of view: give
the Cine Camera the same focal length and filmback to frame alike (as the test does with 35 mm on 36
× 24 mm). The medium's look (grain, halation, the stock's or tube's colors) reaches MRQ's output
with the pass's **Apply Ray Color Model** on; without it the pass writes linear light through the
real lens. Exposure Stops moves a chosen medium's exposure; a body's own medium keeps the body's
exposure.

The beauty pass is named `Ray`, so `{render_pass}` in the file name format gives `Ray.0001.png`.
Each frame's noise is seeded by its output frame number (`ray_renderer_set_seed`), so a shot
renders the same every time and the noise doesn't sit still from frame to frame. Ray renders each
output frame once, on the last of MRQ's samples for it, with its own rays a pixel; MRQ's temporal
samples give the shutter's open and close, and its spatial samples and high-resolution tiles
aren't used.

## Installing a release

From 1.0.0-rc4 each release has `ray-<tag>-unreal-plugin.zip`: the `RayRenderer` folder with
RayCore already built for Linux and Windows (with the NVIDIA GPU backend and Open Image Denoise)
and macOS (Apple silicon, with Open Image Denoise). Its `INSTALL.md` ([here](INSTALL.md)) takes you through installing it step by step: unzip it, copy
`RayRenderer/` into your project's `Plugins/` folder, and open the project: Unreal compiles the plugin's module, so the
project must be a C++ project (add any C++ class from *Tools > New C++ Class* to a Blueprint-only
one). The release's version is in the plugin's descriptor (`VersionName`).

## Fab

Each release also has `ray-<tag>-unreal-fab-ue5.8.zip`, the plugin as a submission to
[Fab](https://www.fab.com), Epic's store, made and checked by `make_fab_package.py` against Fab's
[technical requirements](https://www.fab.com/technical-requirements) for code plugins (sections
4.3.6 and 4.3.7, as of 2026-09-21): the descriptor's `EngineVersion` (4.3.6.a) and the modules'
`PlatformAllowList` (4.3.6.b), the publisher's copyright notice in every source and header file
(4.3.6.1.b), RayCore and its licenses (Ray's, Open Image Denoise's, oneTBB's) under
`Source/ThirdParty/` (4.3.7.3.d), `Resources/Icon128.png`, no `Binaries/` or `Intermediate/`
(4.3.7.3.a), paths under 170 characters (4.3.7.3.c) and no `.exe` or `.msi` (4.3.6.1.e). Fab
builds the plugin's binaries itself with `RunUAT BuildPlugin`; RayCore is prebuilt, which Fab allows
for code that uses no Unreal Engine source (4.3.6.1.a). Make one from a checkout, and build it with
BuildPlugin to check it compiles without warnings:

```sh
integrations/unreal/stage_raycore.sh
integrations/unreal/make_fab_package.py --plugin integrations/unreal/RayRenderer --engine 5.8 \
    --version <tag> --out ray-fab.zip --build-with ~/UnrealEngine
```

The descriptor's `FabURL` (4.3.6.c) is the product's ID in the publisher portal, known only once the
product is made there: pass it with `--fab-url` for later versions. Fab installs plugins as engine
plugins, builds them for the three latest engine versions and reviews them in the latest; the plugin
is developed and tested with 5.8.4.

## Building

The plugin links RayCore, which isn't committed: stage it first, from a Ray checkout,

```sh
integrations/unreal/stage_raycore.sh
```

which builds RayCore with CMake, with Open Image Denoise (`RAY_OIDN`; `RAY_OIDN=OFF
stage_raycore.sh` leaves it out), and with the GPU backend if `RAY_CUDA=ON` is set (2026-alpha-0.38.5.4;
the CUDA toolkit is needed to build it, and `RAY_CUDA_HOST_COMPILER=g++-12` where nvcc wants an
older compiler; the GPU code goes inside RayCore, and from 1.0.0-rc4 the CUDA runtime is linked
in, `RAY_CUDA_STATIC_RUNTIME=OFF` copies it beside it instead), and copies `RayCoreApi.h`, `libRayCore.so` (or `.dylib`) and Open
Image Denoise's CPU libraries (its GPU devices are left out) into
`RayRenderer/Source/ThirdParty/RayCore/`. On Windows, run
`integrations\unreal\stage_raycore.ps1` (1.0.0-rc4; `-Cuda` for the GPU backend, from a Developer
PowerShell with nvcc on the PATH), which builds the `RayCore` target with `-DRAY_OIDN=ON` and
copies `RayCore.dll`, `RayCore.lib` and Open Image Denoise's CPU DLLs into
`RayRenderer/Source/ThirdParty/RayCore/lib/Win64/` (and `RayCoreApi.h` into `include/`). Then copy or link `RayRenderer/` into a project's
`Plugins/` folder and build the project as usual; the library is copied beside the plugin's own
binaries. The module checks at start-up that RayCore's interface (`ray_api_version`) is the one it
was built against, and the pass refuses to run if not.

Developed and tested against a source build of Unreal Engine 5.8.4 on Linux (5.5.1 until 1.0.0-rc4).

## Testing

```sh
integrations/unreal/test_mrq.sh [engine dir]        # default ~/UnrealEngine
```

stages RayCore, makes a host project (`integrations/unreal/HostProject/`, never committed) with the
plugin linked in, builds the plugin's module, makes a level, a three-frame level sequence and an
MRQ config with only the Ray pass and a PNG output (`tests/make_mrq_test.py`, run in the editor as
a commandlet), renders the shot headless (`-game -MoviePipelineConfig ... -RenderOffscreen`), and
checks the frames: frame 0 must be `raythrower`'s image byte for byte, frames 1 and 2 must differ
from it only by their own noise, and the AOV passes must be there. Then it makes a level
(`tests/make_mrq_level_test.py`: the box, sphere, cone and floor above, a cine camera dollying in,
the sphere sliding) and renders it with Ray and Unreal's own deferred pass in the same job, and
checks that Ray sees what Unreal does: the sky over each column of the image must end within a
pixel or so of where Unreal's does (0.98 pixels off on average at 320×240), the picture must be as
bright as Unreal's at the same manual exposure (within 12%; 75.4 against 77.7 of 255), the red
plastic, blue and gold materials must come over, and frame 2 must show the motion. A third run puts a Ray Camera (the Summicron 35 mm on Kodachrome 25) on the cine camera
and checks that the real lens renders, its corners falling off. With Open Image Denoise on (4 rays a pixel), Ray's floor must come out as smooth as
Unreal's, and MRQ's multi-layer EXRs must hold the AOVs as 32-bit float layers. It needs Python 3 with Pillow, and a GPU for Unreal's pass.
It isn't in CI (the runners have no Unreal Engine); run it before merging a change here.

Never commit Unreal assets (levels, sequences, configs): the test makes its own each run.
