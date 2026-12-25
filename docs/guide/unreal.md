# Ray in Unreal Engine

The **Ray Path Tracer** plugin adds Ray to Unreal Engine 5's Movie Render Queue as a render pass.
As the Movie Render Queue steps through a Sequencer shot, Ray builds its own scene from the level
(meshes, lights, the sky, materials and the camera), renders each frame, and hands the pixels back.
Unreal's image and video writers, file naming and render farm support then work as they do for
Unreal's own passes. Ray renders offline: there is no live viewport.

<img src="../images/unreal/mrq_lit.jpg" alt="A test level rendered by Unreal's own pass (left) and the Ray pass (right) in the same Movie Render Queue job" width="720">

*Unreal's own render (left) and Ray's of the same level, in one Movie Render Queue job. Ray traces
what Unreal's raster leaves out: the glowing cube and the gold ball reflected in the floor.*

The plugin is developed and tested with Unreal Engine 5.8.4 (5.5.1 until 1.0.0-rc4).

## Installing the plugin

The easy way (from 1.0.0-rc4): download `ray-<version>-unreal-plugin.zip` from the
[Releases page](https://github.com/jnaujok/Ray/releases). It holds the `RayRenderer` plugin with
RayCore, Ray as a library, already built for Windows and Linux (both with the NVIDIA GPU backend)
and macOS (Apple silicon). Unzip it and follow its `INSTALL.md`, which goes step by step: in short, copy the `RayRenderer`
folder into your project's `Plugins/` folder. Unreal compiles the plugin's own code when the project opens, so the project
must be a C++ project: in a Blueprint-only project, add any C++ class first (*Tools > New C++
Class*).

To build it yourself, the plugin is in Ray's source, in `integrations/unreal/RayRenderer/`. It
links **RayCore**, which has to be built and staged into the plugin first. On Linux or macOS, from
a Ray checkout:

```sh
integrations/unreal/stage_raycore.sh                       # CPU and Open Image Denoise
RAY_CUDA=ON integrations/unreal/stage_raycore.sh           # with the NVIDIA GPU too
```

On Windows, from a Developer PowerShell:

```powershell
integrations\unreal\stage_raycore.ps1            # CPU and Open Image Denoise
integrations\unreal\stage_raycore.ps1 -Cuda      # with the NVIDIA GPU too (nvcc on the PATH)
```

Then copy (or link) the staged `RayRenderer` folder into your project's `Plugins/` folder, and open or
build the project as usual. Unreal compiles the plugin and copies RayCore beside it. In the editor,
check that **Ray Path Tracer** is enabled under *Edit > Plugins*.

At start-up the plugin checks that RayCore is the version it was built for, and refuses to render
if not, so restage RayCore after updating Ray.

## Rendering a shot

1. Open the Movie Render Queue (*Window > Cinematics > Movie Render Queue*) and add your level
   sequence.
2. Open the job's settings. Under **Rendering**, add **Ray Path Tracer**. It needs no other render
   pass, so you can remove Unreal's Deferred Rendering.
3. Add an output (PNG, EXR or video) as usual. The pass is named `Ray`, so `{render_pass}` in the
   file name format gives `Ray.0001.png`.
4. Render, locally or on Unreal's render farm.

For motion blur, set the **Anti-aliasing** setting's **Temporal Sample Count** above 1: Ray reads
where everything is as the shutter opens and closes, and blurs between them. Ray traces its own
rays a pixel, so the Movie Render Queue's spatial samples and high-resolution tiles aren't used.

## The pass's settings

| Setting | What it does |
|---------|--------------|
| Scene Source | **Level**: build Ray's scene from the level each frame. **Ray Scene File**: render a `.ray` scene instead, with its own camera |
| Samples Per Pixel | Rays a pixel (16 by default). More is cleaner and slower |
| Light Samples, Sky Samples | Shadow rays toward each area light and the sky light. Soft shadows need more |
| Emissive Light Samples | Lets emissive meshes light the level as lamps of their own shape (0: they glow but light nothing) |
| Indirect Bounces | Light bounced between surfaces, so colors bleed and shadows get fill light (0: off) |
| Path Tracer | Trace with Ray's path tracer instead: light bounces everywhere, Max Bounces times |
| Device | **CPU**, an NVIDIA **GPU**, **both**, or a **Render Farm** (1.7.2). The GPU needs RayCore staged with `RAY_CUDA=ON` |
| Farm Name, Farm Priority, Farm Engines | With Render Farm: which farm, this render's share of machines that have other renders too (1 to 10), and machines to ask by address |
| Denoise, Denoiser | Smooth the grain: Open Image Denoise, Ray's own, or NVIDIA's OptiX on the GPU |
| Auto Exposure, Exposure EV100 | Ray's brightness: automatic, or Unreal's manual exposure |
| Apply Ray Color Model | Write the picture through Ray's color model (film, tone mapping). Off writes linear light, best for EXR |
| Export AOVs | Also write albedo, world normal and depth. With a multilayer EXR output they become layers of one file |

The plugin's [README](../../integrations/unreal/README.md#settings) lists every setting.

## Rendering on Ray's farm

With Device set to **Render Farm**, Ray's part of the shot is traced by the machines on your network
that run `rayengine --serve` ([Rendering on a farm](rendering.md) says how to set them up); Unreal,
and its own passes, still run on your machine. Put the farm's key in your own key file, as for
`raythrower`. Each frame is the same image as the CPU's, and the log says how many threads on how
many machines it had. With no engine to be found, the frame is traced on your CPU, the log says why,
and the farm is tried again half a minute later. This isn't Unreal's own render farm support, which
shares out whole shots.

## What comes over from the level

- **Meshes:** static meshes, instanced meshes and skinned meshes (posed each frame), with their UVs.
  Nanite meshes come over as their fallback mesh. In a cooked build, a mesh needs Allow CPU Access.
- **Materials:** baked by Unreal's material baker into base color, metallic, roughness, normal and
  emissive maps, and worn as Ray's PBR material. Masked and translucent materials come over as
  opaque.
- **Lights:** directional, point, spot and rect lights in their own units, with their color,
  temperature and soft-shadow size, and the sky light as Ray's sky.
- **The camera:** where the Movie Render Queue renders from, and its field of view.

Each frame's scene is saved as `frame.ray` under `Saved/RayRenderer/` while the shot renders.
Open it with `ray-editor` or `raythrower` to see exactly what Ray was given.

## The Ray Camera

Add a **Ray Camera** component to a Cine Camera actor, and the Ray pass sees through one of Ray's
real cameras instead of an ideal pinhole: a camera body, a lens traced element by element, and a
film stock, camera tube or digital sensor (see [Cameras, lenses and film](cameras.md)). Focus and
aperture can follow the Cine Camera's, so Sequencer's focus pulls carry over. A real lens frames by
its own focal length on the film: give the Cine Camera the same focal length and filmback so the
two frame alike. Turn on the pass's **Apply Ray Color Model** to see the film's grain and colors.

<img src="../images/unreal/ray_camera.jpg" alt="Unreal's Cine Camera, and the Ray Camera with a Summicron on Kodachrome and as the BBC's Pye Mk III" width="720">

## When something looks wrong

- **The frame is black, or Ray reports an error:** check the Output Log for `LogRayRenderer`.
- **The GPU isn't used:** the log says why (RayCore staged without CUDA, or something in the scene
  the GPU can't render), and the frame renders on the CPU instead.
- **Too grainy:** raise Samples Per Pixel, or turn on Denoise.
- **Too dark or too bright:** turn off Auto Exposure and set Exposure EV100 to match the level's
  post-process volume.
- **Look at `frame.ray`:** rendering it with `raythrower` shows what Ray saw, outside Unreal.
