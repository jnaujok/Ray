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
| Material Bake Size | 256 | Pixels a side materials are baked at |
| Auto Exposure, Exposure EV100 | on, 10 | Ray has no exposure of its own, so every light, the sky and emissive surfaces are scaled by one: auto puts a white surface square to the brightest light at about 0.7; off, a pixel is luminance / (1.2 × 2^EV100), Unreal's manual exposure |
| Light Samples, Sky Samples | 4, 8 | Shadow rays a point sends to each area light (rect lights, and lights with a source radius or angle), and to the sky light's sky (0: the sky is only seen) |
| Samples Per Pixel | 16 | Camera rays a pixel, as a stratified grid (the nearest square); 0 keeps the scene's own sampler |
| Max Bounces | 0 | The deepest a ray is traced (and, path tracing, a path's bounces); 0 keeps the scene's |
| Denoise, Denoiser, Denoise Strength | off, Open Image Denoise, 1 | Smooth the grain once the frame is traced (before Ray's color model): Intel's Open Image Denoise (a neural network, on the beauty with albedo and normal beside it), or Ray's own edge-avoiding wavelet filter; a RayCore built without Open Image Denoise uses Ray's own |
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
  diffuse surface's luminance its illuminance / π.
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

The beauty pass is named `Ray`, so `{render_pass}` in the file name format gives `Ray.0001.png`.
Each frame's noise is seeded by its output frame number (`ray_renderer_set_seed`), so a shot
renders the same every time and the noise doesn't sit still from frame to frame. Ray renders each
output frame once, on the last of MRQ's samples for it, with its own rays a pixel; MRQ's temporal
samples give the shutter's open and close, and its spatial samples and high-resolution tiles
aren't used.

## Building

The plugin links RayCore, which isn't committed: stage it first, from a Ray checkout,

```sh
integrations/unreal/stage_raycore.sh
```

which builds RayCore with CMake, with Open Image Denoise (`RAY_OIDN`; `RAY_OIDN=OFF
stage_raycore.sh` leaves it out), and copies `RayCoreApi.h`, `libRayCore.so` (or `.dylib`) and Open
Image Denoise's CPU libraries (its GPU devices are left out) into
`RayRenderer/Source/ThirdParty/RayCore/`. On Windows, build the `RayCore` target with
`-DRAY_OIDN=ON` and copy `RayCore.dll`, `RayCore.lib` and Open Image Denoise's DLLs into
`RayRenderer/Source/ThirdParty/RayCore/lib/Win64/` (and `core/include/RayCoreApi.h` into
`include/`). Then copy or link `RayRenderer/` into a project's
`Plugins/` folder and build the project as usual; the library is copied beside the plugin's own
binaries. The module checks at start-up that RayCore's interface (`ray_api_version`) is the one it
was built against, and the pass refuses to run if not.

Developed and tested against a source build of Unreal Engine 5.5.1 on Linux.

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
plastic, blue and gold materials must come over, and frame 2 must show the motion. With Open Image Denoise on (4 rays a pixel), Ray's floor must come out as smooth as
Unreal's, and MRQ's multi-layer EXRs must hold the AOVs as 32-bit float layers. It needs Python 3 with Pillow, and a GPU for Unreal's pass.
It isn't in CI (the runners have no Unreal Engine); run it before merging a change here.

Never commit Unreal assets (levels, sequences, configs): the test makes its own each run.
