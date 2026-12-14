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
| 0.36.2 | This plugin: the pass, its settings, and frames into MRQ's outputs | Done: it renders a Ray scene file with that scene's own camera |
| 0.36.3 | The scene from each evaluated frame: meshes, instances, the camera, motion blur | Planned |
| 0.36.4 | Lights, sky and materials | Planned |
| 0.36.5 | Open Image Denoise and multi-layer EXR | Planned |

![The Ray pass and its AOV passes, written by the Movie Render Queue](../../docs/images/unreal/mrq_passes.jpg)

*`scenes/scan_test.ray` rendered through the Movie Render Queue at 480×360, 16 rays a pixel, with
the AOVs on: the beauty pass through Ray's color model, then albedo, world normal and depth (the
depth shown scaled; MRQ's PNG writer clips it at 1, its EXR writer keeps it).*

## Settings

Add **Ray Path Tracer** to a job's settings (under Rendering). It needs no other render pass.

| Setting | Default | What it does |
|---------|:-------:|--------------|
| Scene File | | The Ray scene (`.ray`) to render with its own camera; relative paths are from the project's folder. (From 0.36.3 the level is the scene.) |
| Samples Per Pixel | 16 | Camera rays a pixel, as a stratified grid (the nearest square); 0 keeps the scene's own sampler |
| Max Bounces | 0 | The deepest a ray is traced (and, path tracing, a path's bounces); 0 keeps the scene's |
| Denoise, Denoise Strength | off, 0.5 | Ray's own edge-avoiding denoiser, guided by albedo, normal and depth |
| Apply Ray Color Model | off | Write the picture through the scene's own color model (gamma, tone mapping, film, sensor), as `raythrower` does; an 8-bit output then gets `raythrower`'s bytes exactly. Off, the pass writes linear scene light, which Unreal's outputs encode as they do every pass: best for EXR |
| Export AOVs | off | Also write albedo, world normal and depth as passes of their own: `Ray_Albedo`, `Ray_Normal`, `Ray_Depth` |
| Threads (advanced) | 0 | Threads Ray traces with; 0 is one a processor |

The beauty pass is named `Ray`, so `{render_pass}` in the file name format gives `Ray.0001.png`.
Each frame's noise is seeded by its output frame number (`ray_renderer_set_seed`), so a shot
renders the same every time and the noise doesn't sit still from frame to frame. Ray renders each
output frame once, on the last of MRQ's samples for it; MRQ's own spatial and temporal samples
and high-resolution tiles aren't used yet (motion blur from MRQ's sub-frames comes in 0.36.3).

## Building

The plugin links RayCore, which isn't committed: stage it first, from a Ray checkout,

```sh
integrations/unreal/stage_raycore.sh
```

which builds RayCore with CMake and copies `RayCoreApi.h` and `libRayCore.so` (or `.dylib`) into
`RayRenderer/Source/ThirdParty/RayCore/`. On Windows, build the `RayCore` target and copy
`RayCore.dll` and `RayCore.lib` into `RayRenderer/Source/ThirdParty/RayCore/lib/Win64/` (and
`core/include/RayCoreApi.h` into `include/`). Then copy or link `RayRenderer/` into a project's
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
from it only by their own noise, and the AOV passes must be there. It needs Python 3 with Pillow.
It isn't in CI (the runners have no Unreal Engine); run it before merging a change here.

Never commit Unreal assets (levels, sequences, configs): the test makes its own each run.
