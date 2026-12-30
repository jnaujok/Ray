# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions up to
0.2.0 followed [Semantic Versioning](https://semver.org/spec/v2.0.0.html); from 2026 they are named
for the year, the stage and a number (`2026-alpha-0.3`).

Every change that alters rendered output shows its before and after images here.

## [Unreleased]

### Changed

- **Ray's code is in two parts (3.3.2), the first steps toward a scene library that Ray and Wave share.** Nothing it
  renders changes: every picture is byte for byte 3.3.1's.
  - **`scene_core`** reads and describes a scene, traces a ray through it and finishes a picture: loaders, shapes,
    materials, lights, lenses, settings, photons, color models, the flattened scene and `core/shared`. **`ray_render`**
    drives Ray's own render: tiles, tasks, the farm, the choice of device and the GPU backend. `ray_core` is the two
    together, so programs link it as before. No files moved.
  - **The line is kept by the build.** `format_test` and `shared_test` now link `scene_core` alone, and the new
    `lint_core_line` test fails if one of its files includes one of `ray_render`'s headers. The checks that need the
    render driver (the wire, the farm, tasks and engines, the choice of device) are in the new `driver_test`.
  - **`CPictureFinish`** is new: the order a traced picture is finished in (denoiser, flare, filters, bloom, color
    model), which was inside `CTaskMaster::TraceScene`, for any renderer to call.
  - The devices' names moved from `RenderBackend.h` to `DeviceNames.h`, the only thing the scene side
    needed from the render side to link.

### Fixed

- **A test of GPU and CPU threads sharing a picture no longer depends on timing.** Its scene is so small that on a busy
  machine the CPU threads could finish it before the worker that stands in for the GPU had started, and
  `ray_stream_format` failed. The picture was right each time. The threads' first tiles now wait for that worker.
  Only the test changed, not Ray.

## [3.3.1] - 2026-12-29

Everything since 1.8.7: the 2.x and 3.x series.

### Added

- **Ray 3.3 is a full release on GitHub**, with signed Windows installers and downloads for Linux, macOS and Unreal
  Engine. Its notes (`docs/releases/3.3.md`) cover 2.x and 3.x. Like 1.8.7 it was built by `release.yml`'s steps on
  Jeffrey's own computers, with the macOS programs cross-compiled on Linux.
- **The torture test has the surfaces of 3.x (3.3.1).** `tools/add_surfaces_to_torture.py` puts them in: an old brick
  pillar at the right with a copper knob, cut smooth from a coarse cage, on its cap; at the left an oak stump with bark, wearing a
  mop of limp hair that pushes itself apart (`push`) at `"detail": "auto"`, with a blue ball that has swung into it; and in
  front a boulder of layered rock. Everything is cut as finely as it is seen. Its reference render, preview, full-size
  image and ray counts are regenerated: it casts 3.8% more rays than 2.2.0's at 160×120, for the new surfaces. The full-size picture took 17 minutes (1,041 s of tracing) with
  16 threads on pico-dev. The GPU check of this scene with Ray's own integrator now takes 100 rays a pixel: at 25, glints on
  single hairs were noise that differed.

  ![The torture test before (2.2) and after (3.3.1): look for the pillar at the right edge, the stump at the left, and the boulder at the bottom left](docs/images/changelog/torture-surfaces.png)

- **Bark, rock and brick (3.3.0).** Nine ready-made surfaces whose color, roughness and heights are made of the same
  patterns, so they line up: `red-brick`, `old-brick`, `cobblestone`, `fieldstone`, `oak-bark`, `pine-bark`,
  `layered-rock`, `rough-rock` and `cracked-earth`. Name one in a mesh's `materials` and again in its `displacement`:
  `{ "preset": "oak-bark" }`. They are in real sizes, in meters.
  - `"size": 2` beside a preset makes all of it twice as large, its depth too. `seed`, `origin`, `axis` and
    (for bricks) `solid` also apply to every pattern in it. `size` works with the older presets as well.
  - Three new textures for heights and colors: **`bricks`** (courses that run on around a wall's corners, or follow a round
    chimney), **`strata`** (uneven, folded beds of rock) and **`bark`** (long plates, deep furrows and
    cracks across). On the CPU and the GPU.
  - New: `scenes/relief_test.ray` (`tools/make_relief_scene.py`).

  ![An old brick wall and a well, an oak and a pine, a cliff, a boulder and a stone wall, all from presets](docs/gallery/images/a3.3.0-relief.jpg)

  ![The nine presets](docs/gallery/images/a3.3.0-presets.jpg)

- **Detail where it shows (3.2.0).** A mesh's `"subdivision": {"size": 2}` cuts its surface by how it looks in the picture: no
  triangle edge longer than that many pixels, small ones up close and large ones far off. A long wall or a street
  no longer needs millions of triangles everywhere to look real where the camera is near it.
  - **No gaps** where fine meets coarse: the coarser side takes the finer one's points into its edges. The tests
    count the open edges of nine cuts: none.
  - **The same for a whole film.** The camera's whole path (and the object's, and each copy's) is looked at once,
    and each part is cut for the nearest it is ever seen, so nothing changes from frame to frame and nothing shimmers.
  - Works with sharp and partly sharp edges, faces of any number of corners, `displacement`, moving meshes,
    copies (`instance`) and characters, which are cut all over as finely as their nearest part needs. What the
    camera never looks at is cut up to eight times more coarsely; it still casts shadows and shows in mirrors.
  - Not for a mesh that `fur` grows on or that is part of a `csg`: those say so and ask for `levels`.
  - **Less memory for every mesh.** The points that triangles share are kept once on the GPU, and what a cut mesh was
    made of is no longer kept twice. A displaced wall of 8.4 million triangles takes 2.2 GB of main memory in place
    of 6.2 GB, and now renders on a 4 GB card, where 3.1.0 ran out. Images are the same and speed is not lower
    (`docs/performance.md`).
  - New: `scenes/detail_test.ray` (`tools/make_detail_scene.py`).
  - The torture test is unchanged: this goes into it when the 3.x series is done.

  ![A cobbled street between stone walls, all cut to the same fineness in the picture](docs/gallery/images/a3.2.0-detail.jpg)

  ![The same street cut coarsely, so the triangles show: small in the distance, large in the world, the same size in the picture](docs/images/changelog/3.2.0-triangles.jpg)

- **Surfaces pushed out by a texture (3.1.0).** A mesh's `"displacement"` moves each point of it along its normal
  by a texture's value there, when the scene loads. A bump map only changes how a surface is lit; this changes
  its shape, so bricks stand out from a wall's outline and drop shadows into the mortar. A mesh without one renders byte
  for byte as before.
  - **Any texture or image**, with a `depth` in scene units (which can be a texture too, or less than 0 to push
    in) and the `middle` value that stays where it is. The mesh is cut finer first by its `subdivision`; `"scheme":
    "linear"` keeps its flat faces.
  - **No cracks.** Every point is pushed once, one way, by the average of what the texture says on each side of a
    seam. The tests count the open edges of a ball and a mug wrapped in an image: none.
  - **Sharp edges stay sharp** where a flat mesh's faces meet at more than 30° (`creaseAngle` changes it), and its
    sides move out by the full depth, as a box grows.
  - **Colors line up.** The mesh's textures are read where the surface was before it was pushed, so a color and a
    height made from the same pattern lie on each other, however a character is bent.
  - 16-bit gray PNG files keep all their steps for heights, and heights are read from an image smoothly, without
    steps between its pixels.
  - Characters are bent first, then smoothed, then pushed out, and fur grows on the result.
  - Rays, shadows, bounce light and the GPU see plain triangles: the GPU's image of the new scene matches the
    CPU's at 77 dB.
  - New: `scenes/displacement_test.ray` (`tools/make_displacement_scene.py`).
  - The torture test is unchanged: this goes into it when the 3.x series is done.

  ![A boulder, a cobbled block, a brick chimney, a hammered ball and a waving figure in scales, all pushed out of plain meshes](docs/gallery/images/a3.1.0-displacement.jpg)

  ![The same cobbles on a ball as a bump map, with a smooth outline, and as a displacement, with a rough one](docs/images/changelog/3.1.0-bump.png)

- **Smooth surfaces from coarse meshes (3.0.0).** A mesh's `"subdivision"` makes its faces a cage and cuts a
  smooth surface from it by Catmull and Clark's rule, the way animated films and Blender do. `"subdivision":
  3` cuts each face in four three times. A mesh without one renders byte for byte as before.
  - **Faces with any number of corners**, given in the scene or read from an OBJ, PLY or Blender file. glTF
    and STL files hold only triangles, so pairs that were one four-sided face are joined again
    (`joinTriangles`).
  - **Sharp and partly sharp edges and points:** `creases` and `corners` in the scene, the creases a `.blend`
    holds, the `t crease` and `t corner` lines OpenSubdiv's OBJ files have, or every edge that bends by more
    than a `creaseAngle`. Open borders stay borders, with round or kept corners.
  - **The surface itself, not a guess at it.** Each point is moved to where endless cutting would put it, with
    the surface's own normal there, so a coarse cut's points lie on a fine cut's to rounding. Against
    Blender 4.0's subdivision (Pixar's OpenSubdiv), seven test shapes agree to 2.4e-7, single precision's
    rounding, but for a few points of two of them that Blender works out approximately (up to 6e-4).
  - **Characters are bent first and smoothed after**, so a pose can't show the cage's corners. Fur grows on the
    smooth skin, moves with it, and meets it.
  - Surface coordinates are smoothed with the surface, and stay straight along a seam, without cracks.
  - `"scheme": "linear"` cuts the faces and leaves the shape, for what is to come in 3.1.
  - Rays, shadows, bounce light and the GPU see plain triangles: the GPU's image of the new scene matches the
    CPU's at 85 dB. The mesh is cut on every core when the scene loads; up to 100 million triangles.
  - New: `scenes/subdivision_test.ray` and `scenes/models/mug.obj` (`tools/make_subdivision_scene.py`), and
    `scenes/models/blend_creased.blend`.
  - The torture test is unchanged: this goes into it when the 3.x series is done.

  ![Coarse meshes at the back and the smooth surfaces cut from them in front: cubes, a jack, a mug, a sheet and a figure](docs/gallery/images/a3.0.0-subdivision.jpg)

  ![A waving wooden figure, its triangles showing at the left and smoothed at the right](docs/images/changelog/3.0.0-figure.png)

- **Snow on the roadmap.** Two sets of work: snow that lies and falls in 3.4 and 3.5 (a sparkling snow
  material, drifts, snow on things, tracks, flakes, a winter sky), and snow that flies in 5.5 (powder and
  spindrift). In `docs/roadmap.md` and the gallery's coming releases; nothing in Ray changes yet.
- **The gaps in fur (2.3.1).** Four things 1.8 left open:
  - **Hairs push each other apart.** `"push"` in a fur's `motion` gives each hair that is worked out room of
    its own, so limp hair stays full where it fell into itself. Off (`0`) unless given.
  - **Moving fur meets what moves:** `animated` objects, characters whose pose plays, and the other parts of
    what carries it, so the fur of an arm meets the body. A frame still comes out the same whichever frames
    were made before it, on threads and engines. Not met: other fur, and instances of a mesh whose pose
    plays.
  - **`"detail": "auto"`** grows only as many hairs, each as much wider, as the camera can tell apart, chosen
    again at each frame. Six furs 160 units away: 727 MB before, 41 MB after, 3.64 s before, 1.97 s after,
    with the brightness within 0.05%.
  - **Millions of hairs on the GPU.** A backend gets only a grown hair's points, 12 bytes each, and works its
    pieces out when a ray meets them. Three million hairs ran out of memory on a 4 GB card; they now render,
    and so do four million.
  - New: `scenes/fur_touch_test.ray` and `scenes/fur_detail_test.ray` (`tools/make_fur_scene.py`).
  - The torture test's scene is unchanged: these go into it with the 3.x features. Its small render is the
    same as before.

  ![Two balls of limp hair, the second pushing itself apart, and a ball that has swung through a fringe](docs/gallery/images/a2.3.1-touch.jpg)

  [The same as a film](docs/gallery/images/a2.3.1-touch.mp4) (960×640, on the GPU).

  ![A row of furry balls going off into the distance](docs/gallery/images/a2.3.1-detail.jpg)
- **Mosswick walks (2.3.0).** The furry monster of 1.8.6 has a skeleton of 17 joints and a walk, a waddle
  on feet and knuckles, made by a script as his body and groom are (`tools/make_monster_walk.py`, which
  writes `scenes/models/mosswick.glb`). At rest he is just as `monster_test.ray` has him, and the same
  painted pictures groom him. Nothing in Ray itself changes in this step.
  - With `bog`, the script also writes a film: his walk through a misty bog at dusk, by a pool that mirrors
    him, among reeds, dead trees and fireflies, with motion blur. 144 frames at 1280×720 and 24 a second.
    It and the bog's models are written on demand and aren't in the repository.
  - New: `scenes/monster_walk_test.ray`.
  - The torture test is unchanged: this step adds a model and scenes, not a feature.
  - From here on the torture test is rendered once, when a series of versions is done, instead of at each
    minor version (`CLAUDE.md`).

  ![Mosswick walks past a pool in a misty bog at dusk](docs/gallery/images/a2.3.0-mosswick.jpg)

  [The film](docs/gallery/images/a2.3.0-mosswick.mp4) (1280×720, on the GPU).
- **Fur on a character that moves (2.2.0).** `fur` can grow on a mesh whose pose plays. Its hairs are
  planted and groomed once, on the skin at rest; each then stays on its own spot of its own face and turns
  as the skin round it does, so fur neither slides nor flickers. With a `motion`, the hairs worked out as
  rods are pulled along by their roots, so the fur lags and swings with a stride, and they are kept out
  of the body as it bends. On the CPU and the GPU, blurred with the skin while the shutter is open, and in
  `animated` and `moving` objects.
  - A carrier of such fur needs no `pivot`: it turns about the middle of the character at rest.
  - Not yet: swinging within the time the shutter is open (the hairs go on with the skin in the shape
    they have at the frame), and hairs that meet another character whose pose plays.
  - On the GPU, more than 2.5 million pieces of hair are built into several of OptiX's trees. Building
    one tree of the three figures' first test took more memory than a 4 GB card has.
  - New: `scenes/furred_test.ray` (`tools/make_mannequin.py`).
  - Fixed: a scene with an `animated` object whose parts have a picture on them (a texture, or one that
    grooms fur) couldn't go to a later frame unless Ray was started in the scene's own folder. The parts
    now carry their pictures from frame to frame.

  ![Three figures in fur: one walks in, one walks on the spot, one waves](docs/gallery/images/a2.2.0-furred.jpg)

  [The same as a film](docs/gallery/images/a2.2.0-furred.mp4) (960×600, on the GPU).
  - In the torture test the waving figure has a head of ginger hair, which swings as it is carried along,
    turns and waves. Rays cast: +0.01% against 2.1.2. The full-size image took 1,309 seconds on
    pico-dev's 16 cores, shared with other work, so that isn't a speed to compare.

  ![The torture test's figure before and after](docs/images/changelog/2.2.0-torture.png)

  Look for the hair, which grows only on the crown of its head.
- **Characters that go places, and from one animation to the next (2.1.2).** A mesh whose pose plays can be
  one of the parts of an `animated` object, so it walks while the object's keys carry it, or of a
  `moving` one. A pose's `next` lists the animations it goes on to: each takes over from a frame of its
  own, blended over a few frames (`"blend"`, 8 unless given) joint by joint, so a walk settles into a
  wave without a jump. On the CPU and the GPU, with motion blur.
  - Without a `pivot`, an `animated` object turns about the middle of such a character at rest, so its
    turning point doesn't wander with its arms and legs.
  - `ray-editor`'s view draws the parts of an `animated` object, where they are at the scene's frame, and
    a character in its pose. It drew only a box round them.
  - Still refused: a playing pose inside a `csg`.
  - New: `scenes/arrive_test.ray` (`tools/make_mannequin.py`).

  ![A wooden figure walks in, turns and waves, while a smaller one crosses behind it](docs/gallery/images/a2.1.2-steps.jpg)

  [The same as a film](docs/gallery/images/a2.1.2-arrive.mp4) (960×600, on the GPU).
  - In the torture test the waving figure is now carried along and turned by an `animated` object while
    its walk blends into the wave, with motion blur. Rays cast: +0.00% against 2.0.1. The full-size
    image took 1,557 seconds on pico-dev's 16 cores, shared with the other checks, so that isn't a
    speed to compare.

  ![The torture test's figure before and after](docs/images/changelog/2.1.2-torture.png)

  Look for the arms and hands, which streak where they swing fastest.
- **Motion blur for moving characters (2.1.1).** With the animation's `shutter` open, a pose that plays is
  bent several times over the time it is open (`"steps"`, 16 unless given), and each ray meets the
  shape of its own time, so a swinging arm streaks and a planted foot stays sharp. Instances blur with
  their mesh, also while an `animated` object carries them. On the CPU and the GPU, which agree to 5
  levels in 255 at the worst pixel of the new test scene.
  - A pose that isn't changing is kept once, so it costs nothing more.
  - Not on the GPU yet: a character that glows while it blurs, as for other moving lamps.
  - New: `scenes/stride_test.ray` (`tools/make_mannequin.py`).

  ![A wooden figure striding, its legs streaked, and one waving](docs/gallery/images/a2.1.1-stride.jpg)
- **Characters that move (2.1.0).** A `pose` takes a `"play"`, so a glTF model's animation goes on from
  frame to frame of the scene's: `"loop"` starts it again when it ends, and `"once"` stops there. A
  `speed` makes it faster, slower or backwards, and `start` is the frame it starts at. Threads, engines
  and the GPU all draw it, and engines are still sent only each frame's number: every one bends its own
  copy, and a frame is byte for byte the same rendered alone or in a run.
  - Instances of the mesh move with it. Fur can't grow on a playing mesh yet, and it can't go in an
    `animated` object yet.
  - New: `scenes/play_test.ray` (`tools/make_mannequin.py`).

  ![Wooden figures walking and waving, and a puppet talking](docs/gallery/images/a2.1.0-characters-poster.jpg)

  [The play test as a film](docs/gallery/images/a2.1.0-characters.mp4) (960×600, on the GPU, its second played three times).
- **Faces: morph targets (2.0.1).** A glTF model's morph targets (Blender's shape keys: a smile, an open
  mouth, a blink) move its points before its skeleton does. Their weights come from the pose's
  animation, from the file, or from the scene, by name or in the file's order:
  `"pose": {"morphs": {"smile": 1, "blink": 0.5}}`. On the CPU and the GPU.
  - The bent shapes agree with Blender's to a millionth of the model's size.
  - New: `scenes/face_test.ray` and its puppet's head (`tools/make_puppet.py`).
  - Not read: targets on a Draco-compressed mesh, which a pose that needs them refuses.

  ![Six faces of one wooden puppet](docs/gallery/images/a2.0.1-faces.jpg)
- **The torture test has two characters:** a wooden figure waving from the right end of the mirror's
  frame, and a puppet's head on the floor at the right, part way through its `Talk` animation. Its
  reference render, preview and full-size image are regenerated. It casts 2.0% more rays than 1.8.6's at 160×120, for the extra polished wood. The full-size picture
  took 31 minutes (1,861 s of tracing) on pico-dev's 16 threads, shared with other work.

  ![The torture test at 1024x768, with the two characters](docs/images/torture_test.png)
- **Characters in poses (2.0.0, the first step of 2.x).** A glTF mesh with a skeleton takes a `"pose"`:
  one of the file's animations, by name or number, and a time in it
  (`"pose": {"animation": "Walk", "time": 0.25}`). The skin is bent as the scene loads, its normals
  with it, by any number of joints a vertex and step, linear or cubic spline keys. It works on the CPU
  and the GPU.
  - Textures read in space (wood, marble, layer lines) stay with the skin, on both.
  - `fitSize` and `align` measure the model at rest, so a pose doesn't resize or lift it.
  - Without a `pose` a skeleton is left out as before, so existing scenes render the same.
  - The bent shapes were checked against Blender's: Cesium Man's walk agrees to a millionth of his
    size, and the Fox's three animations to a hundred-thousandth of its.
  - New: `scenes/pose_test.ray` and its figure (`tools/make_mannequin.py`), and
    `scenes/khronos_poses.ray`, with models from `tools/fetch_khronos_models.sh`.

  ![A wooden figure at rest, walking and waving](docs/gallery/images/a2.0.0-mannequin.jpg)
- **The render engine in a container** (1.8.8), for a farm that is up in minutes on a cluster or AWS and
  scales by itself. `packaging/container/` has a Dockerfile (an 88 MB image of `rayengine` and
  `raythrower`, which is given its farm key when it starts and never holds one), a Compose file,
  Kubernetes files with an autoscaler and network rules, a script that renders a scene on a cluster from
  any machine with `kubectl`, and a CloudFormation template for Amazon ECS on Fargate, with a guide.
  Tried on Docker, with an engine added and one removed in the middle of a render, and on a one-machine
  Kubernetes, where a render took the farm from 1 engine to 4 and its end back to 1: both pictures were
  byte for byte the threads' own. The AWS template passes `cfn-lint` but hasn't been run on AWS.
- **`dns:<name>`** in `raythrower --engines` and `RAY_ENGINES` (so in the editor and Unreal too) uses the
  engine at every address a name has, and looks it up again every 3 seconds, for engines that come and
  go. `serve_test.py` checks it.
- **The roadmap goes on to 2.x, 3.x, 4.x and 5.x** (`docs/roadmap.md`): animated characters, then
  displacement and subdivision surfaces, then oceans and moving water, then explosions, flame and
  fluid flow, each broken into steps. The gallery's "Coming releases" lists them. No code changed.
- **Ray 1.8.7 is a full release on GitHub**, the first since 1.7, with signed Windows installers and
  downloads for Linux, macOS and Unreal Engine. Its notes (`docs/releases/1.8.7.md`) cover hair and fur
  from 1.8.1 on. It was built by `release.yml`'s steps on Jeffrey's own computers rather than on GitHub,
  with the macOS programs cross-compiled on Linux.
  The notes say that a farm mixing Windows and Linux can differ from one machine's picture in a few
  pixels: 310 of the full-size torture test's 786,432, by at most 10 steps of 255, cause not yet known.

### Changed

- **Fur with a `motion` looks a little different where it touches something that moves (2.3.1),** since it
  now meets it. Of the test scenes, `monster_walk_test.ray` and `fur_motion_test.ray` change, and their
  references with them. Working out Mosswick's fur for one frame takes longer (3.0 to 5.5 s here).

  ![The walking monster and the three moving furs, before and after](docs/images/changelog/2.3.1-moving-fur.png)

  Look at the fur of Mosswick's arms and tail against his body, and at the middle ball's right side, where
  its long hair now lies against the spinning ball.
- **Dense fur renders faster on the GPU (2.3.1).** OptiX grows its boxes with the distance a ray starts from,
  so rays from far off tested almost every hair. They now look for hairs from close by. A million
  hairs at 300×200 took 204 s and take 5.0 s; `fur_test.ray` at 600×400 went from 63.8 to 7.2 s.
  `monster_test.ray` got 7% slower (4.77 to 5.12 s).
- **GitHub Actions does far less by itself.** The seven jobs that ran on every push, and again on
  every pull request, used about 50 minutes of build time a run. A pull request now gets one Linux build
  and the tests labelled `smoke` (`RAY_CI_SMOKE` in `tests/CMakeLists.txt`, `ctest --preset smoke`);
  pushes, merges to `main` and changes to documentation alone run nothing. The other platforms, the
  sanitizers, the CUDA build and the scene editor moved to `full.yml`, which runs only by hand. The
  full suite runs locally before a merge, as before (`ctest --preset full`). `release.yml` is
  unchanged.
- The checks of hair and fur moved from `ray_stream_format` to a test of their own, `hair_checks`, and
  the furry monster's round trip is left out of `smoke`, so GitHub's quick check spends little on hair.
  The full suite runs both.
- **The engine's guide has the whole of a Windows service's setup,** from making the farm key to
  checking that the engine runs, and says which prompt each step needs. The 1.7 release was tried on
  a real Windows 11 PC for the first time: the service installed, started, stopped and started again,
  a render through it on that PC was byte for byte the threads' own, and masters with no key or
  another were turned away.

### Fixed

- **An engine in a container starts a thread for each CPU it may use,** not for each the machine has,
  and judges whether another render fits by the memory it may use. Held to 4 CPUs of a 64-CPU machine
  it ran 64 threads before. `raythrower`, the editor and scene loading count CPUs the same way. Limits
  are read from Linux control groups (version 2), a systemd unit's among them.
- **The torture test's green glass box no longer rests exactly on the floor.** Its base and the floor
  were at the same height, so for a ray inside the glass near its base, rounding decided which of the
  two it hit. That left pale patches in the glass, and since Windows and Linux sometimes round a
  sine or cosine differently in its last digit, it was also most of why a farm of both differed in a
  few pixels. The box now sits 0.01 higher. At 1024×768 with a 2×2 grid of samples, 40 pixels differ
  between the two systems instead of 262, all of them on or beside the teapot (not traced yet); at the
  reference's 160×120, 1 instead of 7. Only the scene changed, not the tracer.

  ![The green glass box before and after: with pale patches at its base and top, and green all through](docs/images/changelog/torture-glass-box.png)

  *Look at the base and the top of the glass: the pale patches are gone.* The full-size render took
  12 min 13 s on pico-dev's 16 threads while other work ran there. `tests/reference/renders.tar.gz`
  (`torture_test.raw` only), its preview and `docs/images/torture_test.png` are regenerated; its rays
  are 0.2% fewer than 1.8.6's.
- The release gallery shows the lifted glass box as an update after 1.8.7, whose own picture stays.
- The guides promised that a farm's image is byte for byte the threads' own. They now say that this
  needs the same build on every machine, and that Windows and Linux together can differ in a few
  pixels.
- The getting started guide said that the Windows programs aren't signed; they are, from 1.0.0.

## [1.8.7] - 2026-12-26

Hair and fur on the GPU, so the torture test, its furry monster included, renders there again.

### Added

- **The `hair` material on the GPU:** both models (Chiang's and Kajiya and Kay's), each hair's own
  scattered ray, light from behind a strand, and the rays aimed at the bright parts of a sky image.
  The snapshot carries hair now, and the sky's aiming table with it.
- **Fur on the GPU:** round fur, still or moving, and fur colored through its skin
  (`"coords": "skin"`): the snapshot carries each hair's root, where its textures are read.
- `tools/gpu_check.py` has five new cases (`hair_path`, `hair_own`, `fur_own`, `monster_own`,
  `fur_motion_own`), and its three torture cases run again; all 121 cases pass. A hair is thinner
  than a pixel, so single pixels differ as noise does (25 to 31 dB) while the light matches: the
  GPU's brightness is within 0.07% of the CPU's in every hair and fur case, and the new cases hold
  it within 0.5%. Averaged over 8 by 8 pixels the pictures match at 43 to 50 dB.
- **The full-size torture test on the GPU** (1024×768, the adaptive sampler at 16 to 100 rays, Ray's
  own integrator) took 3,530 s (59 minutes) of tracing on pico-dev's laptop RTX 3050 and matches the
  CPU's picture at 53.0 dB. pico-dev was in its quiet power profile, which holds the card back, so
  this is not a time to set beside 0.39.5's 1,899 s. The release gallery's torture list has the
  GPU's picture.

  ![The full-size torture test on the CPU and on the GPU, and the furry monster on its mirror frame enlarged from each](docs/images/changelog/1.8.7-torture-cpu-gpu.jpg)

  The CPU's picture is on the left and the GPU's on the right; look at the monster's fur, enlarged
  below, which has the same color, shading and shadow in both.

  ![Mosswick rendered on the CPU and on the GPU](docs/images/changelog/1.8.7-monster-cpu-gpu.png)

### Fixed

- **Strands on the GPU no longer shadow themselves falsely.** OptiX's curve test reports hits that
  aren't there for a ray that starts inside a curve, which left curled strands lit from behind at
  less than half their brightness. A ray that leaves a strand light passes through now ignores its
  own strand until it is out of it. Opaque curves are unchanged.
- A shape on the GPU that grows no hair was read as growing it at the first root once any fur with
  skin colors was in the scene, which put other shapes' textures in the wrong place.

### Not yet

- The GPU's snapshot still takes every piece of every hair (about 64 bytes a piece on the card),
  not the compact strands of 1.8.5, so fur of millions of hairs can outgrow a 4 GB card. Use the
  CPU for those.

The CPU's code paths are untouched: its images are byte for byte those of 1.8.6.

## [1.8.6] - 2026-12-25

A furry monster, and hair and fur in the torture test: the last step of 1.8.

### Added

- **Mosswick**, a monster of Ray's own design: a round bog creature with a long mossy coat, rust stripes,
  a cream face and front, eyes on furry stalks and a tufted tail. `tools/make_monster.py` builds it and
  paints the two small pictures its groom comes from: one holds the hairs' length, how thickly they grow
  and how they clump, the other their color. A gusty wind blows its long fur (`motion`).

  ![A round, shaggy green monster with rust stripes, a cream face and front, amber eyes on two furry stalks and a wide smile](docs/gallery/images/a1.8.6-monster.jpg)
- `scenes/monster_test.ray`, `render_monster`, and its round trip and network tests.
- **The torture test has fur:** a small Mosswick sits on its mirror frame, put there by
  `tools/add_monster_to_torture.py`: fur grown by a painted groom, wind, `detail`, both hair models and
  a `curves` smile.

### Changed

- The torture test's picture, for its new monster (before on the left, after on the right; look at the
  top of the mirror frame):

  ![The left of the mirror frame before and after: empty, and with a small furry monster sitting on it](docs/images/changelog/1.8.6-torture-monster.png)

  It casts 0.67% more rays than 2026-alpha-0.37.0's at 160×120. The full-size picture took 21 minutes (1,257 s of tracing) on the 12-thread Windows laptop it was rendered on.

### Not yet

- Hair, and fur colored through its skin (`"coords": "skin"`), render on the CPU for now, so **the torture
  test no longer renders on a GPU** until they do: `--device auto` picks the CPU for it, `--device cuda`
  says what it can't carry, and `tools/gpu_check.py`'s three torture cases wait. `shared_code` checks that
  hair is all that is missing.

## [1.8.5] - 2026-12-25

Millions of hairs in memory.

### Added

- **A fur's `detail`:** for fur far away, the share of its hairs that are grown, each as much wider
  (after Cook, Halstead, Planck and Ryu's stochastic simplification, 2007). The hairs grown are the
  same ones as with full detail. A bunny 240 pixels wide with a quarter of its 1.6 million hairs came
  out within 1% as bright as with all of them, in 0.37 GB instead of 2.23 GB; with 6%, within 5%.

### Changed

- **Strands take about an eighth of the memory, and trace faster.** Only a strand's points are kept; its
  curved pieces, the planes they end at and the parts the tree holds are worked out again when a ray
  needs them, by the same arithmetic, so images are byte for byte the same. The tree is built by the
  surface-area cost rather than by halving, on every core, and a scene's copies share one. Measured on
  Windows (12 threads, 240×180, 4 rays a pixel) on the Stanford bunny with 1.6 million hairs of Ray's
  own fur: see `docs/performance.md`.

  | | 1.8.4 | 1.8.5 |
  |---|---|---|
  | Peak memory | 18.8 GB | 2.2 GB |
  | Whole run | 211 s | 22 s |

  The same bunny with 8 million hairs peaks at 13.7 GB.
- A `curves` object's strand can have at most a million points.

## [1.8.4] - 2026-12-25

Hair that moves.

### Added

- **A fur's `motion`.** Fur hangs under gravity, blows in a wind with drifting eddies, falls on its own
  skin and on the scene's still objects, and swings on an `animated` object that carries it. A few
  hundred plain hairs of the groom are worked out as thin elastic rods, and every other hair bends as
  those around it do, keeping its length, curl and clump. A rod's bending is solved exactly each step,
  so stiff hair needs no tiny steps. `stiffness` is in the units of gravity: a level hair sags by
  gravity / (8 × `stiffness`) of its length, as an elastic rod held at one end does. The tests hold it to
  that: within 3% at the default step, and 0.5% at a fifth of it.

  ![Three balls of moving fur: brown fur blown to the right by a gusty wind, long blond hair hanging down to the floor, and red fur flung out as its ball spins](docs/gallery/images/a1.8.4-fur-motion.webp)
- A frame's fur is the same whichever frames were made before it. On a farm, or through RayCore, the
  frames of a scene with moving fur are sent whole, so the motion is worked out once.
- `raythrower --bake` also saves where moving fur is.
- `scenes/fur_motion_test.ray`, `render_fur_motion` (threads stepping through frames, frames rendered
  afresh and engines must agree byte for byte), `roundtrip_fur_motion_test`, and `format_test`'s checks.

### Changed

- Cloth's wind noise moved to `WindNoise.h`, which fur's wind shares. Cloth renders as it did.

### Not yet

- Hairs don't push each other apart, don't meet moving objects, and don't follow a skin that changes
  its own shape. A hair's own swinging within a frame isn't blurred.

## [1.8.3] - 2026-12-25

Fur: hairs grown on a mesh when the scene loads.

### Added

- **A `fur` object.** It grows up to 20 million hairs on a mesh, their roots spread evenly over its
  area. Hairs are combed in a direction (`comb`, `lay`), or follow guide hairs the scene draws, each
  turned from its own place on the skin to theirs and blended by nearness. They droop, stray, gather in
  clumps, curl and frizz. `density`, `length`, `lay` and `clump` can be textures, and with
  `"coords": "skin"` the fur's color is read where each hair grows. The scene holds the settings, never
  the hairs: every engine of a farm grows the same ones from the same `seed`, whatever its cores.

  ![Six furry balls: combed and patchy, clumped, curly, following guide hairs, patterned by its skin, and frizzy](docs/gallery/images/a1.8.3-fur.jpg)
- `scenes/fur_test.ray` (made by `tools/make_fur_scene.py`), its `render_fur`, `roundtrip_fur_test`,
  `network_fur` and `network_threaded_fur` tests, and `format_test`'s fur checks.
- `tools/make_pbrt_fur.py` sets up the furry bunny of pbrt's authors for Ray. With pbrt's own 1.5
  million hairs, camera and light, Ray's picture (600×450, 64 rays a pixel) agrees with
  [the one they publish](https://github.com/mmp/pbrt-v4-scenes/blob/master/images/bunny-fur/bunny-fur.png)
  within 1% on the floor and wall and 5% on the fur, tuft for tuft. It can put a groom of Ray's on the
  same bunny instead. None of pbrt's files are in this repository.

### Changed

- `CObjects::TextureAt` is virtual, so an object can say where its textures are read.

### Not yet

- Fur takes a lot of memory: about 10 KB a hair, 16 GB for 1.6 million. 1.8.5 is to pack it.
- Fur renders on the CPU for now, and waits with hair to join the torture test in 1.8.6.

## [1.8.2] - 2026-12-25

A hair material: the second step of roadmap 1.8. It renders on the CPU for now.

### Added

- **Hair.** The `hair` material scatters light as a hair does, by the model of Chiang, Bitterli, Tappan
  and Burley (2016): a white glint off the hair's scales, light that passes through its colored
  inside, and light that bounces within it, with only the pigment taking any. Its pigment is
  `melanin` and `pheomelanin`, or a `color`; `roughness` and `roughnessAround` spread its highlights
  along and around the hair, and `tilt` is the angle of its scales. `"model": "kajiya-kay"` is Kajiya
  and Kay's 1989 model, for a cheap, drawn look. Settings that vary can be maps. Documented in
  `scenes/README.md`.

  ![Seven hanging locks of hair: blond, red, brown, black, a smoother brown, a dyed blue and the same blue in the Kajiya-Kay model](docs/images/tests/hair_test.png)

  Seven locks of 300 strands: blond, red, brown and black by their melanin, a smoother brown, a
  dyed blue, and that blue in the Kajiya-Kay model.
- **Light aimed at an image's sun.** An HDR picture of a real place holds a sun thousands of times
  brighter than the sky, which a hair's own ray hardly ever finds. A hair now sends a second ray
  toward the bright parts of the picture, the brighter the likelier, and the two are weighed
  (multiple importance sampling), so no light is counted twice. Only `hair` uses it: other materials,
  and their images, are as they were. In haze or smoke only the hair's own ray looks.
- **Strands from a file.** A `curves` object's `file` reads its strands from pbrt's curve lists,
  gzipped or not. The file goes into saved scenes and to networked engines.
- **Checked against another renderer.** `tools/make_pbrt_hair.py` sets up pbrt's own hair scene (3.3
  million curves, by Cem Yuksel) with the same camera, light and hair settings, to lay Ray's picture
  beside [the one pbrt's authors publish](https://github.com/mmp/pbrt-v4-scenes/blob/master/images/hair/hair-actual-bsdf.png).
  At 512×512 with 256 rays a pixel the curls, highlights and shadows fall in the same places, the
  background agrees within 1%, and the whole picture's red, green and blue average within 5% of
  pbrt's; the hair itself is a little brighter, by up to 8% in
  places. None of pbrt's files are in this repository.
- `scenes/hair_test.ray` (made by `tools/make_hair_scene.py`), its `render_hair`,
  `roundtrip_hair_test`, `network_hair` and `network_threaded_hair` tests, and `format_test`'s hair
  checks: white hair neither gains nor loses light, alone or in a crossing of 60 strands; the
  sampled directions match the model; pbrt's curve files are read and bad ones refused; and
  the aimed light's chances add up to 1.
- `ray-editor` shows hair in the color of its pigment.

  ![pbrt's hair scene rendered by Ray: a head of curly blond hair in a sunlit field](docs/gallery/images/a1.8.2-curly-hair.jpg)

  pbrt's scene, rendered by Ray with 256 rays a pixel. Hair by Cem Yuksel
  ([his hair models](http://www.cemyuksel.com/research/hairmodels)); surroundings
  "[Sunflowers](https://polyhaven.com/a/sunflowers)" by Sergej Majboroda, Poly Haven (CC0).

### Fixed

- The `standing_engine` test failed on a Windows computer with a farm key of its own: its engine
  found that key and one of its renders didn't. The farm itself was right to refuse it.

### Not yet

- The GPU doesn't have the hair material: it names it, and the scene renders on the CPU. For that reason
  hair is not in the torture test yet, which the GPU's checks render. It joins with 1.8.6's furry
  monster.

## [1.8.1] - 2026-12-25

A curve primitive: the first step of roadmap 1.8, hair and fur.

### Added

- **Curves.** `"type": "curves"` is an object made of strands, each a list of control points:
  a Catmull-Rom curve through them (the default), a cubic B-spline near them, cubic Bezier pieces,
  or straight pieces (`basis`). A strand is round, with a width that can be set at each point, for
  each strand from root to tip, or for the whole object, so a hair tapers to its tip. With
  `"flat": true` each strand is a ribbon that turns to face every ray, as RenderMan's curves do.
  Its surface coordinates run around the strand in u and from root to tip in v, so textures and
  bump maps work on it. Documented in `scenes/README.md`.

  ![Curves: straight pieces, a Catmull-Rom curve and a B-spline through the same five points, a tapering spring, a tuft of grass and a tuft of striped ribbons](docs/images/tests/curves_test.png)

  The same five points as straight pieces (red), a Catmull-Rom curve (green) and a B-spline
  (blue), then a spring that tapers to a point, 260 round blades of grass and 120 flat ribbons
  with a checker texture along them.
- **How a ray meets a strand.** Every piece of a strand is a cubic Bezier curve with its radius as
  a fourth coordinate, and each piece (halved where it bends more than its width) has a box of its
  own in the object's tree, so a ray tests only the few pieces it passes. A piece is moved into
  the ray's frame and halved until each part is straight to within a twentieth of its width; each
  straight part is then solved exactly as a tapering cone, which is the cone of Reshetov and
  Luebke's phantom intersector. The roadmap named that paper's method. Ray keeps its cone but
  reaches it by halving (as Nakamaru and Ohno, and pbrt, do) in place of the paper's iteration,
  which can fail to settle on a strongly bent curve. Pieces join on mitre planes, so a strand has
  no gaps or overlaps at its joints. Strands are open tubes: they have no end caps.
- **Curves on the GPU.** The path tracer's GPU backend builds the strands as OptiX's own round
  cubic Bezier curves, in a tree of their own beside the triangles and the analytic shapes, and
  shades them with the CPU's code (`core/shared/SharedCurves.h`). A scene without curves gets
  the program it had. Ribbons, curves inside a csg and glowing curves are not carried yet: the GPU
  names them and the render stays on the CPU.
- `scenes/curves_test.ray` (made by `tools/make_curves_scene.py`), its `render_curves`,
  `roundtrip_curves_test`, `network_curves` and `network_threaded_curves` tests, and
  `format_test`'s curve checks: a tube, a taper, a ribbon, the bases, width rules, and the tree
  against every strand tested alone.
- `ray-editor` draws curves in its view and moves them.
- **Release notes for 1.7** (`docs/releases/1.7.md`): what came since 1.0.0, how to set up a render
  farm, and what is not tried yet. A minor release's tag covers several changelog sections, so
  `tools/changelog_section.py`, and with it `release.yml`, uses `docs/releases/<tag>.md` when there is
  one. Ray 1.7 was released on GitHub on 2026-12-25, and the gallery says so.

### Fixed

- CI builds four files at a time (`build.yml`), as `release.yml` does. `cmake --build --parallel` with
  no number has `make` start every file at once, and GitHub lost the machine of the sanitizer job
  partway through its build several times, probably for want of memory.
- The README said that the Windows programs aren't signed; they are, from 1.0.0.

### Notes

- Existing scenes render byte for byte as before: this adds a kind of object and changes no other.
- The torture test gains its fur in 1.8.6, with the monster the roadmap plans, in place of a bare
  strand now.
- A strand much thicker than the radius of its own bends shows seams where its pieces join; hair
  and fur are far thinner than that.

## [1.7.2] - 2026-12-24

"Render on the farm" in the editor and the Unreal plugin: the last step of roadmap 1.7.

### Added

- **The editor renders on the farm.** *Render > On the Render Farm* sends Render View to every
  standing engine on the local network that has this farm's name and key; the image sharpens in the
  view pass by pass as it does on the CPU, and is the same, byte for byte. The status bar says how
  many engines and threads are drawing it. *Render > Render Farm Settings...* sets the farm's name,
  this editor's priority from 1 to 10, and machines to ask by address, such as those beyond a
  router; the editor remembers them.
- **The Unreal plugin renders on the farm.** The pass's *Device* setting has *Render Farm*, with
  *Farm Name*, *Farm Priority* and *Farm Engines* under it. The engines keep the scene between
  frames, and the log says how many threads on how many machines each frame had.
- **RayCore renders on the farm:** `RAY_DEVICE_FARM`, with `farm`, `farm_engines`, `farm_key` and
  `farm_priority` in the frame's settings, and `farm_engines` and `farm_threads` in the frame.
  `RAYCORE_API_VERSION` is 7.
- With no engine to be found within two seconds, or if every engine is lost during a frame, all
  three render on the CPU and say why. The Unreal plugin and RayCore then try the farm again half a
  minute later.
- The `farm_clients` test renders on a standing engine through the editor's logic and through
  RayCore, and `integrations/unreal/test_mrq.sh` renders a level on one.

### Changed

- `CTaskMaster` has `RequestStop` and `WasStopped`, in place of a stoppable master of its own in
  the editor and in `CFrameRenderer`. A master looking for engines stops at once too.

## [1.7.1] - 2026-12-24

Several renders share the farm at once, each with a priority. The second step of roadmap 1.7.

### Added

- **A standing engine traces for several masters at once,** up to 4 unless `--max-renders <count>`
  says otherwise (1 is as before). Each render still has a process, memory and scratch directory of
  its own, which end with it. The engine's threads are shared among them: a render that starts
  beside another picks up threads as the other's tiles finish, and one that ends, or has nothing to
  trace for a second, leaves its threads to the rest.
- **`raythrower --priority <1-10>`** (default 5), with `--farm` or `--engines`, sets a render's
  share of each engine: one of 10 gets twice the threads of one of 5. Every render gets one thread
  at least.
- **Memory is checked first.** A master says how much memory its scene takes, and an engine that
  has a render already takes another only if the machine has room for both. Otherwise the master is
  told so and asks again every few seconds. An engine with no render takes any scene, as before.
- The table `raythrower` prints at the end shows an engine's share, such as `12/16`, when other
  renders had some of it, and `--stats-json` has each engine's `share`. `raythrower --farm-list`
  shows how many renders an engine has, such as `1 of 4`; `busy` now means it takes no more.

### Changed

- `--max-load` pauses every render the engine has; the engine's own renders don't count as other
  work.
- `RAY_WIRE_VERSION` is 18, so engines and masters must both be of this release.

## [1.7.0] - 2026-12-24

The render farm gets a key. The first step of roadmap 1.7.

### Added

- **The farm key.** A standing engine (`rayengine --serve`) with a key takes work only from masters
  that prove they hold the same one. A master with a key sends a scene to an engine on another
  machine only once that engine has proved it too, so a machine that only says it is an engine is
  sent nothing. The key itself never crosses the network.
- **`rayengine --make-key [file]`** makes a new random key, in a file only its owner can read. Copy
  it to every machine of the farm. It never replaces a file that is there.
- **`--farm-key <file>`** on `rayengine --serve` and on `raythrower` with `--farm` or `--engines`
  names the key's file. Without it they use the file the `RAY_FARM_KEY` environment variable names,
  else the user's own (`~/.config/ray/farm.key` on Linux, `%APPDATA%\Ray\farm.key` on Windows,
  `~/Library/Application Support/Ray/farm.key` on macOS), else the machine's (`/etc/ray/farm.key`,
  `C:\ProgramData\Ray\farm.key`, `/Library/Application Support/Ray/farm.key`).
- **The installers make a key** for the engine's service, unless there is one: the `.deb` and
  `.rpm` in `/etc/ray/farm.key`, which root alone can read (systemd hands the service a copy), and
  the Windows installer in `C:\ProgramData\Ray\farm.key`, for administrators and the service. The
  service is still installed switched off.

### Changed

- **A standing engine without a key takes masters on its own machine only.** Before, it took them
  from anywhere. Farms of 1.6 need a key on every machine.
- `RAY_WIRE_VERSION` is 17, so engines and masters must both be of this release.

### Security

- The key says who may use the farm. It doesn't encrypt: a scene and its pixels cross the network
  as they did, for anyone who can read its traffic.
- It covers standing engines. An engine that dials a master itself (`rayengine <master-host>`, with
  `raythrower --listen`) is not asked for a key, as before.
- A key file that every user of the machine can read or change is refused, except on Windows, where
  it isn't checked.

## [1.6.2] - 2026-12-24

The render farm starts with the machine. The last step of roadmap 1.6.

### Added

- **A standing engine as a service**, on every system, installed **switched off**: until the farm
  key of roadmap 1.7 anyone who can reach its port can send it work, so it is for you to enable, on
  a network you trust. [`rayengine/README.md`](rayengine/README.md#as-a-service) has the commands.
  - **Linux:** a systemd unit, `rayengine.service`, in the `.deb` and `.rpm`, and in the archive to
    copy into place. It runs as a user of its own that exists only while it does, sees none of the
    machine's files but its own directory, which only it can read, and takes its options from
    `/etc/default/rayengine`. An upgrade restarts it if it was running; removing Ray stops it and
    removes what it kept.
  - **Windows:** the installer registers a service, `rayengine`, that runs as the
    `LocalService` account. An upgrade keeps its settings and starts it again if it was running;
    the uninstaller removes it.
  - **macOS:** a launchd agent, `io.github.jnaujok.rayengine.plist`, in the archive and the disk
    image, which starts an engine when you log in once you have copied it into place.
- **`rayengine --serve --log <file>`** adds the log to a file instead of printing it. A file over
  1 MB is renamed to `<file>.old` when the engine starts. The Windows service logs to
  `C:\ProgramData\Ray\rayengine.log`.
- **A soak test**: `tests/serve_test.py --renders 100` or more renders ten scenes in turn on one
  engine and fails if the service ends holding over 4 MB more memory than after the first, or more
  than two more files or threads. Run on pico-dev through 1,000 renders, the service held 6.0 MB
  after the first and 6.0 MB after the last.

## [1.6.1] - 2026-12-24

The render farm finds itself.

### Added

- **`raythrower --farm [name]`** traces with every standing engine (`rayengine --serve`) on the
  local network, with no list of hosts to keep. It looks for a second, starts with the engines
  there are, and goes on looking, so one started in the middle of a render joins it. `-N` is
  optional. Images are byte for byte those of threads.
- **`raythrower --farm-list [name]`** lists the engines on the network: name, address, farm,
  threads, free or busy, memory held, and protocol version.
- **`rayengine --serve --farm <name>`** says which farm an engine belongs to (`default` unless
  told otherwise), so two farms on one network stay apart. `--no-announce` keeps an engine unseen.
- **`RAY_ENGINES`** names standing engines `--farm` uses besides those it finds, for machines
  beyond a router, which discovery doesn't pass.
- Engines announce themselves in small UDP messages on port 7998, by multicast (239.255.97.121)
  and broadcast, every 5 seconds and at once when a master asks. They are also a DNS-SD service,
  `_rayengine._tcp`, which `avahi-browse` and `dns-sd` show.

### Security

- A farm's name keeps farms tidy, not safe: anyone on the network can announce an engine, and a
  master that uses `--farm` sends it the scene. Use it only on a network you trust until the farm
  key of roadmap 1.7. An engine answers only machines on its own networks, at most 50 times a
  second, and one bound to one address announces itself only there.

## [1.6.0] - 2026-12-24

The first step of roadmap 1.6, the render farm: engines that stay running.

### Added

- **`rayengine --serve [port]`: a standing engine.** It stays running, and masters connect to it,
  the reverse of `rayengine <master-host>` (which works as before). It traces for one master at a
  time; another is told it is busy, and gets its turn when it asks again.
  - **Nothing of a render stays behind.** Each render runs in a process of its own that ends with
    it, so the system takes back every byte of its memory. Its temporary files go into a directory
    of its own that only the engine's user can read, removed when the render ends, is stopped or
    crashes; directories left by a crash of the engine itself are removed when it next starts on
    that port. Core dumps are off, and the log names the master and counts tiles but says nothing
    of the scene. An animation is one render, so its frames share the scene the engine has read.
  - It runs at the lowest priority (`--nice 19`) unless told otherwise. `--max-load <percent>` has
    it take no more tiles while the machine's other work uses more than that much of its CPUs.
    `--bind <address>` listens on one address only, `--scratch <directory>` says where temporary
    files go, and `--lock-memory` keeps a render out of the swap file (Linux).
  - `--threads <count>` is the same as `-N<count>`, for every engine.
- **`raythrower --engines <file>`** traces with the standing engines a file lists, one `host` or
  `host:port` a line. It starts with those that answer first and brings the others in as they
  answer or come free. An engine that is lost gives its tiles to the others and is connected to
  again. `-N` is optional with it. Images are byte for byte those of threads.
- **The `standing_engine` test** runs in CI, under the sanitizers too: renders one after another,
  an animation, a second master, strangers and other versions, a worker killed in the middle of a
  render, and a check after each that no file is left.

### Changed

- **The wire protocol is version 16**: a master greets a standing engine, which answers with its
  hello or a refusal. Use engines and masters of one release.
- `raythrower --spawn` without `--listen` picks a free port, so it works on a machine whose
  standing engine has the default one.
- **Docs: roadmap 1.3 and 1.5 closed.** The wavefront path tracer (1.3.1) is not built in Ray:
  `docs/performance.md` records what it could win (25.6 to 60.3 million rays a second across
  four scenes, so at most about twice on heavy ones), and its design is written up as a
  possible project of its own, "Wave" (https://github.com/jnaujok/Wave, private for now). Multiple importance sampling for glossy surfaces
  (1.5.3) is not done either. No code changed.
- **Docs: multiple importance sampling was tried for matte surfaces and not kept** (roadmap
  1.5.3). A trial weighed a path's bounce ray that meets a glowing object against the rays aimed
  at it (the balance heuristic), where today the bounce's glow is left out. At 4 rays a pixel
  against a 256-ray reference the error was the same with and without it: 7.8 against 7.7 on
  `glow_test`, 26.8 against 26.6 on `cornell_path`. `docs/performance.md` has the numbers and
  why; the roadmap says what is left (glossy surfaces) and what it would take. No code changed.

### Fixed

- **Windows programs built with MinGW no longer crash now and then as a tracing thread ends**
  (`tools/cross_windows.sh`'s, two runs in eight of `rayengine` under wine). MinGW frees a thread's
  storage before it destroys the objects kept there. The Windows downloads are built with
  Microsoft's compiler, which doesn't.

### Security

- **A standing engine takes work from anyone who can reach its port** until the farm key of
  roadmap 1.7, so run one only on a network you trust, or with `--bind 127.0.0.1`. It reads nothing
  from its own disk for a scene: every file a scene uses comes with it, and a scene that names
  another is refused. It reads at most 256 bytes from a connection before it knows it for a
  master's.

## [1.5.2] - 2026-12-23

Ray's own denoiser on every core.

### Changed

- **Ray's own denoiser runs on every core**. It filtered the whole image on one thread,
  about a second at 640×480 and four at 1280×960, which was most of what `raythrower --fast`
  cost on the CPU and all of what `denoise` cost a scene that asks for it. Each round now
  filters a row a job across the cores (`RayParallel::For`); a pixel reads only the round
  before, so every image is byte for byte the same. Best of three on 16 threads, with the
  machine busy with other work: `denoise_test` at 1280×960 8.2 s from 17.4 s, `cornell_path`
  with `--fast` at 1280×960 5.4 s from 8.2 s, `benchy_test` with `--fast` 5.8 s from 9.5 s,
  `lamps_test` with `--fast` at 640×480 3.1 s from 6.4 s. Open Image Denoise and the GPU's
  denoiser are as they were.

## [1.5.1] - 2026-12-23

Lights under --fast.

### Changed

- **`raythrower --fast` picks four lights a point** in a scene with more than four lights
  that doesn't pick already: the scene's own `lightSampling` (`weighted`, `picks` 4), which the
  CPU and the GPU both have, so each point is lit by the four lights that matter most there and
  not by every one. `lamps_test` (six lights and a neon tube, 640×480, 16 threads) traces in 2.8 s
  where `--fast` took 5.0 s and the full render 15.0 s; `showcase_lantern` in 24.8 s where
  `--fast` took 28.4 s and the full render 71 s. Two picks were faster by little and left dark
  speckles the denoiser can't take out; four come out nearly clean. A light tree (roadmap 1.5) was
  not built: it speeds the choosing among hundreds of lights, and no scene here has more than
  eight. Renders without `--fast` are unchanged.

  ![The street lamps as the scene says, and with --fast: four lights picked a point, a quarter of the rays, denoised](docs/images/changelog/fast-lamps.png)

  Left the full render, 15.0 s; right `--fast`, 2.8 s. The light on the wall and floor is the
  same; look for a little grain left at the ends of the neon tube.
- **`--fast` leaves the denoiser off where it saved no rays**: a scene whose sampler has none to
  spare and that has four lights or fewer (`projector_test` took 1.1 s with `--fast` against 0.2 s
  without, all of it the denoiser).

## [1.5.0] - 2026-12-23

The first step of roadmap 1.5: an opt-in flag that trades an exact image for speed.

### Added

- **`raythrower --fast`** trades an exact image for speed, and is the only way to get the
  faster images of roadmap 1.5: without it every render is exactly as before. Its first step is
  fewer rays and a denoiser. The camera's sampler sends about a quarter of the rays a pixel (a
  stratified grid of half the side, rounded up; an adaptive sampler's fewest and most rays
  quartered, but no fewer than 4), and the image is denoised as `--denoise optix` does: NVIDIA's
  denoiser on the GPU, else Open Image Denoise, else Ray's own. `--aa`, `--denoise` and a scene's
  own denoiser are kept as given. `cornell_path` at 1280×960 traces in 2.3 s where it took 4.3 s
  on the GPU (another program sharing it), and in 5.0 s where it took 15.3 s on 16 threads;
  `cornell_spheres` on the GPU in 1.5 s where it took 4.6 s. A scene of quick pixels gains
  nothing (`benchy_test` 0.99 s against 0.64 s: the denoiser's passes cost more than the rays
  saved). Three new tests (`render_fast_*`) hold it to about a quarter of the camera rays and an
  image close to the full render's.

  ![The Cornell box as the scene says, 4 rays a pixel, and with --fast, 1 ray a pixel and denoised](docs/images/changelog/fast-cornell-path.png)

  Left as the scene says, right with `--fast`, both on the GPU: the grain is gone and the light
  is the same; edges are a little rougher at one ray a pixel.

### Changed

- **Roadmap 1.4 is closed** with no release: its faster noise came in 1.1.6, a multiply-by-inverse
  box test for the scene's tree was measured and gave no gain, and float nodes were not built
  after that (`docs/performance.md`). No code changed.

## [1.3.0] - 2026-12-23

Threads that take the next pixel, on the GPU.

### Changed

- **The GPU's threads take the next pixel when theirs is done, where pixels are slow**.
  A launch had a thread for each pixel, and the GPU runs threads 32 in step: 31 that were done
  waited for the slowest, and a whole launch for its slowest few. A launch whose pixels take two
  microseconds or more each now has fewer threads than pixels (16,384 at most), and each thread
  takes one pixel after another until none is left. Scenes with slow pixels trace 1.10 to 1.19
  times as fast on the GPU (`cornell_path` at 1280×960: 5.19 s to 4.36 s, with another program
  sharing the GPU), light scenes and renders through a lens go as before, and every image is the
  same, byte for byte. Launches are no longer than they were. See `docs/performance.md`.

## [1.2.0] - 2026-12-23

The GPU's last tiles, and the tiles it shares with the CPU's threads.

### Changed

- **The GPU alone no longer cuts its last tiles into pieces**. The last tiles of a trace
  were cut into quarters, down to 8 pixels, so that no thread waited while another finished a big
  one. One task has nobody to wait for, and a tile takes the GPU as long as its slowest pixel
  however small it is. `--device cuda` is 1.17 to 2.56 times as fast on scenes with slow pixels
  (the torture test at 96×72: 46.2 s to 17.7 s; `naujok_box` at 240×180: 31.0 s to 13.1 s) and
  unchanged on light ones. The images don't change:
  a pixel comes out the same in any tile. A single CPU thread (`-N1`) keeps its tiles whole too.
- **`--device hybrid` shares the tiles better**, up to 19% faster than it was (seven scenes; six gained 4% or more).
  The GPU takes the biggest tile left, starting from the end of the image, where it used to take
  the threads' leftover pieces while whole tiles waited. And a thread with nothing left takes over
  the tile the GPU is still at: it goes out again in the threads' pieces, whichever traces a pixel
  first has it, and the trace ends without waiting for the GPU. `raythrower` says how many tiles
  were taken over. Hybrid is now level with the GPU alone or ahead of it on every scene that takes
  more than a second or two (`cornell_spheres` 1.36 times as fast, `naujok_box` 1.39), but still
  behind it on scenes that take less, so `--device auto` still picks the GPU alone. See
  `docs/performance.md`.

## [1.1.15] - 2026-12-23

Rays that miss a torus, on the GPU.

### Changed

- **Toruses trace 1.23 times as fast on the GPU**, with the same images. Meeting a torus means solving a
  quartic in double, which the GPU is slow at; most rays that miss it are now told apart in float first.

## [1.1.14] - 2026-12-23

Less local memory for each GPU thread.

### Changed

- **The GPU traces 2% to 8% faster** (the torture test 1%), with the same images. Each thread kept room for 32 rays still to trace in
  its own memory, though few pixels need more than 8. It now keeps 8, and the few that need more take a
  block shared by the whole launch, so each thread's own memory is about half what it was.

## [1.1.13] - 2026-12-23

Compacted trees on the GPU.

### Changed

- **A mesh's tree takes less than half the memory on the GPU**: the Benchy's goes from 15.8 MB to 6.7 MB. OptiX
  builds a tree in room for the worst case; it is now copied into just what it takes, and the rest is given back.
  Images and speed are the same.

## [1.1.12] - 2026-12-23

A tile the GPU fails is never left black.

### Fixed

- **A tile the GPU fails is no longer left black.** When the GPU ran out of memory partway through a
  render, or a launch failed, the tile stayed black, only a line on stderr said so, and the render ended as if
  it had worked. Now the GPU's task gives up, as a lost engine does: with `--device hybrid` the CPU's
  threads trace the tile and the rest of the image, and with `--device cuda` the render fails.

## [1.1.11] - 2026-12-23

Cheaper shadow rays toward glowing lamps.

### Changed

- **Shadow rays toward glowing objects stop at the first thing in the way** on the CPU: 7% to 16% less
  processor time on the path-traced Cornell scenes and 4% on the torture test. Such a ray searched the
  scene for its closest hit, then checked that it was the lamp. It now tries the lamp first
  (`CScene::HitsFirst`), and the first object in front of it ends the search. Every image is the same
  byte for byte, and `format_test` checks the answers against testing every object.

## [1.1.10] - 2026-12-23

Cheaper rays on the CPU.

### Changed

- **Rays are cheaper to read on the CPU**: about 10% less processor time on `cornell_spheres`, 5% on
  `chess_dof_test`, and a little on the torture test. A ray's position, direction and distance were read
  through virtual functions that nothing overrides, and a scene's objects, lights and materials
  through calls into another file; the compiler now reads them in place. Every image is the same byte
  for byte.

## [1.1.9] - 2026-12-23

Big scans load faster.

### Changed

- **Big scans smoothed by `creaseAngle` load faster**: `classic_nefertiti` loads in about 30 seconds,
  where it took 51. The corners at each place of a mesh, and an OBJ file's vertices, are found with a
  hash table (`core/include/PlaceIndex.h`) instead of an ordered map; the smoothed normals are summed
  on every core; and the OBJ reader puts the text of an error together only when there is one. Every
  image is the same byte for byte.

## [1.1.8] - 2026-12-23

Rays walk meshes four boxes at a time on the CPU.

### Changed

- **Meshes are faster on the CPU**: 15% less processor time on `benchy_test`, whose boat has 225,706
  triangles. Rays walk a mesh's tree four boxes at a time, kept as floats made a little larger than
  their rounding, where they walked it two at a time in doubles. The triangles themselves are tested
  as before, so every image is the same byte for byte. Scenes where meshes are a small part of the
  work are no faster.

## [1.1.7] - 2026-12-23

Triangle hits, pictures and the closest-hit search faster on the CPU.

### Changed

- **Meshes, pictures and the closest-hit search are faster on the CPU**: 8% less processor time on
  `chess_dof_test`, about 4% on `cornell_spheres`; the torture test, whose time goes elsewhere, is no
  faster. A ray that meets a triangle well inside its edges is kept without working out three arc
  cosines; a picture's bytes are decoded from sRGB through a table, not by twelve powers a lookup;
  and the scene's search no longer calls the math library for every object it tries. Every image is
  the same byte for byte.

## [1.1.6] - 2026-12-23

Noise, photon lookups and tube lights faster on the CPU.

### Changed

- **Three hot spots of the CPU tracer are faster**: another 6% off the torture test's processor
  time, and 12% off `solid_textures_test`. Perlin noise takes well under half the time (floors without a
  library call, gradients from a table instead of branches); a caustic lookup skips the cells of the
  photon map that can't hold a photon near enough or on the surface; and picking a point on a round
  tube light works each piece's share out once, not up to twice. Every image is the same byte for byte.

## [1.1.5] - 2026-12-23

Fewer allocations while tracing on the CPU.

### Changed

- **The CPU tracer allocates almost no memory while it traces**: the torture test takes 6% less
  processor time and `cornell_spheres` 7%. A mesh's face wears the mesh's own material list when it
  is shaded rather than a copy, and the working lists of blobs, csgs, light picking, gathered bounce
  light, haze volumes and lenses are kept by each thread from one ray to the next
  (`core/include/Scratch.h`). An 80×60 torture test makes 0.6 million allocations, where it made 31.7
  million. Every image is the same byte for byte.

## [1.1.4] - 2026-12-23

Compiling the GPU's program ahead of the render.

### Added

- **`raythrower --warm-up`** compiles the GPU's program for a scene and ends, tracing nothing, so the
  first render of it on the GPU starts at once. The driver keeps the program, for every scene made of
  the same kinds of things.
- **`ray-editor` compiles for the GPU in the background** (*Render > Compile for the GPU in the
  Background*, on unless you turn it off): while a GPU is picked to render on, an edit that brings in a new kind of
  object, material, light or setting starts a compile a moment later, at low priority, and the
  status bar says when it is ready. Moving, copying or recoloring things doesn't. Another such
  edit, or closing the editor, ends the one going. The editor runs itself for it:
  `ray-editor --warm-up scene.ray`.

### Changed

- **The GPU's program compiles on up to ten threads**: 27 seconds rather than 47 for
  `cornell_path`. The torture test gains less, since one part of it is most of the work.
- **An animation compiles once.** A camera that stood still at first and then moved, with the shutter
  open, made the GPU compile a second program at its first moving frame (27 seconds), and a scene
  whose photon mapped caustics reached nothing in some frames could have too.

## [1.1.3] - 2026-12-23

The photon map's lookups on the GPU.

### Changed

- **Photon mapped caustics 4 to 5% faster on the GPU**: a lookup reads where hundreds or thousands
  of photons are and the light of only the few near enough, so the places are now packed together,
  apart from the rest. The torture test takes 4% less GPU time, `cornell_caustic` and
  `cornell_spheres` 5% and `naujok_box` 4%; `caustics_test` and `picks_test` stay within the noise.
  Every image is the same byte for byte. Cells half as wide, tried too, sped the torture test up
  but slowed the other scenes, and were dropped (`docs/performance.md`).

## [1.1.2] - 2026-12-22

Pixels in blocks, and bigger launches on the GPU.

### Changed

- **GPU renders up to 1.25 times as fast again**: the GPU traces a tile's pixels in blocks
  of 8 by 4 rather than row by row, so the threads it runs in step follow nearby rays, and launches
  double, up to 131,072 pixels, while they come back within a quarter of a second. glTF is 1.25
  times as fast, Tranquility 1.21, the torus 1.16, a real lens 1.15, chess 1.10 and the Cornell box
  1.01. Scenes with photon mapped caustics, the torture test among them, keep their rows, which are
  faster for them. The bench's 14 images are the same byte for byte (`docs/performance.md`).

## [1.1.1] - 2026-12-22

The GPU's program, compiled for each scene.

### Added

- `RAY_GPU_WHOLE_PROGRAM` in the environment compiles the GPU's whole program, as before 1.1.1, to
  check the scene's own against it.

### Changed

- **GPU renders up to 2.4 times as fast**: the GPU's program is compiled for the scene, with
  only the kinds of shapes, materials, lights and textures it has and the features it uses. On the
  laptop RTX 3050 the Cornell box is 1.9 times as fast, chess 1.8, the Benchy 2.1, csgs 2.1, a
  real lens 1.7 and glTF 1.6; the torture test, which uses nearly everything, gains 1%. The first
  render of each mix compiles in about 20 seconds (4 minutes for the torture test) where the
  whole program took 11 minutes. The CPU's images are untouched; the GPU's match as before
  (`docs/performance.md`).

## [1.1.0] - 2026-12-22

Where the GPU's time goes, measured before anything is changed.

### Added

- **The GPU backend can say where its time goes** (the first step of the 1.1 to 1.5 speed push): with
  `RAY_GPU_TIMES` set in the environment, a render ends with the seconds its launches ran by the
  GPU's own clock, its tiles' seconds and the host's seconds on a lens's rays.
  `tools/gpu_bench.py` renders 14 scenes with one build or several and compares them. What it
  found, and the any-hit change it ruled out, is in `docs/performance.md`. No image changes.

### Fixed

- `tools/sign_windows_release.sh` replaces the signed files' lines in `SHA256SUMS.txt` whichever
  form `sha256sum` wrote them in (`hash *name` on Windows runners). In 1.0.0 it had kept the old
  lines beside the new ones; the published file was corrected by hand before the release went out.

## [1.0.0] - 2026-12-22

Ray 1.0: the release candidates' pieces, with the Unreal plugin on Unreal Engine 5.8 and a Fab
package of it, install steps in its zip, and the Windows files signed.

- **The version is 1.0.0** (`RAY_RELEASE`; the Unreal plugin's descriptor is version 3, 1.0.0).

Checked on pico-dev: every Movie Render Queue test passes against Unreal Engine 5.8.4 on the CPU,
the GPU and both, and BuildPlugin builds the Fab package with no warnings. The core is rc4's:
the CPU's images are byte for byte those of 1.0.0-rc4.

### Added

- **Signed Windows files** (from the next release): `tools/sign_windows_release.sh` signs Ray's
  Windows programs (`raythrower.exe`, `rayengine.exe`, `ray-editor.exe`), builds each installer
  again from the signed programs and signs it and the uninstaller it writes (`ray.nsi`'s new
  `SIGN` hooks), and signs `RayCore.dll` in the Unreal plugin zips, with HarvestWave, LLC as the
  publisher, through Microsoft's Trusted Signing service. The signing sign-in stays on pico-dev, so
  `release.yml` now leaves the release a draft (`sign_windows`, on by default) and the script
  uploads the signed files with new checksums and `SHA256SUMS.txt`, then publishes it
  (`--publish`). Tried on a release dry run's files: every file signed, and the signed installer
  installs under wine, with a signed uninstaller.
- **The Unreal plugin is tested with Unreal Engine 5.8.4**, the newest release, in place of 5.5.1:
  pico-dev's source build is now 5.8.4, every Movie Render Queue test passes on it (CPU, GPU and
  Ray's own integrator), and the Fab package is for 5.8 (`ray-<tag>-unreal-fab-ue5.8.zip`; Fab
  builds the three newest versions and reviews in the newest). One port: the pass reads the frame's
  size from `OverscannedResolution` on 5.6 and later (5.6 deprecated `EffectiveOutputResolution`,
  and Fab allows no warnings), and still builds on 5.5. BuildPlugin builds the Fab package against
  5.8.4 with no warnings.
  `test_mrq.sh` clears its assets before each step (5.8 won't delete a saved level from Python),
  and it and `make_fab_package.py` build with `-NoUBA`, since Epic's build accelerator fails to
  link on pico-dev.
- **Installation steps in the Unreal plugin's zip** (`INSTALL.md`, from
  `integrations/unreal/INSTALL.md`): what you need, making the project a C++ project, where the
  folder goes, rebuilding the modules, adding the Ray pass in the Movie Render Queue, and what to do
  when something goes wrong.
- `RayCameraComponent.cpp` includes `Policies/CondensedJsonPrintPolicy.h` itself: Epic's
  `BuildPlugin`, which builds without the shared headers, couldn't compile it.
- **A Fab package of the Unreal plugin** (`ray-<tag>-unreal-fab-ue5.8.zip`, made by
  `integrations/unreal/make_fab_package.py` in the release): the plugin as a submission to Epic's
  Fab store, checked against Fab's technical requirements for code plugins (EngineVersion,
  PlatformAllowList, copyright notices, third-party licenses under `Source/ThirdParty`, no local
  folders, path lengths, no installers), with `--build-with` to compile it with `RunUAT
  BuildPlugin`. The package for 5.5 builds without warnings against Unreal Engine 5.5.1 on pico-dev.
- The plugin's source files carry Jeffrey's copyright notice (Apache 2.0), as Fab requires, and the
  plugin has an icon (`Resources/Icon128.png`).
- `stage_raycore.sh` and `.ps1` stage the licenses of what they stage (Ray's, Open Image
  Denoise's, oneTBB's) in `licenses/` beside RayCore.

## [1.0.0-rc4] - 2026-12-20

The fourth release candidate of 1.0: the Unreal plugin, ready to install.

### Added

- **The Unreal plugin in the release** (`ray-<tag>-unreal-plugin.zip`): the `RayRenderer` plugin
  with RayCore prebuilt for Linux and Windows (with the NVIDIA GPU backend, the CUDA runtime
  linked in, and Open Image Denoise) and macOS (Apple silicon, with Open Image Denoise), and the
  release's version in its descriptor. `release.yml` stages RayCore on each system
  (`unreal-raycore`) and zips one plugin folder with all three (`unreal-plugin`). Unreal compiles
  the plugin's module in the user's C++ project.
- `integrations/unreal/stage_raycore.ps1`: stages RayCore on Windows (`-Cuda` for the GPU
  backend), as `stage_raycore.sh` does on Linux and macOS.

### Changed

- `stage_raycore.sh` links the CUDA runtime in when `RAY_CUDA=ON` (`RAY_CUDA_STATIC_RUNTIME`, on
  unless set `OFF`), and stages into `RAY_STAGE_DIR` when it is set.
- The plugin's descriptor is version 2, `1.0.0-rc4`, and points at the [Unreal
  guide](docs/guide/unreal.md).
- **The version is 1.0.0-rc4** (`RAY_RELEASE`).

Checked on pico-dev with `integrations/unreal/test_mrq.sh` against Unreal Engine 5.5.1, RayCore
staged with the GPU backend and its CUDA runtime linked in: every check passed on the CPU, the GPU
and both. No code changed; the CPU's images are byte for byte those of 1.0.0-rc3.

## [1.0.0-rc3] - 2026-12-20

The third release candidate of 1.0: installers and NVIDIA GPU builds in the release.

### Added

- **A Windows installer** (`ray-<tag>-windows-x86_64-setup.exe`, `packaging/windows/ray.nsi`,
  made with NSIS by the release workflow): Ray in Program Files, Start menu shortcuts for the
  editor, a command prompt with Ray on its PATH, the sample scenes and the user guides, and an
  uninstaller in Settings > Apps that leaves the user's own files. Checked on pico-dev by building
  it from the MinGW cross-build and installing, rendering and uninstalling under wine.
- **A macOS disk image** (`ray-<tag>-macos-arm64.dmg`), beside the archive, with an Applications
  link to drag `ray-editor.app` to.
- **NVIDIA GPU builds in the release**: `ray-<tag>-linux-x86_64-cuda.tar.gz`, and
  `ray-<tag>-windows-x86_64-cuda.zip` with its installer. `RAY_CUDA_STATIC_RUNTIME` (off by
  default) links the CUDA runtime statically, so they need only NVIDIA's driver; checked on
  pico-dev: no `libcudart` dependency, renders on the RTX 3050, and with the GPU hidden
  (`CUDA_VISIBLE_DEVICES=`) `--device auto` renders on the CPU byte for byte as the plain build.
- `ray-editor.exe` has Ray's icon (`editor/gui/ray.ico`, from the PNG), in Explorer, the title
  bar and the taskbar.
- The release archives carry the user guides, in `guide/`.

### Changed

- `release.yml`: the matrix comes from the version job, and `skip_macos` leaves out the macOS
  runner to try the workflow (it then publishes nothing). A release with no stage (1.0.0) is
  published as a full release, not a prerelease.
  The CUDA builds run on ubuntu-24.04 and windows-2022 (nvcc 12.6 takes GCC up to 13 and Visual
  Studio up to 2022), and the wxWidgets cache is kept for each runner image, since a cache from
  another Visual Studio can't be reused.
- The GPU code's constants (`core/cuda/PathTracer.cu`, `core/shared/SharedSpectrum.h`) are
  `constexpr`: nvcc hosted by Visual C++ refuses plain `const` floats and doubles in device code.
  The same values, and `tools/gpu_check.py` passes on pico-dev. `FAR` is `FAR_LIMIT` (a Win32
  macro).
- **The version is 1.0.0-rc3** (`RAY_RELEASE`).

The CPU's images are byte for byte those of 1.0.0-rc2 (`ctest --preset full`: 361 of 361).

## [1.0.0-rc2] - 2026-12-20

The second release candidate of 1.0: the user guides.

### Added

- **User guides** in [`docs/guide/`](docs/guide/README.md), for people rendering with Ray rather
  than building it: [getting started](docs/guide/getting-started.md) (installing, a first render,
  a first scene and a better one), [writing scenes](docs/guide/scenes.md) (objects, materials,
  textures and presets, lights, the sky, bounce light and caustics, models, motion),
  [cameras, lenses and film](docs/guide/cameras.md) (framing, real lenses, bodies, color models,
  film, tubes, sensors, filters), [rendering](docs/guide/rendering.md) (samplers, output files,
  threads, engines across machines, the GPU with the Eratosthenes and pico-dev timings, the path
  tracer, long renders, speeding up a slow scene), [the editor](docs/guide/editor.md) and
  [Ray in Unreal Engine](docs/guide/unreal.md). Their example scenes are in `docs/guide/scenes/`
  (`first.ray`, `second.ray`, `tour.ray`, `lens.ray`), each rendered for the guide's pictures, and
  every snippet in them was checked by loading it with `raythrower`.
- The README links the guides from its introduction, its Usage section and its layout table.

### Changed

- **The version is 1.0.0-rc2** (`RAY_RELEASE`).

No code changed; the CPU's images are byte for byte those of 1.0.0-rc1.

### Documentation

- `docs/performance.md`: the full-size torture test in `--device hybrid` on a desktop RTX 3090 and
  a Ryzen 9 5950X (Eratosthenes, 32 tasks): 265.5 s wall, 2.2× pico-dev's hybrid (585.5 s), 61.7 dB
  against the reference; the same render on its 32 CPU threads alone took 301.1 s (byte for byte
  the reference), so the GPU adds 1.13×. Added to the 1.0 gallery page.

## [1.0.0-rc1] - 2026-12-20

Ray leaves alpha. 1.0.0-rc1 is 2026-alpha-0.39.5's code, renamed: the first release candidate of
1.0 (Jeffrey, 2026-12-20). Versions drop the `2026-alpha-` prefix from here on.

### Changed

- **The version is 1.0.0-rc1** (`RAY_RELEASE`, what RayCore's `ray_version` returns), and
  releases are tagged `1.0.0-rc1`, `1.0.0` and so on. The release workflow reads such a tag as
  version 1.0.0, stage rc1 (the packages carry 1.0.0~rc1 and 1.0.0-0.rc1, which sort before the
  final 1.0.0), and a tag with no stage as a final release.
- The gallery has a 1.0 page, and names versions from 1.0 on without "alpha" (`index.html`,
  `tools/make_gallery_md.py`).

Not in this candidate yet, and still planned for 1.0.0 ([roadmap](docs/roadmap.md)): the bundled
releases (`raythrower`, `rayengine` and `ray-editor` for Windows, Linux and macOS, and the Unreal
plugin with its RayCore) and the user guides.

No code changed; the CPU's images are byte for byte those of 0.39.5.

## [2026-alpha-0.39.5] - 2026-12-20

The full-size torture test on the GPU with Ray's own integrator, and its wall time against the
CPU's and 0.37's, the last step of 0.39 (Jeffrey, 2026-12-18). 0.39 is tagged here; next is
1.0.0 RC1.

### Added

- **The full-size torture test** (1024×768, the adaptive sampler at 16 to 100 rays, Ray's own
  integrator: gathered bounce light under the camera's clamp, photon caustics, subsurface, haze
  and the lens's flare), on pico-dev with nothing else running:

  | Render | Wall time |
  |---|---:|
  | GPU (laptop RTX 3050) | 1,899 s (31.7 min) |
  | CPU (16 threads) | 658 s (11.0 min) |
  | GPU and CPU together (`--device hybrid`, the GPU and 15 threads) | 586 s (9.8 min) |
  | 0.37's CPU render (16 threads) | 24 min |
  | 0.38.4.25's GPU render, path tracer | 46 min |

  The GPU's image matches the CPU's at 56.6 dB, the hybrid one at 61.7 dB; the CPU's is byte for
  byte `docs/images/torture_test.png`. The GPU renders the torture test 1.5 times faster with
  Ray's own integrator than it did with the path tracer, but the 16 threads, more than twice as
  fast as in 0.37, still beat the laptop GPU 2.9 to 1 on a scene this heavy: double math in its
  shape tests, a large stack in each thread, one thread for all of a pixel's rays, and the lens's
  rays made on the host each round of the adaptive sampler. Those are the speed releases after
  1.0 (1.1 to 1.5 on the [roadmap](docs/roadmap.md)). The GPU beside the threads is the fastest,
  11% faster than the threads alone.
- The release gallery's torture list gets its first image rendered on the GPU.

![The full-size torture test on 16 CPU threads and on the GPU, Ray's own integrator](docs/images/changelog/0.39.5-torture-cpu-gpu.jpg)

The full-size torture test with Ray's own integrator: 16 CPU threads (left, 658 s) and the RTX
3050 (right, 1,899 s), matching to 56.6 dB.

- The CPU's images are unchanged: every reference render matches byte for byte. No code changed.

## [2026-alpha-0.39.4] - 2026-12-20

The GPU renders everything in the torture test with Ray's own integrator, the fourth step of 0.39,
and [docs/gpu.md](docs/gpu.md) lists, feature by feature, what renders where.

### Added

- **The camera's sample clamp on gathered bounce light, on the GPU** (`clamp` with `indirect`).
  The CPU clamps each gathering ray's light (and that of the rays it gathers in turn) before
  weighing it into the point that sent it (`CObjects::GatherAlong`); the GPU now does the same: a
  gathering ray starts white, the light it and its own gathers bring is summed for its bounce, and
  when the point sends its next ray that sum is clamped and weighed into the bounce before it (or
  the sample). This was the last thing keeping the torture test, `picks_test` and
  `showcase_chair` off the GPU. At 160×120 the torture test matches the CPU at 56.5 dB,
  `picks_test` at 56.3 dB and `showcase_chair` at 79.9 dB; all three are new cases in
  `gpu_tolerances.json`. 115 of the 136 sample scenes now render on the GPU (112 before).
- **[docs/gpu.md](docs/gpu.md)**: a table of every feature and the device that renders it. What
  the GPU can't render (a panorama camera, camera filters and the polarizer, the random sampler,
  `SpecularMaterial`, `Include` objects, `LensElements`, text in a csg, and a few limits such as
  more than four bounces of gathered light) goes to the CPU's threads under `--device auto` and
  `hybrid`, with the reason printed, as before.

![The torture test at 160×120 with Ray's own integrator on the CPU and the GPU](docs/images/changelog/0.39.4-torture-cpu-gpu.jpg)

The torture test at 160×120 with Ray's own integrator: 16 CPU threads (left) and the RTX 3050
(right), which until now refused it. Look at the purple subsurface blob behind the glass globe
and the soft light under the objects: the same on both.

### Fixed

- **The GPU's photon lookup could loop for ever** at a point very far from the scene (the
  torture test's sky): its cell number overflowed an `int`, so the loop over neighbouring cells
  never ended and the render hung (0.39.3). A point beyond the photon map's reach, where no photon
  can land, now gets no caustic light, as on the CPU.
- A subsurface material's probe rays count as a bounce on the GPU; the clamp's sums now take only
  gathering rays, so a subsurface object lit through bounce light keeps its own light.

### Changed

- `shared_test`: the torture test's snapshot now carries everything; a panorama camera's still
  names what it can't carry.

The CPU's images are unchanged: every reference render matches byte for byte.

## [2026-alpha-0.39.3] - 2026-12-20

The GPU renders Ray's own integrator's photon mapped caustics, the third step of 0.39.

### Added

- **Photon mapped caustics on the GPU** (`caustics`). The scene still shoots its photons on the
  CPU as it is prepared, the same map on every engine and thread; the GPU is handed that map
  (the photons in order of their cells, and an open-addressed table of the cells) and gathers
  from it as `CPhotonMap::Irradiance` does: the photons within the radius about a point, on its
  surface and arriving from the side the eye sees, weighed by a cone filter, light its diffuse
  materials as a light of that irradiance along the normal (`CObjects::CausticShade`), at every
  surface Ray's own integrator shades, bounce light's included. The GPU passes over cells no
  photon in could count from (beyond the radius, or off the surface's slab). Of the 136 sample
  scenes, 112 now render on the GPU (108 before); the five that map caustics match the CPU at 81
  to 83 dB and are new cases in `gpu_tolerances.json`. CPU images are unchanged.
- `editor_test` renders its scene with photon caustics on the GPU and checks it is as bright as
  the threads' (the GPU's fallback is still checked where there is no GPU).

### Changed

- The editor's and `raythrower`'s READMEs: the GPU renders photon caustics; the editor's example
  of a fallback is now a sample clamp with bounce light.

Time to trace on pico-dev at 640×480 (16 threads, the GPU, and both; other work on the
machine, load 4 to 13, so rough): the Cornell spheres 91.2 s, 72.0 s and 44.9 s; the Cornell
caustic 76.6 s, 68.9 s and 47.8 s; the Naujok box 214.4 s, 164.0 s and 104.7 s
([docs/performance.md](docs/performance.md)). The GPU beside the threads halves the time on the
heavy ones; the small `caustics_test` and `underwater_test`, a second or less, are faster on the
threads alone. At 160×120 the GPU alone is slower than the threads (too few pixels to fill it).

![Photon caustics on 16 CPU threads and on the GPU](docs/images/changelog/0.39.3-caustics-cpu-gpu.jpg)

*The Cornell spheres and the Naujok box on 16 CPU threads (left) and on the GPU (right): the
same bright caustic under the glass ball, focused from the photon map.*

## [2026-alpha-0.39.2] - 2026-12-19

The GPU gathers bounce light the way Ray's own integrator does, the second step of 0.39.

### Added

- **Gathered bounce light on the GPU** (`indirect`, by either method; the Unreal pass's Indirect
  Bounces). A point on a matte surface gathers the light its surroundings send it, as
  `CObjects::IndirectShade` and `GatherAlong` do: over the half above it (`"hemisphere"`), or
  aimed at the nearby objects that fill the most of its view (`"objects"`: each one's bounding box
  or a plane's disc within `distance`, the one it stands inside of over the whole half with four
  times the rays, a closed object it is inside of lighting itself), each ray counting only if it
  meets its object first, the surface it meets lit by the lights, the sky and what glows, and
  gathering again while bounces remain. The GPU's stack holds the gathering point and one ray a
  bounce deep: the point makes its rays one at a time, each traced and shaded before the next,
  and its targets are kept in a frame for its bounce. The scene's objects' bounds and planes go to
  the GPU for it. A scene with the camera's `clamp` and bounce light, more than 4 bounces or more
  than 16 `objects` still renders on the CPU, saying why, as does one that maps caustics with
  photons (`caustics`, 0.39.3). Of the 136 sample scenes, 108 now render on the GPU (100 before),
  and the 14 that gather bounce light and could be compared match the CPU at 49 to 82 dB; seven
  are new cases in `gpu_tolerances.json`.
- `editor_test` renders its Whitted scene gathering bounce light on the GPU and checks it is as
  bright as the threads' and brighter than without it; a scene with photon caustics falls back.
  `test_mrq.sh` renders the Unreal level with Indirect Bounces on the CPU, the GPU and both
  (320×240, 16 rays a pixel, one bounce: 3.3 s, 6.2 s and 2.3 s a frame).

### Changed

- The Unreal plugin's Device and Path Tracer tooltips and README rows, the editor's and
  `raythrower`'s READMEs: the GPU gathers bounce light.

Time to trace on pico-dev (16 threads, the GPU, and both; other work on the machine, so rough):
the Cornell box at 640×480 104.0 s, 64.0 s and 43.5 s; the Revit house 12.8 s, 7.1 s and 5.4 s;
`bounce_test` 6.6 s, 11.3 s and 4.4 s. The GPU wins where many gather rays go a pixel and loses
on the light ones; the GPU and the threads together win on all seven scenes timed
([docs/performance.md](docs/performance.md)). Images are unchanged on the CPU.

![Gathered bounce light on 16 CPU threads and on the GPU](docs/images/changelog/0.39.2-gathered-cpu-gpu.jpg)

*The Cornell box and the Revit house on 16 CPU threads (left) and on the GPU (right): the same
light bounced off the walls onto the boxes and under the house's eaves.*

## [2026-alpha-0.39.1] - 2026-12-19

The GPU traces with Ray's own integrator, the first step of 0.39.

### Added

- **Ray's own integrator on the GPU** (`--device cuda`, `hybrid` or `auto`, ray-editor's *On the
  GPU*, RayCore's `RAY_DEVICE_GPU`, the Unreal pass's Device). The GPU tracer already lit each
  point the way the CPU does (every light's shadow rays and an area light's samples, the glowing
  objects, the sky) and kept mirrors' and glass's rays on an explicit stack in place of recursion,
  with the adaptive sampler; under Ray's own integrator it now makes no path bounce and adds the
  ambient material's color (and a printed material's parts' own views), as `CObjects::Shade`
  does. A scene that gathers bounce light (`indirect`, 0.39.2) or maps caustics with photons
  (`caustics`, 0.39.3) still renders on the CPU, saying why. Of the 136 sample scenes, 100 now
  render on the GPU (the rest need those two, or a camera filter, a polarizer, a panorama, the
  random sampler, text in a csg, lens elements or include objects), and all 99 compared at
  160×120 match the CPU's images at 38 to 99 dB; ten are new cases in `gpu_tolerances.json`.
- `editor_test` renders its Whitted scene on the GPU and checks it against the threads', and a
  scene gathering bounce light falls back; `test_mrq.sh` renders the Unreal level with Ray's own
  integrator on the CPU, the GPU and both, beside the path-traced frames.

### Changed

- The Unreal plugin's Device and Path Tracer tooltips and README rows: the GPU no longer needs
  Path Tracer.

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

![The glow and lens tests on 16 CPU threads and on the GPU with Ray's own integrator](docs/images/changelog/0.39.1-whitted-cpu-gpu.jpg)

The CPU's image on the left, the GPU's on the right: the same picture (the GPU's in float, so
its noise differs), the GPU 3.5 times faster on the glow test and 2.1 times on the lens test.
The CPU's images are byte for byte as before. The torture test gathers bounce light and maps
caustics, so it stays on the CPU until 0.39.5.

## [2026-alpha-0.38.6] - 2026-12-19

The last step of 0.38: a single-precision CPU mode, measured and dropped.

- The whole CPU tracer was built with `FLT` as `float` and timed against the usual double build
  (path traced, 640×480, 64 rays a pixel, full power). It was no faster anywhere that counts (the
  Cornell box 55 s either way, the materials test 12 s either way) and broke fine geometry: the
  csg test came out 7.5 times slower (99 s against 13 s) with its shells and bevels gone, and the
  Benchy and the Cornell box were 21 dB from the double images. On x86-64 a scalar float costs
  what a double does, and the tracer's epsilons are double's. As the roadmap said, it is kept
  only if faster, so no code changed; the measurements are in `docs/performance.md`.
- The GPU stays Ray's single-precision path. This ends 0.38, tagged `2026-alpha-0.38`.

![The Cornell box and the csg test, double and float](docs/images/changelog/0.38.6-float-cpu.jpg)

Double on the left, float on the right: the Cornell box is as fast and only noisier, but the csg
test is 7.5 times slower and wrong (the clear capsule, the bowl's rim and the die's bevels).

## [2026-alpha-0.38.5.4] - 2026-12-19

**Re-measured at full power** (pico-dev back in its performance profile, the same day; the
power-saving table follows below): the threads gain far more than the GPU, so the GPU alone
wins only on simple scenes and the GPU beside the threads is 1.2 to 3.0 times the threads, and
no faster on the torture test.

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

![Time to trace at full power on 16 CPU threads, the GPU, and both](docs/images/changelog/0.38.5.4-cpu-gpu-timings-full.jpg)

The editor's progressive Cornell box (0.38.5.3) at full power: 4.1 s on the threads, 2.4 s on
the GPU, 2.0 s on both.


The last step of 0.38.5: the GPU in RayCore and the Unreal pass, and a table of CPU-against-GPU
timings.

- **RayCore** frames can be traced on the GPU: `RayFrameSettings::device` (`RAY_DEVICE_CPU`, the
  default, `RAY_DEVICE_GPU`, `RAY_DEVICE_AUTO` or `RAY_DEVICE_HYBRID`), `ray_has_gpu`, and
  `RayFrame::device` and `device_why`, what traced the frame and, if it isn't what was asked for,
  why (`RAYCORE_API_VERSION` 6). The renderer starts its tasks again only when the device
  changes. `raycore_test` traces the path-traced Cornell box on each device.
- **The Unreal pass** gains *Device* (CPU, GPU, or GPU and CPU) and, for levels, *Path Tracer*:
  the level traced with Ray's path tracer, which the GPU can trace (the level's usual light and
  sky samples are Whitted-style, which it can't). The log says what traced each frame, and why
  not the GPU when it couldn't. `stage_raycore.sh` builds RayCore with the GPU backend when
  `RAY_CUDA=ON` is set, copying the CUDA runtime beside it; `test_mrq.sh` renders the level path
  traced on each device and checks the GPU's frames match the CPU's.
- The CPU's images are unchanged.

**CPU against GPU, power-saving profile.** `raythrower`, path traced, on pico-dev in its
power-saving profile (the GPU held to 30 W), time to trace:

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

The GPU alone beats the threads on simple scenes (three times faster on the Cornell box and the
Benchy) and loses on the torture test, whose teapot patches it traces slowly; the GPU beside the
threads is the fastest everywhere, 1.3 to 3.8 times the threads. The Unreal level's frame
includes sending the GPU the scene each frame.

![Time to trace on 16 CPU threads, the GPU, and both, for twelve scenes](docs/images/changelog/0.38.5.4-cpu-gpu-timings.jpg)

Each scene's three times against its CPU time: the orange bar, the GPU beside the threads, is
always the shortest.

### Added
- `RayFrameSettings::device`, `ray_has_gpu`, `RayFrame::device` and `device_why`.
- The Unreal pass's *Device* and *Path Tracer*; `RAY_CUDA=ON stage_raycore.sh`.

## [2026-alpha-0.38.5.3] - 2026-12-19

The third step of 0.38.5: ray-editor's render on the GPU.

- **Render > On the CPU / On the GPU / On the GPU and CPU** picks what *Render View* runs on.
  The GPU traces the same five coarse-to-fine passes (each pass's pixels go to it as one list),
  and *On the GPU and CPU* runs it beside the processor's threads as `raythrower --device hybrid`
  does. Where the editor was built without `-DRAY_CUDA=ON`, or the scene uses something the GPU
  can't trace (the Whitted integrator, say), the render runs on the CPU, and the status bar says
  why; it always says where the render ran ("Rendering on GPU: 4x4 blocks (pass 3 of 5)...").
- `CRenderJob::SRequest` gains `nDevice` and the job `GetDevice`; `editor_test` renders the
  path-traced Cornell box on each device (on the GPU where there is one, its brightness within
  5% of the CPU's; elsewhere the CPU's image byte for byte).
- The CPU's render is unchanged, and stays the default.

![The path-traced Cornell box rendered progressively on the CPU, the GPU, and both](docs/images/changelog/0.38.5.3-editor-gpu.jpg)

`cornell_path` at 640×480, progressively as the editor renders it, on pico-dev in its
power-saving profile: 6.2 s on 16 CPU threads, 2.8 s on the laptop RTX 3050, 2.5 s on both.
The images differ only in their noise (the GPU draws the same samples in float).

### Added
- ray-editor's *Render > On the GPU* and *On the GPU and CPU*.

## [2026-alpha-0.38.5.2] - 2026-12-19

The second step of 0.38.5: NVIDIA's OptiX AI denoiser.

- **`"method": "optix"`** for the camera's `denoise`: the OptiX denoiser (its AOV model) on the
  GPU, given the traced colors with the albedo and world-space normal passes as guides, mixed in
  by `strength` as the other methods are. It needs a build with `RAY_CUDA` and an NVIDIA GPU; any
  other build or machine uses Open Image Denoise if it has it, else Ray's own wavelet filter, and
  says once on stderr why OptiX couldn't run.
- **`raythrower --denoise <method>[:<strength>]`** turns the denoiser on, off or to another method
  for one render (`wavelet`, `oidn`, `optix` or `off`).
- **RayCore** gains `RAY_DENOISER_OPTIX` and `ray_has_optix_denoiser` (`RAYCORE_API_VERSION` 5),
  and the Unreal pass's Denoiser an "OptiX (NVIDIA GPU)" choice; the staged RayCore has no CUDA
  yet, so there it falls back.
- On `denoise_test` (four random rays a pixel), against the same scene at 1,024 rays a pixel: the
  traced image 23.1 dB, Ray's own filter 26.8 dB, OptiX 30.0 dB. It took 0.9 s with the GPU's
  start, against 0.5 s for the wavelet filter. Open Image Denoise isn't in pico-dev's builds.

![The denoise test: as traced, Ray's own filter, OptiX, and 1,024 rays a pixel](docs/images/changelog/0.38.5.2-optix-denoise.jpg)

`denoise_test` at four rays a pixel: as traced (top left), Ray's own wavelet filter (top right),
the OptiX denoiser (bottom left) and 1,024 rays a pixel (bottom right). Look at the frosted
panes and the gold sphere: OptiX leaves no blotches.

- The CPU's images are unchanged; the RayCore test checks the fallback. The torture test keeps
  Ray's own denoiser: with OptiX, its image would depend on the build and the machine.

### Added
- The `"optix"` denoiser method, `raythrower --denoise`, `RAY_DENOISER_OPTIX` and
  `ray_has_optix_denoiser`.

## [2026-alpha-0.38.5.1] - 2026-12-19

The first step of 0.38.5, where the GPU pays off: the GPU as one more tile engine beside the CPU's
threads.

- **`--device hybrid`** (or a scene's `"device": "hybrid"`): one of the `--tasks` traces on the GPU,
  the rest on the CPU's threads. The tiles are queued at the GPU's size (`--gpu-tile`, default 128
  pixels); the GPU takes the first whole one, and a CPU thread splits the tile it takes into
  quarters down to `--tile`, the rest going back where it was. A pixel comes out the same in any
  tile, so only which device traced it changes; the GPU's pixels match the CPU's closely, as with
  `--device cuda` (the torture test's hybrid image is 57.1 dB from the CPU's). Without a GPU, or
  for a scene it can't render, the CPU traces alone.
- **Patch surfaces go to the CPU first.** Bezier patches and B-spline surfaces are the one shape the
  GPU is much slower at, so before the first tile goes out, a ray through the middle of each 8×8
  block of the image (the camera's aim, without its lens) finds where one shows; a tile with such
  a block, or next to one, goes to a CPU thread first, and the GPU takes tiles without one. The
  trace reports the probe's rays and blocks.
- **The engine table** shows the GPU and the threads as engines of their own, each with its tiles
  and rays.
- **Timings** (the torture test at 320×240, adaptive sampler 16 to 100, path tracer, pico-dev in its
  power-saver profile, which caps the laptop GPU at 30 W, so all three are slower than yesterday's):

  | Render | Time to trace |
  |---|---:|
  | 16 CPU threads | 166 s |
  | GPU and 15 threads, no patch probe | 158 s |
  | GPU and 15 threads (`--device hybrid`) | 130 s |

  The GPU traced 0.7 million rays a second, about as many as six of the CPU's threads, so the best
  a 16-task mix could do is about 125 s; tiles of 64 pixels took 138 s.

![The torture test on 16 CPU threads and on the GPU beside 15 of them](docs/images/changelog/0.38.5.1-hybrid.jpg)

The torture test at 320×240 with the path tracer: 16 CPU threads (left, 166 s) and `--device
hybrid` (right, 130 s), the teapot's tiles traced by the CPU.

- A new check traces a patch cube and a sphere with the mixed tiles and, without a GPU, gets the
  CPU's image byte for byte; `tools/gpu_check.py` gains a case's `"device"` and a `torture_hybrid`
  case (89 cases). The CPU's own images are unchanged.
- Fixed the README's status line, which named 0.38.5 twice.

### Added
- `--device hybrid`, `--gpu-tile`, and the patch probe that sends patch surfaces' tiles to the CPU.

## [2026-alpha-0.38.4.25] - 2026-12-19

The last step of 0.38.4: the whole torture test rendered on the GPU with the path tracer, and its
wall time against the CPU's.

- **Why the GPU was slower**: rendering the torture test's objects one at a time, then adding them
  one by one (Jeffrey's suggestion), showed the Utah teapot (the `bezier` patch surface) took the
  GPU from 7.6 s to 40.3 s at 80×60 while the CPU went from 5.2 s to 6.8 s. The same teapot as
  triangles cost the GPU 10.3 s, so the patch code itself was at fault. Four fixes, all in the
  GPU's own code:
  - **Texture filtering's footprint** looked up the patch's surface coordinates at five points
    around every hit, four of them off the surface, and each lookup is a search of the patch's
    pieces; only checker and image textures read those widths. They are worked out now only when
    such a texture asks (`FootprintWidths`), the same numbers as before: 31 s to 19.6 s.
  - **Bicubic patches' math in registers** (`BezierEvaluateCubic`): arrays sized for any degree
    up to 15, indexed by a degree known only while tracing, lived in the GPU's slow local memory.
    40 s to 31 s.
  - **Each piece of a patch surface is a box of its own** in the hardware's tree, tested in float
    with two more of Newton's steps onto the surface (without them a point left a few of float's
    widths off the surface shadowed itself), and the hit keeps its patch and place for the normal,
    which no longer tests the surface a second time in double.
  - The torture test at 160×120 now takes the GPU 67 s, down from 126 s, matching the CPU to
    51.9 dB as before.
- **The full-size torture test** (1024×768, the adaptive sampler at 16 to 100 rays, the path
  tracer), on pico-dev:

  | Render | Wall time |
  |---|---:|
  | GPU (RTX 3050 laptop), path tracer | 2,786 s (46 min) |
  | CPU (16 threads), path tracer | 1,756 s (29 min) |
  | 0.37's CPU render, Ray's own integrator | 24 min (19,768 CPU s) |

  The two path-traced images match to 54.3 dB. Other jobs loaded the machine near the end of both
  runs, so both times are a little high. The laptop GPU stays behind 16 cores on a scene this
  heavy: double math in its shape tests, a large stack in each thread, one thread for all of a
  pixel's samples and a sync after each launch, the structural work planned for 1.1.

![The full-size torture test on the CPU and the GPU, both with the path tracer](docs/images/changelog/0.38.4.25-torture-cpu-gpu.jpg)

The torture test at 1024×768 with the path tracer and the adaptive sampler: the CPU on 16 threads
(left, 1,756 s) and the RTX 3050 (right, 2,786 s). They match to 54.3 dB.

- The CPU's images are unchanged: every reference render matches byte for byte.
- Next, 0.38.5: where the GPU pays off.

### Changed
- GPU: patch surfaces are traced a piece a box, in float, with bicubic math in registers; the
  hit's patch and place carry to the normal; texture filtering's surface-coordinate widths are
  found only when a texture reads them.

## [2026-alpha-0.38.4.24] - 2026-12-18

The fourth step toward the torture test on the GPU (roadmap 0.38.4): the printed, subsurface and
regolith materials. Nothing in the torture test is refused on the GPU now.

- **The regolith material on the GPU** (lunar soil: Hapke's shadow-hiding surge and its blend with
  Oren-Nayar), its brightness factor and lit color moved into shared code
  (`RayShared::RegolithFactor`, `RegolithLit`), which the CPU now calls. `tranquility_test`
  matches to 58.2 dB.
- **The printed material on the GPU**: its layers texture (`RayShared::LayersPattern`) and the
  bead's tilted normal (`RayShared::PrintedTilt`), in scene or model space, both shared code the
  CPU calls too. A tilted normal can face away from a light that still reaches the surface, so a
  printed object's light samples aren't skipped there, as on the CPU. `benchy_test` matches to
  67.3 dB.
- **The subsurface material on the GPU**: each shaded point sends the CPU's probes (the same
  distances, directions and axes, drawn from the same sample numbers) through its own shape alone,
  finds every point a probe meets, and lights each as white matte, weighed by the diffusion
  profile over the chance of finding it. The profile, its sampling and the probes' chance are
  shared code (`SubsurfaceProfile`, `SubsurfaceSample`, `SubsurfaceProbeChance`). The GPU has no
  photon map, so a probe's point gets no caustics there. `subsurface_test` matches to 76.8 dB,
  its probe ray counts within 0.001% of the CPU's.
- `regolith`, `printed`, `subsurface` and `torture_path` (the whole torture test at 160×120) are
  new GPU tolerance cases (88 in all). The torture test matches to 54.2 dB at 320×240.

![subsurface_test and benchy_test on the CPU and the GPU](docs/images/changelog/0.38.4.24-materials-cpu-gpu.jpg)

With the path tracer at 480×360: the CPU on 16 threads (left) and the RTX 3050 (right), wall times
including the GPU's start-up. `subsurface_test` (two subsurface balls and a green slab, light spreading under their surfaces) matches to
76.9 dB; `benchy_test` (the printed Benchy's layers) to 71.2 dB. Scenes this small finish too fast
for the GPU to pay off; the torture test at 160×120 takes 126 s there against 52 s on the CPU,
which 0.38.4.25 looks into.

- The CPU's images are unchanged: every reference render matches byte for byte.
- Next, 0.38.4.25: the torture test on the GPU, its wall time against the CPU's.

### Added
- GPU: the regolith, printed and subsurface materials and the layers texture.
- `core/shared/SharedMaterials.h`: the regolith factor, the printed tilt and the subsurface
  profile; `SharedTextures.h`: the layers pattern.
- GPU tolerance cases `regolith`, `printed`, `subsurface` and `torture_path`.

### Changed
- The regolith, printed, layers and subsurface classes compute through the shared code; the CPU's
  numbers are unchanged.

## [2026-alpha-0.38.4.23] - 2026-12-18

The third step toward the torture test on the GPU (roadmap 0.38.4): motion blur, a moving camera,
spectral tracing and glass's dispersion.

- **Motion blur on the GPU**: a `moving` or `animated` object's copies (one for each step of the
  shutter, made on the CPU as before) all go to the GPU, each there only for rays whose time falls
  in its own step (`CMoving::Now`). Each camera sample's time is the CPU's own
  (`CRay::ShutterTime`, its formula now shared with `CRay::WavelengthOffset` in
  `SharedSampling.h`), and every ray the sample makes traces at it. `motion_test` matches to
  54.8 dB, `animation_test` to 46.5 dB. A moving object that glows still renders on the CPU.
- **A moving camera** (`move`, or keys that move it over the shutter) starts each sample's rays
  where it is at the sample's time, on the GPU as on the CPU.
- **Spectral tracing on the GPU** (`dispersion` `spectral`): through a chromatic lens, each sample
  goes out as four single wavelengths, made through the lens on the host as before, each weighed
  by how its wavelength looks; the color matching fit, the parts' wavelengths and the channel
  numbers are shared code now (`SharedSpectrum.h`). Each sample is kept to zero and above before
  it is averaged into its pixel, as the CPU's pixel sums keep it (a spectral sample can come out
  below zero).
- **Glass's dispersion on the GPU** (`abbe`): a ray in every channel meeting dispersive glass goes
  on as three, red, green and blue, each keeping its own channel, or traced spectrally as four
  single wavelengths, each bent by its own index (`CLens::DispersedIndex`, now shared).
  `prism_test` matches to 81.7 dB.
- `spectral_lens_test` (new: `spectral_test`'s chromatic lens traced spectrally from a moving
  camera), `motion_test`, `animation_test` and `prism_test` are new GPU tolerance cases (84 in
  all). The torture test without the three materials still to come matches to 52.1 dB at 160×120.

![motion_test and spectral_lens_test on the CPU and the GPU](docs/images/changelog/0.38.4.23-motion-dispersion-cpu-gpu.jpg)

With the path tracer: the CPU on 16 threads (left) and the RTX 3050 (right). `motion_test` at
960×480 (rolling, sliding and spinning balls blurred over the shutter) matches to 54.3 dB;
`spectral_lens_test` at 720×480 (the chromatic lens's four wavelengths a sample, the camera moving)
matches to 48.8 dB and takes 11.3 s on the GPU against 13.4 s.

- The CPU's images are unchanged: every reference render matches byte for byte.
- Next, 0.38.4.24: the printed, subsurface and regolith materials on the GPU; then 0.38.4.25
  renders the torture test there.

### Added
- GPU: motion blur (moving and animated objects), a moving camera, spectral tracing through a
  chromatic lens, and glass's Abbe dispersion (colors or wavelengths).
- `core/shared/SharedSpectrum.h`: the spectrum's color matching fit, split wavelengths, channel
  numbers and Abbe index, shared by the CPU and the GPU.
- `scenes/spectral_lens_test.ray`, and GPU tolerance cases for it, `motion_test`,
  `animation_test` and `prism_test`.

### Changed
- `CRay::ShutterTime` and `CRay::WavelengthOffset` share one formula
  (`RayShared::SampleStratum`); the CPU's numbers are unchanged.

## [2026-alpha-0.38.4.22.2] - 2026-12-18

The lab's processes for every film stock (at Jeffrey's ask, for a cinematic look in Unreal): five
treatments labs gave a film or its print, each off by default, so every existing image is byte for
byte as before.

- **Pre-flashing** (`flash`, 0 to 1): a faint even exposure before the picture, as a share of mid
  gray's, as cinematographers flashed negatives to soften contrast; it lifts the shadows and lowers
  their contrast. Any stock.
- **Printer lights** (`printerRed`, `printerGreen`, `printerBlue`, 0 to 50 points, 25 neutral): the
  lab's print timing, each point over 25 printing that layer 0.025 log exposure denser (12 points a
  stop), so raising red prints cooler and raising blue warmer.
- **Bleach bypass** (`bleachBypass`, 0 to 1): skipping the bleach leaves the developed silver beside
  the dyes, a neutral density following the image and deepest in the shadows, so blacks are dense,
  contrast rises and the colors are muted (the look of *Saving Private Ryan* and *Se7en*).
- **ENR** (`enr`, 0 to 1): Technicolor's partial bleach bypass, its silver kept mostly in the
  shadows, deepening them while the highlights keep their color.
- **Cross-processing** (`cross`, 0 to 1): a slide film developed in a negative's chemistry, each
  layer steeper by its own amount and shifted, so the highlights go yellow-green and the shadows
  blue-cyan (representative, not measured).

Push and pull processing were already there (`development`). The color processes act on color
stocks and do nothing to a black-and-white one, so a camera can keep them as its stock changes.
Film is developed on the CPU once the image is traced, so a render on the GPU takes them too.

![The lab's processes on Ektachrome MS](docs/images/changelog/0.38.4.22.2-lab.jpg)

`film_test` on Ektachrome MS as it comes, pre-flashed (the blacks lifted to a dark gray), printed
warm, bleach-bypassed (the balls muted, the shadows denser), with ENR (the dark steps deeper, the
colors kept) and cross-processed (yellow-green grays, garish balls).

- **ray-editor's Render > Film and Lab dialog** sets the scene camera's film: on or off, the stock,
  the print's layers and every lab process (and development), with *As the Stock Comes* to put them
  back; a setting at its default stays out of the scene. Its logic (`editor/logic/FilmSettings`,
  toolkit-free) is checked by `editor_test`.
- **The Unreal Ray Camera** has Lab sliders (Pre-Flash, Printer Light Red, Green and Blue, Bleach
  Bypass, ENR, Cross-Process) under its print layers, written into Ray's scene only when changed.
- `raythrower --film` takes the new settings: `--film bleachBypass=1,printerBlue=28`.
- New scenes `lab_test.ray` (pre-flashed, printed warm, half bleach-bypassed) and `lab_cross_test.ray`
  (cross-processed with ENR), with references, previews and render tests.
- The torture test is unchanged: a film there would change every pixel of it.

### Added
- A film's `flash`, `printerRed`, `printerGreen`, `printerBlue`, `bleachBypass`, `enr` and `cross`,
  ray-editor's Film and Lab dialog, and the Unreal Ray Camera's Lab settings.

## [2026-alpha-0.38.4.22.1] - 2026-12-18

Technicolor's four print layers, remixed (at Jeffrey's ask): the first step toward the lab
processes of the other stocks.

**A print's layers**: a `film` color model's new `cyan`, `magenta`, `yellow` and `key` settings, each
a scale from 0 to 4 on one layer of the print. A dye-transfer print was made by soaking cyan,
magenta and yellow dyes from three relief matrices (the red, green and blue records) into a blank
that carried a faint silver key image, and the lab could print each a little heavier or lighter:
now so can a scene. Each dye's density over the base is scaled (cyan from the red record, magenta
from the green, yellow from the blue), and `key` scales the silver key (from the green record as
exposed, so it is unchanged by `magenta`). `1` is the stock's own and every image is byte for byte
as before; `0` leaves a layer out. The dyes remix any color stock's print or slide; the key belongs
to Technicolor, the only stock with one. Film is developed on the CPU once the image is traced, so
a render on the GPU (`--device cuda`) takes the same settings.

![Technicolor's print layers remixed](docs/images/changelog/0.38.4.22.1-print-layers.jpg)

`technicolor_test` as the stock comes (top left); with more cyan and magenta, less yellow and half
the key (top right: the grays lean blue and the shadows open); without its key (bottom left: the
dark steps lift); and with less cyan and magenta, as a faded print (bottom right: warm, the blue
ball paling).

- **`raythrower --film <settings>`** changes the scene's film settings, keeping the rest:
  `--film cyan=1.2,key=0`, or any other film setting (`development=1.3`).
- **The Unreal Ray Camera** has Print Layers sliders (Cyan, Magenta, Yellow and Silver Key) under
  its film stock, written into Ray's scene only when changed (the log then shows the film it was
  given); `test_mrq.sh` renders Technicolor remixed through it and checks they reach Ray.
- `test_mrq.sh` runs in a fresh checkout: it makes the host project's `Saved` folder and writes
  the plugin's module list, which a first module-only build leaves out.
- New scene `technicolor_remix_test.ray`, with its reference, preview and render test, and
  `render_technicolor_film_option`, the same remix given to `technicolor_test` by `--film`.
- The torture test is unchanged: as with film before (0.20), a stock there would change every pixel
  of it.

### Added
- A film's `cyan`, `magenta`, `yellow` and `key` print layers, `raythrower --film`, and the Unreal
  Ray Camera's Print Layers.

## [2026-alpha-0.38.4.22] - 2026-12-18

The second step toward the torture test on the GPU (roadmap 0.38.4): weighted light sampling, a
layered material over a glow, cavity textures, texture filtering, and the denoiser's passes.

- **Weighted light sampling on the GPU** (`lightSampling` `weighted`, as the torture test's two
  picks): each light and glowing object is weighted by a guess at the light it gives the point, a
  few are picked by those weights with the CPU's own sample numbers, and each one picked is
  shaded as before and scaled by its chance, as `CObjects::PickedLightShade` does.
- **A layered material over a glow**: a coat or sheen over an `ambient` base (the torture test's
  coated UV-grid ball and velvet roll) renders on the GPU; the base's ambient glow shows through
  the coat as it does on the CPU. A base that samples its glow as a light still renders on the CPU.
- **Cavity textures on the GPU**: a mesh's per-corner hollowness (its bends, depths and openness,
  worked out on the CPU as before) goes to the GPU with the mesh, and the texture's ramp, jitter and
  wear are read there as `CCavityTexture::ColorAt` reads them. `classic_test`'s scanned heads now
  render there (66 dB).
- **Texture filtering on the GPU**: each camera ray carries its footprint (its width, growing by a
  pixel's angle with distance, and passed on to the rays it makes); where it meets a shape, its
  width across the surface in texture space and surface coordinates is worked out once, as
  `CObjects::FootprintAt` does, and checker textures average over it (a box filter) and image
  textures read the mipmap levels either side of it. `filtering_test` matches to 69 dB.
- **The denoiser's passes from the GPU**: a camera ray's first surface gives its albedo, normal and
  depth, so a scene with `denoise` (the torture test's camera has it) renders on the GPU and is
  denoised as on the CPU.
- `picks_test` (new: the torture test's floor, coated ball and velvet roll under its five lights,
  two picked, its textures filtered and the image denoised), `filtering_test` and `classic_test`
  are new GPU tolerance cases.
- **The GPU's first-start compile stays at about 8 minutes.** OptiX inlines every function that
  asks for its thread's launch index at each of its calls; a first try that looked the footprint up
  by the launch index in the texture code tripled the compile. The footprint now travels on the
  copy of the hit's shape that its textures are read with.

![picks_test and filtering_test on the CPU and the GPU](docs/images/changelog/0.38.4.22-picks-filtering-cpu-gpu.jpg)

With the path tracer: the CPU on 16 threads (left) and the RTX 3050 (right). `picks_test` at
720×480 (its picked lights, coated ball, velvet roll and filtered checks, denoised) matches to
55.0 dB and takes 38.0 s on the GPU against 45.9 s; `filtering_test` at 720×360, its distant
checks and grids averaged to grey alike, matches to 63.2 dB.

- The CPU's images are unchanged: every reference render matches byte for byte.
- Next, 0.38.4.23: motion (moving and animated objects), spectral tracing and glass's dispersion
  on the GPU; 0.38.4.24: the printed, subsurface and regolith materials; then 0.38.4.25 renders
  the torture test there.

### Added
- GPU: weighted light sampling, layered materials over an ambient base, cavity textures, texture
  filtering (ray footprints, the checker's box filter, image mipmaps), the denoiser's passes.
- `scenes/picks_test.ray`, and GPU tolerance cases for it, `filtering_test` and `classic_test`.

## [2026-alpha-0.38.4.21] - 2026-12-18

The first step toward the torture test on the GPU (roadmap 0.38.4, at Jeffrey's ask): lights'
slides and mapped settings, and mirrors and glass whose settings a texture drives.

- **Lights on the GPU take their slides** (a `filter`, as a projector's or a spot's gobo; the
  shared `LightFilterPoint` reads it where `CLight::FilterAt`, `CSpotLight::FilterAt` and
  `CDirectionalLight::FilterAt` do), **a mapped `intensity`** and **a mapped `tint`**, read at the
  lit point. A rectangle light's slide isn't carried yet.
- **The caustics texture** is shared code now (`RayShared::CausticsPattern`): the CPU calls it,
  in its own steps, so its images are unchanged, and the GPU draws it.
- **Mirrors and glass on the GPU** take a textured `roughness`, glass a textured
  `indexOfRefraction`, and glass whose `attenuationColor` or `attenuationDistance` a texture drives
  is added up a step at a time through the glass, as `CTransparentMaterial::VolumeTransmittance`
  does. Glass with an Abbe number (dispersion) still renders on the CPU.
- `projector_test`, `underwater_test` and `maps_test` now render on the GPU; they are new GPU
  tolerance cases. `maps_test`'s rough glass, whose roughness and index vary with textures, sends
  some paths another way in float: it matches to 42 dB, mean brightness within 0.01%.

![projector_test and maps_test on the CPU and the GPU](docs/images/changelog/0.38.4.21-lights-glass-cpu-gpu.jpg)

720×480 with the path tracer: the CPU on 16 threads (left) and the RTX 3050 (right). The slides
and the textured glass match (82.0 and 42.5 dB). Scenes this small take about as long either way:
the GPU spends most of its second on starting up.

- The torture test still renders on the CPU. What it still needs on the GPU comes in 0.38.4.22
  to 0.38.4.24 (weighted light sampling, a layered material over a glow, cavity textures, texture
  filtering, motion, spectral tracing and dispersion, the printed, subsurface and regolith
  materials); 0.38.4.25 renders it there and times it against the CPU and 0.37.
- The CPU's images are unchanged: every reference render matches byte for byte.
- The GPU's first start compiles its program for about 7 minutes (7 min 14 s, about what it took
  before this step); the driver caches it, so later starts take under a second.

### Added
- GPU: light filters, mapped light strength and tint; textured roughness on mirrors and glass,
  textured index of refraction, and textured absorption through glass; the caustics texture.

### Changed
- `CCausticsTexture` draws its web through the shared `RayShared::CausticsPattern`.

## [2026-alpha-0.38.4.20] - 2026-12-18

Ray's first zoom lens and Technicolor film (roadmap 0.38.4, both at Jeffrey's ask).

**`zoom-35-70mm`**, a 35 to 70 mm f/3.5 to 5.4 zoom for 35 mm film, Ray's own design in the
two-group form of the standard zooms of the 1970s and 1980s: a negative front group (a crown
meniscus and a flint) and a positive rear group of four elements behind the stop. A lens's new
`focalLength` sets it: `CLens::Prepare` moves the front group, finding by bisection the air behind
it (`s_aoZooms`, the zoom table in `Lens.cpp`) that gives that focal length, and the focus then
places the film as for any lens, so the lens grows longer toward 35 mm and opens less wide toward
70 (f/3.5, f/4.3 at 50 mm, f/5.4). Its glass was designed for this release by damped least squares
on real rays in three colors (the d, F and C lines) at 35, 50 and 70 mm, on axis and at half, three
quarters and all of the frame's half diagonal: RMS spots of 0.005 to 0.15 mm wide open, sharpest at
50 mm, the corners softest at the ends of the range. Without `focalLength` it rests at 50 mm. The
GPU traces it like any lens (0.38.4.19), so it zooms there too.

![The zoom at 35, 50 and 70 mm](docs/images/changelog/0.38.4.20-zoom.jpg)

`zoom_test` from one place at 35, 50 and 70 mm (f/4.5, f/4.5 and f/5.6): the frame narrows, the
background grows, and the depth of field shrinks.

**`technicolor`**, Technicolor's three-strip process (Process 4, 1932 to 1955), as a dye-transfer
print: three black-and-white separations exposed at once behind a beam-splitting prism, printed in
cyan, magenta and yellow dyes over a faint silver key image. The stock's red, green and blue are
nearly pure separations, its curves steep (gammas 2.3, 2.2 and 2.1, a maximum density of 3.2) and
its grain almost none, and a new `SStock` field, `nKey`, adds the key: density from the green record
laid under all three dyes, which deepens the shadows. ISO 8, about the speed of the camera in the
late 1930s.

![Ektachrome MS and Technicolor](docs/images/changelog/0.38.4.20-technicolor.jpg)

`film_test` on Ektachrome MS (left) and Technicolor (right), exposed for each stock's speed: the
balls deep and pure, the gray steps' shadows darker under the key, and no grain.

- New scenes `zoom_test.ray` and `technicolor_test.ray`, with references, previews, render tests
  and GPU tolerance cases (79.1 and 73.6 dB against the CPU); `scenes/cutaways/zoom-35-70mm.ray`
  shows the zoom's glass at 50 mm.
- The torture test is unchanged: as with film and camera bodies before (0.20), a new lens or stock
  there would change every pixel of it. 0.38.4.21 renders it on the GPU.

### Added
- The `zoom-35-70mm` prescription and a lens's `focalLength`.
- The `technicolor` film stock.

## [2026-alpha-0.38.4.19] - 2026-12-17

A real lens traced on the GPU (roadmap 0.38.4). Until now the CPU made every camera ray through a
lens (`CCamera::PrimaryRay`, through `CLens`) and handed them to the GPU, round by round. `CLens`'s
geometry (meeting a surface, aspheres and cylinders, the stop and its blades, bending a ray, the
film's curve and movements, the pupils' pass weights) and the whole camera ray for a lens without
ghosts moved into the shared code (`core/shared/SharedLens.h`), templated on the scalar. The CPU
runs it in double, making its own operations in its order, and its images are byte for byte the
same. The GPU (`CLens::Snapshot`, `CCamera::LensSnapshot`) gets the lens's surfaces, pupils and
pass tables and traces its own camera rays through the glass in float; the lens point is still
drawn in double, so it draws the CPU's numbers. A lens with ghosts, and a mirror with no lens,
still make their rays on the CPU.

![bokeh_test on the CPU and on the GPU](docs/images/changelog/0.38.4.19-lens-cpu-gpu.jpg)

`scenes/bokeh_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads (left, 34.0 s)
and the GPU, a laptop's RTX 3050 (right, 5.8 s), matching to 52.6 dB. Look for nothing: they are
the same. With its rays made on the CPU the GPU took 30.6 s, so the lens alone made it 5.3 times
faster here. At 320×240 the depth-of-field chess scene is a little faster and the anamorphic as
fast. Traced in double the GPU was slower than the CPU's rays (the anamorphic 4 times), hence
float.

- All 15 lens cases in `tests/reference/gpu_tolerances.json` match the CPU (39.5 to 68.4 dB);
  71 of the 72 cases passed on pico-dev (`classic_nefertiti`, which has no lens, couldn't get the
  1.1 GB it needs while another program held the GPU's memory).
- The roadmap adds 0.38.4.21 (the torture test on the GPU with the path tracer, its wall time
  against the CPU's and 0.37's), the single-precision CPU mode as 0.38.6, 0.39.5 (the torture test
  on the GPU with Ray's own integrator), 1.0.0 (out of alpha: bundled releases and the Unreal
  plugin, user guides) and the speed push, 1.1 to 1.5; the gallery's plans list them too.

### Added
- Real lenses traced through their glass on the GPU with `--device cuda`.

### Changed
- `CLens` and `CCamera::LensPoint` use the shared lens code; images byte for byte the same.

## [2026-alpha-0.38.4.18] - 2026-12-17

Bezier patches and B-spline surfaces on the GPU (roadmap 0.38.4, #60). `CBezier`'s tracer (the
tree of nearly flat pieces, each piece's start from its corners' triangles, Newton's method to the
surface, the normal, and finding where a point is on the surface) moved into the shared code
(`SharedBezier.h`). The CPU runs it in double as before, and its images are byte for byte the
same. The GPU (`LOCAL_BEZIER`, its patches, points, pieces and tree in lists of their own, with
float copies) runs the same search in float and takes Newton's last steps in double to the CPU's
tolerance. It keeps only the hit point, so it finds the patch and (u, v) for the normal by meeting
the point again with a short ray, and for textures by the CPU's own search, in float with a double
finish.

![patches_test on the CPU and on the GPU](docs/images/changelog/0.38.4.18-patches-cpu-gpu.jpg)

`scenes/patches_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads (left, 11.6 s)
and the GPU, a laptop's RTX 3050 (right, 18.8 s), matching to 68.6 dB. Look for nothing: they are
the same. Patches are the one shape the GPU is slower at: each ray runs its own Newton's method,
so the GPU's threads drift apart, and the last steps need double, which this card runs at 1/64 of
float's speed. 0.38.5, which runs the GPU beside the CPU's threads, sends the tiles a patch
surface covers to the CPU first.

- 85 of the 129 sample scenes can go to the GPU (with `--integrator path`), `patches_test`
  (60.3 dB) and `nurbs_test` (71.9 dB) among them.
- `tests/reference/gpu_tolerances.json` has 72 cases: `patches_test` and `nurbs_test` are new.

### Added
- Bezier patches and B-spline surfaces with `--device cuda`.

### Changed
- `CBezier` (and so `CBSpline`) traces, and finds points on its surface, through the shared code.

## [2026-alpha-0.38.4.17] - 2026-12-17

Implicit surfaces on the GPU (roadmap 0.38.4, #60). The stack machine that runs a compiled formula,
with its exact slopes for normals, moved out of `CExpression` into the shared code
(`SharedExpression.h`), and the implicit surface's march (short steps, longer where its Lipschitz
bound allows, then halving) and normal into `SharedFields.h`. The CPU runs them in double, and its
images are byte for byte the same. The GPU runs the same program in float: an implicit surface's
record (`LOCAL_IMPLICIT`) points into a list of the scene's programs. A csg on the GPU no longer
treats an implicit surface as closed: its box cuts it open, so a ray can enter it through the box's
side with no crossing, which the CPU counts as it is.

![gpu_implicit_test on the CPU and on the GPU](docs/images/changelog/0.38.4.17-implicit-cpu-gpu.jpg)

The new `scenes/gpu_implicit_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 205.8 s) and the GPU, a laptop's RTX 3050 (right, 130.7 s), matching to 51.8 dB. A torus
written as a formula, a Schwarz P lattice cut by a box (a csg), a sphere rippled by sines, and a
ball on a cube made with `min`. Look for nothing: they are the same.

- 83 of the 129 sample scenes can go to the GPU (with `--integrator path`), `implicit_test`
  (52.1 dB) among them.
- `tests/reference/gpu_tolerances.json` has 70 cases: `implicit_test` and `gpu_implicit` (49.4 dB)
  are new.

### Added
- Implicit surfaces with `--device cuda`.

### Changed
- `CExpression` runs its program, and `CImplicit` traces, through the shared code.

### Fixed
- A csg on the GPU with an implicit surface as a part: rays entering it through its box's side.

## [2026-alpha-0.38.4.16] - 2026-12-17

Fractals and blobs on the GPU (roadmap 0.38.4, #60). What the field shapes share (the box a ray is
clipped to, the surface coordinates on a sphere about the center), the fractals' distance
estimates (the Mandelbulb, the Menger sponge and the Sierpinski tetrahedron), their sphere
tracing and normals, and the blob's hit test (the balls it passes through sorted by where the ray
enters and leaves them, each stretch's sum a polynomial of degree six) and normal moved into the
shared code (`SharedFields.h`). The CPU runs it in double with its own sort and root search, and
its images are byte for byte the same. On the GPU a fractal is sphere traced in float, and a
blob's balls go in a list of their own (`LOCAL_BLOB`, up to 32 balls a blob; more stay on the CPU,
which says so), its roots found in float and polished in double, as a lathe's are. A Mandelbulb's
detail is chaotic, so at one sample a pixel float's rounding sends some of its rays down other
paths: its tolerance cases are traced at 16 samples a pixel, where the noise averages out.

![gpu_fields_test on the CPU and on the GPU](docs/images/changelog/0.38.4.16-fields-cpu-gpu.jpg)

The new `scenes/gpu_fields_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 554.1 s) and the GPU, a laptop's RTX 3050 (right, 77.8 s), matching to 47.2 dB. A blue
Mandelbulb, a checkered Menger sponge, a red blob with a negative ball pressing a dent in it, a
green blob with a ball taken out (a csg) and a white Sierpinski tetrahedron. Look for nothing:
they are the same.

- 81 of the 128 sample scenes can go to the GPU (with `--integrator path`), `fractal_test`
  (43.4 dB) and `blob_test` (53.5 dB) among them.
- `tests/reference/gpu_tolerances.json` has 68 cases: `fractal_test`, `blob_test` and
  `gpu_fields` (41.1 dB) are new.

### Added
- Fractals and blobs with `--device cuda`.

### Changed
- `CFractal` and `CBlob` trace through the shared code, and `CFieldShape` clips rays and works out
  surface coordinates through it.

## [2026-alpha-0.38.4.15] - 2026-12-17

Lathes on the GPU (roadmap 0.38.4, #60). The lathe's hit test (each piece of its profile, spun
round the axis, meets a ray where a polynomial of degree up to six is zero), its end faces, its
normal and its surface coordinates (both from the profile's nearest point) moved into the shared
code (`SharedLathe.h`); the CPU runs it in double with its own root search, in its order, and its
images are byte for byte the same. The GPU carries each lathe's pieces and end-face outline in
lists of their own (`LOCAL_LATHE`). Its sums stay in double, which a laptop's GPU does at a
small fraction of its float speed, so it finds each root in float first (regula falsi between the
polynomial's turning points) and polishes it with the CPU's Newton steps in double. That took
`lathe_test` at 720×480 from 75 s to 38 s on the GPU: level with the CPU's 16 threads, not ahead.

![gpu_lathe_test on the CPU and on the GPU](docs/images/changelog/0.38.4.15-lathe-cpu-gpu.jpg)

The new `scenes/gpu_lathe_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 21.8 s) and the GPU, a laptop's RTX 3050 (right, 17.5 s), matching to 58.5 dB. A blue
vase turned 220 degrees and capped, an open checkered bowl, a red lathe with a ball taken out of it
(a csg) and a green drop. Look for nothing: they are the same.

- 78 of the 127 sample scenes can go to the GPU (with `--integrator path`), `lathe_test`
  (46.5 dB) among them.
- `tests/reference/gpu_tolerances.json` has 65 cases: `lathe_test` and `gpu_lathe` (50.3 dB) are
  new.

### Added
- Lathes with `--device cuda`.

### Changed
- `CLathe` traces through the shared code.

## [2026-alpha-0.38.4.14] - 2026-12-17

Rounded boxes, superquadrics and single triangles on the GPU (roadmap 0.38.4, #60). The rounded
box's hit (three slabs, twelve edge cylinders and eight corner balls, their stretches together),
normal and surface coordinates, and the superquadric's (its field found along the ray by a golden
section search and bisection, or stepped through for a pinched one; its normal the field's
gradient) moved into the shared code (`LOCAL_ROUNDED_BOX`, `LOCAL_SUPERQUADRIC` in
`SharedLocalShapes.h`), which the CPU now runs in double with its own operations in its order. On
the GPU, in float, the superquadric's gradient steps farther (3e-4 of its size, not 1e-6). A
triangle on its own goes to the GPU as a mesh of one face, traced on its hardware as a mesh's are.
CPU images are byte for byte the same. Lathes, whose profile solver is larger, are the next step.

![gpu_quadrics_test on the CPU and on the GPU](docs/images/changelog/0.38.4.14-quadrics-cpu-gpu.jpg)

The new `scenes/gpu_quadrics_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 104.7 s) and the GPU, a laptop's RTX 3050 (right, 43.5 s), matching to 53.7 dB. A marble
rounded box, a gold superquadric cylinder, a blue pinched star, a glass rounded box with a
superquadric scoop taken out (a csg) and a checkered triangle behind them. Look for nothing: they
are the same.

- 76 of the 126 sample scenes can go to the GPU (with `--integrator path`), `shapes_test`
  (45.8 dB), `triangle` and `triangle2` among them.
- `tests/reference/gpu_tolerances.json` has 63 cases: `gpu_quadrics` (47.1 dB), `shapes_test`,
  `triangle` and `triangle2` are new.

### Added
- Rounded boxes, superquadrics and single triangles with `--device cuda`.

### Changed
- `CRoundedBox` and `CSuperquadric` trace through the shared code.

## [2026-alpha-0.38.4.13] - 2026-12-16

Constructive solid geometry on the GPU (roadmap 0.38.4, #60). A csg's parts go to the GPU as shapes
of their own that only it traces (`SHAPE_CSG`, its parts listed in `anCsgParts`), and one GPU
primitive walks them as `CCsg::Find` does: every crossing of each part, each found by asking the
part again from just past the one before, sorted, then walked until the solid's inside changes.
Nested csgs (three deep) are walked by a function for each depth, without recursion. The part
crossed there is what is shaded, its normal turned inside out where it is subtracted, with the
csg's materials and bump map or, with `childMaterials`, its own. Parts may be spheres, boxes,
cylinders, cones, the other analytic shapes and tori; a csg with a mesh, text or another shape the
GPU can't carry stays on the CPU, which names it. Float needed two guards the CPU's double doesn't:
a part is first asked from just before its box, and a sphere part is tested about its center, so a
ray grazing a part doesn't find one crossing of the pair and leave it inside (faint rings, before
the fix). CPU images are byte for byte the same.

![gpu_csg_test on the CPU and on the GPU](docs/images/changelog/0.38.4.13-csg-cpu-gpu.jpg)

The new `scenes/gpu_csg_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads (left,
16.9 s) and the GPU, a laptop's RTX 3050 (right, 8.4 s), matching to 58.4 dB. A marble block with a
red bore and a blue torus groove (`childMaterials`), a gold Steinmetz solid (three cylinders'
intersection), a glass ball with a cone bitten out and a smaller ball inside it, and a cells-textured
rounded cube with three holes through it (a csg in a csg). Look for nothing: they are the same.

- 72 of the 125 sample scenes can go to the GPU (with `--integrator path`), `csg_test` among them
  (58.8 dB).
- `tests/reference/gpu_tolerances.json` has 59 cases: `gpu_csg` (50.2 dB) and `csg_test` are new.
- The roadmap adds a step at the end of 0.38.4, at Jeffrey's ask: a real lens's rays traced through
  its glass on the GPU, with Ray's first zoom lens and a Technicolor film stock.

### Added
- Csgs with `--device cuda`.

## [2026-alpha-0.38.4.12] - 2026-12-16

The torus on the GPU (roadmap 0.38.4, #60). A ray meets a torus where a quartic is zero, and float
loses a thin ring, so the GPU solves it in double, as the CPU does. The torus's hit, normal and
surface coordinates moved into the shared code (`LOCAL_TORUS` in `SharedLocalShapes.h`), and a new
`SharedPolynomial.h` holds the plain root search that `CLocalShape::PolynomialRoots` speeds up: the
derivative's roots split the range into stretches that only rise or fall, and each root is bisected
down to neighboring doubles, each product and sum rounded on its own. The CPU keeps its faster
search, which skips only work it can prove changes nothing; `format_test` checks that the two find
the same roots, bit for bit (38,789 roots of random quartics and sextics). CPU images are byte for
byte the same.

![gpu_torus_test on the CPU and on the GPU](docs/images/changelog/0.38.4.12-torus-cpu-gpu.jpg)

The new `scenes/gpu_torus_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 10.3 s) and the GPU, a laptop's RTX 3050 (right, 7.9 s), matching to 57.5 dB. A marble
doughnut, a tilted ring in a cells texture, a gold ring standing on its rim and a thin glowing ring
on the floor. Look for nothing: they are the same.

- 70 of the 124 sample scenes can go to the GPU (with `--integrator path`), `caustics_test` among
  them.
- `tests/reference/gpu_tolerances.json` has 57 cases: `gpu_torus` (49.6 dB) and `caustics_test`
  (72.6 dB) are new.

### Added
- The torus with `--device cuda`.

## [2026-alpha-0.38.4.11] - 2026-12-16

Neon tubes' light on the GPU (roadmap 0.38.4, #60): a surface lit by a neon tube (a round `sweep`
or `neon` with glow samples) is now lit on the GPU as on the CPU. The CPU aims its shadow rays at a
tube along its middle line (each piece by about the angle it fills, a place along it evenly by
angle, a point across it), while the GPU aimed at it as at any mesh, over its faces by area: the
same light on average but different noise, which put `glow_test` at 32 dB. The aiming moved into
the shared code (`SweepAim` in `SharedShapes.h`), the snapshot carries each tube's middle line, and
the GPU aims the same way; CPU images are byte for byte the same.

![glow_test on the CPU and on the GPU](docs/images/changelog/0.38.4.11-neon-cpu-gpu.jpg)

`scenes/glow_test.ray` at 640×480 with the path integrator and its own 3×3 sampler: the CPU on 16
threads (left, 155.4 s) and the GPU, a laptop's RTX 3050 (right, 67.8 s), matching to 39.5 dB.
The neon tubes alone now match to 74 dB (from 32). What is left is the noise of nine samples a
pixel lit by a bright glowing lamp: at 144 samples a pixel the GPU's image is within 0.8 (of 255,
RMS) of the CPU's, and at nine both are as noisy as each other (8.8 and 9.2 RMS against it).

- `tests/reference/gpu_tolerances.json` has 55 cases: `glow_test` (39.4 dB) is new, with a
  looser mean difference for its noise.

### Fixed
- `--device cuda` lit surfaces near neon tubes with different noise from the CPU's.

## [2026-alpha-0.38.4.10] - 2026-12-16

Haze that scatters light on the GPU (roadmap 0.38.4, #60): a haze or volume with a `scatter` now
sends the light of the scene's lamps, its sun and its glowing objects toward the eye on the GPU as
on the CPU: spotlight beams, halos round lamps and glowing balls, sunlit mist. The GPU follows
`CScene::ScatteredAlong` step for step, drawing the same sample points: a sunlit step falls by the
share of light the haze lets through, a lamp's or glowing object's crowds toward the place nearest
it (equiangular sampling), and each step sends a shadow ray to the light. The equiangular setup and
step and the sunlit step's depth moved into the shared code (`SharedHaze.h`) first; the CPU calls
them, every image byte for byte the same.

![gpu_beams_test on the CPU and on the GPU](docs/images/changelog/0.38.4.10-haze-scatter-cpu-gpu.jpg)

The new `scenes/gpu_beams_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 100.3 s) and the GPU, a laptop's RTX 3050 (right, 93.2 s), matching to 58.9 dB. Scattering
haze over the whole scene, a denser box of it at the back right and a small glowing ball with its
halo. Look for nothing: they are the same. Scattering costs a shadow ray per step, per light, per
bounce, and the GPU gains little over 16 CPU threads here; making that cheaper is for later.

- 68 of the 123 sample scenes can go to the GPU (with `--integrator path`), `clouds_test` and
  `smoke_test` among the new ones.
- `tests/reference/gpu_tolerances.json` has 54 cases: `gpu_beams` (56.2 dB), `clouds_test`
  (72.7 dB) and `smoke_test` (75.6 dB) are new.
- Known: `glow_test` runs on the GPU but its neon tubes' glow differs from the CPU's (32 dB, with
  or without haze); the neon tubes are next on the list.

### Added
- Haze and volumes that scatter light, with `--device cuda`.

## [2026-alpha-0.38.4.9] - 2026-12-16

Haze and volumes on the GPU (roadmap 0.38.4, #60): the scene's haze and its volumes dim and tint
every ray the GPU traces, camera rays and bounces alike, and the light on its way from each lamp
and glowing object, as on the CPU. Even haze, haze thinning with height, haze in a box or an
ellipsoid, and textured smoke (marched, each ray's steps read where its sample puts them) all go.
Haze's math moved into the shared code first (`core/shared/SharedHaze.h`: the stretch in the box,
the density, the closed-form and marched depth, the transmittance and how a color is seen through
it); `CHaze` calls it, every image byte for byte the same. Haze that scatters lamp light toward the
eye (beams and halos) is the next step.

![gpu_haze_test on the CPU and on the GPU](docs/images/changelog/0.38.4.9-haze-cpu-gpu.jpg)

The new `scenes/gpu_haze_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 36.5 s) and the GPU, a laptop's RTX 3050 (right, 16.8 s), matching to 62.8 dB. Ground mist
over the floor, a pale blue ellipsoid round the marble ball, a puff of textured smoke beside the
gold and an orange box of haze round the cells box. Look for nothing: they are the same.

- 64 of the 122 sample scenes can go to the GPU (with `--integrator path`): `haze_test` and the new
  one. The other haze scenes scatter light, or have a directional light.
- `tests/reference/gpu_tolerances.json` has 51 cases, `gpu_haze` (61.2 dB) and `haze_test`
  (66.9 dB) among them.
- Known: a haze with an untextured density and a `fade` has no density at all on the CPU (its
  reader sets the density before it knows the haze is marched); no sample scene has one, and the
  GPU does the same.

### Added
- Haze and volumes (without scattered light) with `--device cuda`.
- `scenes/gpu_haze_test.ray`.

### Changed
- `CHaze`'s math is in `core/shared/SharedHaze.h`; images are byte for byte the same.

## [2026-alpha-0.38.4.8] - 2026-12-16

Textured material influences on the GPU (roadmap 0.38.4, #60). A material's share of a surface
(`influence`) can be a texture's channel, scaled and moved, as any number setting can; the scene
snapshot now carries it as a textured number, and the GPU reads it at the point it shades, wherever
it used the constant: lights, glows, the sky's light, mirrors', glass's and metals' rays on and a
layered material's bases.

![gpu_influence_test on the CPU and on the GPU](docs/images/changelog/0.38.4.8-influence-cpu-gpu.jpg)

The new `scenes/gpu_influence_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 22.9 s) and the GPU, a laptop's RTX 3050 (right, 11.9 s), matching to 60.1 dB. A floor of
two colors and a gold ball checkered by solid checker textures' influences, copper veined by a
marble's brightness and a ball glowing where a noise is bright. Look for nothing: they are the same.

- 62 of the 121 sample scenes can go to the GPU (with `--integrator path`): the new one. Each
  scene with a textured influence also has something else the GPU can't render yet (the Whitted
  integrator, haze, a torus).
- `tests/reference/gpu_tolerances.json` has 49 cases, `gpu_influence` (54.0 dB) among them.
- Known: a glow with a negative influence (a constant one too) differs between the CPU and the
  GPU (39 dB); the test scene keeps its influences from 0 up.

### Added
- Textured material influences with `--device cuda`.
- `scenes/gpu_influence_test.ray`.

## [2026-alpha-0.38.4.7] - 2026-12-16

The adaptive sampler through a real lens on the GPU (roadmap 0.38.4, #60). The CPU makes a lens's
camera rays (its own lens code, in double), so the GPU can't ask for them one at a time as a pixel
settles; it goes in rounds instead. The first round is each pixel's least rays; after each, the GPU
says which pixels have enough, and the next round's rays, twice as many as the pixel has taken so
far, are traced through the lens only for the pixels still settling. Each pixel's sums wait on the
GPU between rounds. The pixels take exactly the CPU's rays in the CPU's order, so the stopping
rule sees what it sees on the CPU.

![anamorphic_test with the adaptive sampler on the CPU and on the GPU](docs/images/changelog/0.38.4.7-lens-adaptive-cpu-gpu.jpg)

`anamorphic_test` (path-traced, through its anamorphic attachment) at 960×400 with
`adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`: the CPU on 16 threads
(above, 11.6 s) and the GPU, a laptop's RTX 3050 (below, 10.7 s), matching to 54.7 dB. Look for
nothing: the oval bokeh and the checkered ball are the same. A lens's scenes stay about as fast
on the GPU as on the CPU, as the lens itself is traced on the CPU.

- Making every pixel's most rays up front instead, and letting the GPU take what it needs, was
  twice as slow at 160×120 (8.3 s against 4.2 s), so it was dropped.
- 61 of the 120 sample scenes can go to the GPU (with `--integrator path`). 0.38.4.6 counted 62:
  a check that ran out of time missed `classic_nefertiti_turntable`'s animation. The toy car
  showcase, which the lens sampler was meant to free, also has a denoiser, so it waits with the
  helmet on passes, in 0.38.5.
- `tests/reference/gpu_tolerances.json` has 48 cases, `lens_adaptive` (43.7 dB) and
  `anamorphic_adaptive` (52.7 dB) among them.

### Added
- The adaptive sampler through a real lens with `--device cuda`.

## [2026-alpha-0.38.4.6] - 2026-12-16

The adaptive sampler on the GPU (roadmap 0.38.4, #60): rays until each pixel settles, as
`CAdaptiveSampler` decides it. Its math moved into the shared code first
(`core/shared/SharedAdaptive.h`: the pixel's shift of the R2 sequence, where each ray falls, the
running sums and the stopping rule, with or without channels and Student's t); the CPU calls it,
every image byte for byte the same. Each GPU thread runs one pixel's rays in one loop for every
sampler, keeping the sums in double, so it draws the CPU's sample points. 62 of the 120 sample
scenes can now go to the GPU (with `--integrator path`).

![cornell_path with the adaptive sampler on the CPU and on the GPU](docs/images/changelog/0.38.4.6-adaptive-cpu-gpu.jpg)

`cornell_path` at 640×640 with `adaptive:min=16,max=256,threshold=0.004,confidence=0.95,channels=rgb`:
the CPU on 16 threads (left, 604 s) and the GPU, a laptop's RTX 3050 (right, 91.9 s, 6.6 times as
fast), matching to 46.9 dB. Look for nothing: the noise falls in the same places.

- **Exact sample points:** nvcc fuses a multiply and an add into one operation by default, which
  Ray's CPU builds never do, so from a pixel's third ray on the GPU's sample points came out a bit
  apart from the CPU's and every path after them differed. The shared code's double products and
  sums (`MulD`, `AddD` in `RayShared.h`) now round each step on the GPU as the CPU does.
- **GPU speed and compile time:** a material's number and color settings moved out of its record
  into tables of their own, so the record the GPU reads at every hit is small again. This won back
  most of 0.38.4.5's slowdown (`cornell_path_hd` 19.5 s in 0.38.4.5, 15–16 s now, 13.9 s in
  0.38.4.4) and cut the driver's first compile of the GPU program from about 120 s to 44 s.
- The adaptive sampler through a real lens is still named unsupported (the toy car showcase waits
  on it, next); the helmet showcase waits on passes (its denoiser), in 0.38.5.
- `tests/reference/gpu_tolerances.json` has 46 cases, `gpu_gltf_adaptive` (72.0 dB) and
  `cornell_adaptive` (43.2 dB) among them.

### Added
- The adaptive sampler with `--device cuda` (through a pinhole).
- **Unreal plugin: glowing meshes as lights, and light bounced between surfaces.** The Ray Path
  Tracer pass's new **Emissive Light Samples** setting (default 0, as before) gives an emissive
  mesh's `glow` that many shadow rays, so it lights the level as a lamp of its own shape, with soft
  shadows. **Indirect Bounces** (default 0, off), **Indirect Samples**, **Indirect Objects** and
  **Indirect Distance** turn on Ray's `indirect` light for the level, so light carries from surface
  to surface and colors bleed (the red box's shaded side lit by the floor, the floor warmed by the
  box). The test level (`tests/make_mrq_level_test.py`) takes `RAY_TEST_GLOW_LIGHT`,
  `RAY_TEST_BOUNCES` and `RAY_TEST_BOUNCE_SAMPLES`, and `test_mrq.sh` checks that the glowing cube
  lights the floor and that bounced light reaches the box's shaded side. No core change, so no
  reference render or torture render changes. Rendered with both, the 0.36 test level's dolly as a
  24-frame animation (640×480, 64 rays a pixel, Open Image Denoise, one bounce with one gathering
  ray an object, 8 shadow rays to the cube: 82 minutes on pico-dev's 16 cores, about 3½ minutes a
  frame): [Ray alone](docs/images/unreal/dolly_bounce.mp4) and
  [beside Unreal's own pass](docs/images/unreal/dolly_bounce_side_by_side.mp4).

  ![The test level as before, with the glowing cube as a light, and with one bounce of light between surfaces](docs/images/changelog/unreal-glow-bounce.jpg)

### Changed
- `CAdaptiveSampler` calls the shared code; the CPU's images are unchanged (349 tests).
- The GPU's materials keep their settings in tables of their own (faster, quicker to compile).

## [2026-alpha-0.38.4.5] - 2026-12-15

Layered materials on the GPU (roadmap 0.38.4, #60): a clear coat (tinted or not, rough or not),
an iridescent thin film and a sheen over any base materials the GPU carries, as glTF's
clearcoat, iridescence and sheen extensions give them. `CLayeredMaterial`'s math moved into the
shared code first (`core/shared/SharedLayers.h`: the coat's and film's reflectance, the film's
color over 32 wavelengths, the sheen's lobe and albedo, and what the layers make of the light the
base sends back), the CPU calling it with every image byte for byte the same. The film's
wavelength weights and the sheen's albedo table are worked out once on the host and handed to the
GPU. 61 of the 120 sample scenes can now go to the GPU.

![gltf_materials_test on the CPU and on the GPU](docs/images/changelog/0.38.4.5-layered-cpu-gpu.jpg)

`gltf_materials_test` (path-traced) at 1120×256 with 64 samples a pixel: the CPU on 16 threads
(above, 23.4 s) and the GPU, a laptop's RTX 3050 (below, 13.5 s), matching to 56.0 dB. Look for
nothing: the clear-coated, sheen and iridescent spheres are the same.

- The GPU's material code is restructured: one function shades a material's view (a mirror's,
  glass's, metal's or PBR surface's ray on, a glow's color) with its weight scaled, so a layered
  material runs its base materials through it under the layers, then adds the top's reflection;
  another lights a material, so the lights, the sky and the path's bounce all see a layered
  material's coat, sheen and highlight.
- A layered material over a glow, or within another layered material, is still named unsupported.
- `tests/reference/gpu_tolerances.json` has 44 cases, `gltf_materials` (52.1 dB at 320×240) among
  them. The helmet and toy car showcases now wait only on the adaptive sampler.

### Added
- Layered materials (coat, film, sheen) with `--device cuda`.

### Changed
- `CLayeredMaterial` calls the shared code; the CPU's images are unchanged.

## [2026-alpha-0.38.4.4] - 2026-12-15

glTF models on the GPU (roadmap 0.38.4, #60): the metallic-roughness (`pbr`) material, number
settings a texture drives, a model's images on its faces (base color, metallicRoughness, normal
and emissive), combine textures and glTF parts' alpha cut-outs. As before, the CPU's math moved
into the shared code first and the CPU calls it, every image byte for byte the same.

![gpu_gltf_test on the CPU and on the GPU](docs/images/changelog/0.38.4.4-gltf-cpu-gpu.jpg)

The new `scenes/gpu_gltf_test.ray` (Khronos' SciFiHelmet, BoomBox and Lantern sample models in
their own materials, under a sphere light and a sky) at 960×720 with 64 samples a pixel: the CPU
on 16 threads (left, 67.9 s) and the GPU, a laptop's RTX 3050 (right, 28.8 s), matching to
67.7 dB. Look for nothing: the helmet's normal-mapped panels, the lantern's glowing glass and the
wood's grain are the same.

- **Shared code**: `CPbrMaterial`'s Schlick term, GGX highlight, lit color and clear reflection
  (`PbrSchlick`, `PbrHighlight`, `PbrFacing`, `PbrLit`, `PbrMirror` in `SharedMaterials.h`), and a
  model image's read through a face's image coordinates (`FaceWeights`, `ModelImageColor` in
  `SharedTextures.h`).
- **Textured settings**: `SSceneSnapshot` carries a `CScalarMap` as a record (its constant, or its
  texture, channel, scale, offset and range), read at the point on the GPU as `CScalarMap::At`
  reads it: a `pbr` material's metallic, roughness and index, and a bump map's depth or strength.
  Textured material influences are still named unsupported.
- **Model images**: each face of a glTF mesh carries its images (one for each map), image
  coordinates, base color factor and part alpha; the `faceColors` texture reads them, and a glTF
  part masked by its alpha is cut in the GPU's any-hit program.
- **Combine textures** whose parts are not combines themselves.
- `tests/reference/gpu_tolerances.json` has 43 cases, `gpu_gltf` (66.5 dB at 320×240) among them.
  The other glTF scenes still wait on layered materials (clear coat, sheen, film), the next step.

### Added
- The `pbr` material, textured number settings, glTF model images, combine textures and glTF
  alpha cut-outs with `--device cuda`.
- `scenes/gpu_gltf_test.ray`.

### Changed
- `CPbrMaterial` and `CMeshFace::SurfaceImage` call the shared code; the CPU's images are
  unchanged.

## [2026-alpha-0.38.4.3] - 2026-12-15

Meshes on the GPU (roadmap 0.38.4, #60): parts in their own materials and bumps, colored models'
face colors, alpha cut-outs, and instances in their source's materials. Meshes were the most common
reason a sample scene couldn't go to the GPU (16 scenes, 6 with nothing else in the way).

![chess_dof_test on the CPU and on the GPU](docs/images/changelog/0.38.4.3-chess-cpu-gpu.jpg)

`chess_dof_test` (path-traced, through its lens) at 960×540 with 64 samples a pixel: the CPU on
16 threads (left, 279.9 s) and the GPU, a laptop's RTX 3050 (right, 67.6 s), matching to 67.8 dB.
Look for nothing: the pieces are a glTF model's parts, each in its own material.

- **Parts**: each face's materials and bump (`CMesh::FaceMaterials`) go to the snapshot as a
  material set where they aren't the mesh's own, and the GPU reads the face's set wherever it read
  the shape's materials. An instance that wears its source's materials goes the same way.
- **Face colors**: a colored model's faces' colors, read by the `faceColors` texture (its default
  where a face has none).
- **Cut-outs**: a mesh's `cutout` (one channel of a picture through the faces' surface coordinates)
  is tested in the GPU's any-hit program, so a cut-away part of a face lets rays through. The
  channel's bilinear read moved into the shared code (`RayShared::ImageChannel`); the CPU calls it,
  its images unchanged.
- What `SSceneSnapshot` can't carry is now named one by one: meshes with their model's images (and
  a glTF part's alpha cut-outs) wait for glTF's PBR materials, the next step.
- `tests/reference/gpu_tolerances.json` has 42 cases: `blend_test` 50.4 dB, `chess_dof_test` 66.8,
  `models_test` 55.8, `cutout_test` and `cutout_path` 62.8. `instances_test` without its layered
  rocks matches to 68.9 dB.

### Added
- Mesh parts, face colors, cut-outs and instances in their source's materials with `--device cuda`.

### Changed
- `CImageTexture::SampleChannel` calls the shared `RayShared::ImageChannel`; the CPU's images are
  unchanged.

## [2026-alpha-0.38.4.2] - 2026-12-15

Bump maps on the GPU (roadmap 0.38.4, #60): heights by central differences and normal maps in the
surface's tangent frame, from any texture the GPU carries. `CBumpMap::Perturb`'s math moved into
the shared code first (`core/shared/SharedBump.h`, `BumpTilt`), the CPU calling it in double with
every image byte for byte the same; the GPU calls the same function in float, reading the texture
near the point through its own lookup.

![bump_test on the CPU and on the GPU](docs/images/changelog/0.38.4.2-bump-cpu-gpu.jpg)

`bump_test` (path-traced) at 960×720 with 64 samples a pixel: the CPU on 16 threads (left,
49.2 s) and the GPU, a laptop's RTX 3050 (right, 16.0 s), matching to 50.0 dB. Look for nothing:
the hammered copper, the orange peel, the wood floor's grain and both brick walls' mortar are the
same.

- `SSceneSnapshot` has a bump map record (its texture, mode, depth, strength and step), and each
  shape names its own. A bump map whose depth or strength a texture drives is still named
  unsupported; that and the rest of the textured settings are 0.38.4's next step.
- `tests/reference/gpu_tolerances.json` has 37 cases, `bump_test` among them (44.5 dB at its own
  320×240). The other sample scenes with bump maps still wait on other features (textured bump
  depth, haze, meshes with parts, more shapes).

### Added
- Bump maps (height and normal) with `--device cuda`.

### Changed
- `CBumpMap::Perturb` calls the shared `RayShared::BumpTilt`; the CPU's images are unchanged.

## [2026-alpha-0.38.4.1] - 2026-12-15

Real lenses with the GPU (roadmap 0.38.4, #60). Rather than a second lens tracer, the host traces
each camera ray through the lens with the CPU's own code (`CCamera::PrimaryRay`, in double, the
pixel's rays together in SIMD lanes as the stratified sampler has them, spread over every core),
and the GPU traces those rays into the scene: the lens is exactly the CPU's, ghosts, pupil tables,
anamorphics, movements and all. A chromatic lens's three channels each keep their own color, as
the tile tracer does; a ray the lens blocks traces as black. A mirrored (direct positive) camera
goes the same way. 54 of the 117 sample scenes can now go to the GPU.

![anamorphic_test on the CPU and on the GPU](docs/images/changelog/0.38.4.1-anamorphic-cpu-gpu.jpg)

`anamorphic_test` (path-traced) at 960×400: the CPU on 16 threads (above, 10.7 s) and the GPU
(below, 12.3 s), matching to 53.8 dB. Look for nothing. In scenes this simple the lens is most of
the work, and it stays on the CPU, so the GPU is no faster; it pays where the scene is the work.

- `SSceneSnapshot`'s camera says whether it has a lens (or is mirrored) and how many channels;
  `CCudaBackend` makes those rays for each tile and the GPU's ray generation reads them.
- The solid checker's nudge off a cube's face is 1e-4 of a square in float (1e-6 stays the CPU's,
  in double): float's rounding flipped squares on a box side lying on a cube face
  (`daguerreotype_test`'s box: 35.9 dB, now 64.7 dB).
- `tests/reference/gpu_tolerances.json` has 36 cases, the lens scenes among them: `lens_test`
  70.1 dB, `bokeh_test` 49.0, `anamorphic_test` 55.2, `kollmorgen_test` 49.3, `tilt_test` 60.1,
  `rise_test` 65.3, `swirl_test` 54.1, `apollo_lenses_test` 63.6, `polaroid_test` 46.7,
  `flare_test` 68.4, `flare_nikkor_test` 39.4 (a sunset field at few samples: the noise moves more;
  its tolerance is looser and its mean brightness within 0.03%), `daguerreotype_test` 64.7.

### Added
- Real lenses and mirrored cameras with `--device cuda`, as above.

### Fixed
- The GPU's solid checkers on a box side lying on a cube face.

## [2026-alpha-0.38.4] - 2026-12-15

More shapes on the GPU (roadmap 0.38, #60): cones and cylinders, and the shapes worked out in a
frame of their own that have closed-form hits, discs, annuli, paraboloids and hyperboloids, with
the "corners" sampler. As before, each moved into the shared code first, the CPU calling it and
keeping every image byte for byte. 42 of the 117 sample scenes can now go to the GPU.

![gpu_shapes_test on the CPU and on the GPU](docs/images/changelog/0.38.4-gpu-shapes-cpu-gpu.jpg)

The new `scenes/gpu_shapes_test.ray` (a capped cylinder, an open cone, a disc, an annulus, an open
paraboloid and a capped hyperboloid) at 720×540 with 64 samples a pixel: the CPU on 16 threads
(left, 9.2 s) and the GPU (right, 2.9 s), matching to 48.7 dB. Look for nothing.

- **Shared code**: `CCone::Hit`, its parts, normal and surface coordinates (`SharedShapes.h`), and
  a new `SharedLocalShapes.h` with `CLocalShape`'s frame and the disc's, paraboloid's and
  hyperboloid's hits (with the precise form of the quadratic's roots), normals and coordinates.
- **The GPU**: the shapes as custom primitives. A shape a ray leaves is tested again past a small
  distance when it can be met again (an open cone, a disc, a hyperboloid: `CLocalShape`'s
  minimum), at least a few of float's steps at the ray's start (the CPU's minimum, 1e-6 or 1e-7 of
  the shape's size, is below float's resolution and left open cones speckled). Open shapes show
  the side a ray sees.
- **The "corners" sampler** on the GPU: each pixel's middle and four corners, the corners traced
  again by each pixel sharing them (they come out the same).
- **Compile time**: the GPU program had grown to 4.3 MB of PTX, which the driver took 4.5 minutes
  to compile on a new build's first run. The texture lookup is now a function of its own rather
  than copied into every caller: 0.96 MB, 14 seconds, and no slower (`cornell_path` at 512×512 is
  11.3 s either way; keeping the lights and bounce out of line too was 15% slower).
- `tests/reference/gpu_tolerances.json` has 24 cases.

Not yet on the GPU (0.38.4 continues): real lenses (21 scenes), meshes' parts, face colors and
images (16), bump maps (13), haze (8), tori, superquadrics, rounded boxes, CSG, blobs and lathes.

### Added
- `scenes/gpu_shapes_test.ray`, and cones, cylinders, discs, annuli, paraboloids, hyperboloids
  and the corners sampler on the GPU.

### Changed
- `CCone`, `CDisc`, `CParaboloid` and `CHyperboloid` call the shared code. No image changes.

## [2026-alpha-0.38.3] - 2026-12-15

More of Ray on the GPU (roadmap 0.38, #60): highlights, metals, sun and spot lights, the
procedural, checker and image textures, and environments. Each moved into the shared code first,
with the CPU's classes calling it and every CPU image byte for byte the same (all 349 tests); the
GPU then compiles the same code in float. Of the 117 sample scenes rendered with `--integrator
path`, 37 can now go to the GPU (19 in 0.38.2).

![gpu_materials_test on the CPU and on the GPU](docs/images/changelog/0.38.3-gpu-materials-cpu-gpu.jpg)

The new `scenes/gpu_materials_test.ray` at 720×480 with 64 samples a pixel: the CPU on 16 threads
(left, 18.6 s) and the GPU (right, 6.4 s). Look for nothing: they match to 66.9 dB. Marble with a
Cook-Torrance highlight, rough gold, copper, a cells box, a noise ball, a checkered floor, a wood
wall, a soft spot light with a cosine beam, a soft sun and an inverse-square point light.

- **Shared code** (`core/shared/`): Perlin noise, turbulence, cells, the solid textures' ramps and
  the marble, wood, noise and cells patterns (`SharedTextures.h`); the checker's squares and the
  sphere's, plane's and box's surface coordinates; 8-bit image texels (sRGB) and their bilinear
  blend; Cook and Torrance's highlight (`CSpecularMaterial`), a conductor's Fresnel reflectance and
  rough microfacet (`CMetalMaterial`); the beam profiles (`CLight::ProfileFactor`), spot cones and
  the sun's disc; the environment's image coordinates, gradient sky, panorama lookup and
  irradiance map (`SharedEnvironment.h`).
- **The snapshot** carries them: specular, metal and ambient materials (the path tracer leaves
  ambient out), a material's texture or textured color map (noise, marble, wood, cells, checker,
  image; scaled and moved as a map is), each shape's texture frame and surface coordinates
  (meshes' corner UVs), directional and spot lights with their beam profiles (tables too), the
  environment (gradient or HDR picture, with its sky-light map) and the "none" sampler. What it
  can't carry is now named by what failed (a texture, a material) rather than the object holding
  it, and the photon map no longer stops a path-traced scene (the path integrator doesn't read it).
- **The GPU** shades with them: highlights from every light, metal reflections weighed by their
  Fresnel reflectance, spot and sun lights (points or soft), textured colors, the environment seen
  by rays that leave the scene and the sky's light on matte surfaces from its shadow rays.
- **`tools/gpu_check.py`** runs each scene from its own folder (models are named from there), and
  `tests/reference/gpu_tolerances.json` has 19 cases. Unfiltered textures only: a scene with
  `textureFiltering` on keeps its checker and image textures on the CPU.

`tools/gpu_check.py` on pico-dev (`--integrator path`, 160×120 unless named; wall seconds include
loading the scene):

| case | CPU | GPU | mean difference | PSNR |
|------|----:|----:|----:|----:|
| `gpu_materials_test` (240×160, 9 a pixel) | 0.38 s | 0.68 s | 0.017 | 62.5 dB |
| `environment_test` (HDR sky and sky light) | 0.24 s | 0.79 s | 0.005 | 66.9 dB |
| `spec_test` | 0.02 s | 0.5 s | 0.000 | 92.7 dB |
| `film_test` (a sun) | 0.06 s | 0.54 s | 0.001 | 64.0 dB |
| `teapot_textured` (image) | 0.07 s | 0.64 s | 0.000 | 89.7 dB |
| `texture_test` (checker, image) | 0.06 s | 0.59 s | 0.030 | 52.1 dB |
| `classic_nefertiti` (a scanned mesh) | 101 s | 113 s | 0.001 | 79.0 dB |
| `naujok_box` | 1.13 s | 1.05 s | 0.063 | 41.5 dB |

Small images are mostly setup on the GPU; Nefertiti's time is reading her scan. Next (0.38.4): the
other shapes (cylinders block 24 scenes), the lenses and samplers, haze, and the materials still
on the CPU (PBR, layered, regolith, printed, meshes' parts and cut-outs).

### Added
- `scenes/gpu_materials_test.ray`, and the GPU's highlights, metals, sun and spot lights,
  textures and environments, as above.

### Changed
- The CPU's noise, textures, highlight, metal, light profiles, environment and surface
  coordinates call the shared code. No image changes.

## [2026-alpha-0.38.2] - 2026-12-15

The GPU backend's first light (roadmap 0.38, #60): Ray's path integrator on an NVIDIA GPU through
OptiX, in a build configured with `-DRAY_CUDA=ON`, chosen with `raythrower --device cuda` (or
`auto`, or `settings.device`). The CPU renderer and its images are unchanged; the GPU's images
match the CPU's closely, not byte for byte.

![cornell_path on the CPU and on the GPU](docs/images/changelog/0.38.2-cornell-cpu-gpu.png)

`cornell_path` at 512×512 with 64 samples a pixel: the CPU on 16 threads (left) and the GPU
(right). Look for nothing: they match to 41.7 dB, their mean brightness is 83.230 and 83.227, and
only the noise's last levels differ.

- **`core/cuda/PathTracer.cu`**: the OptiX programs. One thread a pixel runs the stratified
  sampler's rays and follows `CObjects::Shade`, `PathBounce` and the materials step for step with
  the shared code (`core/shared/`) in float. The CPU's recursion (a mirror's or glass's ray, a
  path's next bounce) becomes a stack of rays still to trace, each carrying the weight its color
  takes to the pixel; every step is linear in what the next ray brings back, so the sum is the
  same. The sample state stays in double, so the GPU draws the CPU's own numbers: where each ray
  falls in its pixel, every area light and glowing-object sample, each bounce's direction and
  Russian roulette. Mesh triangles go on the GPU's hardware tree (an any-hit program leaves out
  the face a ray left and one-sided faces seen from behind, as `CTriangle::HitFace` does);
  spheres, planes and boxes are custom primitives over the shared hit tests. A path leaving a
  closed shape starts 2e-5 of its coordinates' size off it (the CPU's 1e-7 is below float's
  resolution).
- **`core/cuda/CudaBackend.cpp`**: the backend. It builds the scene's snapshot, checks it fits the
  GPU's free memory, uploads it in float, builds the trees and the pipeline from the embedded PTX,
  and launches 32,768 pixels at a time (so no launch trips a display's watchdog). It registers
  itself with `RayDevice`; `raythrower --device cuda` makes the GPU one task with 512-pixel tiles.
  Waiting on the GPU sleeps rather than spinning a core.
- **Supported so far**: the path integrator; spheres, planes, boxes and plain meshes (no parts,
  face colors, images or cut-outs); the diffuse, reflective (rough too), transparent (rough, with
  attenuation) and glow materials without textures; point, sphere and rectangle lights (no
  filters, tints or beams) and glowing objects; a pinhole camera and the stratified sampler. A
  scene with anything else renders on the CPU under `auto`, and `--device cuda` names what the
  GPU can't render yet. 0.38.3 and 0.38.4 bring the rest.
- **`cmake/RayCuda.cmake`**: `RAY_CUDA` finds the CUDA toolkit, fetches NVIDIA's OptiX 9.0 headers
  (`optix-dev`, pinned; never kept in the repository; `RAY_OPTIX_INCLUDE` for a local SDK), has
  nvcc compile `PathTracer.cu` to PTX (`RAY_CUDA_HOST_COMPILER` for its host compiler; pico-dev's
  CUDA 12.0 needs `g++-12`) and embeds it (`cmake/EmbedPtx.cmake`). OptiX itself is the driver's;
  OptiX 9.0 needs R570 or later.
- **`tools/gpu_check.py`** renders scenes on the CPU and the GPU and holds them to tolerances kept
  in `tests/reference/gpu_tolerances.json` (mean absolute difference, PSNR, the share of pixels
  more than 16 levels apart, mean brightness). In a CUDA build, ctest's `gpu_cornell_path` (label
  `gpu`) runs it, and skips where there is no GPU.
- **CI**: a new job builds the CUDA backend on Linux (NVIDIA's nvcc and runtime packages only)
  and runs the tests that need no GPU.

`tools/gpu_check.py` on pico-dev (the GPU an RTX 3050 Laptop, 4 GB; the CPU on 16 threads):

| case | CPU | GPU | mean difference | PSNR | outlying pixels | brightness |
|------|----:|----:|----:|----:|----:|----:|
| `cornell_path` (128×128, 4 a pixel) | 0.45 s | 0.57 s | 0.03 | 48.8 dB | 0.05% | 1.0000 |
| `cornell_path` (512×512, 64 a pixel) | 97.5 s | 11.0 s | 0.08 | 41.7 dB | 0.15% | 1.0000 |

The GPU counts a few fewer shadow rays toward glowing objects: the CPU casts them from mirror and
glass surfaces too, where they add nothing. The first render after a new build spends about 8
seconds compiling the program for the GPU; the driver caches it.

### Added
- The CUDA/OptiX backend, `RAY_CUDA`, `tools/gpu_check.py`, the `gpu_cornell_path` test and the
  CUDA CI job, as above.

## [2026-alpha-0.38.1] - 2026-12-15

The first step of the GPU backend (roadmap 0.38, [issue #60](https://github.com/jnaujok/Ray/issues/60)):
the code both backends need, with no GPU code yet. Every image is byte for byte the same (all 230
reference renders, and `tools/bench.py`'s MD5s), so there is no torture render.

- **Shared host/device code** in `core/shared/`, header-only, templated on the scalar, with a
  `RAY_HD` macro that is `__host__ __device__` under nvcc: the CPU instantiates it with `double`
  and the GPU will with `float`, so each formula is written once. Each function makes the CPU's
  own operations in its order (Ray builds with `-ffp-contract=off`), so the CPU's images don't
  change. Moved in: the sample keys and points (`CRay::SamplePoint`, `InheritSample`, the pixel
  key, Sampling.h's disc, cone, microfacet and basis maps, the stratified sampler's jitter), the
  path integrator's cosine direction and Russian roulette, the sphere, plane and box hit tests and
  the box's normal, the matte material's cosine, the mirror direction and rough mirror, glass's
  refraction and attenuation, the glow's edge, sphere and rectangle light points, light fall-off,
  and the aim toward a glowing object (`CObjects::AimAtBall`, the cone half of
  `CMesh::AimWeight`). The sample state stays in double on the GPU too, since a ray's key hashes
  its parent's exact bits: the GPU will draw the CPU's own numbers.
- **`SSceneSnapshot`** (`SceneSnapshot.h`): a scene flattened into plain arrays for a backend that
  can't walk Ray's classes: analytic shapes and meshes' placed triangles (with face and corner
  normals and the area sums glowing meshes are aimed at by), materials and lights as tagged
  records, the camera and the path integrator's settings. Each class that can be carried fills its
  own record (`Snapshot`, `SnapshotLight`); anything else is named in its unsupported list (the
  torture test names many), so `--device auto` renders that scene on the CPU.
- **`IRenderBackend`** (`RenderBackend.h`): what traces a task's tiles. `CCpuBackend` puts the CPU
  tracer (`CTileTracer`) behind it, and `CTaskSlave` now traces through its backend, so a GPU can
  be one of a master's tasks. `CThreadTaskMaster::SetGpuTasks` gives its first workers the GPU.
- **`settings.device`** and **`raythrower --device cpu|cuda|auto`**: where to trace. `cpu` is the
  default; `cuda` fails, saying why, in a build without the GPU backend (0.38.2 adds it) or for a
  scene it can't render; `auto` falls back to the CPU.
- **`shared_test`** (the `shared_code` test, in CI): the shared code's float instances against its
  double ones, the snapshot of `cornell_path` (complete) and of the torture test (not), and the
  device choice without a GPU.

`tools/bench.py` on pico-dev (16 threads, CPU seconds, the faster of two runs; other projects'
tests kept the load at 15 to 20), before and after, the same MD5s:

| case | 0.37.3 | 0.38.1 |
|------|-------:|-------:|
| torture | 1308.2 | 1292.2 |
| benchy | 43.1 | 44.1 |
| chess | 100.2 | 97.8 |

### Added
- `core/shared/`, `SSceneSnapshot`, `IRenderBackend`, `settings.device`, `raythrower --device`,
  `shared_test`, as above.

### Changed
- The CPU classes named above call the shared code for their math; `CTaskSlave` traces through a
  backend. No image changes.

## [2026-alpha-0.37.3] - 2026-12-14

The end of 0.37: a speedup led by profiles in place of the planned triangle blocks, ray packets and
shading loops, which Jeffrey dropped since the SIMD trials showed they wouldn't help ("if they
don't help, they don't stay"); the experiment branches are deleted. Every image is byte for byte the
same, so there is no torture render.

Sampled with gdb on one thread, the Benchy spent a third of its time walking the mesh's tree for
shadow rays and a further 12% in the triangle test. Two changes:

- **The mesh tree's box tests multiply by the direction's inverse** instead of dividing by the
  direction at every node (`HitsTwoBoxesFast` in `core/src/Mesh.cpp`). A product rounds differently
  from a quotient in its last bit, so a box's ends move by about 1e-16 of the distance, but every
  box is the mesh's margin (1e-6 of its size) larger than its faces, so no face a ray hits is left
  out: the hits, and the images, are the same (the reference renders and `tools/bench.py`'s MD5s
  check it).
- **`CTriangle::HitFace` takes its corners and normal by reference.** Taken by value, every call
  copied four vectors through memory; now the compiler keeps them in registers.

`tools/bench.py` on pico-dev (16 threads, CPU seconds, the faster of two runs, low load):

| case | 0.37.2 | 0.37.3 |
|------|-------:|-------:|
| benchy | 46.84 | 42.76 |
| chess | 101.76 | 100.67 |
| as11 | 39.98 | 39.47 |

The torture test's time goes mostly to procedural textures (Perlin noise, cells and turbulence, a
third of it), which are left as they are.

### Changed
- The mesh tree's box tests and `CTriangle::HitFace`'s arguments, as above.
- The roadmap's 0.37.3 to 0.37.5 are dropped; 0.37 ends here and is tagged `2026-alpha-0.37`.

## [2026-alpha-0.37.2] - 2026-12-14

The camera's own rays through a real lens, in SIMD lanes. Each pixel's samples have their first
try through the lens traced together, and a ray the lens blocks has its next tries traced four at
a time (the first of them that gets through is taken, as if traced one after another). About 38%
of first tries through the anamorphic's pupil are blocked, and those retries were most of the
lens's cost. Every image is byte for byte the same at every level, so there is no torture render.

At 1280×960, 16 threads, CPU seconds (pico-dev shared with other work, load 14 to 17):

| scene | off | avx2 (the default) | avx512 |
|-------|----:|-----:|-------:|
| `anamorphic_test` | 910.7 | 649.9 | 717.9 |
| `kollmorgen_test` | 471.9 | 459.7 | 572.9 |
| `apollo_lenses_test` | 228.0 | 229.5 | 265.5 |

AVX-512 is slower than AVX2 in every whole render measured: the i7-11800H lowers its clock for
512-bit work, which slows the scalar code around the kernels too. So the default is now the widest
level up to AVX2, and `--simd avx512` asks for AVX-512.

Two other SIMD steps were tried and left out, both byte-identical but slower on pico-dev with one
ray at a time in doubles: mesh trees collapsed four and eight to a node (Benchy 46.0 CPU s with the
binary tree, 48.6 with AVX2, 53.7 with AVX-512), and a leaf's triangles turned away four or eight at
a time (46.4, 54.8 and 59.9).

### Added
- **`CCamera::PrepareLensRays`**: the stratified sampler hands a pixel's samples to the camera,
  which traces their first tries through the lens together (in each channel a chromatic lens is
  traced in) for that thread's next `PrimaryRay` calls; `CLens::RayForMany` makes each ray bit for
  bit as `RayFor` does. A spectral camera's wavelengths are still traced one ray at a time.
- **Blocked-ray retries in lanes**: `CLens::RayFrom` traces its tries after the first a lane each.
- `format_test` checks a batch of camera rays against `RayFor`, ray by ray, at every level.

### Changed
- **The default SIMD level is at most AVX2** (`RaySimd::Default`); AVX-512 only when asked for.

## [2026-alpha-0.37.1] - 2026-12-14

The first SIMD step: lanes of doubles, chosen at run time, and the lens trace as the first kernel
on them. Every image is byte for byte the same at every level, so there is no torture render.

The anamorphic test spent most of its CPU before its first pixel, building the lens's tables:
about 60 million rays traced from the film through every element. Those rays now go through the
lens 2, 4 or 8 at a time. With `tools/bench.py --simd` on pico-dev (16 threads, CPU seconds):

| scene | off | sse2 | avx2 | avx512 |
|-------|----:|-----:|-----:|-------:|
| `anamorphic_test` | 107.0 | 64.9 | 47.1 | 42.9 |
| `apollo_lenses_test` | 10.1 | 7.6 | 6.6 | 6.2 |
| `kollmorgen_test` | 20.8 | 18.1 | 16.9 | 16.5 |

pico-dev's i7-11800H runs AVX-512 (AVX-512F and DQ), so all three widths were tested there.

### Added
- **SIMD levels chosen at run time** (`core/include/SimdLevel.h`): CPUID picks AVX-512, AVX2 or
  SSE2 on x86-64; `raythrower --simd off|sse2|avx2|avx512|auto` or `RAY_SIMD` forces one (never
  wider than the CPU runs). Other machines run the scalar code.
- **Lane types** (`core/src/simd/SimdLanes.h`) with the same operations at each width, and the
  first kernel on them, **the lens trace** (`core/src/simd/LensKernel.inl`, built once for each
  width with fused multiply-adds off): `CLens::TraceMany` traces a set of rays from the film as
  `CLens::Trace` traces each, bit for bit. The exit pupils and exposure shares are found with it.
  A lens with an aspheric surface, or a stop the blades shape, is traced one ray at a time.
- **`format_test` checks the lanes** against one ray at a time at every level the CPU runs, through
  spheres and the Kowa's cylinders, in RGB channels and a single wavelength, edge cases included.
- **`tools/bench.py --simd`** runs each case at each level and requires the same image; three lens
  scenes join its cases.

### Fixed
- **Fused multiply-adds in some builds.** GitHub's GCC runners build for a CPU with FMA, and GCC
  then fuses a multiply and an add into one rounding by default, so those builds' numbers differed
  from every other build's in their last bits (the lane test caught it). Ray now builds with
  `-ffp-contract=off` on GCC and Clang (MSVC doesn't fuse by default), so every build makes the
  same arithmetic.

## [2026-alpha-0.37.0] - 2026-12-14

A 3D-printed material. Jeffrey asked for the Benchy's layer lines to have a settable height and
direction, with up as the default, and then for them to be a material any object can wear rather
than something the Benchy alone had. The new `printed` material is plastic laid down in layers,
each a rounded bead whose seams darken and whose edges tilt the normal, all from a few settings:

```json
{ "type": "printed", "color": [0.2705, 0.2789, 0.2502], "layerHeight": 0.2, "axis": [0, 1, 0] }
```

The Benchy is reprinted in grey filament (#8E9089, given in the scene as its linear color) at its true size (60 mm long, 48 mm tall: 240 layers of
0.2 mm), seen whole.

![The Benchy, before and after](docs/images/changelog/benchy_0_37_0.jpg)

0.36's Benchy (left) was orange, with 0.1 mm layers from a `layers` texture and a bump map, close
up on its bow; 0.37.0's (right) wears one `printed` material in grey, 0.2 mm layers. The
gallery's render is 1920×1440 shrunk to 1600×1200, 25 rays a pixel, 473 CPU seconds.

Those 0.1 mm layers were already stacked up the boat: a mesh's textures are looked up in its
file's own coordinates, and 3DBenchy.stl stands on z, so the scene's `"axis": [0, 0, 1]` was the
scene's up. That was easy to misread, so layers are now measured in the scene by default.

The torture test's Benchy now wears the `printed` material (orange, 0.2 mm layers in the model
file's own millimeters, `"space": "model"`) in place of its layers texture and bump map, so its
reference render changes. The full-size torture image took 19,768 CPU seconds (24 minutes on 16
threads), against 0.34.1's 19,813. The instance scene keeps its layers in the model's own space and
renders byte for byte as before. `benchy_test`'s reference is now 640×480.

### Added
- **The `printed` material** (`core/src/PrintedMaterial.cpp`): `color`, `layerHeight` (default
  0.2), `axis` (default `[0, 1, 0]`), `space` (`"scene"`, the default, or `"model"`), `seam`
  (how dark the seams are, default 0.85), `bead` (the bead's depth as a share of the layer, default
  0.3, which tilts the normal), and the finish's `gloss`, `power` and `ambient`. Within, it is an
  ambient, a diffuse whose color is a `layers` texture and a specular, each shaded with the
  normal tilted by the bead's slope, worked out exactly (no bump map's finite differences).
- **`layerHeight` and `space` on the `layers` texture.** `layerHeight` is `scale` by a clearer
  name (give one or the other). `space` `"scene"` measures the layers from the hit point in the
  scene; `"model"` from the object's texture space, as before.

### Changed
- **The `layers` texture's defaults**: layers 0.2 thick (was 0.1) along `[0, 1, 0]` (was
  `[0, 0, 1]`) in the scene's space (was the object's texture space). A scene that relied on the
  old defaults gives `"scale": 0.1, "axis": [0, 0, 1], "space": "model"`.
- **`benchy_test.ray`**: the whole boat in grey `printed` plastic, 0.2 mm layers, at 1024×768.

## [2026-alpha-0.34.2] - 2026-12-14

A fix for 0.34.1's cloth: the gallery's gingham tablecloth was too thin at the cafe table's sharp
rim, and the dark wood showed through in slits and specks along the front edge. The XPBD solver
kept only the cloth's masses thickness off the table, so the flat triangles between a mass on the
top and one on the side cut straight across the corner. It now keeps the spans between the masses
clear too. The cloth test and the torture test's napkin carry their baked shapes, so no reference
render changes and there is no torture render.

![The tablecloth's front rim, before and after](docs/images/changelog/tablecloth_rim_0_34_2.png)

Look at the front edge of the table top: 0.34.1's cloth (left) shows a brown slit of the rim and
dark specks where the table's corner pokes through; 0.34.2's (right) wraps the rim. With the table
top painted bright green, 312 green pixels showed through 0.34.1's cloth at 1600×1200 and none
through 0.34.2's. The gallery's tablecloth is rendered again (1920×1440 shrunk to 1600×1200, 25
rays a pixel, 2,021 CPU seconds in all, about 83 of them working out the cloth); the cloth falls a
little differently, since it is chaotic.

### Fixed
- **A sharp edge showed through XPBD cloth** (`core/src/Cloth.cpp`). After each step's contacts,
  every span between two masses (each thread, and the diagonal a square's two triangles share) is
  traced from one end to the other; one that goes into an object is traced back for where it comes
  out, the faces there are taken as flat, and the span is lifted along the line halfway between
  their normals until no point of it is nearer either face than the cloth's `thickness`. Its
  masses' last places move with it, so the lift adds no speed. It costs about 7% more time to work
  out the gallery's tablecloth.

### Added
- **`edgeContacts`** (cloth, default `true`; XPBD only): `false` keeps only the masses off the
  scene's objects, as 0.34.1 did. The 0.29.8 spring solver is unchanged and still bakes byte for
  byte as before. `format_test` drops a 24-mass cloth over a sharp-edged disk: 90 of its spans cut
  into the disk without edge contacts, none with them.

## [2026-alpha-0.36.6] - 2026-12-14

The Ray Camera, the last step of 0.36 (added by Jeffrey): a component on an Unreal Cine Camera has
the Ray pass see through one of Ray's own camera bodies, real lenses and films, picked from
RayCore's catalogs, with focus and aperture following the Cine Camera so Sequencer's focus pulls
carry over. This finishes 2026-alpha-0.36, Ray in Unreal Engine 5's Movie Render Queue, tagged
`2026-alpha-0.36`. No reference render changes, so there is no torture render.

![Unreal's Cine Camera, and the Ray Camera with a Summicron on Kodachrome and as the BBC's Pye Mk III](docs/images/unreal/ray_camera.jpg)

The test level at 720×480: Unreal's own render through its Cine Camera (35 mm, f/2.8, 36 × 24 mm),
the Ray Camera with Leica's Summicron 35 mm at f/2.8 on Kodachrome 25 (72 seconds), and as the
BBC's Pye Mk III (89 seconds). Look at the framing, which the real 35 mm lens matches, its falloff
toward the corners, Kodachrome's colors, and the image orthicon's dark halos round the bright floor.

### Added
- **`URayCameraComponent`** (Ray Camera, `RayCameraComponent.h`): Body, Lens, Attachment,
  Follow Cine Camera (focus distance and aperture from the Cine Camera's current ones, else F
  Number and Focus Distance), Blades, Coating, Ghosts, Flare, Medium (the body's own or sRGB, a film
  stock, a sensor or a camera tube) with Film Stock, Sensor, Tube and Exposure Stops, and Filters.
  Each name list is filled from RayCore's catalogs. The pass finds the component on the camera the
  shot is cut to and writes it into Ray's camera: `body`, a `lens` (prescription, attachment,
  fNumber, focusDistance in meters, the Cine Camera's filmback width as `sensorWidth` without a
  body, blades, coating, ghosts, flare), the medium as the color model at its own exposure
  (shutter moved by Exposure Stops), and `filters`.
- **RayCore's interface version 4: catalogs.** `ray_catalog_count`, `ray_catalog_name` and
  `ray_catalog_description` for `RAY_CATALOG_BODIES`, `_LENSES`, `_ATTACHMENTS`, `_FILM_STOCKS`,
  `_SENSORS`, `_TUBES` and `_FILTERS` (16 bodies, 38 lenses, 2 attachments, 19 stocks, 2
  sensors, 3 tubes, 63 filters); `raycore_frames` checks every entry is named and described.
- `tests/make_mrq_level_test.py` puts a Ray Camera on the cine camera (`RAY_TEST_LOOK`: the
  Summicron on Kodachrome, a Helios-44-2 on Kodachrome, or the Pye Mk III; `RAY_TEST_STOPS`,
  `RAY_TEST_FILMBACK=full` for 35 mm on 36 × 24 mm), and `test_mrq.sh` renders through it.

## [2026-alpha-0.36.5] - 2026-12-14

Open Image Denoise and multi-layer EXRs, the last step of Ray as a Movie Render Queue pass in
Unreal Engine 5 ([issue #22](https://github.com/jnaujok/Ray/issues/22)). The camera's `denoise`
takes a `method`: `"oidn"` denoises with Intel's Open Image Denoise 2.5.1 (a build option,
`RAY_OIDN`, that downloads its release), which cleans a path-traced image of 4 rays a pixel; RayCore
and the Unreal plugin carry it, and the pass's AOVs go into MRQ's multi-layer EXRs as 32-bit float
layers for compositing. Scenes without the new method render byte for byte as before, so no
reference render changes and there is no torture render.

![A path-traced Cornell box at 4 rays a pixel, as traced, with Ray's own denoiser, and with Open Image Denoise](docs/images/changelog/oidn_cornell_path.jpg)

`cornell_path.ray` at 400×400 with a 2×2 stratified sampler (4 rays a pixel, path traced): as
traced, with Ray's own wavelet denoiser, and with Open Image Denoise (both at strength 1). Look at
the walls and ceiling: the wavelet filter smooths the light but leaves the fireflies, while Open
Image Denoise leaves clean walls, soft shadows and sharp edges.

### Added
- **Open Image Denoise** (`RAY_OIDN`, off by default): CMake downloads Open Image Denoise 2.5.1's
  release for the platform (Linux x86-64, Windows x64, macOS arm64 and x86-64), pinned by SHA-256,
  and links it; the camera's `"denoise": { "method": "oidn" }` then runs its RT filter on the whole
  image with the albedo and normal passes, in place of Ray's wavelet filter (`strength` mixes it in
  the same way). A build without it falls back to the wavelet filter, so scenes load everywhere.
  `CDenoise::GetMethod`, `SetMethod` and `HasOidn`.
- **RayCore's interface version 3:** `RayFrameSettings.denoiser` (`RAY_DENOISER_RAY` or
  `RAY_DENOISER_OIDN`, -1 for the scene's) and `ray_has_oidn()`. RayCore looks for its libraries
  beside itself (`$ORIGIN` on Linux, `@loader_path` on macOS). `raycore_frames` checks that Open
  Image Denoise denoises its own way where the build has it, and that Ray's own stands in where not.
- **The Unreal plugin's Denoiser** setting (Open Image Denoise, the default, or Ray's own);
  Denoise Strength now defaults to 1. `stage_raycore.sh` builds RayCore with Open Image Denoise and
  stages its CPU libraries beside RayCore (its GPU devices are left out), and `Build.cs` copies
  everything staged beside the plugin's binaries; on Windows the module loads RayCore with its
  folder on the DLL search path.
- **Multi-layer EXRs:** with MRQ's EXR output set to Multilayer, the Ray pass's AOVs
  (`Ray_Albedo`, `Ray_Normal`, `Ray_Depth`) are 32-bit float layers of one file beside the beauty.
  `test_mrq.sh` renders the level test denoised (4 rays a pixel) with an EXR output and checks that
  Ray's floor is as smooth as Unreal's and that the EXRs hold the AOV layers as floats.
- CI builds with `RAY_OIDN` on the Linux (GCC) and Windows (MSVC) jobs; on Windows Open Image
  Denoise's DLLs are copied beside the programs and the tests.
- **No macOS jobs in pull request CI:** macOS runners are few and their builds slow, so
  `build.yml` builds and tests on Linux and Windows only; macOS is checked by cross-compiling on
  pico-dev during development with the new `tools/cross_macos.sh` (osxcross in Docker, for Apple
  silicon and Intel, with Open Image Denoise; nothing signed or run).
- The oldest macOS Ray builds for is 10.15 (`CMAKE_OSX_DEPLOYMENT_TARGET`, which `std::filesystem`
  needs); an Intel build aimed lower and failed, as the cross-build found.
- `tools/cross_windows.sh` and `cmake/mingw-w64.cmake`: a Windows (x86-64) cross-build with
  MinGW-w64 and Open Image Denoise on pico-dev; under wine its `raythrower` renders `scan_test`
  byte for byte as the Linux build does.
- Open Image Denoise is found also when cross-compiling (`NO_CMAKE_FIND_ROOT_PATH`).
- **Releases are made by hand:** `release.yml` (Linux, macOS and Windows, the packages and the
  GitHub Release) no longer starts on a tag, only when run (`gh workflow run release.yml -f
  tag=<tag>`); tags now mark minor releases (2026-alpha-0.36), not each patch step.

### Changed
- The roadmap gains 0.36.6, Ray's cameras in Unreal: a Ray Camera component on a Cine Camera
  picking Ray's camera bodies, real lenses and film stocks (added by Jeffrey on 2026-12-14).

## [2026-alpha-0.36.4] - 2026-12-14

Lights, sky and materials: the Ray pass in Unreal's Movie Render Queue now brings over the level's
directional, point, spot and rect lights in photometric units, its sky light's captured sky, and the
meshes' materials, baked by Unreal's own material baker into Ray's metallic-roughness `pbr` with
texture maps, emissive glow and normal maps, all at the level's exposure. Rendered beside Unreal's
deferred pass at the same manual exposure, Ray's picture of the test level is as bright (75.4
against 77.7 of 255 on average), with the same red plastic, gold and blue. No reference render
changes, so there is no torture render.

![Unreal's own render and Ray's of the same lit, materialed level](docs/images/unreal/mrq_lit.jpg)

The test level at 640×480: Unreal's deferred pass (left) and Ray's (right, 64 rays a pixel, 33
seconds a frame on 16 threads), the sun, a warm point light, a spot on the cone and the sky light at
EV100 2. Look at the materials and the light: the red plastic box, the blue cone, the gold ball with
the box mirrored in it, the glowing cube, and the shadows. Ray also traces the glowing cube and the
gold ball reflected in the floor, which Unreal's raster leaves out.

### Added
- **Lights** (`FRaySceneExtractor::Lights`): directional lights in lux (their source angle as
  Ray's `angle`, with Light Samples), and point, spot and rect lights in candelas
  (`ULocalLightComponent::GetUnitsConversionFactor`) as Ray lights of that strength at 1 m with
  `inverseSquare` attenuation: `point`, or `sphereLight` with a source radius; `spot` with its outer
  angle, the inner as its falloff, and its radius; `rectangleLight` of its width and height facing
  its way. Color and temperature carry over.
- **The sky light** as Ray's `sky` environment: zenith, horizon and ground colors from the sky
  light's captured irradiance harmonics, lighting with Sky Samples shadow rays.
- **Exposure:** Ray's lights, sky and emissive surfaces are scaled by the exposure, a pixel being
  luminance / (1.2 × 2^EV100) as in Unreal's manual exposure. Auto Exposure (on) puts a white
  surface square to the brightest light at about 0.7; off, Exposure EV100 is used.
- **Materials** (`RayMaterials.cpp`): each material baked once a shot by Unreal's `MaterialBaking`
  module over UV 0 (base color, metallic, roughness, normal, emissive; a constant property bakes to
  one value) into PPM textures, and worn as a Ray `pbr` with texture maps, a `glow` for emissive and
  a normal-map `bump` (green turned over for DirectX's convention). Meshes are written one PLY a
  section, so each material slot wears its own, and a component's override materials are used.
  Without the baker, a material instance's BaseColor/Color, Metallic and Roughness parameters.
- Settings: Translate Lights, Translate Materials, Material Bake Size, Auto Exposure, Exposure
  EV100, Light Samples, Sky Samples. Default Lighting now lights only a level with no lights.
- The test level has red plastic, gold, blue, glowing and floor material instances (one material
  with BaseColor, Metallic, Roughness and Emissive parameters), a warm point light, a spot light and
  a post process volume fixing Unreal's exposure; `test_mrq.sh` checks the brightness against
  Unreal's at the same exposure and each object's color.

### Fixed
- `test_mrq.sh` copies the freshly staged RayCore beside the plugin's binaries itself: a
  module-only build didn't always, so the test could run an older library.
## [2026-alpha-0.35.3] - 2026-12-14

A fix for `ray-editor`: a scene named on its command line opens again. No rendering changes.

### Fixed
- **`ray-editor scene.ray` quit with "Unexpected parameter"** instead of opening the scene, as the
  README and `editor/README.md` say it does: the editor emptied wxWidgets' command-line parser to
  take the file itself, but a parser with no parameters declared refuses any. It now declares the
  scene as its one optional parameter (`editor/gui/EditorApp.cpp`); an unknown option still gets
  the usage line, now `ray-editor [scene]`. Checked on pico-dev in a nested X server (Xephyr), with
  0.35.2's progressive Render View on the torture test stepping through its five passes.

## [2026-alpha-0.36.3] - 2026-12-14

The level as Ray's scene: the Ray Path Tracer pass in Unreal's Movie Render Queue now builds Ray's
scene from the level as MRQ evaluates each frame, with its static, instanced and skinned meshes,
MRQ's camera, and motion blur from MRQ's temporal samples. Rendered beside Unreal's own deferred
pass in the same job, Ray's picture of a test level lines up with Unreal's to under a pixel. Lights
and materials come in 0.36.4; until then every mesh is a plain grey under a sun of Ray's own. No
reference render changes, so there is no torture render.

![Unreal's own render and Ray's of the same level](docs/images/unreal/mrq_level.jpg)

A test level through the Movie Render Queue at 640×480: Unreal's deferred pass (left) and the Ray
pass (right, 36 rays a pixel, 3.2 seconds a frame on 16 threads). Look at the outlines: the
unevenly scaled, three-ways-turned box, the cone, the sphere and the floor's far edge sit in the
same places. In frame 2 the camera dollies in and the sphere slides behind the box while the
shutter is open, and Ray blurs both.

### Added
- **The level as the scene** (Scene Source: Level, the default; `RaySceneExtractor.cpp`): every
  visible static mesh component and instanced static mesh instance from its mesh's LOD 0
  (positions, normals, UV 0), written once a shot as a binary PLY in Ray's space and placed as a
  Ray `instance` each frame (scale, rotation, position); skinned meshes skinned on the CPU and
  written each frame; MRQ's view location and rotation and the camera's field of view. Unreal's
  left-handed z-up centimeters become Ray's left-handed y-up meters by Ray (x, y, z) = Unreal
  (y, z, x) / 100, which keeps handedness and winding. Hidden, editor-only and hidden-in-game
  components are left out.
- **Motion blur from MRQ's sub-frames:** placements noted on the first temporal sample of each
  frame and again on the last; a mesh that moved goes in a `moving` object (its move, and its turn
  about where it was), and a camera that moved gets the camera's `move`.
- **Default Lighting** (on): a sun and a pale sky of Ray's own, while Unreal's lights aren't
  translated; meshes wear a plain grey, double-sided.
- Each frame's scene is kept as `frame.ray` beside the meshes while a shot renders.
- `tests/make_mrq_level_test.py` and a second check in `test_mrq.sh`: a level (a box, a sphere, a
  cone, a floor, a dollying cine camera, a sliding sphere) rendered by Ray and Unreal's deferred
  pass in one job; the sky's edge over each column must be within a pixel or so of Unreal's, and the
  motion must show.

### Changed
- The Ray pass's Scene File is used only with Scene Source: Ray Scene File.

## [2026-alpha-0.36.2] - 2026-12-14

Ray in Unreal Engine's Movie Render Queue: the **Ray Path Tracer** plugin
([`integrations/unreal/RayRenderer/`](integrations/unreal/README.md)) adds Ray as a render pass
in Unreal Engine 5's Movie Render Queue. As MRQ steps through a Sequencer shot, the pass has Ray
render each output frame through RayCore (0.36.1), blocking until it is done, and hands the pixels
to MRQ's output builder, so MRQ's own PNG, EXR and video writers write them. For now it renders a
Ray scene file with that scene's own camera (the level becomes the scene in 0.36.3). Built and
tested headless against Unreal Engine 5.5.1 on pico-dev: a three-frame shot through MRQ comes out
with frame 0 byte for byte `raythrower`'s image. No reference render changes, so there is no
torture render.

![The Ray pass and its AOV passes, written by the Movie Render Queue](docs/images/unreal/mrq_passes.jpg)

`scenes/scan_test.ray` at 480×360, 16 rays a pixel, rendered through the Movie Render Queue with
its AOVs: the beauty pass through Ray's color model, then albedo, world normal and depth (shown
scaled for display).

### Added
- **The Ray Path Tracer plugin** (`integrations/unreal/RayRenderer/`): `RayRenderer.uplugin`
  (depends on MovieRenderPipeline), `RayRenderer.Build.cs` linking RayCore from
  `Source/ThirdParty/RayCore/` (copied beside the plugin's binaries; delay-loaded on Windows), and
  `UMoviePipelineRayRenderPass`, a `UMoviePipelineRenderPass` with settings in the MRQ window:
  Scene File, Samples Per Pixel, Max Bounces, Denoise and its strength, Apply Ray Color Model,
  Export AOVs and Threads. `SetupImpl` starts a RayCore renderer and loads the scene,
  `RenderSample_GameThreadImpl` renders on the last of MRQ's samples for each output frame (not
  on warm-up frames), seeded by the output frame number, and sends `TImagePixelData<FLinearColor>`
  with a payload for each pass (`Ray`, and with AOVs `Ray_Albedo`, `Ray_Normal`, `Ray_Depth`) to
  `OutputBuilder`; `TeardownImpl` frees it. The module checks RayCore's interface version at start.
  With Apply Ray Color Model, the beauty is the color model's bytes as linear light, chosen by
  inverting MRQ's own 8-bit sRGB table so its PNG writer gives back the same bytes.
- `integrations/unreal/stage_raycore.sh` (builds RayCore and stages it into the plugin) and
  `test_mrq.sh` (makes a host project, builds the plugin, makes a level, a three-frame sequence and
  an MRQ config with `tests/make_mrq_test.py`, renders headless, and checks the frames against
  `raythrower`). Not in CI, which has no Unreal Engine; run before merging a change to the plugin.
  Neither the staged library, Unreal's build output nor the host project is committed.
- **RayCore's interface version 2:** `RayFrameSettings` has `samples` (a stratified grid, the
  square nearest), `max_bounces` and `denoise` (less than 0 keeps the scene's), overriding the
  scene's own (`SFrameSettings` in C++); an override stays on the scene for the frames after.
  `raycore_frames` checks that 4 samples a pixel are `raythrower --aa stratified:grid=2`'s image
  byte for byte and stay, and that bounces and the denoiser change the image.

### Changed
- `RAYCORE_API_VERSION` is 2; `ray_frame_settings_init` sets `denoise` to -1 (the scene's).

## [2026-alpha-0.36.1] - 2026-12-14

The core as a library, the first step of Ray as a Movie Render Queue pass in Unreal Engine 5
([issue #22](https://github.com/jnaujok/Ray/issues/22)). `RayCore` is a shared library
(`libRayCore.so`, `libRayCore.dylib`, `RayCore.dll`) made from the same objects as `raythrower`,
exporting only a small C interface, so Unreal's build tool can link it with nothing else of Ray's:
it loads a scene, steps it to a frame, and renders the frame into memory on a pool of threads that
serve every frame, blocking until the frame is done. A frame comes back as linear RGBA floats, the
color model's bytes (byte for byte what `raythrower` writes), and on request each pixel's albedo,
world normal and depth. A frame and sample number seed its noise, so every frame of a sequence has
noise of its own and renders the same every time. No reference render changes, so there is no
torture render: every image is byte for byte 0.35.2's.

### Added
- **`RayCore`** (`RAY_BUILD_LIBRARY`, on by default): the core as a shared library, from
  `ray_core`'s own objects (so every class that registers itself is in it), with IASLib inside and
  only the C interface in [`core/include/RayCoreApi.h`](core/include/RayCoreApi.h) exported
  (`RAYCORE_API`; hidden visibility for everything else). `ray_renderer_create` (threads),
  `ray_renderer_load_scene_file` and `_json`, `ray_renderer_set_frame`, `ray_renderer_set_seed`,
  `ray_renderer_render_frame` (blocking; a `RayFrame` of `beauty` RGBA, `display` bytes, `albedo`,
  `normal`, `depth`, ray counts and seconds, its buffers kept until the next frame),
  `ray_renderer_stop` (from another thread), `ray_renderer_last_error`, `ray_api_version` and
  `ray_version`. `RayFrameSettings` sets the size, the AOVs and a progressive trace with a callback
  after each pass (0.35.2's passes, for Unreal's preview).
- **`CFrameRenderer`** ([`core/include/FrameRenderer.h`](core/include/FrameRenderer.h),
  `core/src/FrameRenderer.cpp`): the same in C++ inside Ray. A thread task master started once;
  each frame traces into an image in memory keeping linear colors and passes. A frame stepped to
  (`SetFrame`) with nothing else changed sends the threads only the frame step, as `raythrower`'s
  frames do; threads lost to a frame are started again for the next.
- **Noise seeds:** the settings' `noiseFrame` and `noiseSample` (0 to 2147483647, both 0 by
  default; `CSettings::SetNoiseSeed` and `NoiseKey`). `CTileTracer` arms the key for each tile
  (`RaySampling::ArmNoiseSeed`), and `RaySampling::Seeded` mixes it into the stratified, random
  and adaptive samplers' keys, the lens's pixel shift and each camera ray's sample key, from which
  every area light, rough reflection, gathered light and path sample is drawn. Both 0 leaves every
  key exactly as it was, so no image changes; the photon map and lens flare (made once a frame
  before the tiles) don't change with the seed. Documented in `scenes/README.md`.
- Test: `raycore_frames` (in CI) renders through the C interface alone and checks that a frame's
  bytes are `raythrower`'s, byte for byte, and again; that AOVs leave the image alone and come back
  sensible; that a progressive frame calls back five times and ends as the top-down one; that seed
  0, 0 is the scene's own noise, the same seed the same noise and another seed other noise
  (`cornell_path`); and that a frame stepped to is the frame loaded at (`animation_test`).

### Changed
- `ray_core` and IASLib are compiled position-independent with hidden symbols when `RayCore` is
  built. No arithmetic changes: `tools/bench.py`'s MD5s are the same, and its torture case took
  1,328.8 CPU seconds against 1,317.1 before (0.9%, within the run-to-run spread; see
  `docs/performance.md`).
- The ray cost is unchanged.

## [2026-alpha-0.35.2] - 2026-12-14

Progressive refinement, for a render someone watches (the editor's Render view now, Unreal
Engine's viewport in 0.36): instead of filling in from the top, the trace first casts one pixel in
every 16×16 block and draws the whole block in its color, then the pixels of every 8×8 block not
traced yet (three in four), then 4×4, 2×2 and the rest, so the whole picture shows at once, blurry,
and sharpens pass by pass. Each pixel is still traced once, with the camera's whole sampler, so the
finished image is byte for byte what a top-down render makes. Headless renders (`raythrower`,
engines, batch) stay top-down unless asked: `raythrower --progressive <file>` rewrites a preview
PNG after each pass. No reference render changes.

![The torture test after each progressive pass](docs/images/progressive/torture_passes.jpg)

The full-size torture test (1024×768, adaptive sampler) after each pass: 16×16 blocks, 8×8, 4×4,
2×2 and every pixel, as `raythrower --progressive` wrote its preview after each. The last is byte
for byte 0.34.1's image: 19,551 CPU seconds (21:50 on 16 threads, 98.3% busy), against 0.34.1's
19,813 top-down, so the passes cost nothing here.

### Added
- **Progressive traces** (`CTaskMaster::SetProgressive`, `core/src/TaskMaster.cpp`): a coarsest
  block size (a power of two, 2 to 64; 16 is used) queues one pass of tiles for each block size,
  coarse to fine, each pass's tiles in reading order and about as many pixels as a whole tile. A
  tile has a step and a skip (`STile` in `core/include/TileTracer.h`): only its pixels whose x and y
  are multiples of the step, less those on the grid twice as coarse, which the pass before traced.
  Threads and engines take a pass's tiles as any other, but a pass's tiles go out only once the
  pass two before it is in, so the fast tasks don't run ahead to fine passes at the top while a
  slow coarse tile is still out (the pass between keeps them busy); the splitting into quarters
  near the end (of the passes that may go out yet), lost and late tiles, tile time limits and checkpoints all work on them. As each pixel comes in
  the master draws it over its block, wherever nothing finer has come in yet, and after each pass
  calls `SetPassDone`'s callback with the image file holding the picture so far (the last pass
  waits for the finished image: denoise, flare, bloom and the film included).
- **`raythrower --progressive <file>`**: traces progressively, rewriting the PNG after each pass
  (written beside it and moved over it, so a viewer never reads half a file) and printing a line
  as each pass is in. With frames, the file is numbered like the others.
- `CImageFile::CopyRGB`: every pixel's bytes so far, from the file or memory.
- Tests: `render_progressive_*` (every sampler, a 3×3 stratified grid, the denoiser's passes, a lens
  and the torture test, each with its OpenEXR passes) and `network_progressive` (multithreaded
  engines) must match a top-down trace byte for byte, and `checkpoint_progressive` resumes from a
  checkpoint of sparse tiles; all extended. `format_test` checks a sparse tile's pixels and its wire
  messages, in CI.

### Changed
- **`ray-editor`'s Render view is progressive**: one trace at full size, 16×16 blocks to every
  pixel, in place of its quarter-size quick pass followed by the full one. The status bar says
  which pass is going (`CRenderJob::GetPass` and `GetPassCount`; `SRequest::bProgressive`, true by
  default, replaces `bQuickPass`).
- **The wire's tile and pixels messages** carry the tile's step and skip after its size (28 bytes
  of header, from 20), and a pixels message holds the tile's own pixels only: `RAY_WIRE_VERSION`
  is 15, so engines must be this release's. A checkpoint written by an older release isn't read
  back (it is traced afresh).
- **The image file skips the seek for a pixel that follows the last one written**
  (`CImageFile::PutRGB`): a seek flushes the file's buffer, so every pixel was a write of its own,
  and the master, which writes every pixel, held cheap renders back. A tile's rows now go out a
  row at a time: `scan_test` at 800×600 on 16 threads with the corner sampler takes 0.4–0.5 s, not
  1.5 s (wall time; the images are byte for byte the same). A progressive trace holds a file's
  pixels in memory (`CImageFile::HoldInMemory`) and writes them once at the end, since it paints
  most of them several times. What progressive costs (800×600, 16 threads, wall and CPU seconds,
  top-down against progressive): one ray a pixel 0.27 s and 2.3 s against 0.6–1.0 s and 3.3–4.4 s;
  a 3×3 stratified grid 1.5 s and 21.5 s against 2.0 s and 24.1 s; the corner sampler 0.4–0.5 s and
  5–5.6 s against 1.1 s and 11.5 s, since a pixel traced alone can't share its corner rays with its
  neighbors (top-down tiles share them). The adaptive torture test at full size cost nothing extra.

## [2026-alpha-0.34.1] - 2026-12-14

A better cloth solver, so a tablecloth's hem bunches into folds instead of hanging in arches
([issue #34](https://github.com/jnaujok/Ray/issues/34)). A cloth's new `"solver": "xpbd"` works
it out by extended position-based dynamics: each thread and bend has a compliance (its give in
physical units) and a Lagrange multiplier, so a cloth is as stiff whatever its step and
iterations, and the sheet bends by the angle across each edge of its mesh, which doesn't resist a
squeeze in its plane as 0.29.8's bend springs do. The 0.29.8 solver stays the default, and every
scene that doesn't ask for the new one bakes byte for byte as before. The cloth test and a new
napkin in the torture test use it. Reference renders: `cloth_test` and `torture_test` change.

![Before and after: the 0.29.8 tablecloth and 0.34.1's](docs/images/changelog/cloth_0_34_1.png)

Look at the tablecloth's skirt: 0.29.8's (left) hangs in smooth arches between its four corners;
0.34.1's falls straight down from the table's edge and gathers into vertical folds, the corners
hanging lowest. Both are 72 masses across, 1280×960 at 25 rays a pixel shrunk to 960×720 (0.34.1's
bake took 75 s, its render 189 CPU seconds).

![A gingham tablecloth on a cafe table](docs/images/cloth/tablecloth.jpg)

The gallery's tablecloth: gingham 1.8 m across, 100 masses each way, dropped by the XPBD solver over
a round cafe table and lit low from a window on the left so the folds throw shade (1920×1440
shrunk to 1600×1200, 25 rays a pixel, 1,886 CPU seconds to render and 65 to work out the cloth).

### Added
- **The XPBD cloth solver** (`"solver": "xpbd"`, in `core/src/Cloth.cpp`), after Macklin, Müller
  and Chentanez (2016). Each step is cut into `iterations` substeps of one Gauss–Seidel pass each
  ("small steps", Macklin et al. 2019), forward and backward on alternate substeps so the solve
  doesn't drift the cloth one way. Every constraint C with compliance α moves its masses by
  Δλ = (−C − α̃λ) / (Σ w|∇C|² + α̃), α̃ = α/h². Distance constraints along the grid
  (`stretchCompliance`, default 0.001 m/N) and across each square (`shearCompliance`, default
  1000 m/N: real cloth shears far more easily than it stretches, and stiff diagonals stop a skirt
  gathering), each divided by `compress` when squeezed. Bending (`bending`) across every edge two
  triangles share: `"dihedral"` (the default), the signed angle between the triangles with
  Bridson, Marino and Fedkiw's (2003) gradients, taken by `atan2` so a flat sheet at rest has no
  zero over zero to skip, or `"isometric"`, Bergou et al.'s (2006) linear constraint from
  cotangent weights. `bendCompliance` (default 10⁴ 1/(N·m)) is one over the bending rigidity,
  scaled by each hinge's edge and area (Grinspun et al. 2003) so the cloth bends the same at any
  grid.
- **Contacts held through the substeps.** A mass that comes to rest on one of the scene's objects
  keeps that surface as a constraint in every substep until it leaves, with Coulomb friction on
  its slide (Macklin et al. 2014: held while shorter than `friction` times how far it was pushed
  in), so a skirt's weight pulling over a table's edge doesn't drag the cloth off. A mass whose
  step crosses a surface is pushed back out along its normal rather than put back where its path
  crossed, which would undo the substeps' solve and set the stiff threads shaking.
- **`rumple`** (default 1 mm): each mass starts up to this far off flat, from a hash of its place
  on the grid, since a perfectly flat sheet squeezed at its edge stays unbuckled.
- **A napkin in the torture test:** a blue-checked cloth draped across the bumpy yellow tube,
  worked out by the XPBD solver and baked into the scene (cloth is chaotic, and other compilers
  drape it a little differently). The 160×120 torture render casts 1.26% more rays than 0.34's
  (indirect light off the napkin, +6.45%), and its counts are recorded for 0.34.1.
- `tools/make_cloth_scene.py --solver xpbd|pbd` (XPBD by default) and `--tablecloth`, the gallery's
  tablecloth; `format_test` runs its cloth checks under both solvers and both bendings, checks that
  an XPBD cloth stretches as far whatever its iterations and further for more compliance, and
  that its fields load, save and refuse bad values.

### Changed
- **`cloth_test.ray`** is worked out by the XPBD solver (the silk keeps its own lightness, losing
  its spring `bend`), baked into the scene; its reference render, README preview and the torture
  test's change.
- The XPBD solver costs about three times the springs, on one thread as the scene loads: the cloth
  test's tablecloth takes about 8 s at 36 masses across and 30 s at 72. Graph-colored batches,
  which the plan offered for running the solve on several threads, aren't needed yet.
- `scenes/README.md` documents the solver and its fields, and the roadmap marks 0.34.1 done.

Full-size torture test (Release build, 16 threads, the adaptive sampler): 19,813 CPU seconds
(26:00 wall, shared with other jobs), 2.04 billion rays, against 0.34's 19,784 CPU seconds; the napkin adds the extra rays.

## [2026-alpha-0.35.1] - 2026-12-14

A lighter CI. The runners rendered all 223 render tests on four systems and again under the
sanitizers; they now render six scenes that between them use most of Ray, and every other render
runs on pico-dev before each merge. Nothing in the renderer changes: every reference render and
the torture test are byte for byte as in 0.35.

### Changed
- **CI renders six scenes** (`RAY_CI_RENDERS` in `tests/CMakeLists.txt`): `render_torture` at
  160×120 (every kind of object, material, texture and light through the double Gauss, with
  `ray_cost_torture` checking its ray counts), `render_showcase_tranquility` (meshes,
  superquadrics, image and procedural textures, regolith, a film color model),
  `render_animation` (keyed animation and motion blur, engines stepped by frame messages),
  `network_threaded_glow` (multithreaded engines sharing one scene, against threads),
  `checkpoint_network` (a stopped render resumed from its checkpoint, with EXR passes, on engines)
  and `ray_counts_environment` (ray counts by kind on 4 threads, 2 threads and engines). The
  torture test, which CI used to leave out, now runs in CI's Release jobs; the sanitizer job
  still leaves it out (`-LE "extended|torture"`).
- **The other 217 render tests are labelled `extended`** (every `render_*`, `network_*`,
  `ray_counts_*` and `checkpoint_*` test not in the list, labelled at the end of
  `tests/CMakeLists.txt`), with the landscape tools' `earth_tools`. CI runs `ctest -LE extended`;
  the new `extended` preset runs only them (16 at a time), and the new `ci` preset runs what CI
  does. `full` still runs everything. Every test that renders nothing (format and wire checks,
  scene round trips, texture checks, engine churn, image output, the editor's logic, the lint)
  stays in CI. On pico-dev the CI set takes about 2 minutes against about 4 for the whole suite.
- `README.md` (Testing) and `CLAUDE.md` describe the split; a new feature's render test is
  extended, and the feature goes into the torture test, which CI renders.
- **Roadmap:** progressive refinement moves from 0.35.1 to 0.35.2.

## [2026-alpha-0.35] - 2026-12-13

The 1963 console's panels and the control room, rebuilt. The control room showcase of 0.29.7 was
laid out from Tony Farrell's measurements of the set around Vargr's model of the console, which
has no colors and is not part of Ray. With the reference pictures from the TARDIS Builders forum
now in hand (Farrell's "50th anniversary blueprints", drawn from the BBC's set plan for "An
Unearthly Child", the principal control dimensions courtesy of Chris Petts), the console, all six
of its panels and the room are built by a new script, `tools/make_control_room.py`, with nothing
outside Ray. No engine code changes: every reference render and the torture test are unchanged.

![Before and after: the 0.29.7 control room and 0.35's, both on 405 lines](docs/images/changelog/control_room_0_35.png)

Look at the console (its fins, collar and column, and the panels' controls now standing out at
their real sizes), the fault locator's bays behind it with their round downlighters and the raised
scanner, and the columns, floor plates and canopy of Farrell's floor plan.

Render times with a Release build on pico-dev's 16 threads: `control_room` 960×720 at 25 rays a
pixel, 1,279 CPU seconds; `control_room_color` 1920×1440 at 25, 1,473; `console_panels` 1920×1280
at 36, 5,015.

![The control room in color](docs/images/control_room/control_room_color.jpg)

![The console close up](docs/images/control_room/console_panels.jpg)

### Added
- **`tools/make_control_room.py`** writes `control_room` (the room on 405 lines through the Pye
  Mk III and its image orthicon, as viewers saw it), `control_room_color` (the same set in color,
  on Ektachrome) and `console_panels` (the console close up over panels 4, 5 and 6, in color):
  - the console at Farrell's dimensions: 84 in across its corners and 42 in high, the hexagonal
    plinth 34 in across its flats with its corner fins and the recess in its face, the flared
    skirt, the 3 in rim, six panels rising 9 in to the bevelled collar, the dividing fins between
    them, and the Perspex column, 22 in across and 16 in tall, with the column's workings inside
    (the pole, its frames and mirrored triangles, the ribbed balls and the lamp under them);
  - every control on the six panels where Farrell's panel drawings put it and at their sizes, in
    the BBC's TX23 pale moss green: the 1.5 in ping-pong lamps lit under their chrome hoods, the
    red Wipac lamps (the domed one on panel 6, the ribbed cone on panel 5) and the arrowhead,
    triangle and fan inserts in their 4.75 in ring surrounds, the main levers (a slotted housing,
    the slice of a 10 in circle, on its plate, with a 2.375 in scalloped bakelite knob, red topped
    on panel 6), the secondary levers in their rows with red and yellow balls, the chrome levers,
    the slide switches on their finger plates, the fast return switch, the red box, the meters
    with their scales (panel 5's external temperature and pressure scales lettered), panel 5's
    radiation meter, the copper rings, the expanded metal and perforated grilles, toggles and
    pointer knobs on brushed plates, black styrene strips and domed black screws;
  - the room from Farrell's floor plan of the set: the fault locator's bays across the back,
    10 ft tall, with lamps on their back panels, Perspex screens in their frames and round louvred
    downlighters, the scanner raised in the middle bay, the two columns, the metal hexagonal floor
    plate under the console and the pale one under the canopy, the canopy hung over it with its
    round light, the photo blow-up wall down the left, the 3D roundel walls (25 in roundels lit from
    behind) at the left front and the right, the partitions and the doors to the living quarters,
    and the main doors' wall.

### Changed
- `tools/make_historic_showcases.py` names 0.29.7's control room (still written only with
  `--console`, around Vargr's model) `control_room_vargr`; the control room is now
  `make_control_room.py`'s.
- The gallery has a page for version 0.35, and the brag gallery the console close up.

## [2026-alpha-0.33.5] - 2026-12-13

Alpha cut-outs, so leaves are leaves. Plants in game and archive scenes are flat cards with a
picture of a leaf and a mask saying where the leaf is; Ray drew the whole card. Now a mesh's
`cutout` names the mask, and where it is below its cutoff the mesh isn't there, for every ray: the
camera's, shadow rays, bounced light, photons and the path integrator's. Leaves render, and cast
their shadows, as leaves. With it, the two McGuire archive scenes 0.33.2 couldn't show, San Miguel
2.0 and the Amazon Lumberyard Bistro, are rendered at 1920×1080 for the galleries:

> Models downloaded from Morgan McGuire's Computer Graphics Archive https://casual-effects.com/data

Every existing reference render and the torture test are unchanged byte for byte, and the torture
test's ray counts too: a mesh without a mask doesn't look for one. The feature isn't added to the
torture test this time, since the release's plan
([issue #56](https://github.com/jnaujok/Ray/issues/56)) asked for the torture render to stay as it
was.

### Added
- A mesh's `cutout` (`scenes/README.md`, *Alpha cut-outs*): an `image` (placed as an image texture
  is), the `channel` to read (`alpha`, `luminance`, `red`, `green` or `blue`) and a `cutoff`
  (default 0.5). The mask is read through the mesh's surface coordinates, bilinearly from the
  full-size image, in the mesh's face test, so the BVH and its SIMD box tests go on to what is
  behind a cut-away texel. It is part of the mesh's shape (shared by its instances) and goes to
  networked engines with the scene.
- glTF's `"alphaMode": "MASK"` with its `alphaCutoff` cuts a part where its base color's alpha is
  below the cutoff (`"BLEND"` is cut at 0.5; partial transparency is still to come).
- The PNG decoder reads alpha: gray and alpha, RGBA, and `tRNS` transparency for palette, gray and
  RGB images. An image's alpha also goes to engines in an embedded scene. Opaque images decode as
  before.
- `cutout_test.ray` and `cutout_path.ray` (written by `tools/make_cutout_scenes.py`, with the masks
  `textures/leaf.png` and `textures/lattice.png`): a leaf cut out by its alpha and a lattice card
  cut out by its luminance over a checkered floor, under both integrators. Reference renders: two
  added, with the README's previews and a networked test. `format_test` checks that a ray through a
  cut-away texel misses and one through a solid texel hits, for hits and shadow rays, an embedded
  copy, glTF masks and the error messages.
- `tools/make_mcguire_scenes.py` gives every part whose MTL has a `map_d` mask, or a `map_Kd` PNG
  with transparent texels, a `cutout`; `tools/fetch_mcguire_models.sh` downloads San Miguel and the
  Bistro (its exterior, interior and three texture archives).
- Two showcase scenes, rendered at 1920×1080 with 16 rays a pixel, the denoiser and `reinhard`, on
  pico-dev's 16 cores (`docs/images/mcguire/`):
  - **The Bistro** (Amazon Lumberyard, CC BY 4.0; materials remastered by Morgan McGuire): a Paris
    street corner at midday, its trees, hedges, ivy and flowers cut out of 15 of its 132 materials.
    27,739 CPU-seconds.
  - **San Miguel** (Guillermo M. Leal Llaguno, CC BY 3.0): the hacienda's courtyard tables under
    the trees, ten million triangles, the leaves of 95 of its 287 materials cut out. 22,009
    CPU-seconds.

![Before and after: a leaf card and a lattice card drawn whole, then cut out by their masks, with their shadows](docs/images/changelog/alpha-cutouts.png)

`cutout_test.ray` at 640×480 without its cut-outs (left, as 0.34 draws the cards) and with them
(right): look at the leaf's outline and the round holes, in the cards and in their shadows.

![San Miguel and the Bistro](docs/images/changelog/mcguire-cutouts.jpg)

## [2026-alpha-0.33.2] - 2026-12-12

Showcase scenes from Morgan McGuire's Computer Graphics Archive, rendered by Ray as it is: no
engine code changes. Eight of the archive's scenes, Bitterli's breakfast room, Salle de Bain,
living room and fireplace room, Crytek Sponza, the BMW, the sports car and the LPS head, rendered
at 1920×1080 (the head 1440×1920) for the galleries, each credited as its license asks:

> Models downloaded from Morgan McGuire's Computer Graphics Archive https://casual-effects.com/data

The scenes are not in git; a script downloads them from the archive, so anyone can render the same
images. No reference render changes and no torture test of its own: the engine is the one 0.33.4
shipped (the renders were made with it), and the torture test is 0.34's.

### Added
- `tools/fetch_mcguire_models.sh` downloads the archive's scenes into `models/mcguire/` (not in
  git), resuming and retrying a download the server drops; the eight showcases' and nine more for
  later showcases.
- `tools/make_mcguire_scenes.py` (with `tools/mcguire_obj.py`) writes `scenes/mcguire_*.ray`. Ray
  reads OBJ geometry, texture coordinates and normals but not MTL materials, so each OBJ is split by
  material into OBJs Ray reads, and each part wears Ray materials translated from its MTL entry
  (color or texture, roughness from `Ns` and `Ks`, metals, emitters as lights, glass, height bump
  maps) or chosen by hand where the MTL says too little: chrome and gold, glass, car paint under a
  clear coat, Sponza's stone with its height maps, and skin as `subsurface`.
- The eight scenes (`scenes/README.md`):
  - **The breakfast room** (Wig42, CC BY 3.0): low sun through the blinds striping the table and
    the wall.
  - **La Salle de Bain** (Nacimus Ait Cherif, CC BY 3.0), lit by its own window panel.
  - **The living room** (Jay, "The White Room", CC BY 3.0) and **the fireplace room** (Wig42,
    CC BY 3.0), lit by their window panels and two bounces of light.
  - **Crytek Sponza** (Frank Meinl, Crytek, CC BY 3.0): the sun falling into the atrium. The plants,
    thorns and chains are drawn through alpha masks, which Ray doesn't have, so they are left out.
  - **The BMW** (Mike Pan and Morgan McGuire, CC0) and **the sports car** (Yasutoshi Mori,
    CC BY 4.0) in a studio of glowing softboxes, in metallic paint under a clear coat.
  - **The LPS head** (I-R Entertainment, CC BY 3.0): Lee Perry-Smith's scan as skin, light
    spreading a few millimetres under it, its 6000 × 6000 height map as a bump map.

![The eight McGuire archive showcases: the breakfast room, Salle de Bain, living room, fireplace room, Crytek Sponza, the BMW, the sports car and the LPS head](docs/images/changelog/mcguire-showcases.jpg)

The full renders are in `docs/images/mcguire/`, each with 16 rays a pixel (a 4×4 stratified
sampler), Ray's denoiser and `reinhard` tone mapping, on pico-dev's 16 cores: the breakfast room
8,904 CPU-seconds, Salle de Bain 17,822, the living room 87,678, the fireplace room 47,441, Sponza
17,645, the BMW 13,245, the sports car 19,021 and the head 10,403.

## [2026-alpha-0.34] - 2026-12-12

A path tracer, and faster trees. `settings.integrator` `"path"` (or `raythrower --integrator
path`) traces any scene by following one random path a sample through every kind of surface: a
reference to check Ray's own lighting (its gathering for bounced light and its photon map for
caustics) against. The scene's and the meshes' bounding volume trees now test both children of a
node at once, in the two lanes of an SSE2 or NEON register, and a ray plainly outside a mesh
triangle is turned away before the triangle's angle test: every image is byte for byte the same,
and mesh scenes take 10 to 16% less CPU. Reference renders: one added.

### Added
- The path integrator, `settings.integrator` (`scenes/README.md`): `{ "method": "path", "bounces":
  8, "roulette": 3 }`. A matte surface is lit by the lights directly as before, then sends one ray
  on in a direction spread by the cosine (`CObjects::PathBounce`), and whatever it meets is shaded
  the same way, mirrors and glass included, so light bounced any number of times and caustics come
  back along the paths. Paths end after `bounces` matte bounces, by Russian roulette from the
  `roulette`-th. `indirect`, `caustics` and `ambient` materials are left out; a glowing object or
  sky that lit a surface directly isn't counted again where its path meets it, and past the first
  bounce area lights and glowing objects are lit from one point a surface. The paths' choices come
  from each sample's own point (two new sampling purposes), so engines match threads byte for byte.
- `raythrower --integrator whitted|path[:bounces=N,roulette=M]` traces a scene with either.
- `scenes/cornell_path.ray` (written by `tools/make_cornell_scenes.py`): the Cornell box with the
  mirror and glass spheres, path traced. Tests: `render_cornell_path` (a new reference render),
  `network_cornell_path`, `roundtrip_cornell_path`.
- `core/include/Simd.h`: `RaySimd::HitsTwoBoxes`, the slab test for two boxes at once (SSE2 on
  x86-64, NEON on 64-bit ARM, plain code elsewhere), each lane making exactly the one-box test's
  subtractions, divisions and choices, so it answers the same, entry point included.

### Changed
- The scene's tree (`CScene::ClosestHit`, `CScene::Intersect`) and the meshes' (`CMesh::Intersect`,
  `CMesh::Occludes`) test a node's two children together when the node is reached and push only
  those the ray passes through, with where it enters them; one whose entry is past the closest hit
  by the time it comes off the stack is skipped, just as testing its box then would decide. The
  objects and faces are tried in the same order as before.
- `CTriangle::HitFace` (every mesh face) turns away a point more than 1% of the triangle's longest
  edge outside one of its edges before summing the three angles (three square roots and three arc
  cosines): from there the angles fall short of 2π by more than 3 × 10⁻⁴, far past the 10⁻⁶ the
  test allows, so the answer is the one the angles would give.
- Measured with `tools/bench.py` (16 threads, CPU seconds, 0.33.4 against 0.34 back to back, the same
  MD5s): Benchy 9.15 → 7.68 s, the chessboard 112.9 → 102.2 s, AS11 49.4 → 43.0 s
  (`docs/performance.md`). The full-size torture test (few meshes) is byte for byte 0.33.3's (with
  0.33.4's flare), in 19,784 CPU seconds against 20,968; its ray counts are unchanged.

![The Cornell boxes: Ray's own lighting on the left, the path tracer at 1,024 samples a pixel on the right](docs/images/changelog/path-cornell.png)

The path tracer's renders are new images, not changes: Ray's own are as before. Look at the ceiling
and the shadows, where the path tracer brings more light bounced more than twice, and under the
glass sphere, where the paths find its caustic without a photon map. 256×256: the box 2,832 and
2,784 CPU seconds, the spheres 6,537 and 9,886, the Naujok cube 5,321 and 11,741.

### Fixed

- `render_anamorphic`, `render_as11_40_5927` and `render_lens_cutaway` may take 15 minutes: they timed
  out at 5 under the sanitizers on loaded CI runners (`render_anamorphic` on every run since 0.33.4
  traced the Nikkor's flare through it).

## [2026-alpha-0.33.4] - 2026-12-11

Lens flare, traced from the lights through the lens's own glass. A lens's `flare` follows every
light (and glowing object) in front of the camera forward through the real prescription to the
film once the picture is made: a ghost for every pair of surfaces that reflect, and the veiling
glare of light scattered by the barrel, the rings round the elements and the iris. The new Nikon F2
body carries the 1971 Nikkor-P Auto 105 mm f/2.5, single-coated as it was made, to show it. The
torture test's double Gauss is now single-coated and throws its lights' flare. Reference renders
change for the torture test only, and one is added.

### Added
- The lens's `flare` (`scenes/README.md`): `CLensFlare` (`core/src/LensFlare.cpp`) traces each light
  through the lens's surfaces in the lens's frame.
  - **Ghosts:** for each pair of reflecting surfaces, a coarse grid finds the part of the front
    element whose light lands near the frame, then a fine grid (about a ray to every two pixels of
    it, up to `grid`) is traced over it and each cell laid on the image as two triangles carrying
    its light: smooth ghosts in the iris's shape, bright where they fold into caustics. A ghost the
    glass spreads into a spectrum is also drawn between its wavelengths, so its colors blend.
  - **Coatings as thin films:** each surface's reflectance is worked out with the characteristic
    matrices of its layers at the angle the light meets it, both polarizations, with total internal
    reflection: bare glass, a quarter wave of MgF₂ at 550 nm, or a three-layer quarter-half-quarter
    multicoat at 510 nm whose inner layer suits each glass (under 0.1% from 480 to 560 nm). Twelve
    wavelengths across the visible (`wavelengths`), each with every glass's own index.
  - **Veil:** `veil` photons from each light point, split at every surface into what passes and
    what reflects, scatter off the black barrel (`barrel`, and optionally the paint's `gloss`), the
    rings and the iris's blades; what reaches the film other than directly or as a two-bounce ghost
    is gathered on coarse grids and spread over the image. Each run of photons follows one path's
    chances at every wavelength.
  - Each light is shadowed through the scene at points over the front element, and the flare is
    set against the light the lens brings to the film directly and the lens's exposure, so it sits
    in the picture at the strength the light really has. It goes in before the camera's filters,
    bloom and color model, and engines need nothing new: the master adds it.
  - `raythrower` reports the flare's light points, ghosts, rays and time.
- The `"nikon-f2"` camera body: 24 × 36 mm with the Nikkor-P Auto 105 mm f/2.5 of 1971.
- `tools/make_flare_scenes.py` writes the `flare_nikkor_test.ray` test scene (Spot the cow in a
  meadow at sunset, the sun in the frame) and, with `--gallery`, the gallery's five versions.
- Tests: `render_flare_nikkor`, `network_flare_nikkor`, `roundtrip_flare_nikkor_test`, and
  `format_test`'s flare checks (coatings against known reflectances, where a light's direct spot
  lands, uncoated over single over multicoated, repeatable ghosts and veil, the JSON fields).

### Changed
- `CLens::Meet`, the meeting of a ray with one surface, is split out of `CLens::Step` (the same
  arithmetic, so images are unchanged) for the flare to use.
- The torture test's lens is single-coated with a light `flare` (eight wavelengths, one point a
  light, 100,000 veil photons).

![The Nikkor 105 mm into the sun: no flare, single-coated, and the sun just outside the frame](docs/images/changelog/flare-nikkor.png)

The Nikkor scene at 1200×800 with no flare traced (as before), with the single-coated lens's flare
(its purple veil and the iris's seven-sided ghost round the sun), and turned so the sun is just
outside the frame. The three coatings side by side are in the README (`docs/images/historic/flare-nikkor.jpg`):
uncoated, the lens's ghosts and glare wash out the whole frame, as such lenses did into the sun;
multicoated, it is nearly clean. The single-coated image took 2,738 CPU-seconds, about 1,950 of
them the flare, against 794 with none.

![The full-size torture test at 0.33.1 and 0.33.4](docs/images/changelog/torture-flare.png)

The full-size torture test at 0.33.1 and 0.33.4. Its lights are out of the frame, so the single
coat's flare is a faint purple veil over the whole picture (look at the sky and the dark checks),
with no ghost of a light's own shape. It took 20,955 CPU-seconds (37 minutes 35 seconds on 16
tasks, the machine shared with another project's tests), against 20,548 for 0.33.1; the flare
itself took 55 seconds. At 160×120 the torture test casts the same rays as
0.33.1 (the flare's own rays through the lens aren't the scene's).

## [2026-alpha-0.33.3] - 2026-12-11

A cavity texture for a mesh's grooves and hollows, worked out from the mesh's own shape, which gives
the Stanford bunny the look of Greg Turk's real figurine: dark terracotta with dried white slip in
its grooves, its tops darkened and polished by the oil of many hands. Suzanne gets grime in
`classic_test.ray` and Spot gets dust in the torture test. The Naujok box is closed into a cube.

### Added
- The `cavity` texture (`scenes/README.md`): `texture` or `surface` everywhere, blending to `color`
  in a mesh's hollows. Three ways to find them:
  - `"mode": "cavity"` (the default): the mesh's curvature at each vertex, smoothed, in units where
    1 is a groove whose radius is a hundredth of the model's size.
  - `"mode": "facing"`: as wear would, where a normal turns more than `angle` degrees from the
    mesh's broad shape.
  - `"mode": "height"`: how far a point lies below the surface's local average, in hundredths of
    the model's size, so a crease's floor is its deepest point.
- `distance` (hundredths of the model's size, default 2) sets how far the facing and height modes
  average, and `corner` (degrees, default 180: none) stops the average at a sharp corner rather
  than letting it go around.
- `worn` multiplies a color into the most exposed surface (in height mode, what stands above the
  average), and `noise` with `jitter` raggeds the edge. A mesh works this out once, before tracing,
  only when a material uses a cavity texture, once for each `distance` and `corner` asked for.
- Because number settings are maps, a height-mode cavity texture can drive a bump's depth or a
  sheen's sharpness too. The bunny uses that to polish its oiled tops: the sand-grain bump is cut
  to 15% there, the sheen sharpens, and the slip in its hollows has no sheen.

![The bunny before and after](docs/images/changelog/bunny-terracotta.png)

The bunny in `classic_scans.ray` (1280×720, 2,282 CPU-seconds), 0.33.1 against 0.33.3: white slip
in the grooves (height mode at distance 1, the split a third of the way down its range of heights),
darker clay, and polished tops.

![Spot in the torture test](docs/images/changelog/torture-cavity.png)

Spot in the full-size torture test: a faint dust settles in her creases, a slight change at this size.

### Changed
- **The Naujok box is a cube:** the blue fourth wall closes the box across its open side, and the
  camera stands in that wall's plane behind an 80-degree lens. Before, the walls ran 8.6 m back
  past the camera to the blue wall.

![The Naujok box before and after](docs/images/changelog/naujok-cube.png)

`naujok_box.ray` at 384×384 (3,147 CPU-seconds): the blue wall now shows close up in the mirror
ball, and the box's light is bluer.

The reference renders of `classic_test`, `naujok_box` and `torture_test` are regenerated, along with
the README's previews. Without 0.33.4's flare, the full-size torture test took 20,809 CPU-seconds,
against 20,548 at 0.33.1, with other work loading the machine; that render is the gallery's 0.33.3
torture test. 0.33.3 merged after 0.33.4, so `docs/images/torture_test.png` is rendered again with
both the flare and the dust: 20,968 CPU-seconds, against 20,955 at 0.33.4. It costs no more rays
(`ray_cost`: +0.00%).

## [2026-alpha-0.33.1.2] - 2026-12-11

The bust of Nefertiti turning a full circle on her plinth: ten seconds at 24 frames a second, seen
through a real lens, rendered by pico-dev with Eratosthenes joining as a second engine. Sending her
846 MB model to an engine found two limits in the wire, both fixed. No reference render changes.

### Added
- `classic_nefertiti_turntable.ray`: the bust on an `animated` object turning 360° about its own
  axis over 240 frames (frames 0 to 239, 24 a second), seen through the Nikkor 105 mm lens at f/11
  focused on the front of the bust, so her face is sharp and the backdrop just begins to soften,
  with a 4×4 stratified sampler. `tools/make_classic_scenes.py` writes it beside
  `classic_nefertiti.ray`.

![Four frames of the turntable](docs/images/changelog/nefertiti-turntable.png)

Frames 0, 60, 120 and 160 of the film (0°, 90°, 180° and 240°). The film is in the
[gallery](https://naujok.com/jeff/ray/), as an H.264 MP4 and a lossless FFV1 MKV. Each 720×960
frame took about 76 seconds on pico-dev's 16 cores and Eratosthenes' 32 (Eratosthenes traced
85% of the tiles), about 5 hours for the 240. The lossless film is 118 MB, over GitHub's limit,
so it stays out of git: `tools/publish_gallery_web.sh` publishes whatever is in the untracked
`docs/gallery/large/`.

### Changed
- **Wire version 14:** a message may be up to 2 GiB (it was 256 MB), so a scene carrying a model
  as large as Nefertiti's (an 846 MB OBJ) reaches its engines.

### Fixed
- An engine joining over a slow link gave up ("the master stopped answering") while a large scene
  was still arriving, because nothing counted as hearing from the master until the whole message
  was in. An engine now reads a message in 4 MB parts and counts each part as hearing from the
  master.
- The brag gallery shows films as well as stills.

## [2026-alpha-0.33.1.1] - 2026-12-11

The last two classic models: the bust of Nefertiti and Autodesk's Revit sample house. Neither file
goes into git; `tools/fetch_classic_models.sh` downloads both from their sources so anyone can
render the same images. No reference render changes.

### Added
- `classic_nefertiti.ray`: the Neues Museum's 2008 scan of the bust of Nefertiti (Staatliche Museen
  zu Berlin, CC BY-NC-SA 3.0 DE), a 234 MB download holding a 6.4-million-triangle OBJ and its
  photographed texture, rendered in the bust's own painted colors.
- `classic_revit_house.ray`: Autodesk's Revit sample project as glTF, from e-verse's collection of
  famous sample models (MIT), shown as a white architectural model.
- `tools/fetch_classic_models.sh` fetches both, and resumes and retries a download the server
  drops.

![The bust of Nefertiti and the Revit sample house](docs/images/changelog/nefertiti-revit-house.png)

The two new scenes: the house at 1280×720 (1,944 CPU-seconds) and Nefertiti at 960×1280 (2,155
CPU-seconds, most of it reading her 846 MB OBJ).

## [2026-alpha-0.33.1] - 2026-12-11

The classic test models and the Cornell box. Ray reads Stanford PLY files, so the Stanford scans
load as they were published; the freely licensed classics (Spot the cow, Suzanne, the Utah teapot)
are in the repository and tested, and the Stanford bunny, dragon, Happy Buddha and armadillo are
fetched by a script and shaded as the objects that were scanned. The Cornell box is built from
Cornell's measured data: the standard box with its blocks, the mirror and glass spheres, the
caustic test, and the Naujok box, closed by a blue wall behind the camera. Glowing objects now
send caustic photons, so the box's own ceiling panel throws the glass sphere's caustic. Of the
reference renders only the torture test changes (Spot stands on its glass cube), and new ones are
added. At 160×120 the torture test casts 0.30% fewer rays than 0.33 (the cow hides some of the
glass cube's refraction). The full-size torture test took 20,548 CPU-seconds (45 minutes 22 seconds
on 16 tasks, with the machine shared with a 4K render), against 21,106 for 0.33.

Tranquility Base's 4K showcase image (`docs/images/showcase/tranquility.jpg`, added to the brag
gallery) is rendered with 0.33's fix, its props on the terrain: 127,992 CPU-seconds (3 hours 43
minutes on 16 tasks, the machine shared).

![The Cornell box, its spheres, its caustic and the Naujok box](docs/images/changelog/cornell-boxes.png)

The four box scenes at 384×384. Look under the glass sphere for the caustic the ceiling panel
throws, and at the Naujok box's ceiling and floor, cooled by the blue wall behind the camera.

![The full-size torture test at 0.33 and 0.33.1](docs/images/changelog/torture-spot-full.png)

A part of the full-size image at full size: Spot the cow on the green glass cube, read from her PLY
file in her own texture.

![The torture test's reference render at 0.33 and 0.33.1](docs/images/changelog/torture-spot.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the cow on the cube.

### Added

- The Cornell box scenes, written by `tools/make_cornell_scenes.py` from Cornell's measured data:
  `cornell_box.ray` (the standard box and its two blocks), `cornell_spheres.ray` (a mirror and a
  glass sphere), `cornell_caustic.ray` (the glass sphere's caustic) and `naujok_box.ray` (the box
  closed by a blue wall behind the camera, seen only in the light it throws and in the spheres),
  each lit only by its glowing ceiling panel, with render tests at 64×64 and networked tests of
  the caustic scene.
- Stanford PLY model files: a mesh's `file` can be a `.ply` (ASCII, or binary in either byte
  order), its vertices' positions, normals and texture coordinates and its faces' corner lists
  (fanned into triangles) read, other elements and properties skipped; told by its `.ply` name or
  its `ply` first line.
- The classic test models: `classic_test.ray` (tested at 160×90) holds the freely licensed ones,
  kept in `scenes/models/`: Spot the cow (Keenan Crane, public domain; as a PLY with her texture
  coordinates) in her own texture, Blender's Suzanne and the Utah teapot (Newell's patches) in the
  Melitta pot's white glazed porcelain. `classic_scans.ray` holds the Stanford scans (the bunny,
  the dragon, the Happy Buddha and the armadillo), which `tools/fetch_classic_models.sh` downloads
  into `models/classic/` (not in git: they are free for non-commercial use, with credit to the
  Stanford Computer Graphics Laboratory), each shaded as the scanned object was: the bunny red
  terracotta, the Buddha polished rosewood, the armadillo an action figure's tan plastic; the
  dragon figurine's material isn't recorded, so it is carved jade (`subsurface`).
  `tools/make_classic_scenes.py` writes both. Lucy (325 MB) is fetched only with `--lucy`.
- The torture test: Spot the cow stands on the green glass cube, read from her PLY file in her
  texture. Its reference render, preview and full-size image are regenerated.

### Changed

- Caustics: a glowing object that lights the scene (a `glow` material with `samples`) now sends
  caustic photons too, from points of its surface toward each mirror, metal and glass object, so a
  glowing panel throws a glass ball's caustic as a lamp does. Scenes with no such object make the
  same photon map as before; the torture test's render is unchanged.

## [2026-alpha-0.33] - 2026-12-11

Caustics and subsurface scattering. Caustics now come from a photon map: before the trace each
light sends photons at the scene's mirrors, metals and glass, and they are kept where they land on
matte surfaces, so a glass ball focuses a lamp into a bright spot inside its own shadow. And a new
`subsurface` material lets light into a surface to spread under it: wax, jade, skin, a thin pane
that glows with the light behind it. Scenes that use neither render byte for byte as before; of the
reference renders the torture test changes (its purple metaballs turn translucent and a million
photons carry caustics), the Tranquility Base showcase changes (its props are set on the real
terrain), and caustics and subsurface tests are added. The torture test is meant to cost more: at
160×120 it casts 6.4% more rays than 0.32 (the shadow rays from the subsurface probes' points) plus
719,340 subsurface probe rays, and building its photon map takes about 53 CPU-seconds (10 seconds
on 16 cores, with the machine shared).
The full-size torture test took 21,106 CPU-seconds (57 minutes 30 seconds on 16 tasks, with the
machine shared with a 4K render the whole time), against 16,751 CPU-seconds for 0.32.

![The caustics test without and with caustics](docs/images/changelog/caustics.png)

`caustics_test.ray` with no photons and with half a million. Look inside the glass ball's shadow:
the light it focuses lands there as a bright spot, which no shadow ray can find through glass.

![The full-size torture test at 0.32 and 0.33](docs/images/changelog/torture-caustics-full.png)

A part of the full-size image at full size. Look at the purple metaballs behind the mirror sphere:
light spreads under their surface now, so their shading is softer and their shadowed sides lighter.

![The torture test's reference render at 0.32 and 0.33](docs/images/changelog/torture-caustics.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same metaballs.

### Added

- Caustics by photon mapping (`settings.caustics`: `photons`, `bounces`, `radius`, `strength`).
  Before the trace each light sends photons toward the scene's bounded mirrors, metals and glass;
  they are followed through reflections and refractions (rough surfaces by GGX, metals by their
  Fresnel reflectance, glass by its index, color and absorption, dispersive glass one color at a
  time) and kept where they meet a matte surface, in a hashed grid. A shaded diffuse point adds
  the photons within `radius` that arrived from its side (a cone filter) as a light along its
  normal, on the same scale as a lamp: a mirror under a lamp lights a ceiling as the lamp's image
  would (`format_test` checks it to 10%). The photons go out in runs on every core and are joined
  in a fixed order, so every thread and engine builds the same map. New `caustics_test.ray`.
- The `subsurface` material (`color`, `radius` per color, `samples`): light spreads under the
  surface by Burley's normalized diffusion profile, found by probe rays through the object along
  the normal and the two directions across it, each point found lit as white matte from outside
  (lights, shadows, sky, bounced light, caustics) and weighed by the profile over the chance of
  finding it. A lit flat slab is as bright as a matte one of its color (`format_test` checks it to
  3%), and light behind a thin slab glows through. Probe rays are counted as the new `subsurface`
  ray kind. New `subsurface_test.ray`.
- `ray-editor` previews a `subsurface` material in its color.

### Changed

- The wire version is 13: the pixels message carries the new `subsurface` ray count.
- The torture test: its metaballs are `subsurface` (their diffuse material, same color, spreading
  0.25, 0.1 and 0.2 in red, green and blue, 8 probes), and its settings send a million caustic
  photons gathered within 0.1. Its reference render, preview and full-size image are regenerated,
  and its ray counts recorded for 0.33.

### Fixed

- Tranquility Base's props floated over the terrain or sank into it by up to 37 cm: they were set
  on a plane fitted to the site, which misses its local rises and dips. `tools/make_eagle_scenes.py`
  now sets the flag, the astronaut, the seismometer, the laser reflector and the rocks on the
  terrain mesh itself (its lowest point under each, with glTF's z turned round as Ray reads it), so
  their shadows meet them. The same goes for `as11_40_5927_test.ray`'s foreground rock, bag and
  pole, placed before the LROC terrain was added; seen there along the sun, their shadows hid it.
  Both scenes' reference renders and previews are regenerated.

## [2026-alpha-0.32] - 2026-12-11

Smoke and clouds, and Tranquility Base. A haze's density can now be a texture, so it billows and
breaks up, marched through a box or an ellipsoid with soft edges; and a scene's new `volumes` list
holds any number of such hazes beside its atmosphere: a bank of cumulus the sun lights and that
shades the ground, a column of smoke caught in spot lights, a wisp rising from a lantern. And a
large showcase of Tranquility Base: the LM-5 Eagle on the Lunar Reconnaissance Orbiter's terrain of
the Apollo 11 site, with the flag, an astronaut and the experiments. Scenes without volumes or a
textured haze render byte for byte as before; of the reference renders only the torture test's
changes (smoke rises from its glowing lantern), and clouds, smoke and Tranquility Base tests are
added.
The full-size torture test took 16,751 CPU-seconds (20 minutes 43 seconds on 16 tasks, with the
machine shared with other work), against 15,551 CPU-seconds for 0.30 (0.31 left it unchanged); the
smoke's march and its shadow rays toward the lights are most of the difference.

![The full-size torture test at 0.31 and 0.32](docs/images/changelog/torture-smoke-full.png)

A part of the full-size image at full size. Look above the checkered column at the left: smoke
rises from the glowing lantern on top of it, lit orange by the lantern near its base and thinning
as it climbs.

![The torture test's reference render at 0.31 and 0.32](docs/images/changelog/torture-smoke.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same wisp of smoke
over the lantern.

### Added

- **Uneven haze: smoke and clouds.** A haze's `density` can be a texture (any texture, read in
  scene space through a map's `scale` and `offset`), so it billows, drifts and breaks into separate
  clouds; it is marched `step` units at a time (default 0.1), read at a place in each step that
  differs from ray to ray of a pixel, like a textured glass volume. Shadow rays through it are
  marched too, so clouds shade the ground and smoke what is behind it, and a haze that scatters
  lights its smoke and clouds from the scene's lights.
- **Bounds, shapes and soft edges for haze:** `boundsMin` and `boundsMax` keep a haze inside a box
  (outside it the air is clear; a textured density must have them, so its march has an end),
  `"shape": "ellipsoid"` fills only the ellipsoid in the box, and `fade` thins the density to
  nothing over that many units in from the edge. A uniform haze in a box keeps its closed form over
  the stretch of a ray inside it, and sunlight through a haze in a box is dimmed (its path ends).
- **`volumes`:** any number of bounded hazes beside the scene's `haze`, each written as a haze is.
  A ray is seen through each volume it crosses, the farthest first; light is dimmed by each, and
  each that scatters adds its own light. `clouds_test.ray` (cumulus over a meadow, their shadows on
  it) and `smoke_test.ray` (a smoke column in two spot lights) show them.
- **The torture test** gains a wisp of smoke rising from its glowing lantern: a volume with a
  turbulent noise density in an ellipsoid with soft edges, thinning as it climbs, scattering the
  light of the lantern and the lamps (2 steps, camera rays only). It casts 1.74% more rays than 0.31
  at 160×120, all of them the smoke's shadow rays toward the lights.
- **A Tranquility Base showcase** (`showcase_tranquility.ray`, written by
  `tools/make_eagle_scenes.py`, 1280×720): the Eagle prefab on the LROC terrain and baked
  surroundings under the sun of AS11-40-5927, seen from 21 m south-southwest; the flag of 1969
  (drawn by the script into `textures/flag_1969.png`: 50 stars, 13 stripes) on its crossbar, an
  astronaut a step from it, the seismometer with its two solar panels, the laser reflector's tilted
  array and rocks; the adaptive sampler, denoising and Ektachrome MS. Every asset it uses is public
  domain (NASA, LROC) or the project's own. Rendered at 3840×2160 for the README's showcase.
- `format_test` checks haze in a box (closed form, `DistanceForDepth`, dimmed sunlight), a marched
  density against the constant, noise smoke, two volumes in front of each other, saving them, and
  refusals (a textured density or a volume without bounds, flat bounds).

### Changed

- **Roadmap:** 0.32 done, and 0.35.1 added: progressive refinement, the render traced coarse to
  fine (every 16th pixel drawn as a block, then every 8th, 4th, 2nd and every pixel), for the
  Unreal Engine renderer; the default only for a render shown in a visible window, while headless
  renders keep today's top-down tiles.

## [2026-alpha-0.31] - 2026-12-11

The editor's "Not yet" list, two items shorter. In `ray-editor`'s view, dragging the selected
object now moves it: over the floor, level with where it was grabbed so it stays under the mouse,
or straight up and down with Ctrl, as one change for undo. And the *Add Object* menu adds a csg, a
mesh and text (in a TrueType font you pick) instead of leaving them to be typed as JSON. Nothing in
the renderer changes: every reference render and the torture test are byte for byte as in 0.30, so
there is no torture render.

### Added

- **Dragging objects in the editor's view.** A left press on the selected object grabs it
  (`RayEditor::PickObject` now also says where its ray met the object); while the mouse moves, the
  view draws it where the drag has taken it, and letting go moves it in the scene
  (`CEditorDocument::Move`). The drag follows the ray through the mouse into a level plane through
  the grabbed point, or with Ctrl an upright one facing the view, moving only in y
  (`RayEditor::DragPoint`, which also refuses rays nearly along the plane or far beyond the scene,
  so the object can't be flung to the horizon); Ctrl can be pressed or let go mid-drag. The status
  bar shows the distance.
- **`CEditorDocument::Move`**: moves an object or light by a distance, as one undoable change,
  through whatever places it in its JSON: a `center` (spheres, boxes and every shape in a frame of
  its own, blobs, patches and fractals among them), a `position` (planes, instances, includes,
  text, extrusions, cloth, lens diagrams), a cylinder's or cone's `base` and `top`, a triangle's
  `corners`, a sweep's or neon tube's `path`, a mesh's `vertices` or a model mesh's `translation`,
  and each part of a csg, `moving` or `animated` object (and its `pivot`). A light moves by its
  `position`; a directional light, which has none, is refused, as is a type it doesn't know.
- **Add Object > Csg, Mesh and Text...** in the editor: a csg (a box with a hollow scooped out of
  its top), a mesh (an octahedron with its vertices and faces in the JSON to change) and text,
  which asks for a TrueType font file and the words (`CEditorDocument::NewTextJson`).
- `editor_test` checks picking a point, the drag planes (and a ray over the horizon), moving every
  kind of object the editor adds by its bounds, text, a model mesh, lights, a refused sun, and
  undo.

### Changed

- **Roadmap:** 0.31 done.

## [2026-alpha-0.30] - 2026-12-10

Animation, and each engine's speed in the master. A scene's settings can now give a run of frames
(`animation`), the camera can move by keyframes (`keys`) and an `animated` object moves and turns
other objects by keyframes of its own, each along a smooth curve through its keys, easing to a stop
where a key asks, with a shutter that blurs what moves within a frame. `raythrower --frames 0-47`
renders the frames into numbered files; the scene is read and sent to engines once, then only each
frame's number, and every engine moves its own copy, so a frame comes out byte for byte as it does
rendered on its own. Meshes can move now, as instances. And the master keeps what each engine did
(tiles, rays, busy seconds) and prints it as a table at the end, every few seconds with `--status`,
and in `--stats-json`. Scenes without an animation render byte for byte as before; of the reference
renders only the torture test's changes (its soap bubble now rises and turns while the shutter is
open), and an animation test is added.
The full-size torture test took 15,551 CPU-seconds (16 minutes 51 seconds on 16 tasks) and cast
1.82 billion rays, against 14,986 CPU-seconds and 1.82 billion rays for 0.29 (the 0.29.x releases
left it unchanged).

![The full-size torture test at 0.29.13 and 0.30](docs/images/changelog/torture-animated-full.png)

A part of the full-size image at full size. Look at the soap bubble behind the mirror sphere, left of the
teapot: it is an `animated` object rising and turning between frames 11 and 13, and the scene shows
frame 12 with a half-frame shutter, so it is smeared upward into a faint streak.

![The torture test's reference render at 0.29.13 and 0.30](docs/images/changelog/torture-animated.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same bubble,
smeared upward, over the purple metaballs.

![Frames of the animation test](docs/images/changelog/animation-test.png)

Frames of the new animation test: the camera swings round on its keys while a red ball bounces
(easing at the top of each bounce), a blue box turns a whole turn at a steady rate and a gold
pyramid, an instance of a mesh in the scene's `prototypes`, circles and spins; each streaks with a
half-frame shutter. The same 24 frames at 1280×720, 16 rays a pixel
(`make_animation_scene.py --size 1280x720 --grid 4`), took 91 seconds on 16 cores with
`raythrower --frames 0-23` and were joined by ffmpeg: [the film](docs/gallery/images/a0.30-animation.mp4)
(H.264) and [a lossless copy](docs/gallery/images/a0.30-animation.mkv) in full 24-bit RGB (FFV1).

### Added

- **Animation** (`settings.animation`): `start`, `end`, `step`, `fps`, the `frame` the scene shows
  and the `shutter`, the share of a frame the shutter is open (0.5 is a film camera's 180°). With a
  shutter, whatever moves between the frame and the frame plus the shutter streaks, as motion blur
  does.
- **Camera keyframes** (the camera's `keys` and `interpolation`): each key gives a frame and any of
  `position`, `lookAt`, `up` and `verticalAngle`, and `"ease": true` to slow to a stop there. Each
  setting follows a Catmull-Rom curve through the keys that give it (`"linear"` and `"step"` too),
  held still before the first key and after the last. A keyed camera can't also have a `move`; with
  a shutter its keys move it while the shutter is open.
- **The `animated` object** (`CAnimated`): its objects are turned (about `pivot`) and moved by
  keyframes of `move` and `turn`, with `ease` and `interpolation` as the camera's. With a shutter
  they are placed `steps` times (16 by default) across it, as a `moving` object's are; without
  one they stand at the frame. `CMoving` now builds its copies through `StepsToBuild` and
  `PlacementAt`, which `CAnimated` overrides.
- **`raythrower --frame n` and `--frames a-b`**, with `--skip-done` to pick up a long run: each
  frame into its own files, a run of `#` in a name replaced by the frame (`anim_####.png`), else
  `_0001` before the extension; the checkpoint is per frame too. From the second frame on, the
  master sends threads and engines only the frame (**wire version 12**, `MESSAGE_FRAME`); each
  engine's tasks finish their last tile, the last to stop moves the shared scene to the frame
  (`CFrameGate`, `CScene::SetFrame`), and they go on. A stepped frame is byte for byte the same as
  the frame rendered alone, by threads or engines; `render_animation` checks it.
- **Each engine's speed in the master** (`CTaskMaster::GetEngineStats`): tiles, pixels and rays
  each engine traced, the seconds its tasks were busy and the seconds it was in the trace, as tiles
  and rays a second and how busy it was. `raythrower` prints the table at the end of a render,
  `--status <seconds>` prints progress and each engine's speed as it goes, and `--stats-json`
  writes the list as its `engines`. The threads count as one engine, `threads`; a networked engine
  is named by its machine (its hello now carries the machine's name) and address:

  ```
  Engines:
    engine                           tasks    tiles    tiles/s         rays/s  rays/s per task   busy
    pico-dev (127.0.0.1)                 2      228     105.41         165235            82618  76.8%
    pico-dev (127.0.0.1)                 2      200      90.01         160105            80052  76.7%
  ```
- **`scenes/animation_test.ray`**, written by
  [`tools/make_animation_scene.py`](tools/make_animation_scene.py) (`--size` and `--grid` make a
  bigger copy), with `render_animation` (frames 4 to 6 by threads, then by two spawned engines,
  then each frame alone, all compared byte for byte, and frame 6 against its reference) and
  `roundtrip_animation_test`, and unit tests of tracks, keyed cameras and objects, saving, the
  shutter, errors, the frame and hello messages, and stepped against fresh renders.

### Changed

- **The release gallery shows films**: a shot with `"video": true` plays in place, looping, with
  its `poster` before it starts; a shot's `link` may be relative to the gallery folder. The
  Markdown pages show the poster, linked to the film.
- **Meshes move.** A mesh (and `text`, `extrusion`, `sweep`, `cloth` and instances) inside a
  `moving` or `animated` object moves as instances of itself, each copy sharing its faces and tree.
- **The torture test**'s soap bubble is wrapped in an `animated` object (rising 2.4 units and
  turning 90 degrees from frame 11 to 13), and the scene shows frame 12 with a half-frame shutter,
  so it streaks; the camera has two keys that hold it still. Its reference render, README preview
  and full-size image are regenerated. Its 160×120 render casts 0.02% fewer rays than 0.29's.

## [2026-alpha-0.29.13] - 2026-12-10

The release gallery split into a page for each version. `docs/gallery/index.html` held all 60
releases and their 205 pictures in one page, about 98 KB before any picture, which was long to
scroll, slow to open and slow to update with each release. Now each minor version has its own page,
`docs/gallery/versions/<version>.html` (0.2 to 0.29), and the main page, now 17 KB, keeps the
torture test comparison, a menu of versions and the coming releases. The menu loads the version it
picks into the main page, opening on the newest. No rendering changes.

![The gallery's version menu](docs/images/engine/gallery_versions.png)

### Changed

- **A page for each version.** A version page holds its releases as JSON (a `releases-data`
  script) and shows them on its own; the main page fetches the page its menu picks and draws the
  same releases in place (`index.html#0.21` opens on 0.21). Where a page can't be fetched (opened
  from disk, or in a sandbox), the main page shows the version's page in a frame instead. The styles
  and drawing code moved into `docs/gallery/gallery.css` and `gallery.js`, which every page shares.
- **A release touches one page.** A release adds itself to its version's page and updates its
  version's line in the main page's `VERSIONS`; a new minor version adds a page. `CLAUDE.md` says
  how.
- **`tools/make_gallery_md.py`** writes `docs/gallery/README.md` (the torture test, a table of
  versions and the coming releases) and a Markdown page for each version,
  `docs/gallery/versions/<version>.md`, from the version pages; it now takes the gallery folder.
- **`tools/publish_gallery_web.sh`** copies the version pages, `gallery.css` and `gallery.js` to
  https://naujok.com/jeff/ray/ too. The claude.ai gallery is split the same way.

## [2026-alpha-0.29.12] - 2026-12-10

A parallel scene build. Reading and building a big scene ran on one thread while every other core
waited: the Maroon Bells took 45 seconds before raythrower's threads traced their first pixel, and
80 seconds before a spawned 16-thread engine did. Now the scene's meshes are read and built at once
on every core, a big mesh's tree is built a subtree to a core, the threads' shared copy of the scene
is made straight from the scene instead of through its JSON text, and IASLib writes numbers and
codes SJSON faster. The Maroon Bells now takes 22.8 seconds to its first pixel with threads and
55.6 with an engine. Images are byte for byte what they were: no scene or reference render
changes. As for every 0.29.x release there is no torture render.

![Where the Maroon Bells' load time went, before and after](docs/images/engine/scene_build.png)

### Changed

- **Meshes are read at once.** `CScene` reads every `mesh` among the objects and prototypes first,
  each on its own core through `RayParallel::For` (new, `core/src/Parallel.cpp`, on IASLib
  threads), then the rest in order. The objects come out in the file's order, and an error names
  the first bad object in the file's order, as reading in order did. A scene with one mesh, or
  none, reads as it did. `RayJson::CReadContext` carries what a reader needs to know (where in the
  file it is, the scene's folder and archive) onto the worker threads; reading the archive is
  locked, decoding is not.
- **A big mesh's tree is built on every core.** A mesh of 65,536 faces or more builds the top of
  its tree on one thread, down to subtrees of a few thousand faces each, builds those at once, and
  lays them out in the same order one thread would; `format_test` checks the tree is identical
  (`CMesh::TreeIsAsOneThreadBuildsIt`). Two copies of one mesh read at once wait for the first to
  build it and share it, as before.
- **The threads' copy of the scene is made from its JSON tree.** `raythrower`'s threads share a
  copy of the scene, which was made by writing the scene as JSON text and reading that back; now
  the copy is read from the JSON tree directly, which is the same scene without writing and parsing
  some hundreds of megabytes of text.
- **IASLib** is pinned to the commit with faster number text (a double is written with the fewest
  digits from 15 up, not from 1) and faster SJSON stream coding (cached values compared and kept
  without copying them), byte for byte the same output. Encoding the Maroon Bells as SJSON went
  from 19.6 to 14.0 seconds and decoding from 11.8 to 9.8.
- Speed, on pico-dev (Release, means of three interleaved runs, the same images): the Maroon Bells
  at 4x3 pixels with 16 threads, 45.1 seconds before and 22.8 after; with one spawned 16-thread
  engine, 80.6 and 55.6. Peak memory with threads rises from 3.9 GB to 4.4 GB, since the meshes
  are built at the same time. See `docs/performance.md`.

## [2026-alpha-0.29.11.2] - 2026-12-09

The ray's hit records in a singly linked stack whose records come from a fixed-size block heap.
0.29.11.1 gave every ray a fixed table of 8 records, about 540 bytes, even though most rays carry
none and a nesting ray carries one to three. Now a ray holds one pointer, the top of its stack
(NULL for most rays); each record points at the one before it, and each is a block of the
thread's own IASLib `CMemoryFixedHeap`, so pushing a record takes a block off a free list and
freeing it puts it back, inline and with no lock. A ray drops from about 790 bytes to 208. Images
are byte for byte what they were: no scene or reference render changes. As for every 0.29.x
release there is no torture render.

![The ray's hit stack and the thread's block heap](docs/images/engine/hit_list.png)

### Changed

- **Hit records in a linked stack.** `CRay` keeps one pointer, `m_pHits`, to its newest record;
  `SRayHit::pNext` is the record before it. Records are blocks of this thread's
  `CMemoryFixedHeap`, made for one thread (no lock, taken and given back inline with
  `AllocateBlock` and `ReleaseBlock`). There is no limit of 8 any more and no oldest record to
  drop.
- **Handing records over relinks them.** `CRay::TakeHits` puts the winning try's stack on top of
  the ray's by pointing its oldest record at the ray's newest, instead of copying records; the
  scene's closest-hit search and lens cutaways hand theirs over that way, and a csg's probe and a
  lens cutaway's try are made once per search rather than once per part. `CRay::SetFrom` copies a
  ray without its records; `CRay::Hits` gives the top of the stack.
- `RAY_PLAIN_COPY` and `CRay::MAX_HITS` are gone.
- **IASLib** is pinned to the commit with the one-thread `CMemoryFixedHeap`, its inline block
  calls, and per-thread blocks of object IDs (also `TList` node managers and `TList::Splice`, which
  a first version of this release used). Object IDs used to come from one shared atomic counter:
  with an IASLib list on every ray, 16 threads making rays fought over it, and csg and lens scenes
  were 2.7 and 3.7 times slower until each thread took IDs a block at a time.
- Speed, on pico-dev with 16 threads (CPU-seconds, 0.29.11.1 against 0.29.11.2, the same images):
  chess 103.0 and 104.1, as11 44.6 and 44.6, benchy 7.9 and 7.7, csg_test 11.9 and 12.4, the lens
  cutaway 57.7 and 60.0, patches 1.30 and 1.34, lathes 4.96 and 4.92. Csg and the lens cutaway,
  which test every part on a ray of their own, pay about 4% for taking blocks where the table wrote
  in place; the rest are within the run-to-run spread. See `docs/performance.md`.

## [2026-alpha-0.29.11.1] - 2026-12-08

What an object found kept on the ray itself. Between hitting and shading, objects remembered what
they hit (a mesh's face, a csg's part and whether it is turned inside out, a moving object's copy,
a lens cutaway's part, a Bezier surface's patch and its u and v) once for each thread, in a
`TPerThread`; now each ray carries a small table of hit records, and nothing a ray does writes to
the scene. Images are byte for byte what they were: no scene or reference render changes. As for
every 0.29.x release there is no torture render.

![The hit records a ray carries](docs/images/engine/hit_records.png)

### Changed

- **Hit records on the ray.** A ray holds up to 8 records (`SRayHit`: the object, the part hit,
  the part being shaded, a face or patch, whether the normal is flipped, and five numbers), in a
  fixed array, so recording allocates nothing. An object records only when its `Intersect` reports
  a nearer hit, so objects inside others record first and the nearest hit's records are always the
  newest; `Shade` reads its own with `CRay::HitOf`. The scene's closest-hit search, csgs and lens
  cutaways test their parts on rays of their own and carry the winner's records over
  (`CRay::TakeHits`). Point queries with no ray (`SurfaceNormal`, `SurfaceCoords`, `TextureSpace`,
  `MeshFaceOf`, `SameSurface`, a Bezier surface's `Locate`) read the ray being shaded,
  `CRay::Shading`, which `CShadingRay` sets around every `Shade`.
- `CObjects::HitPart` takes the ray and gives the mesh face hit (`HitPart( oRay, bFlip, nFace )`);
  a mesh face's stand-in is made when it is needed, by the new `CObjects::MakePart`, instead of
  kept for each thread. `CObjects::AimWeight` takes the shadow ray first.
- A shadow ray says it will take any hit (`CRay::SetAnyHit`), which lathes and Bezier surfaces read
  through a new `CLocalShape::LocalHit` overload that is given the ray.
- Speed is as 0.29.11's, within the run-to-run spread, on the benchmark scenes (pico-dev, 16
  threads); patches render about 30% faster, and the lens cutaway about 2% slower (see
  `docs/performance.md`).

### Removed

- `TPerThread` (`core/include/PerThread.h`), and the lathe's memo of the last nearest-point search.

## [2026-alpha-0.29.11] - 2026-12-08

A multithreaded `rayengine`, and one copy of the scene for every task. An engine now traces on one
thread for each CPU (`-N` to choose), its threads asking for tiles over the one connection and all
tracing one copy of the scene, so one engine a machine uses every core even for a scene of
gigabytes; `raythrower`'s own threads share their scene the same way. Images are byte for byte
what they were: no scene or reference render changes. As for every 0.29.x release there is no
full-size torture render; the sample is the Maroon Bells, rendered across two machines.

![The Maroon Bells' peak memory, a copy per task against one shared copy](docs/images/engine/maroon_memory.png)

The Maroon Bells (some 250,000 tree instances) used about 1.9 GB more for each task in 0.29.10,
since each read its own copy; now the tasks share one. Measured with `/usr/bin/time -v` on
pico-dev at 90x60 (4 threads: 9.5 GB in 0.29.10, 3.9 GB now; 16 threads: 4.0 GB now) and for one
32-thread engine on Eratosthenes (4.8 GB); the 0.29.10 figures for 16 and 32 tasks are worked out
from the measured cost of a copy, since 32 engines of the scene would not fit in Eratosthenes'
125 GB.

![The Maroon Bells, traced by two machines at once](docs/images/maroon/maroon_bells.jpg)

The full 1800x1200 Maroon Bells (16 rays a pixel, 739 million rays) traced by a master on pico-dev
with one 32-thread engine on Eratosthenes and one 16-thread engine on pico-dev that joined part way:
361 seconds of tracing, Eratosthenes 7,233 CPU-seconds and pico-dev 657. The JPEG is bit for bit
the one 0.29.9.1 made with threads on one machine. The 320x240 torture scene, traced by
Eratosthenes alone (32 threads) and by Eratosthenes with an 8-thread engine on pico-dev (40 tasks),
matched threads byte for byte too.

### Added

- **`rayengine -N<threads>`:** an engine runs that many tracing tasks (default: one for each CPU)
  over its one connection. Its thread reads what the master sends, reads the scene once and hands
  each task its tiles; the tasks share the scene. The master counts each of an engine's threads as
  a task, so `-N` on the master counts tasks, a tile's time limit (`--tile-limit`) applies to each,
  and an engine that drops out gives back every task's tiles.
- **`raythrower --engine-threads <count>`:** with `--spawn`, start engines of that many threads
  each (enough for `-N` tasks, the last taking the rest); 1 by default, as before.
- **Tracing at a lower priority:** `raythrower` and `rayengine` lower their priority before they
  start a thread (`--nice <0-19>`, as Unix's nice; 10 by default, 0 for normal), so every tracing
  thread yields to the machine's other work, a person's included, instead of taking every core.
  On Windows 1 to 14 is "below normal" and 15 to 19 "idle". Engines that `--spawn` starts run at
  the master's value. Before, a trace ran at normal priority.
- Roadmap: 2026-alpha-0.29.11.1, the hit kept in a small stack on the ray, and 2026-alpha-0.29.12, a
  parallel scene build.
- `TPerThread` (`core/include/PerThread.h`): a value an object keeps for each thread that uses it.
- New `tsan` and `tsan-fast` presets (ThreadSanitizer, optimized). On recent kernels run them under
  `setarch -R`.
- New tests: `network_threaded_*` (thirteen scenes, among them csg, models, lathe, patches, nurbs,
  text, motion, instances, the lens cutaway, glow, haze, cloth and the adaptive sampler, traced by
  engines of three, three and one threads and compared with threads byte for byte), and
  `format_test` checks of the hello's task count and of a task's messages.

### Changed

- **One copy of the scene for every task.** `raythrower`'s threads trace one copy of the scene,
  read once a trace and prepared before any task starts (`CScene::PrepareToTrace`), instead of each
  thread reading its own; an engine's threads do the same. Tracing now only reads the scene: what
  objects kept between `Intersect` and `Shade` (a mesh's hit face and the stand-ins a csg asks for,
  a csg's hit part and the materials it shades with, a moving object's hit copy, a lens cutaway's
  hit part, a lathe's and a Bezier surface's last hits and shadow-ray flag) is each thread's own; a
  sweep's aiming scratch is per thread; ray counts are counted per thread (`CScene::ArmRayCounts`,
  `CScene::CountRay`); the camera's aim-only flag is per thread; each task samples with its own copy
  of the camera's sampler; the last object to block a shadow ray is remembered per thread; and a
  glowing mesh's face areas, a csg's bounds and the scene's tree are built before tracing.
- **Wire protocol version 11:** the hello says how many tasks the engine runs, and every request,
  tile and pixels message starts with the task it is for. Engines and masters of 0.29.10 and
  before don't work with these.
- The `ray_counts_*` tests name their files after their scene: they share one directory and run
  at once, so they could read each other's counts.
- The workers' threads pass "don't delete" to IASLib's `CThread` constructor rather than setting it
  after the thread has started, which raced.


## [2026-alpha-0.29.10] - 2026-12-08

Polaroid instant pictures: the instant films and cameras of the 1960s and 70s, so their pictures
can be recreated, faults and all. Five film stocks print in their white frames with the marks of
the reagent that developed them, and fade and stain with age; four camera bodies carry
reconstructions of their lenses. No existing scene or reference render changes. As for every
0.29.x release, there is no full-size torture render: the release renders a sample scene through
each new camera, and the new lenses in cross-section.

![A birthday table through four Polaroid cameras](docs/images/historic/polaroids.jpg)

A birthday table on a summer lawn through each camera on its own film, as the prints came out of
the camera: the Swinger on Type 20, the Colorpack on Polacolor, the Big Shot a metre from the cake
for its fixed focus, and the SX-70 on its integral film (960 pixels wide at 36 rays a pixel, at a load of 40 to 60: the Swinger 366 CPU-seconds, the Colorpack 391, the Big Shot 595, the SX-70 655).

![The same prints aged](docs/images/historic/polaroids-aged.jpg)

Age and processing: the SX-70 print forty years on (its cyan faded, the white gone yellow),
Polacolor fifty years on (its magenta and yellow faded, going green), a Polacolor print with
`processing: 0` (no development marks) and the black and white pack films Type 107 and Type 87.

![The Polaroid lenses in cross-section](docs/images/historic/cutaways-polaroid.jpg)

The four lenses in cross-section with their film planes, the print's width: the Swinger's and the
Big Shot's single acrylic meniscus behind its stop, the Colorpack's glass triplet, and the SX-70's
four-element Tessar type (its folding mirrors are not drawn).

### Added

- **Instant film stocks** in the `film` color model: `polacolor` (Polacolor Type 108, 1963, ISO
  75, muted and leaning to cyan), `type-107` (1959, ISO 3000 black and white pack), `type-87`
  (1971, ISO 3000 square pack), `type-20` (1965, the Swinger's roll film) and `sx-70` (1972, ISO
  150 integral film). Their curves are steep over a short range (about two stops of latitude each
  way) with soft blacks and a warm white, and the dyes' diffusion softens the picture. The image
  covers the whole print: when it is finished the frame is drawn round the picture (its edge
  ragged where the reagent stopped on peel-apart prints), development wanders over the picture,
  the rollers leave faint streaks along the spread, and the thinning reagent leaves blotches
  along the edge opposite its pod. New film fields `age` (years: each dye fades at its own rate
  and the white yellows), `frame` and `processing` (a scale on the marks; 0 is a perfect print),
  only for instant stocks. Print sizes and speeds are Polaroid's (Type 20's speed is approximate);
  the cast, marks and fading are representative values, not measurements.
- **Polaroid camera bodies:** `polaroid-swinger` (1965), `polaroid-colorpack` (1969),
  `polaroid-big-shot` (1971, fixed focus at about 1 m, flash at 1/50 s) and `polaroid-sx-70`
  (1972), each with its film, exposure and the print's width as its format.
- **Polaroid lenses** in `tools/historic_lenses.py`, all reconstructions since no prescription is
  published: `swinger-100mm` (f/12, a single acrylic meniscus), `colorpack-114mm` (f/8.8, a glass
  triplet, as the Automatic 100's three-element lens), `big-shot-220mm` (f/29, a single acrylic
  meniscus) and `sx-70-116mm` (f/8, four glass elements, a Tessar type, as Polaroid's "4-element
  116 mm f/8 fixed glass" focused by its front element). Their cutaways are in
  `scenes/cutaways/`.
- `tools/make_polaroid_scenes.py` writes the new test `scenes/polaroid_test.ray` (the birthday
  table through the SX-70, the print forty years old) and, with `--gallery`, the table through
  each camera. New tests `render_polaroid`, `roundtrip_polaroid_test` and `network_polaroid`
  (reference render added), and `format_test` checks of the instant fields, fading and the
  reagent's noise.

## [2026-alpha-0.29.9.1] - 2026-12-08

The Maroon Bells pictures centered on the peaks in golden sunrise light with one bounce of light,
with forests of trees that differ in height and width out to 4.5 km, instances scaled per axis, and
a brag gallery on Naujok.com (Jeffrey). No
existing scene or reference render changes: a uniform scale places a copy bit for bit as before.

### Added

- `tools/make_sky_hdr.py --tint R G B` multiplies the sky's colors, to warm (or cool) it past the
  model, and `--sky-elevation E` draws the sky as for a sun E° up, keeping the sun's disc where
  `--sun` puts it and the true sky's brightness, so a sky can be as deep as a lower sun's.
- An `instance`'s `scale` can be `[x, y, z]`, along the mesh's own axes before its rotation, as
  well as one number; normals go by the inverse transpose (divided by the scale and made unit
  length again). `format_test` checks a stretched copy against a mesh built where it is, its
  normals, and that it saves and reads back.

### Changed

- `tools/make_maroon_bells.py` aims the camera at azimuth 235°, between Maroon Peak (233°) and
  North Maroon Peak (238°), instead of 224° (the reference photograph's framing, which left the
  Bells right of center). The pinhole, Fielder and Adams pictures in `docs/images/maroon/` are
  rendered again with bounce light: the pinhole in 18,641 CPU-seconds, the Fielder picture in
  41,705 and the Adams picture in 14,629 (on a 32-core machine). The brag gallery shows the
  Fielder and Adams pictures full size (`fielder.jpg`, `adams.jpg`).
- `tools/make_maroon_bells.py` varies its trees more: each species' height range times a further
  ±25%, one tree in seven a young one (35–65% of full height), and each 20% wider or slimmer
  either way through the per-axis scale, and tilted up to 3° either way, as no tree grows quite
  plumb. It also plants forest beyond 1.45 km, out to 4.5 km
  within 40° of the view, from the 4 m far imagery (about 47,000 more trees; some 125,000 plants
  in all).
- The Maroon Bells scenes gather one bounce of light (`indirect`, the hemisphere method, 8 rays out
  to 6 km): the sunlit slopes, snow and meadow light the shade, about a tenth brighter there and
  warmed by the gold aspens, for about twice the render time.
- The Maroon Bells' light is a golden sunrise instead of mid-morning: the sun 13° up at azimuth
  92°, just over the east ridge where it dips (it was 33° up at azimuth 130°), so the valley is
  still lit, with its light colored gold and rose (`[1, 0.56, 0.30]`; the sun's own color at 13° is
  about `[1, 0.82, 0.53]`), the sky's light warmed by `make_sky_hdr.py`'s new `--tint R G B`
  (`1 0.86 0.72`) and drawn as for a sun 4.5° up, and the haze's light dimmer and mauve
  (`[0.42, 0.44, 0.56]`, was `[0.55, 0.65, 0.82]`), so the lit peaks stand out against a deeper
  dawn sky with pink clouds. All of it is a photographer's golden hour more than the physics
  (Jeffrey): a summer sun in October, since the sun stands there in early September.
- The view cameras stand higher, for more of the Bells' reflection in the lake (Jeffrey): Adams's at
  3.5 m, as from the platform on his car's roof, and Fielder's tripod at 2.25 m, instead of 1.7 m.
- The Fielder picture is exposed a little longer, 1/15 s instead of 1/20 s, for a slightly brighter
  slide (Jeffrey).
- `tools/publish_gallery_web.sh` also publishes the brag gallery, `docs/gallery/brag.html` (Ray's
  showpiece renders full width: the Maroon Bells and the 0.28.1 model showcases at 3840×2160), at
  https://naujok.com/jeff/ray/brag/; the release gallery links to it.

## [2026-alpha-0.29.9] - 2026-12-08

The Maroon Bells from Maroon Lake, built from real data: the classic view of Colorado's most
photographed peaks, in John Fielder's large-format manner (Fielder himself passed it over for
harder-to-reach places). New tools read the public elevation models and aerial imagery, grow the
trees, and make the sky; the view is also made through two photographers' cameras, a 4×5 landscape
kit like Fielder's on a new Fujichrome Velvia 50 and Ansel Adams's 8×10 with his Cooke Series XV on
Kodak Super-XX, with a new Plasmat 150 mm. No existing scene or reference render changes. As for
every 0.29.x release, there is no full-size torture render.

![The Maroon Bells](docs/images/maroon/maroon_bells.jpg)

An early-October morning, the sun just clear of the east ridge: the snow-dusted Bells and the
valley floor in sunlight, the aspens turned bright yellow, and the range mirrored in the lake
(1800×1200, 16 rays a pixel; about 3,620 CPU-seconds, 273 s on 16 threads). About 77,000 plants
are instances of 20 meshes.

![Fielder's and Adams's cameras](docs/images/maroon/cameras.jpg)

The same view through real cameras, each 1500×1200 at 16 rays a pixel. Left, a 4×5 landscape kit
like John Fielder's (he worked with a Linhof Technika; which lenses is not recorded): the new
`plasmat-150mm` at f/32 on `velvia-50`, 1/20 s (about 8,830 CPU-seconds). Right, Ansel Adams's 8×10 with his
Cooke Series XV 312 mm at f/64 and the Wratten 15 (G) of *Moonrise, Hernandez*, on Kodak Super-XX at
ASA 64, 0.15 s, printed selenium-toned (about 9,140 CPU-seconds). At f/64 everything from the nearest grass in
the frame, about 7 m off, to the peaks is sharp.

![The species](docs/images/maroon/trees.jpg)

`tools/make_tree.py`'s species, each a single seed: oak, birch, aspen, weeping willow, pine,
Engelmann spruce, Colorado blue spruce and a shrub.

### Added

- `tools/cog.py`: windowed reading of tiled, compressed GeoTIFFs (cloud-optimized GeoTIFFs such
  as USGS 3DEP elevation models and NAIP imagery): LZW and Deflate, horizontal (including on
  floats) and floating-point prediction, geographic and UTM placement. Only the tiles a window
  needs are read.
- `tools/earth_terrain.py`: a landscape mesh from several elevation models, finest first (1 m
  lidar near, 1/3 arc-second far), cut to a sector, curving away with the Earth (with refraction),
  in glTF's own axes so it lands unmirrored in Ray.
- `tools/earth_ortho.py`: its texture from aerial imagery, with the photograph's shadows lifted
  (found from color, then matched to the sunlit colors within elevation bands), and the
  near-infrared band that says where the leaves are.
- `tools/make_tree.py`: trees grown by recursive branching (an L-system tree) for instances:
  tropism, the da Vinci rule for branch thickness, and species that differ only in their numbers:
  oak, birch, willow, pine, Engelmann spruce, an aspen with a straight central leader, a bare lower
  trunk and leaves only at its tips, a Colorado blue spruce of strict yearly whorls with
  bottle-brush needles and silvery-blue new growth, shrubs and grass tufts.
- `tools/make_sky_hdr.py`: a physically based HDR sky for an `environment`: Preetham, Shirley and
  Smits's daylight model for any sun and turbidity, thinner air at altitude, the sun's color from
  its path through the air, the glow of a low sun and the Belt of Venus, and fair-weather cumulus.
- `tools/make_maroon_bells.py`: builds the Maroon Bells scene from USGS 3DEP and NAIP data (about
  1.5 GB, kept in `models/maroon/` and never committed; `tools/README.md` lists the downloads):
  the terrain, its textures, the forests planted where the imagery shows them (five variants of
  each species, each instance turned at random), grass and shrubs on the meadow, the sky and the
  scene.
- The `plasmat-150mm` lens: a reconstruction of Rudolph's Plasmat (the type of the Schneider
  Symmar-S, Rodenstock Sironar-N and Nikkor-W), 150 mm f/5.6, 6 elements in 4 groups, covering a
  4×5 sheet (about 18 µm RMS spot): the normal lens of a 4×5 landscape kit, written by
  `tools/historic_lenses.py`.
- The `velvia-50` film stock: Fujichrome Velvia 50 (1990), ISO 50 color reversal, steeper and more
  saturated than Kodachrome, with poor reciprocity past a second.
- `tools/make_maroon_bells.py --camera`: the scene through Fielder's and Adams's cameras as well as
  the pinhole (`maroon_bells_fielder.ray`, `maroon_bells_adams.ray`).
- The `earth_tools` test checks the GeoTIFF reader (LZW, the predictors, UTM and geographic
  placement), every tree species and the sky on synthetic data; it is skipped without numpy.

### Changed

- The roadmap gains a 0.33.1, the classic test models (the Stanford bunny, dragon, Happy Buddha,
  armadillo and Lucy, the Utah teapot, Suzanne, the cow, the Nefertiti bust and the Revit house)
  shaded like the objects that were scanned, the Cornell box tests with the caustic test, and the
  Naujok box (a Cornell box whose blue fourth wall, behind the camera, shows only in indirect light
  and reflections), a 0.33.2, scenes from Morgan McGuire's Computer Graphics Archive rendered at 2K
  for the gallery (the renders only, never the scenes, each shown with its license and credit), and
  a 0.34.1, an XPBD cloth solver with dihedral bending
  ([issue #34](https://github.com/jnaujok/Ray/issues/34)), meant to let cloth bunch into folds.
- `tools/geotiff_terrain.py`'s `write_glb` can write glTF's right-handed axes (`gltf_axes`).
  Without it, as the Apollo scenes still use it, Ray's glTF reader negates z and the mesh comes
  out mirrored north to south; the lunar terrains are left as they are for now.

## [2026-alpha-0.29.8] - 2026-12-08

Cloth. A `cloth` object is a sheet of masses joined by springs that is worked out as the scene
loads: it falls under gravity, blows in a gusting wind, hangs from pins, drapes over the scene's
other objects and folds onto itself, and its last shape becomes a smooth, double-sided mesh that
any material dresses. No existing scene or reference render changes. As for every 0.29.x release,
there is no full-size torture render.

![Cloth](docs/images/cloth/cloth.jpg)

A checked tablecloth dropped over a round table, gold silk settled over a ball and a flag flying in
a gusting wind, each 72 masses across (1280×960 shrunk to 960×720, 25 rays a pixel; about 470
CPU-seconds to render and 26 to work out the three cloths, which runs on one thread as the scene
loads).

![The flag over three seconds](docs/images/cloth/flag.jpg)

The flag worked out for 0.25 to 3 seconds: the gusts, eddies half a meter across carried along by
a 6 m/s wind, ripple it and lift its fly end.

![Dark blue satin over a ball](docs/images/cloth/satin.jpg)

Dark blue satin dropped tilted through turbulent air over a ball, 100 masses across (`compress` 0.4, so it slides into long folds), matched to a
photograph of satin: a `layered` material, a navy `pbr` base (metallic 0.75, roughness 0.28) under
a blue sheen, lit by a large soft light and a cool fill (900×1200, 36 rays a pixel, about 2,270
CPU-seconds).

### Added

- **The `cloth` object** (`core/src/Cloth.cpp`): a grid of masses (`grid`) spread flat over `size`
  in its own x–z plane, turned by `rotation` and moved to `position`, joined by structural, shear
  and bend springs (`stretch`, `shear` and `bend`, each the share of its stretch a spring takes back
  every 1/300 s, so the look doesn't depend on the step) with a `strainLimit` on the threads. Squeezed structural and shear springs pull with only
  `compress` (default 0.1) of their stiffness, as cloth gives way to a squeeze, so a hanging edge
  buckles into vertical folds rather than flaring out. Verlet
  steps of `step` for `time` seconds move it by `gravity`, by drag against the `wind` on each
  triangle (gusting by `gust` in gradient noise `gustScale` across that blows along with the wind)
  and by its springs, solved `iterations` times a step as distances, as position-based dynamics
  does. Masses in `pins` or along a `pinEdge` stay put. A mass whose move crosses another object
  stops `thickness` short of it and keeps its speed along it less `friction`; masses that come
  closer than 0.6 of the grid's spacing are pushed apart (`selfCollision`). Everything runs in a
  fixed order with no randomness, so one build bakes the same cloth every time. Builds from other
  compilers can drape it a little differently, since the simulation is chaotic, so `cloth_test.ray`
  carries its baked points and its reference render holds on every system. Surface
  coordinates run from 0 to 1 across and along the grid.
- **Baking.** A cloth is worked out once, when the scene loads, after the scene's other objects and
  in the scene's order, so it must be one of the scene's own objects (not in a csg, an include, a
  moving object or the prototypes). Its points go to tasks and engines inside the scene
  (`baked`), so they never work it out again and match threads exactly; `raythrower --bake` with
  `--save` or `--save-json` writes them into a saved scene too, and a scene that gives `baked`
  loads without the simulation. `ray-editor` shows a cloth as the mesh it baked.
- **`scenes/cloth_test.ray`** (written by the new `tools/make_cloth_scene.py`, which also writes
  the gallery's satin with `--satin`), the `render_cloth`,
  `roundtrip_cloth_test` and `network_cloth` tests, and `format_test` checks that a cloth never
  comes inside what it falls on, drapes, bakes the same twice, keeps its pins, holds its strain
  limit, sends its baked points to tasks exactly and refuses bad fields.

### Changed

- The roadmap gains a 0.29.9, a John Fielder photograph of Colorado (the Maroon Bells from Maroon
  Lake) recreated from USGS elevation data and NAIP aerial imagery, and a 0.29.10, Polaroid instant
  film and cameras of the 1960s and 70s. Proper colors and textures for the 1963 console's six
  panels, from Tony Farrell's research on the tardisbuilders forum, and the control room's revamp are planned for 0.35, and Ray-UE, an offline Movie Render
  Queue render pass for Unreal Engine 5 (issue #22), for 0.36.1 to 0.36.5.

## [2026-alpha-0.29.7] - 2026-12-07

A polarizer, historic showcases, the BBC's 1963 studio camera, and the end of the rings that
stopped-down lenses drew. The `polarizer` filter is worked out where light is polarized: in
reflections off water, glass, lacquer and the dielectric share of other materials (the Fresnel
equations' s and p), and in the clear sky, polarized by the air most strongly 90° from the sun.
Turned the right way it takes the glare off water and darkens the sky. Eleven showcase scenes use
the 0.29 cameras, lenses, filters and emulsions in the manner of famous pictures, two of them
sets on the floor of Lime Grove's Studio D, where the BBC made Doctor Who's first episode in 1963
(a junkyard with a police box, and a time machine's control room of roundels around Vargr's model
of the hexagonal console), through the new `pye-mk3` body (a 3-inch image orthicon on 405 lines) and its turret of
Taylor Hobson Cooke Ortals. Traced lenses stopped down to about f/11 and smaller no longer lay
faint concentric rings over smooth surfaces, so the reference renders of every traced-lens test
change a little. As for every 0.29.x release, there is no full-size torture render.

![The polarizer](docs/images/historic/polarizer.jpg)

A mountain lake from its bank under a high sun, through no filter and through a polarizer turned
across the picture and upright (480×320 each, 16 rays a pixel, about 26 CPU-seconds each).
Turned upright, the polarizer passes least of the sky ahead, 90° from the sun, and of the glare
off the water, polarized across it, so the sky darkens and the lake shows its own color; turned
across, it passes more of both than an unpolarized filter's 38% and the sky pales.

![Colorado on Kodachrome, without and with the polarizer](docs/images/historic/showcase-colorado.jpg)

The lake on a 4 × 5 view camera with the Protar at f/22, on Kodachrome 25: without the polarizer,
and with it turned upright (960×768 each, 25 rays a pixel, about 650 CPU-seconds each).

![Studio D, 1963: a junkyard](docs/images/historic/showcase-studio-d.jpg)

A junkyard built on a studio floor at night, a police box under its lamp among crates, a
cartwheel and drums, mist on the floor, lit hard from the grid: through the new `pye-mk3`, its
Cooke Ortal 50 mm at f/5.6 and its image orthicon on the BBC's 405 lines (960×720, 25 rays a
pixel, about 530 CPU-seconds).

![Studio D, 1963: a control room](docs/gallery/images/a0.29.7-control-room-vargr.jpg)

The time machine's control room as Peter Brachacki designed it in 1963, laid out from Tony
Farrell's measurements of the set ([TARDIS Builders, 2013](https://tardisbuilders.com/index.php?threads/the-original-tardis-interior-blue-prints.4825/)):
pale green walls 125 in tall with 25 in roundels cut through them and lit from behind, the main
doors' wall 161 in wide and the others 148 in, a photo blow-up of roundels, the fault locator's
computer banks, perspex screens 48 in wide, a lighting column, and the hexagonal console on its
140 in metal floor plate beside a beige hexagon, shot from beyond the missing fourth wall by the
same camera (960×720, 25 rays a pixel, about 720 CPU-seconds). The console is
[“Sixties Tardis Console” by Vargr](https://www.thingiverse.com/thing:3025272), dimensioned from
the original drawings, licensed CC BY-NC and used with permission: it is not part of Ray, and
this picture carries its non-commercial terms. `tools/assemble_vargr_console.py` sets its 1963
parts together at full size from the files you download.

![Deep focus](docs/images/historic/showcase-deep-focus.jpg)

Deep focus in the manner of 1941: a figure close by the camera and two far back in a doorway,
all sharp, through a Mitchell BNC with the Summicron 35 mm at f/16 on Super-XX (960×698, 36 rays
a pixel, about 1,510 CPU-seconds).

![Candlelight](docs/images/historic/showcase-candlelight.jpg)

Candlelight in the manner of 1975: two figures at a table lit only by candles, through the
*Barry Lyndon* BNC's Planar 50 mm f/0.7 wide open and focused on the far figure, its depth of
field a few centimeters and its image circle, without the Kollmorgen adapter, short of the
frame's corners (960×698, 100 rays a pixel, about 7,800 CPU-seconds).

![Moonrise](docs/images/historic/showcase-moonrise.jpg)

A moonrise over a village and its graveyard below the mountains, on an 8 × 10 view camera with
the Cooke Series XV at f/32 through a Wratten 15 (G) filter on Super-XX, the sky darkened
(960×768, 25 rays a pixel, about 335 CPU-seconds).

![An 1840s boulevard](docs/images/historic/showcase-boulevard.jpg)

A boulevard of trees and tall houses on the Giroux camera's daguerreotype plate, exposed 15
minutes, mirrored as the plate shows it (960×720, 25 rays a pixel, about 310 CPU-seconds).

![A tintype portrait](docs/images/historic/showcase-tintype.jpg)

A seated sitter under a skylight, through the Petzval portrait lens on a tintype (960×1200, 64
rays a pixel, about 5,215 CPU-seconds).

![The Helios swirl](docs/images/historic/showcase-helios.jpg)

A figure before rows of glints through a Leica M3 with the Helios 44-2 at f/2: the glints blur
into discs that swirl round the middle (960×640, 100 rays a pixel, about 2,125 CPU-seconds).

![An anamorphic night street](docs/images/historic/showcase-night-street.jpg)

A wet street at night under sodium lamps and neon, through the Speed Panchro behind the 2×
anamorphic, 2.39:1 (960×402, 64 rays a pixel, about 9,660 CPU-seconds).

![A 1950s news set](docs/images/historic/showcase-studio.jpg)

An anchor at a desk before a map and a clock, through the image-orthicon studio camera on 525
lines (960×720, 25 rays a pixel, about 1,085 CPU-seconds).

![Before and after: the rings stopped-down lenses drew](docs/images/changelog/lens-pass-rings.png)

The double Gauss at f/22 looking at an even gray background, its contrast stretched 25 times:
before, the share of light reaching each point of the film stepped from ring to ring of the
sensor; after, it falls smoothly (the steps left are single levels of the 8-bit image).

![Before and after: reseau_test](docs/images/changelog/lens-pass-reseau_test.png)

`render_reseau`, the most changed of the 19 traced-lens references (at most 6 levels of 255),
with the difference multiplied by 20: the rings that the fix takes away.

![Before and after: as11_40_5927_test](docs/images/changelog/lens-pass-as11_40_5927_test.png)

`render_as11_40_5927`, the Hasselblad Data Camera's 60 mm Biogon on the Moon.

### Added

- **The `polarizer` filter** (`{ "type": "polarizer", "angle": 0, "efficiency": 0.98 }`): its
  axis across the picture at angle 0, turning counterclockwise in degrees. It passes 38% of
  unpolarized light (a filter factor of 2.6, made up for like any filter's), and light polarized
  by a degree P at an angle ψ to its axis by 1 + k·P·cos 2ψ, k its efficiency. Worked out for
  the camera's own rays (`core/src/Polarizer.cpp`): reflections off a layered material's coat,
  the dielectric share of a PBR material's reflection and highlight, and a specular material's
  highlight, polarized by the Fresnel equations (P = (Rs − Rp)/(Rs + Rp), across the plane of
  incidence); and the sky, by Rayleigh's law (P = Pmax·sin²γ/(1 + cos²γ), γ the angle from the
  sun). Light polarized and then reflected or refracted again, or seen through glass, is taken as
  unpolarized: following it would need every material to carry a Stokes vector.
- **The environment's `sun` and `polarization`**: the sun's direction for the sky's polarization
  (else the first directional light's), and the clear sky's greatest degree of polarization
  (0.75).
- **The `pye-mk3` camera body**: the Pye Mk III studio camera (1955), the BBC's at Lime Grove,
  with a 3-inch image orthicon on the BBC's 405 lines behind the Cooke Ortal 50 mm. A body can now
  bring its tube's line standard.
- **The Cooke Ortals** (`cooke-ortal-50mm`, `-75mm`, `-127mm`, `-203mm`: 50 mm and 75 mm f/2,
  127 mm f/2.8, 203 mm f/4), Taylor Hobson's television primes on the Pye Mk III's four-lens
  turret. No Ortal prescription is published: the Speed Panchro's patent example, Taylor
  Hobson's own double Gauss, stands in, scaled to each focal length and stopped to each Ortal's
  speed (`tools/historic_lenses.py`).
- **The showcases** (`tools/make_historic_showcases.py --gallery DIR`): deep focus, candlelight,
  moonrise, an 1840s boulevard, a tintype, the Helios swirl, an anamorphic night street, a 1950s
  news set, Studio D's junkyard and control room in 1963 (the control room only with
  `--console DIR`, from `tools/assemble_vargr_console.py`), and the Colorado lake with and without the polarizer, with plain
  mannequin figures and mountains made as height fields of ridged noise.
- **The polarizer test** (`polarizer_test.ray`, written by the same script): `render_polarizer`,
  `network_polarizer` and `roundtrip_polarizer`, a reference render and a README preview, and
  unit tests of the Fresnel reflectances, Brewster's angle, total internal reflection, the sky's
  degree, the filter's factor, axis and saving, the new fields' errors, the Pye Mk III and the
  Ortals.

### Changed

- **`tools/assemble_vargr_console.py`**: sets the 1963 parts of Vargr's console model (downloaded
  separately; CC BY-NC, not in the repository) together at full size as OBJ files for the
  control room showcase.
- The release gallery's captions can carry a link (`link` in a shot), and
  `tools/make_gallery_md.py` keeps URLs when it strips comments. The gallery's extra control
  room picture uses it to credit Vargr's model of the 1963 console (CC BY-NC, used with
  permission for the gallery only; the model is not in the repository).

### Fixed

- **Rings in stopped-down lenses** (`CLens`): the share of light that gets through the lens to
  each ring of the film, and the exposure that makes up for it at the center, were counted on a
  fixed 128 × 128 grid over the rear element. Stopped down, only a handful of its points got
  through, so the share stepped from ring to ring and drew faint concentric rings on smooth
  surfaces. It is now found on that grid and measured on a fine one over where light gets
  through. The reference renders of the 19 traced-lens tests change by a level or a few (most by
  under one on average), their README previews are regenerated, and the lens tables stored in
  `lens_test.ray`, `chromatic_test.ray` and `torture_test.ray` are worked out again (their key
  changes, so older stored tables are recomputed when a scene loads).

## [2026-alpha-0.29.6] - 2026-12-07

Emulsions, camera tubes and digital sensors. Film stocks are now exposed through their emulsions'
spectral sensitivities, from the daguerreotype's iodized silver, which sees only violet and blue,
through wet collodion, the gelatin dry plate, orthochromatic and panchromatic film to Kodachrome;
black-and-white prints can be toned and direct positives show as their plates did, development
pushes or pulls the contrast, and long exposures lose speed. Two new color models show the
picture as a 1950s or 60s television camera tube did, scanned in lines, and as a digital camera's
CCD or CMOS sensor behind a Bayer filter. The Giroux daguerreotype camera now takes a daguerreotype
plate, so `daguerreotype_test` is monochrome at last: the one reference render that changes. As for
every 0.29.x release, there is no full-size torture render: the release shows sample scenes and
the emulsions' and tubes' sensitivity curves.

![A still life on six emulsions](docs/images/historic/emulsions.jpg)

A still life in sunlight (a red apple, an orange, a lemon, a plum, a green bottle, a blue vase and
a gray scale), each exposed for 1/ISO s at f/16: in color; on a daguerreotype, where the apple, the
orange and the bottle go black and the vase and sky white, in silver on the plate's dark mirror; a
tintype, as blind to red, in cream and brown; Kodak Verichrome, orthochromatic, where green shows
but red is still dark; Super-XX, panchromatic, close to the eye's grays; and Kodachrome 25 (960×640
each, 64 rays a pixel, about 155 CPU-seconds each).

![Super-XX printed and toned four ways](docs/images/historic/emulsions-toning.jpg)

The Super-XX frame printed neutral and toned in sepia, selenium and cyanotype.

![Three camera tubes](docs/images/historic/tubes.jpg)

A 1950s studio under tungsten lamps through each tube on the 525-line standard, at the same
exposure: the image orthicon squeezes the lamp into its knee and leaves a dark halo round it,
with noise in the blacks; the vidicon's gamma of 0.65 flattens the picture; the Plumbicon is
nearly straight and clean, and dark in the red desk and vase (960×640 each, 64 rays a pixel, about 430 CPU-seconds each).

![An image orthicon on 405 lines](docs/images/historic/tube-405.jpg)

The image orthicon on the BBC's 405-line standard at 1620×1080, so its 377 active lines stand
nearly three pixels apart and show, softened along each line by the 3 MHz bandwidth and edged by
aperture correction (64 rays a pixel, about 1,220 CPU-seconds).

![A CCD and a CMOS sensor at night](docs/images/historic/sensors.jpg)

A street at night under sodium and LED lamps at ISO 800: the CCD blooms each lamp into a vertical
streak and smears a faint column through the frame, and is noisier; the CMOS sensor holds its
overflow. Both pick up false color in the fine grille, from demosaicing the Bayer mosaic (960×640
each, 64 rays a pixel, about 640 CPU-seconds each).

![The daguerreotype, then and now](docs/images/historic/daguerreotype-plate.jpg)

The Giroux camera's still life as 0.29.4 showed it, in full color through the Chevalier lens, and
on the plate: the red checks of the ball go dark, the blue checks of the box all but vanish into
the white, and the gold sign dims (960×734 each, 64 rays a pixel, about 495 CPU-seconds each).

![Spectral sensitivities](docs/images/historic/sensitivity.jpg)

The emulsions' and tubes' spectral sensitivities as Ray models them, each scaled to its peak.

![Before and after: daguerreotype_test](docs/images/changelog/daguerreotype-plate.png)

`render_daguerreotype` before (0.29.4's full color) and after (the plate). Look at the box: its
blue and white checks are nearly one gray.

### Added

- **Spectral sensitivities** (`RaySpectrum::Sensitivity` and `SensitivityWeights`): silver iodide,
  wet collodion, the bromide dry plate, orthochromatic, panchromatic, a color film's three layers,
  and the image orthicon's, vidicon's and Plumbicon's photosurfaces, shapes smoothed from published
  curves. A sensitivity becomes weights on red, green and blue from the spectrum each color stands
  for, adding up to 1.
- **Film stocks**: `daguerreotype` (1839, ISO about 0.002), `ambrotype`, `tintype`, `collodion`
  (printed on albumen), `dry-plate`, `verichrome` (orthochromatic), `super-xx`, `tri-x` and
  `kodachrome-25`, exposed through their sensitivities; the four Apollo stocks keep their own mix.
- **The film's `tone`**: `neutral`, `warm`, `sepia`, `selenium`, `platinum`, `cyanotype`,
  `albumen`, and the direct positives' `daguerreotype`, `ambrotype` and `tintype`; **`development`**
  (a scale on the contrast, 0.5 to 2); and **reciprocity failure** by Schwarzschild's law for
  every stock, past its own time (`reciprocity`: `false` turns it off). No existing scene's
  exposure is long enough to change.
- **The `tube` color model** (`core/src/TubeColorModel.cpp`): the `image-orthicon` (its knee, dark
  halo and noisy blacks), `vidicon` (gamma 0.65) and `plumbicon`, on 405, 525, 625 or 819 lines:
  each line the average of the image across it, low-passed by the video bandwidth, sharpened by
  aperture correction, and drawn by a spot that shows the lines when they are two pixels or more
  apart, in a P4 phosphor's white. The vidicon's lag, the Plumbicon's comet tails and the two
  interlaced fields' difference need moving pictures, so they wait for 0.30's animation.
- **The `sensor` color model** (`core/src/SensorColorModel.cpp`): a `ccd` or `cmos` sensor behind
  a Bayer filter (`pattern`), with photon and read noise, a full well, a CCD's blooming along its
  columns and smear, bilinear demosaicing and a color matrix that undoes the dyes' overlap.
- **Bodies bring their medium**: the Giroux camera a daguerreotype plate (15 minutes at f/16),
  the image-orthicon studio camera an image orthicon tube.
- **The emulsion tests** (`emulsions_test.ray`, `tube_test.ray` and `sensor_test.ray`, written by
  `tools/make_emulsion_scenes.py`, which writes the gallery's comparisons with `--gallery`), with
  `render_*`, `network_*` and `roundtrip_*` tests, reference renders and README previews, and unit
  tests of the sensitivities, the stocks, toning, development, reciprocity, the tubes' curves and
  scan, the sensor's color matrix and blooming, the bodies' media and the new fields' errors.

### Changed

- `daguerreotype_test` is rendered on the daguerreotype plate (`tools/make_historic_scenes.py`;
  `--compare` writes the old full-color scene as `daguerreotype_color`), and its reference render
  and README preview are regenerated.
- A color model can be exposed at the lens's working stop (`UsesLensStop`, `SetWorkingStop` on
  `CColorModel`), so tubes and sensors take `"fStop": "lens"` as film does.

## [2026-alpha-0.29.5] - 2026-12-07

The spectral path and filters. Lights, glowing surfaces and neon tubes can take a spectrum, and
the camera a white balance. Every scene color now stands for a spectrum (D65 daylight times a mix
of three smooth bands that is seen as that color again), so the camera's filters act as real ones:
Kodak Wratten gelatins and Schott colored glasses modeled from their published edges, neutral
density, color conversion and light balancing, and curves of your own, each with its filter
factor, which the camera opens up for. In the `matrix` mode the filters make one 3 × 3 matrix,
which costs nothing; in the `spectral` mode every camera ray is traced as four single wavelengths,
so through a chromatic lens a filter also picks out its own wavelengths' focus. A filter can go
behind the lens, traced as a plate that moves the focus back, and star and diffusion filters
spread the light. No existing scene or reference render changes. As for every 0.29.x release,
there is no full-size torture render: the release shows sample scenes and a cross-section.

![Filters on black-and-white film](docs/images/historic/filters-bw.jpg)

A farm under a deep blue sky on Kodak Panatomic-X, through no filter, a Wratten 8 yellow, a 25
red and a 47 blue, each opened up by its filter factor (Ray rates them at 1.6, 6.3 and 4.4;
Kodak's are 2, 8 and 6). The red filter darkens the sky so the clouds stand out and turns the red
barn pale and the green trees dark; the blue one does the opposite (960×640 each, 64 rays a
pixel).

![Tungsten light, an 80A and a white balance](docs/images/historic/filters-tungsten.jpg)

A still life lit only by studio tungsten lamps (3200 K): seen as daylight film sees it (left), it
is orange; through a Wratten 80A blue conversion filter (middle) it comes out about as 5500 K
light would, still a little warm; balanced for tungsten (right) the gray card is gray.

![Lamps of different spectra, star and diffusion filters](docs/images/historic/filters-lamps.jpg)

A street at night lit by low- and high-pressure sodium, mercury, fluorescent, LED and tungsten
lamps, under a neon and an argon-mercury sign tube: through no filter, a six-point star filter
(red reaches farther than blue, so the streaks' tips fan into color) and a diffusion filter
(960×640 each, 64 rays a pixel, about 2,400 CPU-seconds each).

![A blue filter behind a chromatic lens](docs/images/historic/filters-spectral.jpg)

A single plano-convex crown-glass element, uncorrected for color, at about f/8 on a frame 9 mm
wide, focused on the chart in the yellow light the eye focuses by, every camera ray traced as
single wavelengths: in white light (left) the colors focus apart and fringe; through a green
gelatin behind the lens (middle) the chart is sharpest; through a blue one (right), only blue light
reaches the film, focused short of the chart, and it goes soft, as early photographers' "chemical
focus" did (960×640 each, 64 rays a pixel, spectral, about 680 CPU-seconds each).

![A filter behind the lens in cross-section](docs/images/historic/cutaways-rear-filter.jpg)

The Speed Panchro 50 mm with a 3 mm N-BK7 filter 2 mm behind its rear element, traced as part of
the lens: the plate moves the focus back about a millimeter, and the film with it.

### Added

- **Light spectra** (a light's, a `glow` material's or a `neon`'s `spectrum`, with `kelvin` for
  `"blackbody"`): `d65`, `e`, `a`, `blackbody`, `candle`, `tungsten`, `photoflood`, `flash`,
  `sodium-low`, `sodium-high`, `mercury`, `fluorescent`, `led`, `neon` and `argon-mercury`
  (`core/src/Spectrum.cpp`, with CIE D65's table, Planck's law, and lines from NIST with rough
  strengths). A spectrum gives its light a color, white-balanced to D65 and scaled to the same
  luminance, which multiplies the light's own; the light itself is not traced spectrally.
- **RGB-to-spectrum upsampling** (`RaySpectrum::Basis`): a color stands for D65 times a mix of
  three smooth bands, chosen so it is seen as the same color again; the step there and back is
  linear and exact, so with no filter nothing changes.
- **Camera filters** (the camera's `filters`, `core/src/Filters.cpp`): 39 Wratten gelatins
  (yellows, oranges, reds, the tricolor blues and greens, the 80, 81, 82 and 85 conversion and
  light-balancing series), 24 Schott colored glasses (GG, OG, RG, BG, VG9, KG3), `nd` (a `density`,
  or `nd-0.9`), `conversion` (a `mired` shift) and `custom` (a `transmission` curve). The
  built-in curves are modeled from each filter's published 50% points and peak transmission, not
  measured; a conversion filter is the ratio of two black bodies a mired shift apart.
- **Filter factors**: 1 over the share of white daylight the filters pass as panchromatic film
  sees it (a fifth by red, two fifths each by green and blue), printed by `raythrower`; the
  camera opens up by it unless its `filterCompensation` is `false`.
- **The camera's `spectrum`**: `"matrix"` (the default; the filters as one 3 × 3 matrix on every
  sample) or `"spectral"` (every camera ray traced as four single wavelengths, each passed by the
  filters in its own share; the same image on average, four rays a sample).
- **A white balance** (the camera's `whiteBalance`: a light spectrum's name or a temperature in
  kelvin): that light comes out white.
- **A filter behind the lens** (a color filter's `"position": "rear"`, with `thickness`, `glass`
  and `gap`): a gelatin (0.1 mm of index 1.53) or a glass plate added to the lens as its last two
  surfaces (`CLens::SetRearPlate`), so it moves the focus back by about a third of its thickness;
  `lensElements` draws one (`rearFilter`).
- **Star and diffusion filters** (`"star"`: `points`, `length`, `strength`, `threshold`, `angle`;
  `"diffusion"`: `strength`, `radius`, `threshold`), applied by the master to the whole image
  before the camera's bloom, so engines and threads agree.
- **The filter tests** (`filters_test.ray`, `lamps_test.ray` and `spectral_test.ray`, written by
  `tools/make_filter_scenes.py`, which writes the gallery's comparisons with `--gallery`), with
  `render_*`, `network_*` and `roundtrip_*` tests, reference renders and README previews; the
  rear filter's cross-section in `scenes/cutaways/`; unit tests of the upsampling, the light
  spectra, the filters and their factors, the 80A's conversion, the white balance, the spectral
  mode against the matrix, the star filter, the rear plate's focus shift and the new fields.

### Changed

- `CTileTracer` passes every sample through the camera's filters (none unless given), and in the
  spectral mode traces each camera ray as four wavelengths; `CLight::ShadeAt` and the `glow`
  material multiply by their spectrum's color when they have one. A scene without the new fields
  renders byte for byte as before.

## [2026-alpha-0.29.4] - 2026-12-07

Camera bodies and movements. A lens can move as on a view camera: its front standard raised,
shifted, tilted and swung, its back tilted and swung, its bellows drawn out a set distance past
infinity focus, onto film that can be curved. Seven historic bodies join the Apollo Hasselblads,
among them the Mitchell BNC as cut back for *Barry Lyndon*'s Planar f/0.7 and the Giroux
daguerreotype camera of 1839, whose direct positives are mirror images. Film can be exposed at the
lens's working stop (its T-stop times the bellows factor), and `raythrower` reports the bellows
factor and the lens's image circle. No existing scene or reference render changes. As for every
0.29.x release, there is no full-size torture render: the release shows sample scenes and a
cross-section of the view camera.

![A forward tilt](docs/images/historic/movements-tilt.jpg)

A 4 × 5 view camera 0.6 m over a checkered table, looking down 18° at balls from 0.75 to 6 m
through the Zeiss Protar 200 mm at f/7.5. Square to the film (left), only the balls near the
focus at 1.9 m are sharp. With the front tilted forward 18.5° (right), the plane of focus lies
along the table (the Scheimpflug rule), and every ball is sharp at once; the tilt also turns the
view a little down (800×640 each, 64 rays a pixel).

![Front rise](docs/images/historic/movements-rise.jpg)

A tower 8 m tall and 13 m off, from the same camera 1.5 m up at f/22: aimed up at it (left), its
sides lean in; held level with the front raised 38 mm (right), the whole tower is in frame and
upright (512×640 each).

![A daguerreotype's mirror image](docs/images/historic/daguerreotype.jpg)

The Giroux camera's Chevalier landscape lens at f/15 on a whole plate: a daguerreotype is seen
from the side the light fell on, so it is a mirror image and the sign behind the still life reads
backward (836×640). This shows the camera and lens only: it is rendered in full color, and a
real daguerreotype is a monochrome image in silver on a mirrored plate, sensitive only to blue and
ultraviolet light. That plate response comes with the emulsions in 0.29.6.

![The view camera in cross-section](docs/images/historic/cutaways-view-camera.jpg)

The Protar 200 mm in cross-section, focused at 1.9 m, with fans from the table 1.1, 1.85 and 4 m
off and the film 120 mm across. Square to the film (top), only the middle fan meets the film in a
point; tilted 18.5° forward (bottom), all three do.

### Added

- **Movements** (a lens's `movements`): `rise` and `shift` (mm) move the lens over the film, up
  and to the right; `tilt` (forward) and `swing` (to the right) turn it round its stop (degrees);
  `backTilt` and `backSwing` turn the film round its center. Rays leave from the film's moved
  point and are turned back into the camera's frame. The exit pupil tables reach as far off the
  axis as the moved lens sees the film, and are found from points before and behind the film
  plane as far as tilted film strays, so a moved lens aims its rays as well as a square one; the
  share of light reaching tilted film is taken from the flat film's (the difference is small).
- **Bellows extension** (a lens's `extension`): the film a set distance in mm past where the
  lens focuses infinity, instead of a `focusDistance`. Every lens now works out its **bellows
  factor** (the film's distance from the rear principal plane over the focal length), which
  `raythrower` reports with the stops it costs.
- **Curved film** (a lens's `filmRadius`, mm; positive bows toward the lens), traced exactly, its
  exit pupil tables found on the curve.
- **The image circle**: the diameter where light stops reaching the film, from the pupil tables,
  reported by `raythrower` when it falls inside them.
- **Camera bodies** (`body`): `mitchell-bnc` (35 mm Academy, the Speed Panchro 50 mm),
  `mitchell-bnc-lyndon` (cut back so the Planar 50 mm f/0.7's rear element clears the film),
  `leica-m3` (the 1958 Summicron 35 mm), `view-4x5` (the Protar 200 mm) and `view-8x10` (the
  Cooke Series XV at 312 mm), `giroux-daguerreotype` (the Chevalier lens on a whole plate, a
  mirror image) and `image-orthicon` (a 1950s studio television camera's 32 mm raster, the Speed
  Panchro 50 mm; the tube's own response comes with 0.29.6). A body can name the **room its
  shutter or mirror needs behind the lens** (the camera's `clearance`, mm): a lens whose rear
  element would come closer to the film is refused, so the Planar f/0.7 fits only the cut-back
  BNC. The stock BNC's 10 mm is an estimate; the cut-back one's 2.5 mm lets in this reconstruction
  of the Planar, whose rear element is 3 mm from the film at infinity (the real lens's, 4 mm).
- **Mirror-image direct positives** (the camera's `mirror`): the picture flipped left to right, as
  a daguerreotype or tintype is seen.
- **Film exposed at the lens's working stop** (the film's `"fStop": "lens"`): the lens's
  f-number over the root of its coatings' transmission (the T-stop), times the bellows factor.
- **`lensElements`' `tilt`, `focusDistance` and `objectPoints`**: the lens tilted forward round
  its stop with the film left square to the camera, focused at a distance, and fans traced from
  points in front of the camera to the film.
- **The movement tests** (`tilt_test.ray`, `rise_test.ray` and `daguerreotype_test.ray`, written
  by `tools/make_historic_scenes.py`, which writes the same shots without the movements with
  `--compare`), with `render_*`, `network_*` and `roundtrip_*` tests, reference renders and
  README previews; the view camera's cross-sections in `scenes/cutaways/`; unit tests of rise,
  the plane of focus under a tilt, the bellows factor, curved film, the bodies' clearance, the
  mirror, lens-stop film and the new fields.

### Changed

- `CLens::RayFor` places the film point (moved, turned or curved) before tracing from it; with no
  movements and flat film every ray, and so every image, is byte for byte as before.

## [2026-alpha-0.29.3] - 2026-12-07

Anamorphic. Lens surfaces can be cylinders, and a built-in afocal attachment can go in front of
any lens: a 2× anamorphic in the manner of Kowa's 1960s attachments, whose picture Ray unsqueezes
on output, and the Kollmorgen 0.73× adapter that turned the Planar 50 mm f/0.7 into a 36.5 mm for
*Barry Lyndon*. Through the anamorphic, out-of-focus lights blur into tall ovals. No existing scene or reference render changes. As for every 0.29.x
release, there is no full-size torture render: the release shows sample scenes and cross-sections
of the new optics. The release gallery is now also published at https://naujok.com/jeff/ray/.

![Through the 2x anamorphic](docs/images/historic/anamorphic.jpg)

The Speed Panchro 50 mm at f/2 behind the 2× anamorphic on 35 mm film's 4-perf width, unsqueezed
to 2.39:1, focused on the ball at 1 m: the lamps 12 m behind blur into tall ovals, the look of
anamorphic cinema, and the frame darkens toward its sides, where the attachment's front element
cuts the wide field off (960×402, 64 rays a pixel).

![The Kollmorgen adapter](docs/images/historic/kollmorgen.jpg)

The Planar 50 mm f/0.7 behind the Kollmorgen adapter, wide open: 36.7 mm at f/0.72, the ball at
1.5 m sharp only across its middle, the lamps behind large discs that the adapter cuts into cat's
eyes toward the corners (960×640, 64 rays a pixel).

![The attachments in cross-section](docs/images/historic/cutaways-attachments.jpg)

The Speed Panchro behind the anamorphic, cut through its x-z section, where the cylinders curve
(the axial beam is half as wide at the front as at the lens: the attachment squeezes), and the
Planar f/0.7 behind the Kollmorgen adapter, both with their film.

### Added

- **Cylindrical surfaces** (a surface's `cylinder`: `"x"` or `"y"`): curved in one plane and
  straight along the other, met exactly as a circle in their plane. A lens with one is anamorphic:
  `raythrower` reports its squeeze (the ratio of its two planes' focal lengths at the focus
  distance), and the picture comes out unsqueezed, each pixel covering a patch of the sensor that
  much taller than wide.
- **A pupil grid for anamorphic lenses**: their exit pupil, and the share of light that gets
  through, is found for a 24 × 24 grid over a quarter of the sensor (mirrored to the other three)
  instead of rings round the center, which assume a round lens.
- **Afocal attachments** (a lens's `attachment` and `attachmentGap`, from a new table in
  `core/src/Lens.cpp`): `kowa-anamorphic-2x`, two cylindrical achromats in a reversed Galilean,
  whose focus ring (the gap after its front doublet) Ray sets so its x-z plane is as sharp as its
  y-z plane at the focus distance; it squeezes 2.00× at infinity and less up close (1.77× at 1 m:
  the anamorphic's "mumps"), as front anamorphics do; and `kollmorgen-0.73x`, a spherical
  wide-angle adapter. Both are reconstructions, made afocal and bent to cut their spherical
  aberration by a small optimizer.
- **`lensElements`' `attachment`, `attachmentGap` and `section`**: an attachment drawn in front of
  the lens, and the x-z section shown on the cut face, with fans traced across x.
- **The anamorphic and Kollmorgen tests** (`anamorphic_test.ray` and `kollmorgen_test.ray`,
  written by `tools/make_historic_scenes.py`), with
  `render_*`, `network_*` and `roundtrip_*` tests, reference renders and README previews; their
  cross-sections in `scenes/cutaways/`; unit tests of cylinders, the squeeze, the pupil grid, the
  adapters and the new fields.
- Ghosts trace through attachments like any other surfaces. The anamorphic's well-known
  horizontal streak doesn't come out clearly yet: the ghost light of the flare test spreads about
  as evenly round the lamp as without the attachment, and the uncoated render is too noisy to
  show a finer streak.
- **`tools/publish_gallery_web.sh`**: copies the release gallery to https://naujok.com/jeff/ray/,
  on the web volume of the site's deployment on the Kubernetes cluster, as each release now does.

### Changed

- `CLens` keeps the lens's own surfaces apart from the attachment's and puts them together, and
  works out each surface's place with the attachment's focus; every image is byte for byte as
  before.
- **Roadmap:** 2026-alpha-0.29.8 added: a spring-grid `cloth` object baked under gravity, wind and
  other forces (issue #20), and the rule that 0.29.x releases show a sample scene and a lens,
  camera and film cross-section instead of a torture render. Docs only.

## [2026-alpha-0.29.2] - 2026-12-07

Aspherics, and coatings and flare. Lens surfaces can be aspheric, which brings the Leica Noctilux
50 mm f/1.2 straight from its 1965 patent, and reconstructions of the Noctilux f/0.95 and two
Canon K35 cine lenses. A lens can be coated, uncoated or multicoated, and with `ghosts` a share of
its rays are traced off two of its surfaces, so a bright light throws flare and ghost images
across the frame: the uncoated lenses of the 1930s against the coated ones that followed. No
existing scene or reference render changes. As for every 0.29.x release, there is no full-size
torture render: the release shows sample scenes and cross-sections of the new lenses.

![Flare: the Speed Panchro uncoated and with a single coating](docs/images/historic/flare.jpg)

A bright lamp over a gray bar through the Speed Panchro at f/2.8, uncoated as it was made in the
1930s (left) and with a single MgF2 layer (right), a third of the rays traced as ghosts. Uncoated,
light bounced between the surfaces veils the whole frame and gathers into a bright ghost opposite
the lamp; coated, the frame stays dark (960×640, 400 rays a pixel).

![The Noctilux f/0.95](docs/images/historic/noctilux.jpg)

The Noctilux 50 mm f/0.95 wide open, focused on the ball at 0.6 m: its edges already soften, and
the lamps 10 m behind blur into discs so large they overlap into a soft glow.

![The aspheric lenses in cross-section](docs/images/historic/cutaways-aspheric.jpg)

The Noctilux f/1.2 and f/0.95 and the K35 55 and 85 mm in cross-section with their film (the
aspheric surfaces drawn as their vertex spheres).

### Added

- **Aspheric surfaces** (a surface's `conic` and `aspheric`: A4 to A12): the sag of a conic plus
  even polynomial terms, met by Newton's method from the vertex plane, with the normal from its
  gradient. Spherical surfaces trace exactly as before. The exit-pupil table key includes them.
- **The Leica Noctilux 50 mm f/1.2** (`noctilux-50mm-f1.2`) from US patent 3,459,468 (Marx and
  Sindel, Leitz): its example, 6 elements in 4 groups with aspheric first and last surfaces, read
  from the patent scan; Leitz gave the aspheres as power series in (y² + z²)/2, fitted to Ray's
  form by `tools/historic_lenses.py`. It comes out at 50.0 mm and f/1.2.
- **Three aspheric reconstructions**, optimized with their aspheric terms free: the Noctilux 50 mm
  f/0.95 (8 elements in 5 groups, two aspheres), and the Canon K35 55 mm and 85 mm T1.3 (Gausses
  with one asphere each).
- **Coatings** (a lens's `coating`: `none`, `uncoated`, `single`, `multi`): what each surface
  reflects at the normal, by Fresnel's law for bare glass and cemented surfaces, by the thin-film
  sum for a quarter-wave of MgF2 (so it reflects violet and red more than green), or 0.3% for a
  multicoat. `raythrower` reports the lens's T-stop. `none`, the default, keeps every lens as it
  was.
- **Ghosts** (a lens's `ghosts`: the share of camera rays traced as ghosts, up to 0.5): such a ray
  leaves the film, reflects off one surface back toward the film and off a later one out again,
  for a pair of surfaces picked by a hash of the ray, weighed by what the pair reflects. The rest
  of the rays count for the share left, so the image is as bright as before. Ghost rays match
  between threads and networked engines.
- **The flare test** (`flare_test.ray`, written by `tools/make_historic_scenes.py`): the Speed
  Panchro uncoated with its ghosts, with `render_flare`, `network_flare` and
  `roundtrip_flare_test`, its reference render and README preview; unit tests of aspheric sags
  and tracing, the Noctilux, the coatings' reflectances, the T-stop and ghosts.

### Changed

- `CLens::Trace` is built on a per-surface `CLens::Step`, which can also reflect; every image is
  byte for byte as before.

## [2026-alpha-0.29.1] - 2026-12-07

Historic lenses I, and the iris. Sixteen lenses from 1839 to 1971 join the built-in
prescriptions, for cinema, 35 mm, view cameras and daguerreotypes, and a lens's iris can close to
a polygon, so out-of-focus highlights take its shape. Three lenses are their patents' own worked
examples, read from the patent scans; the rest are reconstructions of each lens's published
construction, optimized by a new script. No existing scene or reference render changes. As
Jeffrey asked for the 0.29.x releases, there is no full-size torture render: the release shows a
sample scene through two of the new lenses, and the new lenses in cross-section with their film.

![Hexagonal bokeh through the Helios 44-2](docs/images/historic/bokeh.jpg)

The Helios 44-2 at f/2.8 with a six-bladed iris, focused on the ball at 0.6 m: every lamp 10 m
behind it blurs into a hexagon (1200×800, the adaptive sampler).

![The Petzval's swirl](docs/images/historic/swirl.jpg)

The Petzval portrait lens wide open on a quarter plate: the lamps blur into ellipses that turn
round the middle as the barrel cuts off the light toward the corners, the swirl Petzval portraits
are known for (1200×800).

![The sixteen historic lenses in cross-section](docs/images/historic/cutaways.jpg)

Each new lens cut away in glass with its ray fans and its film (`scenes/cutaways/`).

### Added

- **Sixteen historic lenses** (`prescription`), written by
  [`tools/historic_lenses.py`](tools/historic_lenses.py) between their own markers in
  `core/src/Lens.cpp`: from patent examples, the Cooke Speed Panchro 50 mm f/2 (US 1,955,591, Lee),
  the Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932) and the Helios 40 85 mm f/1.5 (the
  Biotar f/1.4 of US 1,786,916, Merté); as reconstructions, the Petzval portrait lens (1840), the
  Chevalier landscape lens (1839), the Helios 44-2 (the Biotar 58/2), the Super Baltar 50 mm, the
  Nikkor-P 105 mm f/2.5 (a Sonnar) and the 1971 Nikkor 105 mm f/2.5 (a Xenotar), the Summicron
  35 mm f/2 of 1958, the Planar 50 mm f/0.7 (its last surface under 3 mm from the film), the
  Cooke Series XV triple convertible (combined, and each cell alone, optimized so each also works
  by itself), the Goerz Artar (an apochromatic dialyte) and the Zeiss Protar of 1890. The script
  shares its tracer and Levenberg-Marquardt optimizer with `tools/apollo_lenses.py`, says where
  each lens comes from, and reports its focal length, back focus, distortion and spot size.
- **The iris** (a lens's `blades`, `bladeRounding` and `bladeRotation`): stopped down, the stop
  opens to a regular polygon of the round opening's area, its edges optionally bowed toward the
  circle and the polygon turned; wide open it stays round. Exposure and depth of field are as
  before; only the blur's shape changes. The exit pupil tables account for it (their key includes
  it).
- **A glass catalogue**: beside fused silica and calcium fluoride, sixteen Schott glasses traced by
  their Sellmeier formulas (`glass: "n-bk7"`, `"n-fk51a"`, `"f2"`, ...), each one's nd and vd
  checked against the catalogue, so a lens keeps its glasses' real partial dispersions.
- **Cross-sections with the iris and the film** (`lensElements`' `blades` and `film`): the stop
  drawn as the iris's polygon, and the film as a plate where the lens focuses. The cutaway scenes
  of the historic lenses show their film, as wide as their format (`tools/make_lens_cutaways.py`);
  the other cutaways are unchanged.
- **Test scenes** `bokeh_test.ray` and `swirl_test.ray` (written by
  [`tools/make_historic_scenes.py`](tools/make_historic_scenes.py)), with `render_bokeh`,
  `render_swirl`, their networked and round-trip tests, reference renders and README previews, and
  unit tests of the iris (the polygon's area and shape, rounding, rotation, exposure, saving) and
  the glass catalogue.

## [2026-alpha-0.29] - 2026-12-06

Instancing, and lighter scenes for engines. An `instance` draws a mesh again, with its own
position, turn, scale and (if it gives them) materials, sharing the mesh's faces and tree rather
than copying them, so a field of rocks costs one rock; meshes kept only to be copied go in the
scene's new `prototypes`. And a task's copy of the scene no longer carries its large files inside
its JSON: they travel beside it, raw, once per engine, which more than halves Benchy's start-up
over three engines. Scenes without instances render byte for byte as before; of the reference
renders only the torture test's changes (three small rings), and a test scene is added.
The full-size torture test took 14,986 CPU-seconds (17 minutes 27 seconds on 16 tasks, at a load of
8 to 20) and cast 1.82 billion rays, against 15,357 CPU-seconds and 1.85 billion rays for 0.28
(0.28.1 left it unchanged).

![The full-size torture test at 0.28.1 and 0.29](docs/images/changelog/torture-instances-full.png)

A part of the full-size image at full size. Look at the front left, below the goblet: three small
rings, silver, rainbow and copper, all instances of one ring mesh in the scene's `prototypes`.

![The torture test's reference render at 0.28.1 and 0.29](docs/images/changelog/torture-instances.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same rings, small.

![The instances test](docs/images/changelog/instances-test.png)

The new instances test at three times its size: thirty boulders, every one an instance of the one
rock mesh with its own position, turn and scale (the granite's noise texture moves with each), a
few in moss or sandstone of their own, and three gold rings from one ring mesh.

### Added

- **Instancing** (`instance`, `CInstance`): `of` names a mesh (by its `name`) and the instance
  draws that mesh's geometry again, placed by its own `scale` (one number), `rotation` and
  `position`, without a copy of its faces or tree. A ray is turned into the mesh's frame and tested
  against the shared tree there (`CMesh::SPlace`; distances along the ray stay the same in both
  frames); a face it hits shades through a stand-in placed where the copy is, so a copy shades,
  shadows and glows exactly as a mesh standing there would, and an instance at the origin renders
  byte for byte as its mesh. Its faces wear the mesh's materials (its `materialMap` too) unless it
  gives `materials` (and a `bump`) of its own; the mesh's textures move, turn and grow with each
  copy. The editor draws instances.
- **The scene's `prototypes`**: objects (meshes, or includes that bring meshes) that are never
  drawn themselves, only copied by instances. Instances can copy a named mesh among the objects
  too.
- **`scenes/instances_test.ray`** and `scenes/models/rock.obj`, written by
  [`tools/make_instances_scene.py`](tools/make_instances_scene.py), with `render_instances`,
  `network_instances` and `roundtrip_instances_test`, and unit tests of instances (hits against a
  mesh built where the copy is, the tree against every face, bounds, stand-ins, materials and glow,
  saving, a removed mesh, errors) and of files carried beside the scene.

### Changed

- **Roadmap:** 1950s and 60s tube television cameras (image orthicon, vidicon, Plumbicon, with
  interlaced scan) added to the historic optics plan in 0.29.6 (issue #20); physical exposure moves
  to 0.29.4. Docs only.
- **Roadmap:** historic optics planned as 2026-alpha-0.29.1 to 0.29.7 (period lenses, camera
  bodies and movements, spectral filters, and emulsions from the daguerreotype to CCDs), with the
  research in issue #20; added to `docs/roadmap.md` and the gallery's coming releases. Docs only.
- **Large files travel beside a task's copy of the scene** (`RayJson::SDataSet`, written with
  `RayJson::PutBinary` and read back by `RayJson::BinaryValue`): any file of 4 KB or more that a
  copy for threads or engines carried in its JSON, as base64 and then SJSON, now goes beside it,
  named in the JSON by a hash of its bytes (`ray-data:…`). Threads share the bytes in memory; the
  socket master sends each file as a raw `MESSAGE_DATA` frame before the scene, once per engine for
  the connection's life. Benchy at 160×120 over three engines traces in 2.10 s instead of 4.97 s
  (the master's CPU halves), and on three threads in 0.55 s instead of 1.00 s; images are byte for
  byte the same. See [`docs/performance.md`](docs/performance.md). **Wire version 10**: engines and
  masters must come from the same release.
- **The torture test** gains three small rings at the front left, instances (silver, copper and
  the ring's own rainbow) of a ring mesh in its `prototypes`. Its reference render, README preview
  and full-size image are regenerated. Its 160×120 render casts 0.96% fewer rays than 0.28.1's
  (refraction rays fall most, 4.7%: the rings cover floor whose reflections showed glass).
- `CObjects::GlowSamples` is virtual, so an instance glows as its mesh does.

## [2026-alpha-0.28.1] - 2026-12-06

Four showcase scenes built round public-domain models from the Khronos Group's glTF Sample
Assets, each in its own glTF materials, rendered at 3840×2160 for the README and the gallery.
Nothing in the renderer changes: every existing reference render and the torture test are byte
for byte as in 0.28.

![The four model showcases](docs/images/showcase/lantern.jpg)

![](docs/images/showcase/toycar.jpg)

![](docs/images/showcase/chair.jpg)

![](docs/images/showcase/helmet.jpg)

The lantern at night, the toy car, the velvet chair and the SciFi helmet, each at 3840×2160 with
its own adaptive sampler (at least 16 rays a pixel, at most 100) on pico-dev with 16 tasks: the
lantern 29,325 CPU-seconds (34 minutes) and 10.1 billion rays (half of them haze shadow rays, at
3 steps), the toy car 80,700 CPU-seconds (1 hour 49 minutes) and 23.7 billion rays (its lens
spends rays on depth of field), the chair 58,463 CPU-seconds (1 hour 10 minutes) and 24.2 billion
rays (one bounce of indirect light), and the helmet 25,776 CPU-seconds (31 minutes) and 2.33
billion rays. Look at the neon sign broken up in the lantern's puddles, the softbox in the toy
car's clear coat and its rear falling out of focus, the velvet's sheen brightening toward the
chair's edges, and the helmet's normal-mapped panels catching the two rings.

### Added

- **Model showcases** (`scenes/showcase_lantern.ray`, `showcase_toycar.ray`, `showcase_chair.ray`
  and `showcase_helmet.ray`, written by `tools/make_model_showcases.py`): Microsoft's Lantern at
  night by a brick wall, its glass glowing, over wet cobbles whose puddles mirror a neon sign, in a
  scattering black haze; the Toy Car's clear-coated paint, cloth and green glass in a studio,
  through the double Gauss at f/2.8 with a macro lens's depth of field; Wayfair's Sheen Chair in
  orange velvet in a sunbeam, with Microsoft's BoomBox glowing on the floor; and the SciFi Helmet's
  normal-mapped metal on a black marble plinth before two neon rings. Each renders at 1280×720 as
  written (the README's images are 3840×2160, `--size 3840x2160`).
- **Five glTF models** in `scenes/models/khronos/` (Lantern, ToyCar, SheenChair, BoomBox and
  SciFiHelmet), unmodified, with their `LICENSE.md` files: CC0, credited in
  `scenes/models/README.md` and `NOTICE`. Models under non-commercial terms (the Stanford scans,
  the Damaged Helmet) were left out, since they can't sit in an Apache-licensed repository.
- **Tests** `render_showcase_lantern`, `_toycar`, `_chair` and `_helmet` (128×72, a 2×2
  stratified sampler) and `roundtrip_showcase_*`, with their reference renders and README previews.

## [2026-alpha-0.28] - 2026-12-06

Layered materials, and glTF models that arrive in their own materials. A new `layered` material
puts a clear coat, a sheen and a thin film over any materials: car paint and varnish, velvet,
soap bubbles, oil slicks and coated lenses, the film's colors coming from real interference worked
out at 32 wavelengths. A new `pbr` material is glTF's metallic-roughness model, and a mesh's
`modelMaterials` dresses a glTF model in its own materials: metallic and roughness with their
image, normal maps, emission, and the clearcoat, sheen and iridescence extensions. Scenes that use
none of them render byte for byte as before; of the reference renders only the torture test's
changes, and two new test scenes are added. The full-size torture test took 15,357 CPU-seconds (17
minutes 28 seconds on 16 tasks, at a load of 5 to 17) and cast 1.85 billion rays, against 14,803
CPU-seconds and 1.86 billion rays for 0.27.1.

![The full-size torture test at 0.27.1 and 0.28](docs/images/changelog/torture-layers-full.png)

A part of the full-size image at full size. Look at the UV-grid ball on the right, now under a
clear coat that reflects the scene and catches the lights; the yellow roll at the left, now velvet
whose sheen brightens toward its outline; the soap bubble left of the teapot; and the seven glTF
spheres on top of the mirror frame, right of the letters.

![The torture test's reference render at 0.27.1 and 0.28](docs/images/changelog/torture-layers.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same changes, small.

![The layers test](docs/images/changelog/layers-test.png)

The new layers test at three times its size: red paint under a clear coat; blue paint with rough
aluminum flakes under a slightly rough coat; a deep red velvet with a pink sheen; a soap bubble,
a free film over clear glass whose thickness comes from noise; and a black ball under an
interference coating of index 2.2 whose thickness swirls.

![The glTF materials test before and after](docs/images/changelog/gltf-materials.png)

The new glTF materials test at twice its size: the seven spheres of `models/gltf_materials.glb`
with only their base colors, as 0.27.1 could show them (left), and in their own materials with
`modelMaterials` (right): plastic, gold, a textured sphere with polished metal bands and dimples
from its metallicRoughness and normal images, glowing bands, a clear coat, a sheen and iridescence.

### Added

- **Layered materials** (`layered`, `CLayeredMaterial`): `base` (any materials, presets included)
  with, over it from the bottom up, an optional `sheen`, `coat` and `film`. The **coat** is a clear
  dielectric of index `ior` (default 1.5) that reflects by the exact Fresnel equations, sharply or
  blurred by its `roughness` (GGX, its own sample stream, `RaySampling::PURPOSE_COAT`); the light it
  reflects never reaches the base, which is dimmed on the way in and out and multiplied by `tint`;
  `weight` fades it in, and `highlight` (default on) gives it each light's GGX highlight, as if at
  least slightly rough. The **film** is `thickness` nanometers (default 400) of index `ior`
  (default 1.33): its reflectance is the Airy sum of the light reflected inside it, for both
  polarizations, at 32 wavelengths, each weighed by the CIE 1931 color matching functions
  (`RaySpectrum`). It lies on the coat or, without one, is the top layer itself over a substrate
  of index `over` (default 1, a soap bubble). The **sheen** is Estevez and Kulla's Charlie sheen,
  as glTF's `KHR_materials_sheen` gives it: `color` and `roughness`, lit by each light, with the
  base under it dimmed by its directional albedo (integrated once, numerically, into a table). Every
  setting can be a map.
- **glTF's metallic-roughness material** (`pbr`, `CPbrMaterial`): `color`, `metallic`, `roughness`
  and `ior`, as the glTF specification's appendix B gives the BRDF: a dielectric is diffuse under a
  clear Fresnel-weighted reflection, a metal reflects in its color, both blurred about GGX normals
  of alpha = roughness², with a GGX highlight from each light.
- **A glTF model in its own materials** (a mesh's `modelMaterials`): each part the `materialMap`
  doesn't name wears its glTF material, built when the model loads (and not saved): a `pbr` material
  from `pbrMetallicRoughness` and `KHR_materials_ior`, its metallic and roughness times the
  `metallicRoughnessTexture`; the `normalTexture` as a normal bump map; `emissiveFactor` times the
  `emissiveTexture` as a `glow` of `KHR_materials_emissive_strength`'s intensity; and
  `KHR_materials_clearcoat`, `KHR_materials_sheen` and `KHR_materials_iridescence` as a `layered`
  material around the `pbr` one. The reader keeps each part's material (`ModelFile::SMaterial`)
  and, for such a mesh, decodes its metallicRoughness, normal and emissive images too.
- **The `faceColors` texture's `map`**: `"metallicRoughness"`, `"normal"` or `"emissive"` reads that
  glTF image through each face's coordinates, as `"sample": "uv"` reads the base color
  (`CObjects::SurfaceImage`, which replaces `SurfaceImageColor`).
- **`scenes/models/gltf_materials.glb`** and [`tools/make_gltf_materials.py`](tools/make_gltf_materials.py),
  which writes it: seven spheres, each in a glTF material using one of these features.
- **Two test scenes**, `layers_test.ray` and `gltf_materials_test.ray` (`render_layers`,
  `render_gltf_materials` and their networked and round-trip tests), and unit tests of the Fresnel
  and thin-film reflectances (a film of no thickness is the bare interface, a quarter-wave coating
  of index √n cancels reflection), the sheen's albedo, both materials' shading and saving, and the
  glTF reader and mesh.

### Changed

- **The torture test** wears the new materials: the UV-grid ball has a clear coat (in place of its
  specular highlight), the yellow roll is velvet with a sheen (in place of its glossy reflection), a
  soap bubble floats left of the teapot, and the seven glTF spheres stand on the mirror frame in their
  own materials. Its reference render, README preview and full-size image are regenerated. Its
  160×120 render casts 0.84% fewer rays than 0.27.1's (the coat and sheen replace a highlight and a
  reflection; the bubble adds refraction rays).
- **A `combine` texture** takes one texture as well as several (a single texture tinted by its
  `color`).

## [2026-alpha-0.27.1] - 2026-12-06

Engines that hang no longer stall a render. Until now the master learned an engine was gone only
when its connection closed, so an engine that hung, or a machine that dropped off the network,
kept its tile forever. Now heartbeats go both ways when the line is quiet, and the master drops an
engine it hears nothing from for 30 seconds (`--heartbeat`), handing its tiles to the others; and
each tile has a time limit, at least 60 seconds or 10 times what the slowest tile so far took
(`--tile-limit`), after which another engine traces it. Every image is byte for byte as before.
The full-size torture test came out byte for byte as 0.27's; it took 14,803 CPU-seconds (16
minutes 36 seconds on 16 tasks, at a load of 12 to 16) and cast 1.86 billion rays, against 15,273
CPU-seconds (at a higher load) and 1.86 billion rays for 0.27.

### Added

- **Heartbeats** (`MESSAGE_HEARTBEAT`, `RAY_WIRE_VERSION` 9; `raythrower --heartbeat <seconds>`,
  `CSocketTaskMaster::SetHeartbeat`): the master sends each engine a heartbeat, carrying the
  interval, whenever nothing else has gone to it for a sixth of the heartbeat time (and one as soon
  as it connects), and drops an engine it has heard nothing from for the whole time, closing its
  connection so its tiles go back to the queue. An engine sends its own heartbeats as often from a
  thread of its own (`CSocketTaskSlave`), even while it traces, so a busy engine is never taken
  for a lost one (it now reads and sends through streams of its own, as the master does); while it
  waits for work it gives up on a master silent for as long, so an engine whose master has vanished
  exits instead of waiting forever. The master's heartbeat thread reports a dropped engine itself,
  without waiting for its reader to see the line close.
- **A time limit on each tile** (`raythrower --tile-limit <seconds>`, `CTaskMaster::SetTileLimit`;
  on for engines, off for threads): a tile not back within the larger of the limit (60 seconds
  unless set) and 10 times what the slowest tile so far took for its size goes back to the front
  of the queue for another task, for an engine that still answers but never sends its tile. The
  master keeps track of which pixels are in, so if the first engine's pixels come first after all
  they are used, and a tile that comes in twice counts once. raythrower says how many tiles timed
  out.
- **Hang checks in `engine_churn`**: an engine that goes silent without disconnecting (no tile
  limit, so only its missed heartbeats can free its tile) and one that keeps its heartbeats going
  but never sends its tile back (its tile times out, and it isn't dropped) must leave the image
  exactly what threads make.

## [2026-alpha-0.27] - 2026-12-06

A denoiser, and renders that survive a crash. The camera's new `denoise` smooths the grain a few
rays a pixel leave once the image is traced, with Ray's own edge-avoiding wavelet filter guided by
0.26's passes, so a render needs fewer rays a pixel for the same look. `--checkpoint <file>` keeps
every finished tile in a file as it comes in, and a render that is stopped or crashes picks up from
it, coming out byte for byte as one traced in one go, on threads or networked engines. Scenes
without `denoise` render byte for byte as before; of the reference renders only the torture test's
changes, where the denoiser runs at half strength. Its full-size image took 15,273 CPU-seconds (19
minutes 44 seconds on 16 tasks of the shared 16-core machine, at a load of 5 to 25, some of it
other builds) and cast 1.86 billion rays, against 14,876 CPU-seconds and 1.86 billion rays for
0.26: the denoiser casts no rays and takes a second or two on the master.

![The full-size torture test at 0.26 and 0.27](docs/images/changelog/torture-denoise-full.png)

A part of the full-size image at full size. Look at the haze over the mirror wall and the frosted
patches, whose speckle is smoothed, while the frame's edges, the letters and the checks stay sharp.

![The torture test's reference render at 0.26 and 0.27](docs/images/changelog/torture-denoise.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the speckle in the haze
and on the glossy surfaces is softer at 0.27; nothing else moves.

![The denoise test without and with the denoiser](docs/images/changelog/denoise-test.png)

The new denoise test, `soft_test.ray` with only four random rays a pixel, without the denoiser
(left) and with it (right) at twice its size: the soft shadows, frosted glass and glossy spheres
lose their grain; the checks and the outlines of the boxes and spheres stay sharp. With so few rays,
what a mirror or a frosted pane shows is softened too (a smaller `color` keeps more of it).

### Added

- **A denoiser** (`denoise` on the camera, `CDenoise`): `{ "strength": 1, "levels": 4, "color":
  0.25 }`. Once every tile is in, the master runs an edge-avoiding a-trous wavelet filter (Dammertz
  et al., 2010) over the linear colors, before the bloom: `levels` rounds of a 5×5 B3-spline blur
  whose taps are twice as far apart each round. A tap counts for less as its normal, depth and
  albedo differ from the pixel's, and as its color does (colors scaled by the camera's exposure and
  compressed to 0..1, `color` apart counting for about a third, the allowance halving each round).
  Colors are divided by their albedo before and multiplied back after, so the light on a surface is
  smoothed and its texture isn't; pixels that met nothing blend only with each other. `strength`
  mixes the result with the traced image. The denoiser turns on the scene's `passes`, so tiles
  bring their albedo, normal and depth back with them; it runs on the master alone, so engines and
  threads give the same image. `scenes/README.md` describes it.
- **Checkpoint and resume** (`raythrower --checkpoint <file>`, `CTaskMaster::SetCheckpoint`): every
  tile that comes in is added to the file, flushed, as the wire's pixels message (exact doubles,
  its passes and ray counts too) after a header naming the scene (a 64-bit FNV-1a hash of its
  compact JSON, files and all) and the image's size. Run again with the same file, the master reads
  the tiles back, ignores a tile cut short at the end (a crash while writing), writes the file
  afresh, and queues only what is missing, splitting a part-done tile into the quarters the end of
  a trace makes, so the image and its ray counts come out as one traced in one go. A checkpoint of
  another scene or size is refused, not used or deleted; raythrower deletes the file once every
  image is written. `--stop-after <tiles>` stops a trace part way, as if it crashed, for testing.
- **A denoise test** (`scenes/denoise_test.ray`, `render_denoise`, `roundtrip_denoise_test` and
  `network_denoise`).
- **Checkpoint tests** (`checkpoint_threads`, and `checkpoint_network` with engines, the denoiser
  and an OpenEXR file): a render stopped twice, its checkpoint cut short by garbage on its end, and
  refused at another size, then finished, must match one traced in one go byte for byte, OpenEXR
  file and ray counts included.

### Changed

- **The torture test denoises at half strength** (`"denoise": { "strength": 0.5 }`), so the speckle
  the adaptive sampler leaves in the haze, glass and glossy surfaces is smoothed. Its reference
  render is regenerated (`tests/reference/renders.tar.gz`, `torture_test.raw` only, and the new
  `denoise_test.raw`), with the README's previews. The denoiser casts no rays, so its ray counts
  are unchanged.

## [2026-alpha-0.26] - 2026-12-05

Things move while the shutter is open, and images come out with the passes a denoiser reads. Each
camera sample is now traced at its own time in the shutter, a pixel's samples spread over it in
equal shares; the camera can `move` over that time, and a new `moving` object holds objects that
move and turn, so a rolling ball streaks and its shadow streaks with it. `--exr` writes an OpenEXR
file of the linear colors with albedo, normal and depth layers, which networked engines send back
with their tiles exactly as threads make them. Scenes where nothing moves render byte for byte as
before, and every reference render but the torture test's is unchanged. The torture test gains a
red-and-white ball rolling in front of the gold torus. Its full-size image took 14,876
CPU-seconds (18 minutes 14 seconds on 16 tasks of the shared 16-core machine, at a load of 5 to 20) and
cast 1.86 billion rays, against 15,023 CPU-seconds and 1.84 billion rays for 0.25.

![The full-size torture test at 0.25 and 0.26](docs/images/changelog/torture-motion-blur-full.png)

A part of the full-size image at full size: the ball rolling to the right in front of the gold
torus, streaked by its motion, its checks smeared along its path and turning as it rolls.

![The torture test's reference render at 0.25 and 0.26](docs/images/changelog/torture-motion-blur.png)

The reference render (160×120, 25 samples a pixel) at three times its size. Look in front of the
gold torus, where the ball is a pink streak. Everything else is the same picture, its speckle
moved a little where bounce and reflection rays now find the ball.

![The full-size torture test's passes](docs/images/changelog/torture-passes.png)

The full-size torture test's OpenEXR file, its four layers at half size: the colors, the albedo
(each surface's own color, before light), the normal (x, y and z as red, green and blue, from -1
to 1) and the depth (nearer is lighter; the sky has none).

### Added

- **Motion blur.** Each camera sample is traced at a time in the shutter, 0 when it opens and 1
  when it closes (`CRay::ShutterTime`): a pixel's numbered samples take one each of as many equal
  shares of the shutter, in an order shuffled for the pixel, so the time has nothing to do with
  where a sample falls in its pixel or its wavelength; a sampler that doesn't number its samples
  takes a time hashed from the sample. The tile tracer sets the time for its thread
  (`RayMotion::Time`) before it traces a sample, so every ray made from it (reflections,
  refractions, shadows, bounced light, haze) is traced at the same time, on threads and engines
  alike. A scene where nothing moves traces every ray at time 0, as before.
- **A moving camera** (`move` in the camera): how far it moves over the shutter. Each camera ray
  starts from where the camera is at its time, looking the same way.
- **Moving objects** (`moving`): `objects` that `move` and `turn` (degrees about x, then y, then
  z) about a `pivot` (the middle of their bounds unless given) over the shutter, where the scene
  gives them being where they are when it opens. The objects are copied `steps` times (32 unless
  given, up to 1024), each copy placed where they are at the middle of its share of the shutter,
  and a ray meets the copies for its time. Each copy is a real object where it is (a new
  `CObjects::Place` moves spheres, boxes, planes, cylinders, cones, triangles, csgs, every shape
  worked out in a frame of its own, and moving objects themselves), so it shades, casts shadows,
  reflects and refracts exactly as one standing still; its textures move and turn with it (its
  texture frame moves). Meshes (with text, extrusions, sweeps and neon) and lights can't move yet,
  and a glowing object inside a `moving` one doesn't light the scene. `ray-editor` draws the
  objects where they are when the shutter opens. `scenes/README.md` describes both.
- **OpenEXR output** (`raythrower --exr <file>`, `CImageExport::WriteExr`): the linear colors as
  32-bit float `R`, `G` and `B`, and the layers `albedo.R`, `.G`, `.B`, `normal.X`, `.Y`, `.Z` and
  `depth.Z`, in one scanline part, ZIP compressed sixteen lines at a time with Ray's own deflate
  encoder (a block that doesn't shrink is kept as it is). OpenEXR 3.1 (through ImageMagick) and
  ffmpeg read it, matching the PNG.
- **Passes** (`settings.passes`, which `--exr` turns on for its render): every camera sample's
  first surface records its albedo (each material's color, `CMaterial::AlbedoAt`, by its influence:
  diffuse, mirror, glass, metal and regolith; 0 for what only glows or adds a highlight), its
  shading normal (after any bump map) and its distance from the camera, in `CObjects::BaseShade`.
  Each tile averages them over its pixels' samples in fixed point (so a different split of the
  image can't change them), albedo and normal over all samples (0 where a sample met nothing) and
  depth over those that met a surface (1e10 where none did), and sends them after its colors.
- **A motion test** (`scenes/motion_test.ray`, `render_motion`, `roundtrip_motion_test` and
  `network_motion`): a red ball sliding, a blue checkered ball rolling (its solid checks turning
  with it) and a yellow bar spinning about its middle, each with its shadow, at 16 rays a pixel.
  Its reference is in the README's expected output.

  ![The motion test standing still and moving](docs/images/changelog/motion-test.png)

  The motion test at twice its size, with nothing moving (left) and with the motion (right).
- **The torture test has a rolling ball** (a `moving` sphere that moves 0.6 and turns 98 degrees,
  so it rolls). Its `render_torture` reference and README preview are regenerated
  (`tests/reference/renders.tar.gz`, `torture_test.raw` and the new `motion_test.raw` only; every
  other reference is byte for byte the same). Its ray counts at 160×120 grew 0.16% against 0.25, and
  `tests/reference/torture_ray_counts.json` now holds 0.26's.
- **Tests:** `format_test` checks placements, moving objects' steps, bounds, saving and errors, the
  textures moving with them, the spread of a pixel's shutter times, a moving camera, the OpenEXR
  file read back value for value and the passes of a traced tile. `network_exr_motion` and
  `network_exr_materials` render with threads and with engines and need the OpenEXR files byte for
  byte the same. `image_output` checks the OpenEXR file against the raw image with
  `tools/check_image.py --exr`, which reads it with Python's own zlib.

### Changed

- **The wire** (`RAY_WIRE_VERSION` 8): with the scene's `passes` on, a tile's pixels message carries
  seven more doubles a pixel, its passes, after its colors.
- **The roadmap** marks 0.26 done, and the release gallery has 0.26.
- **The roadmap** adds 2026-alpha-0.27.1: a time limit on each tile and a heartbeat between the
  master and its engines, so an engine that hangs without closing its connection can't stall a
  render. It explains why this beats moving the work queue to a message broker such as NATS. The
  release gallery's "Coming releases" list has it too.

## [2026-alpha-0.25] - 2026-12-02

Textures stop aliasing in the distance, and what a change costs in rays shows before it merges.
A new setting, `settings.textureFiltering`, has each ray carry a footprint, a cone that widens with
the distance from the camera and through reflections and refractions, and checker and image
textures average over the patch of surface it covers: checkers by an exact box filter, images
through mipmaps. Only the torture test and a new filtering test turn it on, so every other scene
renders byte for byte as before. A new check compares the small torture render's ray counts with
the last release's and fails when they grow by more than 1%; like the torture render it runs on
pico-dev with the full preset, never on the CI runners. The full-size torture test took 15,023
CPU-seconds (22 minutes 42 seconds on 16 tasks of the shared 16-core machine, at a load of 10 to
30) and cast 1.84 billion rays, against 15,301 CPU-seconds and 1.86 billion rays for 0.24, likely
because the adaptive sampler settles a little sooner on the smoother distant floor.

![The full-size torture test at 0.24 and 0.25](docs/images/changelog/torture-texture-filtering-full.png)

A part of the full-size image at full size. At up to 100 samples a pixel the floor barely aliased
before; look at the checks toward the horizon at the left edge, whose black and white now blend a
little sooner.

![The torture test's reference render at 0.24 and 0.25](docs/images/changelog/torture-texture-filtering.png)

The reference render (160×120, 25 samples a pixel) at three times its size. Look at the checkered
floor toward the horizon, whose checks now fade to an even gray instead of breaking into a speckle
of black and white, and the checkered pillar at the back left. Nearby checks and the noise
textures (the teapot, the marble) are unchanged.

### Added

- **Texture filtering** (`settings.textureFiltering`, off by default). Each camera ray now carries
  a footprint: it starts at the camera and widens by the angle one pixel takes up, and a reflected,
  refracted or bounce ray starts as wide as its parent had grown where it was made. When the
  setting is on, a shaded point measures the patch of surface the footprint covers, stretched
  along the ray's direction by how obliquely it meets the surface (at most 16 times), in surface
  coordinates and in texture space, by stepping each way across it. Checker textures average the
  two colors over a box that size with an exact integral of the checks, on the surface or, for
  `solid` checkers, in space. Image textures look up a footprint wider than a pixel of the image in
  its mipmaps, the image halved again and again in linear color (after the sRGB curve for `srgb`
  images), blending bilinearly within the two levels nearest the footprint's width and between
  them. The mipmaps are made the first time a filtered lookup needs them and shared by every
  texture using the image. Other textures, light filters and bump maps' own lookups are unchanged.
  The footprint is measured only when a filtering texture asks for it: the small torture render
  takes about 1.5% longer with the setting on and casts 0.01% more rays (weighted light picks
  follow the colors). `scenes/README.md` describes the setting.
- **The torture test filters its textures.** Its `render_torture` reference and README preview are
  regenerated (`tests/reference/renders.tar.gz`, `torture_test.raw` only; every other reference is
  byte for byte the same).
- **A filtering test** (`scenes/filtering_test.ray`, `render_filtering` and `network_filtering`): a
  fine checkered floor running to the horizon, a far wall tiled with the UV grid image, an image on
  a sphere and solid checks on another, at one ray a pixel so that aliasing would show. Its
  reference is in the README's expected output.

  ![The filtering test without and with texture filtering](docs/images/changelog/filtering-test.png)

  The filtering test at twice its size, with the setting off (left) and on (right). Look at the
  floor past the spheres and the far wall: the moiré and the scattered white grid lines are gone.
- **A ray-cost check** (`tools/ray_cost.py` and the `ray_cost_torture` test). `render_torture` now
  writes its ray counts (`--stats-json`), and the check prints each kind beside the last release's
  counts, kept in `tests/reference/torture_ray_counts.json`, and fails when the total grows by more
  than 1% (`--tolerance`). Both tests are labelled `torture`, so the CI runners leave them out and
  the full preset runs them on pico-dev before every merge. Each release records its own counts as
  the new baseline (`--update --release <version>`); this one's are 2026-alpha-0.25's.

### Changed

- **The roadmap** marks 2026-alpha-0.25 done.

## [2026-alpha-0.24] - 2026-12-01

Bounce light and lathes get cheaper. The objects method of bounce light now sizes up nearby
objects by their bounding boxes instead of the spheres round them, so the space beside a long
object such as the mirror wall no longer counts as inside it: the torture test casts 31% fewer
bounce rays. A lathe's hits are found by a Newton search that stops once it is close and leaves
the last digits to the polishing step it already had, which leaves every image byte for byte the
same. On the torture test at 240×180 the two together cut its CPU time by 11% (1,118 to 991
CPU-seconds); the lathe change alone takes 8% and makes the lathe test 41% faster. Only the two
scenes that use the objects method change, and only in their noise: the torture test and the
bounce test. The full-size torture test took 15,301 CPU-seconds (28 minutes 35 seconds on 16 tasks
of the shared 16-core machine, at a load of 14 to 37) and cast 1.86 billion rays, against 16,420
CPU-seconds and 2.06 billion rays for 0.23. (A first render, while other projects' tests held the
load at 85 to 110, took 16,711 CPU-seconds: contention inflates CPU time too.)

![The torture test's reference render at 0.23 and 0.24](docs/images/changelog/torture-bounce-boxes.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same picture, the
speckle moved around (RMS difference under one level in 255, with no change in brightness). Look
round the mirror wall and the plinths in front of it, which now gather from the wall with a
quarter of the rays.

### Changed

- **Bounce light sizes up nearby objects by their bounding boxes** (the `"objects"` method of
  `settings.indirect`). An object's share of a point's view was the cone of its bounding sphere,
  and a point inside that sphere counted as inside the object, so it was gathered from over the
  whole half above the point with four times `samples` rays. For a long object, such as the
  torture test's 15-wide mirror wall, that sphere holds much of the scene. Now an object's share is
  the narrowest cone about the line to its bounding box's middle that holds the whole box; only a
  point inside the box gets the four times the rays, and an object whose cone would be half the
  view or more is gathered over the half above the point with `samples` rays. The cone is never
  wider than the sphere's, which also changes which objects are the nearest `objects`. Light is the
  same on average; noise moves. The torture test at 240×180 casts 31% fewer bounce rays and 10%
  fewer rays in all. `scenes/README.md` describes it. The `render_bounce` and `render_torture`
  references (`tests/reference/renders.tar.gz`, `bounce_test.raw` and `torture_test.raw` only;
  every other reference is byte for byte the same) and their README previews are regenerated.

  ![The bounce test's reference render at 0.23 and 0.24](docs/images/changelog/bounce-boxes.png)

  The bounce test at three times its size: the same light, a different speckle.
- **A lathe's hits are found by a Newton search that stops early.** Each root of a piece's
  polynomial was bisected to neighboring doubles before the Newton steps on the ray and the profile
  together polished it. `CLocalShape::PolynomialRoots` takes a tolerance now: with one, each root
  (and turning point) is found by Newton's method kept inside its bracket and stops within the
  tolerance, about 1e-10 for a lathe's hits, and the polishing takes it the rest of the way. Every
  image is byte for byte the same (the lathe and torture renders, and the benchmark's MD5s). The
  lathe test takes 41% less CPU (5.2 to 3.0 CPU-seconds at 320×240) and the torture test 8%. The
  torus, blob and a lathe's nearest-point search still bisect to rounding. `format_test` checks
  that roots found with a tolerance are within it, close roots included.
- **The roadmap** marks 2026-alpha-0.24 done.

## [2026-alpha-0.23] - 2026-12-01

Lights get cheaper. A shaded point no longer casts shadow rays at lights that can't add anything
to it, which leaves every image byte for byte the same. A new setting, weighted light sampling,
lets a scene pick a few of its lights at each point by how much each is likely to add. The
torture test switches to it and picks two of its seven lights a point. Every other scene still
traces every light and renders exactly as before. The full-size torture test took 16,420
CPU-seconds (22 minutes 45 seconds on 16 tasks of the shared 16-core machine, at a load of 15 to
24) and cast 2.06 billion rays, against 31,127 CPU-seconds and 4.66 billion rays for 0.22.1.

![The full-size torture test at 0.22.1 and 0.23](docs/images/changelog/torture-light-sampling-full.png)

A part of the full-size image at full size. The two look the same: the light's brightness is
unchanged, and at up to 100 samples a pixel the noise from picking lights averages out. Look at
the soft shadows under the torus and the spring, which come from different picks in every sample.

![The torture test's reference render at 0.22.1 and 0.23](docs/images/changelog/torture-light-sampling.png)

The reference render (160×120, 25 samples a pixel) at three times its size: the same picture, with
the speckle moved around. The reference render and its README preview are regenerated.

### Added

- **Weighted light sampling** (`settings.lightSampling`, `{ "method": "weighted", "picks": 2 }`):
  each shaded point is lit by `picks` of the scene's lights and glowing objects instead of all of
  them, each picked with a chance that follows a guess at how much it adds there (its unshadowed
  light toward its middle times the cosine; for a glowing object its glow times the solid angle it
  fills), with a tenth of the chance shared evenly so no light is ever left out. A picked light is
  shaded as before and divided by its chance, so the light is the same on average; a light picked
  twice is shaded once. A point with no more lights that can reach it than `picks` traces them
  all. `{ "method": "all" }`, the default, traces every light as before; scenes that leave the
  setting out are unchanged. The picks come from each ray's own sample point, so threads and
  networked engines give the same image. On the torture test at 240×180, two picks cut its rays
  by another 35% and its CPU time by about 20% (1,222 to 974 CPU-seconds, the two builds back to
  back). Documented in `scenes/README.md`; `format_test` checks that `"all"` and enough picks
  trace exactly what every light does, that two picks give the same light on average, and the
  setting's errors.
- **A roadmap** (`docs/roadmap.md`): 2026-alpha-0.23 makes lights cheaper (skipping the shadow
  rays a light can't use, then many-light sampling), and 2026-alpha-0.24 to 0.34 take up the
  rest of a survey of the feature set, at most two items a release: performance, rendering
  quality, scene and format features, and tooling, each item with its reason and rough cost. The
  release gallery's "Coming releases" list (`docs/gallery/index.html`, `docs/gallery/README.md`)
  shows every step. No code or image changes.

### Changed

- **Shadow rays a light can't use are skipped.** A shaded point casts no shadow ray at a light
  that would add nothing to it: one outside a spot light's cone (or black through its filter or
  tint), behind the side of the surface the viewer sees for every material there that takes light,
  or on a material no light shades directly (mirrors, metals, glass, glows, ambient). Materials say
  which with a new `CMaterial::LitFrom`, worked out exactly as their `GetColor`. The haze's shadow
  rays skip a spot light's dark side too, and the sky's shadow rays are skipped where no material
  is lit by the sky. Every image is byte for byte the same (the benchmark's MD5s and every
  reference render); the torture test at 240×180 casts a third fewer rays and takes 28% less CPU
  (1,667 to 1,195 CPU-seconds). See `docs/performance.md`.
- **The torture test uses weighted light sampling** with two picks. Its reference render, README
  preview and full-size image are rendered again.

## [2026-alpha-0.22.1] - 2026-11-30

The torture test is tuned after 0.22: its haze no longer scatters light (a fifth of its rays went
into the haze's shadow rays), its mirror frame is pale pine so the neon wave's light shows on it,
and the wave is brighter, with no red in its color so its core stays cyan. Its full-size image is
rendered again. Every other render is byte for byte the same. A test that could fail on a busy
machine is fixed.

![The top of the full-size torture test at 0.22 and 0.22.1](docs/images/changelog/torture-0.22.1-full.png)

The top of the full-size image, at full size. Look at the wave and the frame behind it: walnut
under a faint white-cored wave before, pine washed in cyan light after; the halos round the lights
are gone. The full-size image took 31,127 CPU seconds (64 minutes on 16 tasks of the shared
16-core machine, which was running other jobs at a load of 35 to 50 the whole time, so the CPU
time is inflated by contention and doesn't compare with 0.21.6's 24,296). It cast 4.66 billion
rays, none of them into the haze (a quarter of 0.22's were).

### Changed

- **The torture test's haze no longer scatters light** (`scenes/torture_test.ray`: its haze loses
  `scatter`, `steps` and `depth`), to keep its render time down. Its shadow rays into the haze
  were over a fifth of every ray it cast. The haze still thins with height and fades the far floor
  and the horizon; the neon wave, the lantern and the bloom stay. Halos in haze are shown by
  `scenes/glow_test.ray` (`render_glow`), which doesn't change. The `render_torture` reference
  (`tests/reference/renders.tar.gz`, `torture_test.raw` only; every other reference is byte for
  byte the same) and its README preview are regenerated.

  ![The torture test's reference render at 0.22 and without scattering in its haze](docs/images/changelog/torture-no-scatter.png)

  The 160×120 reference render, shown at 3×. Look at the speckle round the lights and over the
  mirror wall, the haze's single scattering step, which is gone; the image is otherwise a little
  darker (a mean of 3.0 levels in 255, 16 at most), the light the halos added.

  At 160×120 (`render_torture`'s size and 5×5 sampler) on 16 tasks, Release build, the mean of two
  runs each (wall clock, scene loading included):

  | | Rays cast | Haze shadow rays | Time |
  |---|---|---|---|
  | Before (0.22) | 60,397,734 | 13,330,552 (22.1%) | 32.3 s |
  | After | 47,067,182 | 0 | 27.7 s (−14%) |

  The full-size `docs/images/torture_test.png` is rendered again for this release (above).
- **The torture test's mirror frame is pine, and its neon wave is brighter, so the wave's light
  shows on the frame.** The neon always lit the frame (a glowing object with `samples` lights every
  surface it can see), but too faintly to see on walnut: the wave is a thin tube (radius 0.035)
  0.38 in front of the frame, and at intensity 4 it added about 0.02 to 0.06 in green and blue to a
  dark red-brown face the other lights had at 0.3 to 0.5, a 5 to 15% tint. The frame now takes the
  `pine` preset (its texture's scale, origin, axis and turbulence and its bump are unchanged) and
  the wave goes from intensity 4 to **8**, leaving its place and color as they were: a clear wash of
  its light round the wave on the pale wood, green-tinged where cyan light meets pine, without
  bloom reaching the RAY letters. The tube's core clipped to white (its red, 0.2 × 8, is past 1)
  with cyan at its edges, until the next entry took its red out. `format_test` checks that a neon tube 0.1 in front of a white wall lights
  it as the line-light integral says (brightly, over 1) and, without `samples`, not at all. The
  `render_torture` reference (`torture_test.raw` only) and its README preview are regenerated.

  ![The torture test's reference render with the walnut frame and with the pine frame and brighter wave](docs/images/changelog/torture-neon-pine.png)

  Look at the frame's top bar round the wave.

- **The torture test's neon wave has no red in its color** (`[0.0, 0.85, 1.0]`, from
  `[0.2, 0.85, 1.0]`), so its core stays cyan instead of clipping to white. At intensity 8 its red
  was 1.6 at the core, well past 1; even at 0.1 it was still 1.65, since the core picks up about 0.8
  in red from the scene's other light, so the red goes to 0, leaving the core at about 0.8 in red
  against 7 in green and 12 in blue: a pale cyan line with deeper cyan edges. Its light on the frame
  is a little less yellow. The `render_torture` reference (`torture_test.raw` only) and its README
  preview are regenerated.

  ![The torture test's reference render with the neon's red at 0.2 and at 0](docs/images/changelog/torture-neon-cyan.png)

  Look at the wave over the frame: white with cyan edges before, cyan after.

### Fixed

- **`editor_logic` could fail on a busy machine** (`tests/editor_test.cpp`). Its check that
  stopping a render straight after starting it leaves no finished image started a 400×300 render,
  which a slow or loaded runner could finish before the test called `Stop`; then the job was,
  rightly, done, and the check failed. It did once, on macOS in CI, for the 0.22 merge. The render
  is now 4000×3000, which can't finish in that time; it stops at once, so the test takes no longer.
  `CRenderJob` itself was right and is unchanged.
- `.claude/` (Claude Code's worktrees and local settings) is ignored by git.

## [2026-alpha-0.22] - 2026-11-30

Things glow: any object can give off light of its own and, with `samples`, light the scene as a
light of its own shape, with soft shadows; neon tubes are a new object; haze scatters light into
halos and beams; and the camera can bloom. Every existing render is byte for byte the same but the
torture test, which shows all four off (its `render_torture` reference changes), and the new
`render_glow`. The wire version goes to 7 for two new kinds of shadow ray.

![A night street lit by neon, glowing letters and a lamp, without and with the haze's halos and bloom](docs/images/changelog/glow-halos-bloom.png)

`scenes/glow_test.ray` at 320×240. Left, the glow alone: the neon ring and bolt, the letters and
the lamp's ball light the wall, the floor, the box and the mirror ball (their shadows are soft, the
shape of what casts them). Right, as the scene is saved: the mist scatters their light into halos
and the bloom spreads the brightest light round the tubes and the ball. Look at the lamp.

### Added

- **`glow` material** (`core/src/GlowMaterial.cpp`): a surface that gives off light, `color`
  times `intensity` (both maps; intensity 0 to 1,000,000), seen whatever lights it, on any object.
  `edge` (0 to 1) dims it toward the outline, as gas in a glass tube is brightest down the middle.
  With `samples` (1 to 256) the object becomes a light: every surface is shaded from it directly
  by that many shadow rays aimed at it, each taking the glow it meets, so a glowing shape of any
  form lights the scene as itself and casts soft shadows. Its light is radiance: a glow filling
  solid angle Ω gives a matte surface the light of a lamp of its color times Ω/π, so it weakens
  with distance as a real lamp does. Bounce light no longer gathers what such an object already
  gave directly. Without `samples` it lights the scene through bounced light only, as `ambient`
  does.
- **Aiming at a shape** (`CObjects::AimAt`, `AimWeight`): how a glowing object spreads its shadow
  rays. Anything bounded takes the cone of its bounding ball; a sphere the exact cone it fills; a
  round sweep or neon tube is sampled as a line light (a piece picked by the angle it fills, then
  equiangular along it, then across its width); a mesh mixes its bounding cone with points on its
  faces by area (one-sample multiple importance sampling, the balance heuristic), so a glowing
  panel lights what is near it without noise. `format_test` checks a glowing ball against
  (R/d)² face on and the cosine aside, a glowing cube against its form factor (within 3%), a tube
  against the integral of a line light (within 2%), that what stands in the way shadows, and that
  bounce light doesn't count a glow twice.
- **`neon` object** (`core/src/Neon.cpp`): a glowing tube along a path, a round `sweep` that
  wears its own `glow` (default neon red-orange, radius 0.03, 8 samples, edge 0.5) and lights the
  scene as a line of light. It takes the sweep's `path`, `smooth`, `closed`, `segments`, `steps`
  and `capped`, and the glow's `color`, `intensity`, `samples` and `edge`. `ray-editor` can add one.
- **Light scattered by haze**: `haze` gains `scatter` (its albedo, 0 to 1; default 0, off),
  `anisotropy` (the Henyey-Greenstein g, -0.95 to 0.95), `steps` (points along a ray, default 8)
  and `depth` (how deep in mirrors and glass rays still gather it; default every ray). Along each
  ray, light from every light and glowing object that reaches a point in the haze is scattered
  toward the eye: halos round lamps, beams from spots, shadows through the mist. Points crowd
  toward lights that fade and glowing objects (equiangular sampling) and follow the haze for
  sunlight and lights that don't fade; in mist thinning with height they come from the closed-form
  inverse of its optical depth. `format_test` checks the phase function sums to 1, the inverse,
  sunlit haze against its exact value, a lamp's halo against the integral (within 1%), that a
  shadowed path scatters nothing, round trips and refusals.
- **Bloom** (`core/src/Bloom.cpp`): the camera's `bloom` (`strength`, `radius` as a share of the
  image's width, `threshold`) spreads what each channel has above the threshold over a narrow and
  a wide Gaussian (the film's spread, `CFilmColorModel::Spread`), keeping every bit of the light.
  The master applies it to the whole image once it is traced, before the color model, so engines
  and threads give the same bytes. `format_test` checks the energy, the spread, its symmetry, that
  far pixels and an image below the threshold are untouched, the camera's round trip and copy, and
  the refusals.
- **Two kinds of shadow ray** counted apart: `shadowGlow` (at glowing objects) and `shadowHaze`
  (from points in the haze to lights).
- **`scenes/glow_test.ray`** and its tests: `render_glow` (160×120), `roundtrip_glow_test`,
  `network_glow` (engines match threads byte for byte) and `ray_counts_glow` (and the same ray
  counts).

### Changed

- **The torture test** gains a cyan neon wave over the mirror frame and a glowing box lantern on
  the checker column, each a light with one shadow ray, haze that scatters a little (`scatter`
  0.3, one step, the camera's rays and one mirror deep) and a touch of bloom. The 160×120
  reference renders in 24 s on four cores, from 17 s. The reference render, README preview and
  full-size image are regenerated. The full-size image took
  9,501 CPU seconds (52 minutes on four cores of a different machine from 0.21.6's 24,296, so the
  two don't compare); a quarter of its rays are the haze's shadow rays and a tenth the glows'.

  ![The torture test's reference render before and after](docs/images/changelog/glow-torture-test.png)

  The reference render at twice its size. Look above the RAY letters for the neon wave and its
  light on the frame and the letters, and at the top of the checker column for the lantern.

  ![The top of the full-size torture test before and after](docs/images/changelog/glow-torture-full.png)

  The full-size image's top, at full size: the neon wave over the frame and the lantern lighting
  the top of the column.

- **Wire version 7** (`RAY_WIRE_VERSION`): the pixels message carries the two new ray kinds.
- `README.md`, `scenes/README.md` (the `glow` material, `neon`, the haze's new fields, `bloom`)
  and `editor/README.md` describe them; `tests/reference/renders.tar.gz` gains `glow_test` and a
  new `torture_test`, and the README's expected-output images are regenerated
  (`tools/render_previews.py`).

## [2026-alpha-0.21.6] - 2026-11-22

The ground of Tranquility Base gets its color: an albedo texture made from the LROC orthoimage of
the site, the sunlight's shading divided out, mottled down to centimeters and roughened with
pebbles; AS11-40-5927 and its baked surroundings are rendered again on it. Ray gains a `combine`
texture and an optional Oren-Nayar term for `regolith`. Every other render is byte for byte the
same but the torture test, whose lump of regolith shows both off (`render_as11_40_5927` and
`render_torture` references change).

### Added

- **`combine` texture** (`core/src/CombineTexture.cpp`): two or more textures of any kind made one,
  `"mode": "multiply"` (the default: channel by channel, so noise can mottle an image) or `"add"`
  (each times its entry in `weights`, as for layering bump heights), the result times `color`
  (default white), which scales a 0 to 1 texture to the albedo wanted. Combines nest, and presets
  inside stay presets when saved. `format_test` checks the product, the weighted sum, the color, a
  product of real patterns at 200 points, round trips and the refusals.
- **Oren-Nayar for `regolith`**: `"orenNayar"` (roughness in radians, 0 to 1.5; default 0, off)
  blends Oren and Nayar's qualitative rough diffuse term, scaled to 1 lit and seen straight on as
  the Lommel-Seeliger term is, into the material by `"orenNayarWeight"` (default 0.65). It darkens
  the soil lit and seen from the side and brightens it toward the light. Off, the material takes
  exactly its old path (every regolith render without it is byte-identical) and saves no new
  fields. `format_test` checks it against the formula, its share, backscatter, Lambert away from the
  light, the round trip and the refusals.
- **`tools/geotiff_albedo.py`** makes an albedo texture for a terrain mesh from an orthoimage
  (PDS3 or GeoTIFF; it reads only the rows it needs, so a partial download of a 944 MB product
  works) and the DTM under it: it samples both on the texture's grid, divides out the
  Lommel-Seeliger shading of the DTM under the orthoimage's sun (`--sun`, or `--fit-sun` to find
  it), fills in pixels on slopes turned away from that sun, divides by a broad Gaussian blur
  (`--highpass`), paints over a lander and its shadow (`--mask-lander`), takes out seams between
  image strips (`--destripe`) and fades to the mean where the image has no data. It writes 8-bit
  linear gray with mean 128. Needs numpy and Pillow (the blur is an FFT; no SciPy).
- **`geotiff_terrain.py --uv-extent METERS`** writes texture coordinates mapping the square ±METERS
  about the center onto an image, north at the top. Positions, normals and triangles are
  unchanged: without it the meshes come out byte for byte as before.
- **The albedo of Tranquility Base** (`scenes/terrain/apollo11_inner_albedo.png`, 1024×1024 over
  ±300 m, 59 cm a pixel, from the 50 cm orthoimage `NAC_DTM_APOLLO11_M150361817_50CM`; and
  `apollo11_outer_albedo.png`, 2048×2048 over ±2.4 km, 2.3 m a pixel, from the 2 m one, which
  covers 73% of that square; 2.2 MB together; NASA/GSFC/ASU, public domain, see `NOTICE`). The
  orthoimage's sun had to be found: fitting the DTM's shading to the image's detail puts it 23° up
  in the west (azimuth 270, correlation 0.56; the east, which the frame's sub-solar azimuth seemed
  to say, correlates at −0.52). The shading divided out at that sun (pixels under 0.3 of flat
  ground's, 0.1% of them, filled in), then an 80 m blur (300 m outside), leaves the bright blast
  zone round the LM, ejecta halos and dark patches, within ±25% of the mean (1st to 99th
  percentile). The LM and its 17 m shadow are painted over (the scene has its own LM), and the
  outer texture is destriped of a seam 1.15 km west. The meshes now carry texture coordinates.

  ![The LROC orthoimage around the LM, de-shaded, and as the tinted texture](docs/images/changelog/lroc-albedo.png)

  The inner ±300 m: left the orthoimage (sun from the left), middle with the shading divided out
  (both stretched for show), right the texture tinted as the scene uses it (×2.7 for show). Look
  at the craters: their sunlit and shadowed walls become even rims, and what is left is albedo,
  the bright halo around the LM in the middle and the crater ejecta.

### Changed

- **AS11-40-5927 and the surroundings on the albedo** (`tools/make_eagle_scenes.py`,
  `scenes/as11_40_5927_test.ray`, `scenes/terrain/apollo11_bake.ray`,
  `apollo11_surroundings.hdr`). The terrain's regolith `texture` is a `combine` multiplying the
  albedo image by noise at 2 m, 20 cm and 1.5 cm (each about ±7%, ±6% and ±4%; darker patches a
  little warmer, brighter ones cooler) and by a color that makes the mean an albedo in Mare
  Tranquillitatis' warm gray (linear 0.135 : 0.125 : 0.112). The inner ground's bump adds pebbles,
  domes over Voronoi cells 2 to 10 cm across, and fine grain to the undulation; the regolith takes
  35% Oren-Nayar at 0.9 rad. The far ground leaves out the finer layers. The exposure is untouched
  (f/11, 1/250 s, sun 3.6): the albedo's normalization was set so the sunlit ground measures as
  the frame does. The ground in front of the LM is in the blast zone, about 15% brighter than the
  site's mean, so the mean albedo comes out at 0.103 (0.111, 0.102, 0.092) and the ground there at
  about 0.12. The surroundings were baked again with it (12 s, 3.8 MB).

  Measured in linear light at 512×512 (`compare_5927.py`, ratios of luminance Y):

  | Region | NASA Y | 0.21.5 Y | 0.21.6 linear RGB | 0.21.6 Y | 0.21.6/NASA | b/r NASA, 0.21.6 |
  |---|---|---|---|---|---|---|
  | sunlit ground | 0.166 | 0.164 | (0.184, 0.166, 0.139) | 0.168 | 1.01 | 0.88, 0.75 |
  | aft box face | 0.576 | 0.523 | (0.501, 0.526, 0.533) | 0.521 | 0.91 | 1.07, 1.06 |
  | copper Kapton | 0.066 | 0.073 | (0.131, 0.055, 0.015) | 0.068 | 1.03 | 0.28, 0.11 |
  | LM shadow | 0.021 | 0.029 | (0.025, 0.024, 0.023) | 0.024 | 1.18 | 0.60, 0.92 |
  | engine bell | 0.529 | 0.303 | (0.291, 0.297, 0.308) | 0.297 | 0.56 | 1.16, 1.06 |

  The sunlit ground stays on the frame's 0.166 (1%). The shadow comes down from 1.43 to 1.18 of
  the frame's, the darker surroundings bouncing less light into it; the Kapton moves from 1.10 to
  1.03 for the same reason. The ground is now warmer than NASA's print (blue over red 0.75 against
  0.88): the Mare Tranquillitatis tint through Ektachrome comes out browner than the scan.

  ![NASA photograph AS11-40-5927 beside Ray's recreation on the albedo texture at 512×512](docs/images/changelog/as11-40-5927-albedo.png)

  Left, NASA's frame (Neil Armstrong; public domain); right, Ray at 512×512. Look at the ground:
  patches and streaks instead of an even gray, and grain and pebbles in the foreground.

  ![AS11-40-5927 at 512×512 in 0.21.5 and 0.21.6](docs/images/changelog/as11-40-5927-albedo-before-after.png)

  Ray before and after at 512×512: the same LM, exposure and ground brightness in front of it; the
  ground mottled, rough near the camera, brighter in the blast zone round the LM.

  ![render_as11_40_5927 before and after](docs/images/changelog/as11-40-5927-albedo-test.png)

  The test render (128×128).

  ![The baked surroundings of Tranquility Base before and after](docs/images/changelog/panorama-albedo.png)

  The baked surroundings, the band from just above the horizon to 30° below it (tone mapped for
  show): the far ground now has the site's dark and bright patches and craters, where it was an
  even gray with the opposition surge's bright spot; the surge is still there, fainter.
- **The torture test's lump of regolith** is mottled by a `combine` of two noise layers, studded
  with pebbles (a `combine` adding `cells` to its bump) and rough (`orenNayar` 0.9, half and half).
  The reference render, README preview and full-size image are regenerated.
  The full-size image took 24,296 CPU seconds (32 minutes on the shared machine; 0.21 took
  24,137).

  ![The torture test's lump of regolith before and after, at three times full size](docs/images/changelog/torture-regolith-mottled.png)

  The lump at the front right, three times full size. The change is subtle, the lump being dark
  and lit mostly from behind: look for the blotchier, less even surface and the slightly darker
  sides turned away from the lights.
- `scenes/terrain/README.md` gives the commands for the albedo textures, explains the de-shading,
  and corrects the meshes' flattened middle to the 9 m they were made with (it said 6 m);
  `NOTICE` credits the orthoimages; `scenes/README.md` documents `combine` and the Oren-Nayar
  fields; `tools/README.md` documents `geotiff_albedo.py` and `--uv-extent`. `tests/reference/renders.tar.gz`
  and the README's expected-output images (`tools/render_previews.py`) are regenerated for
  `as11_40_5927_test` and `torture_test`.

## [2026-alpha-0.21.5] - 2026-11-22

The release gallery joins the repository: every release's pictures, from the 1997 code to today.
Documentation only; no code or render changes.

### Added

- **`docs/gallery/`**: the release gallery that was kept as a claude.ai page, now in the repository.
  `README.md` renders on GitHub: the torture test version by version from 0.4 to 0.21, then a
  section for every release, newest first, with its summary, its changelog images and links to
  the code and changelog at its tag, a few experiments (the heat map of rays a pixel, the foil
  lunar module, the Eagle materials), and the coming releases. `index.html` is the same gallery as
  an interactive page, with a slider that compares any two versions of the torture test; open it
  in a browser or through GitHub Pages. Images still on `main` are referenced where they are; the
  47 the repository no longer has on `main` (each release's torture test, images replaced since,
  and the experiments) are in `docs/gallery/images/` (9.6 MB).
- **`tools/make_gallery_md.py`** writes `docs/gallery/README.md` from the data in `index.html`, so
  the two stay the same.

### Changed

- `CLAUDE.md`: every release now updates `docs/gallery/` (and regenerates its Markdown page) as
  well as the claude.ai copy. README.md links the gallery.

## [2026-alpha-0.21.4] - 2026-11-22

Panoramas and terrain: an equirectangular camera renders the whole surroundings into one image,
ready to be an environment map; a new tool turns a digital terrain model into a mesh; and
AS11-40-5927 now stands on the real ground of Tranquility Base from the LROC NAC terrain model,
with its baked surroundings, its view solved from the footpads and the LM's shadow, and exposed as
the crew exposed it; the Eagle model gets the real LM's proportions. Every other render is byte for byte the same (only `render_as11_40_5927`'s
reference changes, and `render_panorama` is new).

### Added

- **Equirectangular panoramas.** `"projection": "equirectangular"` on the camera traces the whole
  sphere round its `position`, laid out exactly as an `environment` image is read: the top row
  straight up, the bottom straight down, the level direction of `lookAt` in the middle and the
  direction to its right a quarter of the way across. Render one with `--hdr` and it is an
  environment map. It is a pinhole all the way round, so it refuses a `lens`, `body` or `reseau`;
  perspective cameras are untouched (byte-identical renders). New `scenes/panorama_test.ray`
  (128×64; `render_panorama`, `roundtrip_panorama_test`, `network_panorama`), and `format_test`
  checks that every pixel's ray maps back to its own place in an environment map (to 1e-12), that a
  tilted camera's middle is level, the save, and the refusals.

  ![panorama_test.ray, and the baked surroundings of Tranquility Base](docs/images/changelog/panorama.png)

  Top: red (+z) in the middle, green (+x) a quarter to the right, blue behind at both edges. Bottom:
  the terrain to 2.4 km from the AS11-40-5927 camera station (tone mapped for show), the opposition
  surge's bright spot opposite the sun.
- **Terrain from digital terrain models** (`tools/geotiff_terrain.py`): reads PDS3 `.IMG` products
  (such as the LROC NAC DTMs) and plain GeoTIFFs (float32 or int16, equirectangular or geographic,
  with nodata), crops a disc or ring around a point into local meters (x east, y up, z north),
  drops it by the Moon's curvature, flattens the middle where a lander shows as a bump (the plane
  fitted to the ring outside it), and writes a glTF mesh with smooth normals and a float32 GeoTIFF
  crop. `scenes/terrain/` holds Tranquility Base from `NAC_DTM_APOLLO11_E008N0234` (2 m posting,
  NASA/GSFC/ASU, public domain): `apollo11_inner.glb` (out to 300 m at 2 m; 140,128 triangles),
  `apollo11_outer.glb` (300 m to 2.4 km, past the 2.2 km horizon, at 16 m), the crop, and
  `apollo11_bake.ray`, which bakes `apollo11_surroundings.hdr` (2048×1024, run-length encoded by
  the new `tools/hdr_rle.py`) with the panorama camera from the camera station, 1.4 m up, without
  the LM. `scenes/terrain/README.md` says how to make them again and rebake.

  ![The inner and outer terrain meshes round the Eagle, looking west](docs/images/changelog/terrain.png)
- **`tools/solve_5927_view.py`** solves the AS11-40-5927 view from the photograph's four footpads
  on the terrain (the camera 1.03 m above its own ground, the LM tilted onto its plane), and
  **`tools/compare_5927.py`** puts the photograph beside a render and measures both in linear
  light.
- `format_test` checks that `regolith` gathers bounced light (`RegolithBounceChecks`): in a
  shadow beside a sunlit wall it is black without indirect light, lit with it, and more with two
  bounces.

### Changed

- **AS11-40-5927 on the real ground, solved and exposed as shot** (`scenes/as11_40_5927_test.ray`,
  `tools/make_eagle_scenes.py`):
  - *Ground:* the terrain mesh instead of a flat plane, and the baked surroundings as the
    `environment`, so the horizon and the far terrain show past 300 m and in the LM's metals. The
    DTM puts the ground 3.2° downhill toward the east under the LM, and the camera station 0.31 m
    below the LM's ground; the DTM's own lander bump reaches 7 m out, so the flattened middle is
    9 m (a 6 m one left a ridge that hid the near footpads).
  - *View:* the pads fix the LM's heading less the camera's azimuth but not the azimuth itself
    (turning both about the LM moves them only by the terrain's tilt); the LM's shadow fixes it.
    Rendering the rig turned 5° steps showed the shadow reaching past the left footpad as in the
    frame at 115°. With that, the pads give the LM heading 253.47° (Ray rotation [0.954, 73.474,
    −2.238], tilted onto the slope), the camera 12.31 m out at azimuth 115, 1.03 m above its ground
    (0.72 m above the LM's), pitched up 3.0°; the pads land within 17.7 px rms of 1950 (near left
    (296, 1276) against (290, 1312), near right (1644, 1323) against (1645, 1305), far right (1451,
    1197) against (1440, 1190), far left (607, 1168) against (625, 1135)). As a check, the ascent
    stage's top now comes about 80 px of 1950 higher in the frame than the photograph's (it was cut
    off by the frame's edge before the LM got its real proportions, below). Left free, the eye would
    rise another 0.2 to 0.7 m: the 2 m DTM's decimeters near the LM are the limit.
  - *Exposure:* Ektachrome SO-368 (magazine 40/S, color, ALSJ) at the Apollo down-sun setting,
    f/11 at 1/250 s (the Data Camera body's own default), instead of f/8.6. With the regolith left
    at its lunar albedo (0.12), the sun is calibrated to the frame's sunlit ground: 3.6, 2.8 times
    the 1.28 the Moon's sunlight is against sunny 16's 100 klx, so NASA's scan runs about 1.5 stops
    brighter than the exposure alone (the film model's sunny-16 scale makes sun 3.6 at f/11 the
    same as 2.2 at f/8.6, so 0.21.3's materials carried over).
  - *Materials:* the secondary struts from the descent stage out to the legs are gold strut wrap
    (`kapton_gold`); the low aft faces beside the RCS quads, which had been near-black Pyromark,
    are crinkled silver foil: a rough mirror (roughness 0.35) with the sun's lobe, a 35% diffuse
    share, and facets of 6 cm cells, 2 cm deep; the engine bell is a light blue-gray, measured from
    the frame; the anodized panels are held under a measured match (gain 1.5, see below), and the copper
    Kapton's untinted front reflects 12% and scatters a little.
  - *The bounce in the shadow* was not a bug: `regolith` gathers indirect light like `diffuse`
    (the new check). In 0.21.3 a point in the LM's shadow saw only black sky, the LM's dark
    underside and the sunlit ground at grazing angles; on the terrain, with the view moved, the
    shadow measures 0.029 against the frame's 0.021 (it was 0.001).

  Measured in linear light at 512×512 (`compare_5927.py`; ratios of luminance Y). NASA's print of
  the frame looks hand-adjusted, its ascent stage held back (dodged) in printing or scanning, so
  the box face is deliberately kept under its measured value: matched exactly, the ascent stage
  read too bright against the rest.

  | Region | NASA linear RGB | NASA Y | Ray linear RGB | Ray Y | Ray/NASA | b/r NASA, Ray |
  |---|---|---|---|---|---|---|
  | sunlit ground | (0.176, 0.164, 0.155) | 0.166 | (0.173, 0.163, 0.147) | 0.164 | 0.99 | 0.88, 0.85 |
  | aft box face | (0.533, 0.590, 0.568) | 0.576 | (0.503, 0.528, 0.536) | 0.523 | 0.91 | 1.07, 1.06 |
  | copper Kapton | (0.122, 0.052, 0.034) | 0.066 | (0.138, 0.059, 0.017) | 0.073 | 1.10 | 0.28, 0.12 |
  | LM shadow | (0.025, 0.020, 0.015) | 0.021 | (0.030, 0.029, 0.029) | 0.029 | 1.43 | 0.60, 0.96 |
  | engine bell | (0.476, 0.543, 0.551) | 0.529 | (0.298, 0.304, 0.315) | 0.303 | 0.57 | 1.16, 1.06 |

  ![NASA photograph AS11-40-5927 beside Ray's recreation on the LROC terrain at 512×512](docs/images/changelog/as11-40-5927-terrain.png)

  Left, NASA's frame (Neil Armstrong; public domain); right, Ray at 512×512. Look at the horizon
  and the ground's lie, the LM's shadow reaching out past the left footpad, the gold secondary
  struts, the bright foil beside the RCS quads and the pale engine bell. Aldrin, the PSEP and the
  flag are still left out. The engine bell reads darker than the frame's (0.57): the shorter LM
  puts its shaded lower rim in the measured box.

  ![render_as11_40_5927 before and after](docs/images/changelog/as11-40-5927-test.png)

  The test render (128×128) before and after: the view, the terrain and horizon, the struts and
  foil. `tests/reference/renders.tar.gz` and the README's expected-output images
  (`tools/render_previews.py`) are regenerated for it and for `panorama_test`.
- **The Eagle has the real LM's proportions.** NASA's model, scaled by 1.4 to the leg span, was 4%
  too tall for it: 9.00 m across the footpads and 7.02 m high, where the real LM spans 31 ft
  (9.449 m) and stands 22 ft 11 in (6.985 m) with its gear extended, its descent stage 10 ft 7 in
  and its ascent stage 12 ft 4 in (Grumman/NASA, Apollo News Reference). Both stages were off by
  the same factor, so `make_lm5_eagle.py` scales the model's height by 0.948 (y only, the footpads'
  spread kept; the 15 cm strut crush and the prefab's 4 cm pad sink as before): 6.65 m before the
  crush, 6.50 m after. It also sorts the secondary struts into `kapton_gold` and the low aft faces
  into `silver_foil` (above). The panel atlas is drawn again for the shorter panels.

  ![The Eagle prefab before and after the height scale](docs/images/changelog/lm5-eagle-proportions.png)

  The yellow line marks the same height in both: the ascent stage comes down about 35 cm.

## [2026-alpha-0.21.3] - 2026-11-22

Prefabs and the Eagle: any object can be saved as a scene of its own and brought into others with
an `include`; a model's parts can each wear their own materials and bumps; smooth normals can be
worked out with a crease angle; a glTF model's own base color image is sampled smoothly through its
UVs; the LM-5 Eagle is Ray's own model, a prefab dressed part by part; and NASA frame AS11-40-5927
is recreated with it. The lens cutaways' ray fans are half as bright. Every other render is byte
for byte the same.

Not in this release: packed images in Blender `.blend` files aren't read, so `"sample": "uv"` works
on glTF models only, and there is no glTF writer in C++ (the Eagle's cleaned glb is written by the
Python tool, and Ray saves a model as a Ray scene with `--save-object`).

### Added

- **`include`: one scene's objects in another.** A new object type, `{ "type": "include", "file":
  "models/apollo/lm5_eagle.ray" }`, reads a scene (JSON or archive) and brings its objects in after
  itself, placed by the include's own `scale`, `rotation` and `position` about the file's origin
  (meshes only; anything else is refused unless the placement is left alone). The included scene's
  files are read beside it, and includes can nest. A saved scene keeps the include, not what it
  brought in; an archive holds the included scene, and its files under the included scene's folder,
  so `--save-json` extracts them where it looks (the new `RayJson::CArchiveFolder`). A task's copy
  of the scene carries the included objects themselves, so networked engines need no files and
  match threads byte for byte (`network_as11_40_5927`).
- **Object names and `--save-object`.** Any object can have a `name` (kept when saved).
  `raythrower --save-object <object> <file>` saves one object, found by its name or its number from
  1, as a scene archive of its own, and `--save-object-json` as plain JSON with its files beside it,
  ready for an `include`. `ray-editor` has **File > Export Object...** for the selected object
  (`CEditorDocument::ExportObject`); what an include brought in shows in its tree and view, is
  edited through the include, and goes with it when the include is deleted.

  ![models_test.ray, and its puzzle cube saved with --save-object-json and included twice, once moved and turned](docs/images/changelog/include.png)

  On the right, a scene of two includes of the cube saved from `models_test.ray`, one at its own
  place and one moved 1.5 units and turned 30°.
- **`materialMap`: materials for a model's parts.** A mesh loaded from a file can give each of its
  parts (a glTF file's materials, by name; a Blender file's material slots) its own `materials`
  and `bump`: `"materialMap": { "kapton_blanket": { "materials": [...], "bump": {...} } }`. Faces of
  parts not named wear the mesh's own. A name the model doesn't have is refused, and the error lists
  the parts it has.
- **`creaseAngle`** (0 to 180 degrees) on a model mesh: the file's normals are left out and worked
  out from the faces instead, each corner taking the area-weighted normals of the faces around it
  within the angle of its own face, so curved surfaces are smooth and edges sharper than the angle
  stay sharp.
- **`"nodeFrame": "world"`** on a glTF mesh with a `node`: the node is placed by its own and its
  parents' transforms, where the file's scene puts it, instead of in its own frame (still the
  default, so the chessboard is unchanged).
- **`faceColors` reads a model's own image (`"sample": "uv"`).** glTF base color images were taken
  one color a face; with `"sample": "uv"` the `faceColors` texture samples the image itself at the
  hit, through the face's texture coordinates (bilinear, wrapping, converted from sRGB, times the
  material's color factor), so the LM's "UNITED STATES" can be read. Faces without an image keep
  their one color.

  ![NASA's lunar module through faceColors, one color a face before and sampled through each face's UVs after](docs/images/changelog/facecolors-uv.png)

  Look at the descent stage's panel: a sawtooth of face colors before, the flag and lettering after.
- **The LM-5 Eagle, Ray's own model.** `tools/make_lm5_eagle.py` turns NASA's lunar module into
  `scenes/models/apollo/lm5_eagle.glb`: faces NASA wound against their own normals turned round,
  every face sorted into one of 16 named parts by its NASA material, node, height and facing
  (`kapton_blanket`, `kapton_gold`, `silver_foil`, `kapton_mesa`, `black_blanket`, `dps_bell`,
  `porch_aluminum`, `inconel_dark`, `white_paint`, `al2024_anodized`, `al5056_anodized`, `al_olive`,
  `pyromark_black`, `window_quartz`, `rcs_stainless`, `plume_deflector`), normals worked out with a
  45° crease, scaled to the real LM and standing on the ground, its primary struts' lower sections
  shortened smoothly so everything above the footpads sits 15 cm lower (the honeycomb the landing
  crushed). The ascent stage's anodized skin is split into flat panels (8,922), each bellied out
  (the normals at its edges tilted 5° away from its middle, as the thin micrometeoroid-shield panels
  oil-can) and given its own place in a texture atlas: `lm5_eagle_panels.png` holds each panel's
  color, a little different from its neighbors' and some clearly bluer, with its seam and a row of
  rivets around its edge, and `lm5_eagle_rivets.png` the rivets' heights for a bump map. `scenes/models/apollo/lm5_eagle.ray`, written by the new
  `tools/make_eagle_scenes.py`, is the prefab: one mesh whose `materialMap` dresses each part: the
  anodized panels satin metal (diffuse from the atlas through their UVs, metal tinted by it, a soft
  highlight, the rivets as a bump), the aft box's face brought to within 5% of the photograph's
  brightness and tint as measured in linear light; the copper Kapton blankets the film's own untinted
  front surface (a dielectric of index 1.7, about 7% face on and more at grazing) over a copper
  backing, with large
  faceted folds (cells about 27 cm across, 5 cm deep, sharp-edged, as big as Aldrin's head beside
  them in the photograph); the bare aluminum struts and porch dark and metallic; the RCS
  quads polished 304 stainless steel (its own n and k, roughness 0.12, the sun's highlight); the
  plume deflectors below them gray, gently wrinkled and streaked from top to bottom.

  ![The Eagle prefab from the front, far and near](docs/images/changelog/lm5-eagle.png)
- **AS11-40-5927 recreated** (`scenes/as11_40_5927_test.ray`, also written by
  `make_eagle_scenes.py`): Eagle from the east at GET 110:53:38 (1969-07-21 04:25:38 UTC), brought in
  by an `include` (its aft equipment bay to the right, as in the photograph, and 4 cm down, the
  footpads sunk into the regolith), its Scientific Equipment bay closed, a low rock about 70 cm
  across half sunk in the foreground, a white bag and a pole, on `regolith` under the sun as it stood then: 14.96° up (ALSJ's 14.0° at 109:00, rising
  0.508° an hour) at azimuth 90.2°, just south of east, a 0.53° disc. The Data Camera, its 60 mm
  Biogon, Réseau plate and Ektachrome MS exposed at f/8.6 and 1/250 s (the stop that gives the
  sunlit ground the photograph's brightness); two bounces of `"hemisphere"` indirect light at 16 rays
  a point, reaching 20 m; 128×128 in the test suite (`render_as11_40_5927`, `roundtrip_as11_40_5927_test`,
  `network_as11_40_5927`). The camera was matched to the photograph by the footpads' spacing, the horizon's height and the
  aft box seen square on: 12.4 m out on azimuth 295, 1.03 m up, pitched up about 3°, the LM's front
  facing azimuth 244. Measured in linear light against the photograph, the sunlit ground (0.161
  against 0.166), the aft box's face (0.584 against 0.576, the same tint) and the copper blankets
  ((0.122, 0.054, 0.037) against (0.122, 0.052, 0.034)) match within 10%; the ground in the LM's
  shadow is still almost black (0.001 against 0.017), since no bounce light reaches it: a point
  there sees the black sky, the LM's dark underside, and the sunlit ground only at grazing angles.

  ![NASA photograph AS11-40-5927 beside Ray's recreation at 512×512](docs/images/changelog/as11-40-5927.png)

  Left, NASA's frame (Neil Armstrong; public domain); right, Ray at 512×512. Buzz Aldrin, who
  stands at the bay in the photograph, the PSEP and the flag are left out, and the bay is shown
  closed. Look at the aft equipment box on the right, the copper blankets' large folds, the
  stainless RCS quads and gray plume deflectors, the darker struts, the LM's shadow to the left and
  the Réseau crosses; the ascent stage still reads paler than the frame's, and NASA's model is
  taller for its leg span than the real LM.
- `format_test` checks a model's parts and images (`ModelPartChecks`): NASA's LM's 12 parts and its
  images' coordinates, a `materialMap` giving one part a bump and refusing a part the model lacks,
  `creaseAngle` keeping a cube's corners sharp below 90° and rounding them above, `nodeFrame`
  moving the chess rook by its node's translation, `"sample": "uv"` at a face with an image,
  names, `SaveObject`, an include's placement, save and task copy, an include in a folder through
  an archive and back out, the Eagle's 16 parts and its UVs, and `fanOpacity`'s limits. `editor_test` checks
  Export Object and editing an include.

### Changed

- **The lens cutaways' ray fans are half as bright.** A ray tube now glows with half its color and
  lets the rest of the light through (a transparent material of index 1, which doesn't bend it), so
  the glass shows through the fans: the new `fanOpacity` field of `lensElements` (default 0.5;
  `1` is the old look), and `tools/make_lens_cutaways.py` makes the tubes thinner too (0.028 of the
  scale, from 0.035). The scenes in `scenes/cutaways/` and `scenes/lens_cutaway_test.ray` are
  written again, and `tests/reference/renders.tar.gz`, the README's expected-output images
  (`tools/render_previews.py`) and `docs/images/lens_cutaways.png` are regenerated.

  ![The 60 mm Biogon's fans before and after](docs/images/changelog/lens-fans.png)

  The fans let the elements and the checkerboard show through them.
- `CScene::PartToJson` gives an object by the scene's own list (included objects too), so the
  editor's tree and its JSON agree.

## [2026-alpha-0.21.2] - 2026-11-22

Lenses as glass, and packages: every built-in lens can be built in a scene as glass, cut away to
show its elements, with fans of rays traced through it to the film; Linux releases come as a
`.deb`, an `.rpm` and a Flatpak bundle besides the archive, whose editor checks for GTK first; and
the 1997 MFC scene editor is retired in favour of `ray-editor`. Every render that existed before is
byte for byte the same.

### Added

- **Lenses as glass, with their ray fans (`lensElements`).** A new object builds any built-in
  prescription in the scene: each element (the glass between two surfaces) a csg of its two
  surfaces (spheres; a flat surface a very large one) and a capped cylinder at its clear aperture,
  in a pale blue glass with the element's own index and Abbe number (the Sellmeier glasses' worked
  out at the d line); the aperture stop a thin dark ring opened to the f-number; an optional barrel.
  `cutaway` (on by default) cuts off the lens's near half, so the cut faces show each element's
  cross-section. The ray fans are traced through the actual prescription with the lens's own trace
  (the new `CLens::TracePath`, which records the point at every surface; the lens's renders are
  unchanged) from in front of the lens to the film plane, focused at infinity: the on-axis fan in
  red, green and blue (the C, d and F lines, so the colors part near the focus) and one fan for each
  other field angle, drawn as thin unlit tubes (sweeps) just off the cut face. It is one object
  made of its generated parts: a scene file keeps only its settings (`prescription`, `fNumber`,
  `scale` in scene units per mm, `position`, `rotation`, `cutaway`, `barrel`, `fans`, `rays`,
  `fields`, `tubeRadius`, `lead`, `sensorWidth`; see `scenes/README.md`), and a ray that leaves a part
  may meet that part again (the far side of an element) or any other. `ray-editor` draws the rays
  and the glass's bounds.
  - `scenes/cutaways/` has one scene for each of the nine built-in lenses, written by the new
    `tools/make_lens_cutaways.py`, which reads the prescriptions from `core/src/Lens.cpp` and frames
    each from its length and paraxial back focus; the README's lens section shows them together.
    `scenes/lens_cutaway_test.ray` (the double Gauss, 320×180) is in the test suite
    (`render_lens_cutaway`, `roundtrip_lens_cutaway_test`, `network_lens_cutaway`), and
    `LensElementsChecks` in `format_test` checks the elements and parts the double Gauss and the
    Planar 80 are built from, that each ray has a point at every surface and ends on the film,
    that the on-axis rays meet the axis there within 0.15 mm, where rays meet the glass and pass the
    cut-away half, the round trip, and the errors.

  ![The nine built-in lenses built as glass, cut away, with their ray fans](docs/images/changelog/lens-cutaways.png)

  The double Gauss's six elements and stop, the Biogons' deep front and rear groups (and the 60 mm's
  Réseau plate against the film), the Planars, the UV-Sonnar's seven air-spaced crystals, and the
  long telephotos, each with its on-axis fan coming to a focus and its off-axis fan (orange)
  landing below the axis.
- **`.deb` and `.rpm` packages** for Linux, made by CPack (`cmake/RayPackaging.cmake`): the programs
  in `/usr/bin`, the sample scenes in `/usr/share/ray/scenes`, the docs (with a Debian `copyright`
  and changelogs) in `/usr/share/doc/ray`, and a desktop entry, icon (new: a lens bending three rays
  to a focus, `packaging/io.github.jnaujok.Ray.svg`, its PNG drawn by `tools/make_icon.py`) and
  AppStream metadata, so *Ray Editor* appears in the desktop's menu. They name GTK 3 and OpenGL as
  dependencies. Versions come from the tag: 2026-alpha-0.21.2 is `0.21.2~alpha-1` in the `.deb`
  and `0.21.2-0.alpha` in the `.rpm`, both sorting before a final 0.21.2. Everything Ray installs
  is in the `ray` component, so IASLib's and wxWidgets' own install rules stay out. The `.deb` is
  built on Ubuntu 22.04 (for Ubuntu 22.04 and Debian 12 and later) and checked with lintian, the
  `.rpm` on Rocky Linux 9 (for RHEL, Rocky and Alma 9 and later, and Fedora); before a release, each
  is installed in clean Ubuntu 22.04, Debian 12, Rocky Linux 9 and Fedora containers, the package
  manager pulling in its dependencies, and renders a scene.
- **A Flatpak bundle**, `io.github.jnaujok.Ray` on the GNOME 50 runtime
  (`packaging/flatpak/io.github.jnaujok.Ray.yml`), with access to the home folder, the network and
  the GPU: `flatpak run io.github.jnaujok.Ray` starts the editor, and `flatpak run
  --command=raythrower io.github.jnaujok.Ray` renders. It is attached to each release as
  `ray-<tag>.flatpak`; it isn't on Flathub.
- **A launcher for the editor in the Linux archive.** `ray-editor` is now a POSIX shell script
  (`packaging/linux/ray-editor.sh`) for `bin/ray-editor-bin`: it runs `ldd` on the editor first and,
  if GTK 3 or OpenGL libraries are missing, names them and prints the commands that install them on
  Debian and Ubuntu (`apt`), Fedora and RHEL 8 and later (`dnf`), and RHEL 7 (`yum`), instead of the
  loader's bare "error while loading shared libraries". With no display (neither `DISPLAY` nor
  `WAYLAND_DISPLAY`) it says so too. The new `editor_launcher` test checks all three cases with a
  program linked against a library that is then removed, and CI runs shellcheck on it.
- **Downloadable programs.** `.github/workflows/release.yml` builds Release programs for Linux
  (x86-64), macOS (arm64) and Windows (x86-64) when a `2026-alpha-*` tag is pushed, or by hand for
  an older tag (`workflow_dispatch` with a `tag`), and publishes them as a GitHub prerelease named
  `Ray <tag>`, its notes the tag's section of this changelog (`tools/changelog_section.py`, which
  makes its links and images absolute). Each platform's archive (`ray-<tag>-linux-x86_64.tar.gz`,
  `ray-<tag>-macos-arm64.tar.gz`, `ray-<tag>-windows-x86_64.zip`) holds `raythrower`, `rayengine`
  and `ray-editor` (an app bundle on macOS; on Windows, in 2026-alpha-0.21.1 only, also the MFC `Ray.exe`), the sample scenes
  with their models, fonts and textures, the README, this changelog, `LICENSE` and `NOTICE`, with a
  SHA-256 checksum for each and `SHA256SUMS.txt` for all. On Windows `raythrower` and `rayengine`
  use the static C++ runtime; `ray-editor` (whose build keeps wxWidgets on the shared runtime) needs
  the Visual C++ Redistributable. Each build renders a
  small scene before it is packaged. The first release built this way is 2026-alpha-0.21.1, built
  by hand after its tag, which was pushed before the workflow existed. The README's new Downloads
  section has the platform notes (macOS quarantine, GTK 3 for the Linux editor, SmartScreen).

### Removed

- **The MFC scene editor (`Ray.exe`)**, the 1997 Windows editor, now that `ray-editor` does
  everything it did on every platform. Its last version is the `mfc-editor-final` tag (the commit
  before this release): `src/`, `include/`, `res/`, `help/` (its WinHelp project),
  `docs/AppWizardReadMe.txt`, `cmake/RayGui.cmake`, the `RAY_BUILD_GUI` option, its CI job, and
  `Ray.exe` in the Windows release archive are gone, and so is the `RAY_GUI` code in the core (the
  scene tree and dialog hooks compiled into the scene classes, about 1,700 lines), which built only
  for MFC. The core now includes no toolkit headers. `legacy/` is untouched.

### Changed

- **`lint_minmax`** now checks `core/`, `editor/`, `raythrower/`, `rayengine/` and `tests/` (the MFC
  folders are gone), and found three unparenthesized `std::max` calls in `tests/editor_test.cpp`,
  now fixed. The rule stays: IASLib's headers and the wxWidgets editor still bring Windows' `min`
  and `max` macros into the Windows builds.
- **The editor's wxWidgets is built without JPEG** (`wxUSE_LIBJPEG` off in `cmake/RayEditor.cmake`;
  the editor only saves PNG, and Ray's core reads JPEG textures with its own decoder). Built on
  Ubuntu, it had picked up the system's `libjpeg8`, which tied the `.deb` to Ubuntu (Debian has
  `libjpeg62-turbo`).

### Fixed

- `core/include/RayCountMap.h` includes `<cstddef>`: GCC 11 (Rocky Linux 9, building the `.rpm`)
  doesn't bring in `size_t` through `<vector>` as newer compilers do.

## [2026-alpha-0.21.1] - 2026-11-21

JPEG and WebP, read by Ray's own decoders wherever PNG is, and every ray a render casts counted by
kind. The chessboard now wears its set's own lacquer and marble textures. Every other image is byte
for byte what it was.

### Added

- **JPEG images**, read by a decoder of Ray's own (`core/src/JpegImage.cpp`), wherever PNG is read:
  image textures, normal and bump maps, light filters, environment pictures and the base color
  images of glTF models. Baseline and progressive Huffman coding (spectral selection and successive
  approximation), 8-bit samples, grayscale or color (YCbCr, or RGB when an Adobe marker or the
  component ids say so), every chroma subsampling, restart markers, and the Exif orientation, so a
  photo comes out upright. It is integer arithmetic throughout (the IJG's accurate integer inverse
  DCT, libjpeg's "fancy" triangle upsampling for 2:1 chroma, its fixed-point YCbCr to RGB), so
  every platform and engine decodes the same pixels; against libjpeg-turbo (through Pillow) every
  pixel of every test image matches, and so do the chess set's 1024×1024 textures. Refused, each
  with its reason: arithmetic coding, lossless and hierarchical JPEG, 12-bit samples, CMYK and YCCK,
  a height given after the data (DNL), and a file cut off before its end marker.
- **WebP images**, likewise (`core/src/WebpImage.cpp`): the simple and extended (`VP8X`)
  containers; lossless `VP8L` (RFC 9649: the predictor, color, subtract-green and color-indexing
  transforms, the color cache and meta prefix codes), exact; lossy `VP8` key frames (RFC 6386: the
  boolean decoder, segments, every 16×16, chroma and 4×4 intra prediction mode, the DCT and
  Walsh-Hadamard transforms, the normal and simple loop filters with sharpness, several token
  partitions), then YUV 4:2:0 to RGB as libwebp does by default; and the `ALPH` chunk of a lossy
  image, raw or losslessly compressed, with its filtering undone (alpha is dropped, as for PNG, but
  decoded and checked). Every pixel matches libwebp's on the test images, the simple-filter,
  sharpness, four-partition and one-segment files included. Animated WebPs are refused. The VP8
  tables are RFC 6386's (see `NOTICE`).
- **glTF base color images in JPEG and WebP**, through `faceColors` as PNGs are: a texture's plain
  `source` where there is one (usually a lossless PNG), else `EXT_texture_webp`'s, so files that
  ship only WebP get their colors; only KTX2 is still skipped. The lunar module and astronaut keep
  their PNG fallbacks, so the AS11-40-5903 recreation is unchanged.
- **`images_test.ray`**: the bricks of `textures/bricks.png` on three boxes, from the PNG, from a
  JPEG (quality 85, 4:2:0) and from a lossy WebP (quality 80), with render, round-trip and network
  tests, a reference render and a place in the README's Expected output table.

  ![The bricks from a PNG, a JPEG and a lossy WebP](docs/images/changelog/jpeg-webp.png)

  The same bricks three ways: the JPEG and WebP differ from the PNG only by their compression.
- **Ray counts by kind.** Every ray cast into the scene is counted: camera rays; shadow rays toward
  point, spot, area (sphere and rectangle), sun and sky light; bounce rays for indirect light;
  reflections and refractions (rough and dispersed ones included); and others. Each task counts
  into its own copy of the scene with no locks or atomics, sends a tile's counts with its pixels
  (the pixels message now carries one 64-bit count for each kind: `RAY_WIRE_VERSION` 6), and the
  master adds them up, so threads and networked engines report the same totals. A ray the depth
  limit or threshold stops before it is traced isn't counted, and a real lens's recasts happen
  inside the lens, so they aren't scene rays. `raythrower` prints the counts at the end, with
  each kind's share, rays per pixel and rays a second per task (always, or with `--stats` when
  `--quiet`), and `--stats-json <file>` writes them as JSON. The torture test at 240×180 with the
  full-size adaptive command (1,389 CPU-seconds, 110 s on 16 threads):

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

  Seven rays in ten are shadow rays, one at each of the six lights for every point shaded, whether
  or not the light can reach it (a point outside the spot's cone still asks): the place for the
  next optimizations. The chess showcase at 1024×768 cast 883 million (1,123 a pixel: 184 camera
  rays, its spectral lens tracing four wavelengths a sample, 789 shadow rays and 149 reflections).
- **Tests:** `format_test --textures` decodes the fixtures `tools/make_image_fixtures.py` writes
  into `scenes/textures/formats/` (with Pillow and the system's libwebp) and compares them with
  Pillow's decodes: ten JPEGs and eight lossy WebPs within 1 (all match exactly), seven lossless
  WebPs and three alpha planes exactly; refused files say why; every fixture cut to 1/8 through
  7/8 of its length is reported, and 480 damaged copies decode to whole pixels or are reported
  (run under the sanitizers too). The pixels message's counts round-trip. `ray_counts_soft`,
  `_lights`, `_environment` and `_bounce` render a scene at 48×36 with 4 threads, 2 threads and 3
  networked engines and require the same counts, by kind, from all three
  (`tests/RayCountTest.cmake`).

### Changed

- **The chessboard wears its set's own textures.** `chess_dof_test.ray` (written by
  `tools/make_showcase_scenes.py`) now lays Poly Haven's 1k diffuse JPEGs over the pieces through
  their UVs (`image` textures: cream and black lacquer, with the green felt under each base) and
  uses the set's own marble board from the glTF instead of boxes with a checker texture. The three
  JPEGs are committed unmodified (CC0; see `scenes/models/README.md` and `NOTICE`). Its reference,
  README preview and the full-size showcase image are regenerated (1024×768 with the adaptive
  sampler: 3,677 CPU-seconds, 4 min 50 s on 16 threads, against 3,131 before).

  ![The chessboard before and after its textures](docs/images/changelog/chess-textures.png)

  Look at the board, now black and white marble with its frame, and the pieces' lacquer.
- **Decoded images are shared.** Every image texture, and the glTF reader, decode through
  `CImageTexture::SharedImage`, which keeps one decoded picture for every copy of every scene that
  uses the same bytes, while any uses it. A task's copy of the scene now carries an image texture's
  file itself (`data`, in base64) when it is smaller than the pixels (a PNG, JPEG or WebP), and the
  task decodes it to the same pixels. Before this the textured chessboard took 5.2 GB at 16 threads,
  each piece in each thread's copy holding its own decoded JPEG; now 1.9 GB (1.4 GB untextured).

### Fixed

- **glTF texture coordinates were upside down for image textures.** glTF's v runs down from an
  image's top and Ray's runs up from its bottom, so a model's own picture laid over it through its
  UVs came out flipped (the face colors, which read glTF's coordinates themselves, were right). The
  glTF reader now turns v over as it reads; no existing scene laid an image over a glTF model.

## [2026-alpha-0.21] - 2026-11-21

Faster where it showed: frames no longer wait on their last few tiles, copies of a scene share the
files they carry instead of each decoding them, networked engines get one encoding of the scene
between them, and lathes answer shadow rays sooner. Every image is byte for byte what it was, but
for one deliberate change to bounce light that takes the speckles out of objects-method scenes.
The profiles and measurements are in [`docs/performance.md`](docs/performance.md).

### Changed

- **The last tiles of a frame are split.** Once fewer tiles are waiting than twice the tasks, each
  tile handed out is first cut into quarters, down to 8 pixels, so the end of a frame no longer
  waits on one or two threads finishing a big tile while the rest sit idle. A pixel comes out the
  same in any tile. The torture test at 240×180 with its full-size settings went from 153 s to
  108 s of wall time on 16 threads.
- **Scene copies share the files they carry.** Each worker thread reads its own copy of the scene,
  with the model files, images and fonts it uses in it as base64, and each decoded them again. Now
  the last few decoded (up to 128 MB) are kept, by a hash of their text, and shared
  (`RayJson::BinaryValue`), and the model and file caches hash their contents a word at a time
  instead of a byte (`RayJson::HashBytes`). The chessboard renders with 21% less CPU.
- **Networked engines share one encoding of the scene.** A scene packet now starts its SJSON
  stream afresh (sequence 0), so it depends only on the scene, and the master encodes it once a
  trace for every engine instead of once an engine; tiles and pixels aren't SJSON, so nothing else
  on the stream depends on it. `RAY_WIRE_VERSION` is 5. Benchy over three engines takes a third
  less wall time.
- **Lathes answer shadow rays at their first hit** (`CLathe::Occludes`, as Bézier patches do),
  except for a ray leaving the lathe itself, where the nearest hit decides whether it's past the
  surface; and a lathe's nearest-point search remembers its last answer (shading asks twice for the
  same point) and skips pieces whose box is farther than the best so far.
- **The polynomial root finder does less work for the same roots.** It first checks, in the
  Bernstein basis, whether a polynomial is certainly clear of zero over the range, with room for
  rounding (then it has no root there, and none could be found by mistake). And once a bracket is
  small, it certifies which way most of the remaining bisection steps go (the derivative keeps one
  sign, and the polynomial is well clear of zero just either side of the root), so only the last
  dozen steps evaluate it. The roots are exactly the ones plain bisection finds. Evaluations fell
  from about 52 a root to 18, but the function only got 8% faster: bisection is bound by its chain
  of dependent steps.
- **Objects-method bounce light gathers four times the rays from an object around the point.** An
  object whose bounds hold the shading point is gathered over the whole half above it, not a cone,
  so its `samples` rays were spread far thinner, and with one sample a bright patch caught or missed
  showed as a speckle (the AS11 suit's, before 0.20.2 moved that scene to the hemisphere method).
  It now gets four times `samples`. The torture test and `bounce_test` change (their references and
  previews are regenerated, and the full-size torture image), and the torture test costs about 22%
  more CPU, since its long boxes' bounding spheres hold much of the scene.

  ![The AS11 recreation with the objects method and one sample, before and after](docs/images/changelog/bounce-fallback.png)

  The shadowed arm and legs lose most of their dark speckles.

  ![A full-size crop of the torture test, before and after](docs/images/changelog/torture-fallback.png)

  In the torture test the change is slight: shadowed floor and the tube's underside a little
  smoother.

### Added

- **`tools/bench.py`** times six fixed cases (the torture test, Benchy, the chessboard, the fractals,
  the AS11 recreation and three networked engines) and reports wall and CPU time, peak memory and an
  MD5 of each image, so a change can be checked for speed and for exactly the same bytes.
- **`docs/performance.md`**: where the time goes, what was changed and measured, and what's left.

### Measured, not kept

- Link-time optimization: 2–3% less CPU, within the noise of the shared machine, for longer builds.

| Case (16 threads) | Wall 0.20.2 | Wall 0.21 | CPU 0.20.2 | CPU 0.21 |
|---|---|---|---|---|
| Torture test, 240×180, adaptive | 153.4 s | 108.0 s | 1,134 s | 1,387 s (1,113–1,125 s before the bounce change) |
| Benchy, 320×240 | 2.16 s | 2.11 s | 19.0 s | 18.8 s |
| Chessboard, 480×360 | 10.05 s | 8.04 s | 121.7 s | 95.7 s |
| Fractals, 320×240 | 0.49 s | 0.51 s | 3.05 s | 3.08 s |
| AS11-40-5903, 256×256 | 4.72 s | 4.38 s | 48.5 s | 47.9 s |
| Benchy over 3 engines, 160×120 | 8.47 s | 5.64 s | 12.5 s | 8.0 s |

The full-size torture image took 24,137 CPU seconds (34½ minutes on the shared machine).

## [2026-alpha-0.20.2] - 2026-11-21

Model files from more places: Ray decodes Draco-compressed glTF itself, as most of NASA's 3D
Resources are, and reads Blender `.blend` files from 2.8 to 4.x directly, gzip- or
Zstandard-compressed or not. And the AS11-40-5903 recreation loses its speckles. Every other render
is byte for byte as before.

### Added

- **Draco decoding in the glTF reader** (`core/src/DracoDecoder.cpp`): a primitive with
  `KHR_draco_mesh_compression` is decoded in Ray instead of refused. Written from the Draco bitstream
  specification (version 2.2, the one glTF files carry) and, where the 2017 specification and
  Google's decoder disagree, after the decoder: bits read least significant first, values decoded
  even without prediction, the octahedron transforms' center value, the valence traversal's mode
  byte, and a vertex on a boundary when its left-most corner can't swing left.
  - Connectivity: sequential (raw or entropy-coded indices) and EdgeBreaker, with the standard and
    the valence traversals, topology splits and attribute seams (UV and normal seams split a
    position vertex into attribute vertices).
  - Attributes: the depth-first and prediction-degree traversals; integer, quantized and
    octahedral-normal values, raw or rANS-coded (raw and tagged symbols); the difference,
    parallelogram, constrained multi-parallelogram, portable texture coordinate and geometric
    normal predictions with the wrap and both octahedron transforms.
  - Checked against Google's decoder: NASA's Lunar Module decodes to exactly the triangles, normals
    and colors DracoPy gives (all 97,588 triangles, at 1e-3), and the astronaut matches DracoPy's
    copy in every vertex its pose script didn't move, positions, normals and texture coordinates
    alike. Fourteen other NASA models picked at random decode without error and look right.
  - `format_test` holds the Lunar Module to Google's counts, bounds and sums, and refuses data that
    isn't Draco, an older bitstream (by its version) and Draco data cut short anywhere.
  - Point clouds, bitstreams before 2.2 and Draco's deprecated predictions are refused with a reason.
- **A Blender `.blend` reader** (`core/src/BlendFile.cpp`): a mesh's `file` can be a `.blend` file
  saved by Blender 2.80 to 4.x. The reader finds every field by name in the file's own structure
  catalog (SDNA), so it doesn't depend on any one version's layout.
  - Both of Blender's mesh layouts: MVert, MPoly, MLoop and MLoopUV arrays up to 3.x; the `position`
    attribute, face offsets, `.corner_vert`, float2 UV maps and `material_index` from 3.5 on.
  - Every mesh object in the file, or the one a mesh's `node` names, at its world placement: the
    stored matrix, or for files from 4.2 on (which store none) the matrix built from location,
    rotation (every Euler order, quaternions, axis-angle), scale, deltas and the parent.
  - The active UV map, and each material slot's viewport color through `faceColors`, an object's
    own material overriding its mesh's slot where it says so.
  - Checked on 29 real Blender files from glTF-Blender-IO's test scenes (Apache-2.0; read for
    checking, not committed), saved by Blender 2.78 to 5: the 27 that hold their own meshes read
    (2.78 to 4.02), the one that links its meshes from another `.blend` file and the Blender 5 one
    are refused with the reason, and the matrices built from location, rotation, scale and parent
    match the stored ones everywhere but 24 of `A.blend`'s 2,132 triangles, placed by something Ray
    doesn't evaluate (a constraint or bone parent).
- **gzip and Zstandard decompression** (`core/src/Decompress.cpp`), for compressed `.blend` files:
  gzip through the PNG decoder's inflate (now also offered raw, `CPngImage::InflateRaw`), and a
  Zstandard decoder of Ray's own after RFC 8878: frames and skippable frames (Blender's seek table),
  raw, RLE and compressed blocks, literals raw, RLE or Huffman-coded in one or four streams (or with
  the last table), and sequences with predefined, RLE, FSE-described or repeated tables and the
  three repeat offsets. Files packed at levels from -5 to 22, and Blender's several-frame files, unpack byte
  for byte.
- **`tools/make_blend_fixtures.py`** writes `scenes/models/blend_legacy.blend` and
  `blend_modern.blend` (one in each mesh layout) and their gzip and Zstandard copies, the way
  Blender writes them, the same every time.
- **Tests:** `render_blend`, `roundtrip_blend_test` and `network_blend` for `scenes/blend_test.ray`
  (both fixtures, compressed), with a reference render, a README preview and a place in the
  Expected output table; and `DracoChecks` and `BlendChecks` in `format_test --textures`: the Lunar
  Module against Google's decoder; each layout's positions, world placement (moved, turned, scaled,
  parented), z up turned to y up, faces' outward side, material colors and overrides, the active UV
  map; one object by name; gzip and Zstandard unpacking byte for byte; and the errors (not a
  `.blend`, Blender 5, a missing object, files and compressed data cut short, a size limit).

  ![A cube and a pentagon read from Blender's two mesh layouts, Suzanne from a Blender 2.93 file, and NASA's Lunar Module decoded from Draco](docs/images/changelog/blend-draco.png)

  The new test scene; Suzanne read from a Blender 2.93 file (glTF-Blender-IO's `A.blend`, for
  checking only); and NASA's Lunar Module straight from its original Draco-compressed `.glb`.

### Changed

- **NASA's Lunar Module is committed as NASA ships it**, Draco-compressed (717 KB instead of the
  4.0 MB plain copy). The astronaut stays the copy with its arms lowered, since posing it is a change
  to its vertices; `tools/gltf_decompress.py` stays for that. A glTF that requires
  `KHR_draco_mesh_compression` is no longer refused.

### Fixed

- **The speckles on the AS11-40-5903 astronaut.** They weren't a geometry bug or a shadow
  offset: they were the noise of the `"objects"` indirect-light method at one ray an object. The
  suit's own mesh holds every point on it, so it was gathered over the whole half-sphere by a single
  ray, and a leg in shadow found the other, sunlit leg in only a few of its rays, each counting
  heavily; the ground's disc lost half its rays below the suit's horizon. The scene now uses the
  `"hemisphere"` method with four rays, as 2026-alpha-0.20.1's studies recommend for ordinary
  scenes (at 256×256, 52 CPU-seconds against 38). Only this scene's reference changes.

  ![The AS11-40-5903 recreation before and after](docs/images/changelog/as11-speckles.png)

  Look at the shadowed side of the suit: the white specks are gone and the shadows fill in
  smoothly.

  ![The recreation beside NASA's AS11-40-5903](docs/images/changelog/as11-40-5903.png)

## [2026-alpha-0.20.1] - 2026-11-21

Studies and showcases: the torture test sharpened and out of CI, the adaptive sampler able to trust
a few rays only when they really agree, a glTF 2.0 reader, a `metal` material, two showcase scenes
(a chessboard in depth of field and a recreation of NASA photograph AS11-40-5903), and studies of
which indirect-light method works where. Scenes without the new fields render byte for byte as
before; only the torture test changes.

### Added

- **A glTF 2.0 reader** (`core/src/GltfFile.cpp`): a mesh's `file` can be a `.gltf` (JSON, its
  buffers in `data:` URIs or in files beside it) or a `.glb`, read through `RayJson::ReadSceneFile`
  like the other model files, so it goes into a saved archive (a `.gltf`'s buffers and PNG images
  beside it, under their own names) and to networked engines (as `files`). It reads every mesh of
  the default scene with the node hierarchy's matrices or translation, rotation and scale flattened
  in; triangles, strips and fans; accessors of every component type with `byteStride`, normalized
  integers and sparse substitution; `POSITION`, `NORMAL` and `TEXCOORD_0`; and each material's
  `baseColorFactor`, times its `baseColorTexture` at each face's middle when that image is a PNG,
  as per-face colors for the `faceColors` texture. JPEG and WebP images fall back to the factor (a
  texture's plain `source`, often a PNG beside a WebP, is used when there is one); the rest of a
  material, cameras, lights, skins and animation are ignored. glTF is right-handed, so z is negated
  and faces turned back round. A mesh's `node` reads one named node in its own frame (a chess piece
  from a whole set) and `gltfMaterial` only one material's primitives (a visor apart from its suit).
  Draco- and meshopt-compressed files are refused with the extension's name. Of the 257 `.glb` files
  in NASA's 3D Resources, 221 are Draco-compressed, 100 have WebP images, 83 PNG and 31 JPEG (one
  only JPEG), so most need `tools/gltf_decompress.py` (DracoPy) first, which writes them back out
  plain; their colors mostly survive through the PNG fallbacks.
- **The `metal` material:** a conductor's exact Fresnel reflectance from its complex index n + ik in
  red, green and blue, with presets for gold, silver, copper, aluminum, iron, chromium, titanium and
  platinum, your own `n` and `k`, `roughness` and `tint`. The torture test's torus is true gold now,
  and the AS11-40-5903 visor gold over tinted polycarbonate.
- **Adaptive sampling that trusts a few rays only when they agree** (opt-in; existing `adaptive`
  settings sample exactly as before): `confidence` stops once Student's t for that confidence times
  the standard error is under `threshold`, so four rays that happen to agree must agree about three
  times more closely than the plain rule asks before they are believed (though `min` should stay
  near 16, below);
  `"channels": "rgb"` measures red, green and blue apart. `raythrower --ray-count heat.png` writes a
  heat map of each pixel's rays (threads only). Measured with the new `tools/adaptive_sweep.py` at
  240×180 against 256 rays a pixel (CPU seconds on a machine running other work):

  | Sampler | Rays a pixel | CPU (s) | RMS, whole | RMS, worst tenth |
  |---|---|---|---|---|
  | `min=25,max=256,threshold=0.004` (the 0.20 command) | 25.1 | 466 | 9.78 | 20.95 |
  | `min=4,max=256,threshold=0.004,confidence=0.95,channels=rgb` | 85.4 | 1,529 | 6.21 | 14.56 |
  | `min=4,max=100,threshold=0.004,confidence=0.95,channels=rgb` | 71.1 | 1,061 | 5.70 | 14.76 |
  | **`min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`** | **71.8** | **1,273** | **4.94** | **12.07** |
  | `min=4,max=100,threshold=0.006,confidence=0.95,channels=rgb` | 38.9 | 545 | 9.28 | 22.24 |
  | `min=4,max=64,threshold=0.006,confidence=0.9,channels=rgb` | 27.3 | 399 | 11.14 | 27.01 |
  | `min=9,max=100,threshold=0.004` (the plain rule) | 9.4 | 148 | 15.92 | 33.89 |

  On the sharpened torture test the plain rule believes nearly every pixel at its first 25 rays
  (25.1 on average) though they are still noisy (9.78), which is the trap the confidence factor is
  for: with it, pixels whose rays only seem to agree keep going. The bold row is the new full-size
  torture command: half the error of the 0.20 command (4.94 against 9.78) for 2.9 times its rays.
  A cap of 100 measured better than 256 at fewer rays, since a pixel's wavelength strata are
  counted out of the cap and a pixel that stops early covers more of them when the cap is near what
  it uses. **Starting at 4 rays is not safe, though:** on the soft test (frosted glass and area
  lights) and the chessboard, `min=4` gave about twice the error of the plain rule at similar rays,
  because four rays that happen to agree have no spread at all, and no confidence factor can widen
  a zero. Minimum 16 with the confidence factor fixed both:

  | Scene, sampler | Rays a pixel | RMS, whole | RMS, worst tenth |
  |---|---|---|---|
  | soft, `min=25,max=256,threshold=0.004` (plain) | 114.2 | 2.49 | 7.19 |
  | soft, `min=9,max=100,threshold=0.004` (plain) | 44.7 | 3.71 | 10.79 |
  | soft, `min=4,max=100,threshold=0.004,confidence=0.95,channels=rgb` | 48.3 | 5.52 | 16.76 |
  | soft, `min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb` | 56.6 | 3.28 | 9.57 |
  | chess, `min=25,max=256,threshold=0.004` (plain) | 89.7 | 2.17 | 6.22 |
  | chess, `min=9,max=100,threshold=0.004` (plain) | 39.0 | 4.21 | 12.68 |
  | chess, `min=4,max=100,threshold=0.004,confidence=0.95,channels=rgb` | 56.3 | 4.67 | 14.43 |

  So the confidence factor and per-channel errors earn their keep, but `min` stays at 16.

  ![The torture test's rays a pixel under the old and new adaptive settings](docs/images/changelog/adaptive-rays.png)

  Top: the old command, the new one and the 256-ray reference. Below: their rays a pixel. The old
  rule stops almost everywhere at its minimum; the new one spends its rays on the teapot, the frosted
  mirror, the glass and the haze, and leaves the plain floor squares with few.
- **A depth-of-field showcase** (`chess_dof_test.ray`): the Najdorf Sicilian, English Attack, after
  1.e4 c5 2.Nf3 d6 3.d4 cxd4 4.Nxd4 Nf6 5.Nc3 a6 6.Be3 e5 7.Nb3 Be6 8.f3 Be7 9.Qd2 O-O 10.O-O-O
  Nbd7 11.g4 b5, played out by python-chess in the new `tools/make_showcase_scenes.py`, on a full
  board with Poly Haven's Chess Set (CC0, its glTF committed unmodified), through the double Gauss
  wide open and focused on Black's e5 pawn, with lights behind the board blurring into bokeh discs.
  The README's lens section shows it at 1024×768 (with `--aa adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`: 3,131 CPU-seconds).

  ![The Najdorf chessboard in depth of field](docs/images/chess_dof.png)
- **A recreation of NASA photograph AS11-40-5903** (`as11_40_5903_test.ray`): Aldrin in a white
  suit with a gold visor in which Armstrong (a second astronaut behind the camera) and the lunar
  module are reflected, the Solar Wind Composition foil and the flag from ALSJ dimensions, Earth
  small and high, on regolith under a 15° sun, on the Data Camera with the 60 mm Biogon, Réseau
  plate and Ektachrome MS. The astronaut and lunar module are NASA's own models (free and without
  copyright; decompressed, and the astronaut's arms lowered from a T-pose by the new
  `tools/pose_astronaut.py`).

  ![The recreation beside NASA's AS11-40-5903](docs/images/changelog/as11-40-5903.png)

  Left, the render; right, NASA's frame (public domain). The camera was placed by eye, not from a
  recovered station; NASA's astronaut is a generic suited figure (no chest pack, flag patch or arm
  pose of Aldrin's), and the ground is noise, not the footprinted soil.
- **Indirect light studies** (`scenes/studies/`): six scenes comparing the `"objects"` and
  `"hemisphere"` methods at the same rays a point, measured with `tools/bounce_sweep.py` (RMS on a
  0–255 scale over the pixels only bounced light lights, against the objects method at 64 rays an
  object):

  | Scene | Objects in reach | Objects, 4 rays an object | Hemisphere, same rays | Objects, 16 | Hemisphere, same rays |
  |---|---|---|---|---|---|
  | open floor | 2 | 4.49 | 2.38 | 1.20 | 1.13 |
  | sparse balls | 5 | 3.90 | 1.70 | 1.17 | 0.73 |
  | cluttered room | 8 | 7.16 | 2.69 | 3.42 | 1.48 |
  | large wall close by | 3 | 4.64 | 2.13 | 1.45 | 0.94 |
  | small bright object | 3 | 2.41 | 4.34 | 0.92 | 1.70 |
  | distance cutoff | 3 | 4.39 | 2.67 | 1.19 | 1.18 |

  ![The six study scenes with each method](docs/images/changelog/bounce-studies.png)

  At the same rays a point the hemisphere is smoother in five of the six, by about two to one at a
  few rays, and the gap closes as rays grow; the objects method wins clearly only where a small,
  bright object does most of the lighting (half the hemisphere's noise), since it aims every ray at
  it while the hemisphere finds it by chance (the speckles in the middle column). So the hemisphere
  is the better default for ordinary scenes, and `"objects"` for small bright sources, such as the
  glowing objects planned for 0.22. (Both are measured against the objects method's reference, as in
  2026-alpha-0.14.1.)

### Changed

- **The torture test is out of CI:** `render_torture` is labelled `torture` (and still `slow`), and
  every CI job runs `ctest -LE torture`; the `full` preset runs it locally before every merge.
- **The torture test is sharper:** its double Gauss is stopped down to f/8 and focused at 18 units
  with 200 mm a unit (the scene stands for a set four times larger), so everything from the front
  row to the mirror is sharp, where at f/2 the front row was a blur. Its gold torus is the `metal`
  material. The reference render, README preview and full-size image are regenerated; the
  full-size image now uses `--aa adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb` (19,329 CPU-seconds, 69.4 rays a pixel on average; 43 minutes on a machine busy with other work, about 20 idle on 16 cores; against 67,301 CPU-seconds for 0.20).

  ![The torture test at 0.20 and 0.20.1](docs/images/changelog/torture-sharp.png)

  Look at the front row (the goblet, queen, star, spring and torus), which is sharp now, and the
  gold torus, which reflects as gold does. The frame is brighter at the edges too: stopped down,
  the lens vignettes far less.
- **Tests:** `render_`, `roundtrip_` and `network_` tests for the two showcase scenes, and
  `ShowcaseChecks` in `format_test`: a hand-built `.glb` (a padded stride, unsigned short indices,
  a parent's translation and a child's rotation, a base color), the same as a `.gltf` with its
  buffer beside it and in a `data:` URI, a named node in its own frame, the material filter, a
  sparse accessor, and the refusals (Draco, glTF 1.0, a cut-short file, an index out of range, a
  URI leaving the folder); metal reflectance face on, toward grazing and as a dielectric with k 0;
  Student's t against its tables; the adaptive sampler's new fields and their errors; and the ray
  count map.

## [2026-alpha-0.20] - 2026-11-21

The Apollo cameras: the Hasselblads flown to the Moon as camera bodies, seven of their Carl Zeiss
lenses, Kodak film with its curve, grain and spread of light, the Data Camera's Réseau plate whose
crosses bloom away behind bright subjects, and lunar regolith, shown together at Tranquility Base.
Scenes without the new fields render byte for byte as before.

### Added

- **Seven Apollo lenses**, built-in `prescription`s at their nominal focal lengths, written into
  `core/src/Lens.cpp` by the new `tools/apollo_lenses.py`, which holds each lens's data and source,
  traces it, and reports what it measures (Ray's own `Describe` agrees to the micron):

  | Prescription | Source | Focal length | Opens to | Distortion at the corner | RMS spot |
  |---|---|---|---|---|---|
  | `biogon-38mm` | US 2,721,499 (L. Bertele), Example 2: 8 elements in 5 groups, f/4.5, the SWC's Biogon | 38.0 mm | f/4.55 | +0.21% | 35 µm |
  | `biogon-60mm` | reconstruction: the same Biogon at the 61.1 mm Zeiss gave for the flight lens | 61.1 mm | f/5.64 | −0.23% | 35 µm |
  | `biogon-60mm-reseau` | the same with the Data Camera's Réseau plate (3 mm, BK7-like glass: an assumption) | 61.1 mm | f/5.64 | −0.51% | 30 µm |
  | `planar-80mm` | US 2,724,994 (G. Lange, Zeiss), Example I: 5 elements in 4 groups, f/2.8 | 80.0 mm | f/2.75 | −0.19% | 89 µm |
  | `planar-100mm` | family member: Example II of US 2,724,994 at 100 mm, stopped to f/3.5 | 100.0 mm | f/3.47 | −0.10% | 34 µm |
  | `uv-sonnar-105mm` | reconstruction: 7 air-spaced singlets of fused silica and calcium fluoride | 105.0 mm | f/4.33 | +2.97% | 55 µm |
  | `sonnar-250mm` | reconstruction: 4 elements in 3 groups, telephoto ratio 0.94 | 250.0 mm | f/5.66 | +0.66% | 109 µm |
  | `tele-tessar-500mm` | reconstruction: 5 elements in 3 groups, telephoto ratio 0.80 | 500.0 mm | f/8.06 | +0.47% | 45 µm |

  (Spots are RMS over the field at C, d and F light at full aperture, vignetted rays left out.) The
  patents' tables were read from the scanned PDFs; the patent numbers the planning notes gave were
  checked, and not all held: US 2,724,994 is a 5-element Planar of the Rolleiflex kind (the
  Hasselblad 80 mm was a later 7-element version), US 3,038,380 is an f/4 long-back-focus design,
  US 2,720,140 an f/2 five-element Sonnar, and DE 1,447,278 a Voigtländer telephoto, so none of the
  last three is used. Where Zeiss published no prescription (the 60 mm Biogon, the UV-Sonnar, the
  Sonnar 250 and the Tele-Tessar 500), the script builds a layout matching the lens's published
  construction and optimizes it (gradient descent, then Levenberg–Marquardt on the spot, with edge
  thickness, back focus and length as constraints). Ray traces visible light only, so the UV-Sonnar
  is modeled in the visible band.

  ![The same subject through a pinhole and through each Apollo lens](docs/images/changelog/apollo-lenses.png)

  The test subject from one place through each lens: the Biogons' wide fields (with the 38 mm's
  vignetting in the corners) through to the Tele-Tessar's few degrees.
- **Sellmeier glasses.** A lens surface can name `"glass": "fused-silica"` or `"calcium-fluoride"`
  instead of an `ior` and `abbe`; it is traced with Malitson's Sellmeier formula in every channel
  and at every wavelength, since these crystals disperse too little, and too unevenly, for the
  Cauchy fit. (`CLens::SellmeierIndex`.)
- **The `film` color model**, Kodak stocks: `ektachrome-ms` (SO-368, ISO 64), `ektachrome-ef`
  (SO-168, ISO 160), `panatomic-x` (3400, ISO 80) and `high-speed-2485` (ISO 6000). Each layer is
  exposed by a mix of red, green and blue, follows the stock's characteristic curve (a positive),
  and the slide is shown sRGB-encoded. Exposure is v × 256 × `shutter` × ISO / `fStop`², so sunny 16
  puts 0.18 on mid gray. Once the image is traced it is developed again with grain (the same every
  run, Selwyn-scaled to the pixel) and the spread of light in the emulsion (irradiation and
  halation, Gaussians carrying a share of the light, halation reddest in color film). That needs
  the whole image, so color models can now say `NeedsWholeImage` and do it in `Finish`, which
  `CTaskMaster::TraceScene` calls on the master: threads and networked engines get the same bytes.
  The stocks' curves, color response, grain and spread are representative values, not measured
  data.

  ![film_test in sRGB and on each stock](docs/images/changelog/apollo-film.png)

  Gray steps a stop apart, colored balls and an overexposed lamp: each stock's curve and contrast,
  the red-orange halation around the lamp on Ektachrome, Panatomic-X's fine grain and 2485's coarse
  grain and wide glow.
- **Camera bodies and the Réseau plate.** A camera's `body` (`"hasselblad-hec"`,
  `"hasselblad-hdc"`, `"hasselblad-lswc"`) fills in the lens, its format, a film and, for the Data
  Camera, the Réseau plate; a `lens` without a prescription keeps the body's. `reseau` (`count` 5,
  `spacing` 10 mm, `size` 1.2 mm, `lineWidth` 0.05 mm) prints the plate's crosses: no light reaches
  the film under a cross, so the plate draws them, and the film's spread fills them in where the
  picture is overexposed, as on the Apollo frames. The plate's glass is in the
  `biogon-60mm-reseau` prescription; a lens now aims its rays at its last curved surface (or its
  stop), so a flat plate before the film is traced through but not aimed at, which leaves every
  existing lens unchanged.

  ![reseau_test without the plate and with it](docs/images/changelog/apollo-reseau.png)

  On the right, the crosses print black on the soil and the gray ball, and fade away on the bright
  white ball, where its light spreads into them.
- **The `regolith` material**: lunar soil after Hapke, the Lommel–Seeliger law times an opposition
  surge (`surge` 1, `width` 0.06), so the soil brightens toward the point opposite the sun.
- **Tranquility Base** (`tranquility_test.ray`, written with the other new scenes by
  `tools/make_apollo_scenes.py`): a lunar module built from primitives beside a flag on regolith in
  low sun (a 0.53° sun under a black sky), shot with the Data Camera, its Biogon, Réseau plate and
  Ektachrome MS. It imitates the Apollo 11 views of the LM; it is not a recovered camera station,
  and uses no NASA model.

  ![Tranquility Base before and after](docs/images/changelog/apollo-tranquility.png)

  On the right the regolith glows toward the bottom of the frame, opposite the sun (the opposition
  surge), the Réseau crosses print over the scene, and the film's curve keeps the bright ascent
  stage from clipping.
- **Tests:** `render_`, `roundtrip_` and `network_` tests for `apollo_lenses_test`, `film_test`,
  `reseau_test` and `tranquility_test`, with reference renders, README previews and places in the
  Expected output table, and `ApolloChecks` in `format_test`: each lens's focal length, f-number and
  back focus, the Réseau plate against the film, Sellmeier indices and Abbe numbers, glass naming
  and its errors, the film curve through mid gray and its slope, sunny 16, the spread's kernel and
  the light it keeps, grain the same every time, halation around a bright point, the Data Camera
  body and how it saves, where the Réseau crosses are and aren't, the regolith law at known angles,
  and the errors for each.

### Changed

- **Torture test:** a lump of regolith (a superquadric with a noise bump) at the front right. The camera stays a 5×5 lens camera with the clip color model: a body, film or Réseau plate would change every frame of the test. The
  reference, preview and full-size image are regenerated; the full-size adaptive render took
  67,301 CPU-seconds (1 h 35 min wall on a busy machine), 1% more than 0.19's 66,659.

  ![The torture test at 0.19 and 0.20](docs/images/changelog/torture-regolith.png)

  The regolith lump at the front right, behind the puzzle cube: dark, as lunar soil is (an albedo of 0.13), with the bump of its noise.

## [2026-alpha-0.19] - 2026-11-21

Solids from mathematics: implicit surfaces given by a formula in a small built-in language with
exact gradients, metaballs found exactly as polynomials along each ray, and fractals (a mandelbulb,
the Menger sponge and the Sierpinski tetrahedron) found by sphere tracing a distance estimate.
Scenes without the new objects render byte for byte as before.

### Added

- **Implicit surfaces (`implicit`).** A surface given by a formula in x, y and z: where it is zero,
  inside where it is negative, within a box of half-sizes `bounds` around `center`, scaled by
  `scale` and turned by `rotation`.
  - **A small formula language** (`CExpression`), compiled to a program for a stack machine, so it
    is quick and every thread can use it at once: numbers, `x`, `y`, `z`, `pi`, `e`, named
    `parameters`, `+ - * /`, `^` (grouped from the right; `-x^2` is −(x²); `2^-1` works),
    parentheses, and `sin cos tan asin acos atan atan2 sqrt abs exp log pow min max floor clamp mix
    smoothstep`. A mistake is reported with its column, as in `formula: column 5: the formula ends
    too soon`.
  - **Exact normals.** The formula's gradient is worked out alongside its value, carrying the
    derivatives through every operation (forward-mode automatic differentiation), not by
    differences.
  - **Finding it.** A ray steps through the box (the diagonal over `steps`, default 256) and the
    surface is where the formula changes sign between two steps, pinned down by bisection to
    rounding. With `lipschitz`, the most the formula changes per unit of distance, a step is
    |f| / lipschitz where that is longer. Features thinner than a step can be missed, and so can a
    place where the formula only touches zero; the cost is up to `steps` evaluations a ray through
    the box.
  - **A solid,** so a csg can use it.
- **Metaballs (`blob`).** `balls`, each a center, a radius and a strength (negative dents the
  others), add Wyvill's falloff, strength × (1 − d²/r²)³ within the radius, and the surface is where
  the sum is `threshold` (default 0.5). Along a ray each ball's field is a polynomial of degree 6, so
  between the places the ray enters and leaves balls the sum is one polynomial and its roots are
  found exactly, with the same root finder as the torus. Normals from the field's gradient. A solid.
- **Fractals (`fractal`).** Found by sphere tracing a distance estimate, stepping as far as the
  estimate says is safe until within `epsilon` (0.0001) of the surface, for at most `maxSteps`
  (256) steps of `stepFactor` (1) times the estimate. `kind` is `mandelbulb` (`power` 8,
  `iterations` 10, `bailout` 2), `menger` (the Menger sponge, `iterations` 3; 0 is the cube) or
  `sierpinski` (the tetrahedron, `iterations` 6; 0 is the solid tetrahedron). Normals by
  differences of the estimate. Sphere tracing can't start inside, so fractals aren't csg solids.
- **Shared by all three** (`CFieldShape`): a uniform `scale`; surface coordinates projected onto a
  sphere around the center, so textures, bump maps and maps work; and triangles for `ray-editor`'s
  preview by marching tetrahedra through the bounds. All three are in the editor's *Add* menu.
- **`scenes/implicit_test.ray`** (a sphere from its formula beside the sphere itself, a gyroid's
  labyrinth cut to a ball by a csg, and Taubin's heart), **`scenes/blob_test.ray`** (five balls
  melted together, and a ball dented by two of negative strength) and **`scenes/fractal_test.ray`**
  (a mandelbulb, a Menger sponge and a Sierpinski tetrahedron), written by the new
  `tools/make_math_scenes.py`, each with render, round-trip and network tests, a reference render,
  a README preview and a place in the Expected output table.
- **`format_test` checks:** the language's precedence, grouping and every function, exact
  gradients, seven error messages with their columns; an implicit sphere agreeing with the sphere on
  300 rays (hits within 1e-9, normals within 1e-6), from inside and scaled; a Lipschitz bound with 8
  steps; a gyroid hit at the first sign change a 200,000-step march finds, on the surface; an
  implicit ball cut out of a box by a csg; a lone metaball as the sphere of the right radius, two
  merged with a level bridge, a dent; a Menger sponge of 0 iterations as the cube and of 1 drilled
  through; a Sierpinski tetrahedron of 0 iterations; a power-2 mandelbulb; the same trace every
  time; round-trips (parameters keep their order); and nine error messages.

  ![The new solids: implicit surfaces, metaballs and fractals](docs/images/changelog/math-solids.png)

  Left, a sphere from its formula is the same as the sphere beside it; the gyroid ball and the heart
  are formulas too. Middle, metaballs melting together, and a ball dented by two of negative
  strength. Right, a mandelbulb, a Menger sponge and a Sierpinski tetrahedron.

### Changed

- **The torture test** gains a purple cluster of four metaballs behind the mirror sphere, glossy and
  a little reflective. Its reference render, README preview and full-size image are regenerated.

  ![Before and after: the torture test at 0.18 and 0.19](docs/images/changelog/torture-blob.png)

  The metaballs stand to the right of the mirror sphere, in front of the frosted mirror wall (the
  crop below is the full-size image, enlarged). The full-size adaptive render took 66,659 CPU-seconds,
  2% more than 0.18's 65,259 (94 minutes on this machine while it ran tests too).

## [2026-alpha-0.18] - 2026-11-21

Turned and pushed solids: lathes that spin a profile of lines and curves around an axis, traced
exactly, and extrusions and sweeps that push outlines back into solids or carry them along a path,
built into meshes the way text is. Scenes without the new objects render byte for byte as before.

### Added

- **Lathes (`lathe`).** A profile in r and y (r the distance from the axis) spun around the shape's
  own +y, for vases, goblets, bottles, chess pieces and table legs. The profile is a path of points
  and curves, or with `smooth` a curve through its points (see Paths below); `center` and `rotation`
  place it.
  - **Traced exactly, not as triangles.** Each piece of the profile, spun around the axis, meets a
    ray where a polynomial in the piece's own parameter is zero: degree 2 for a line (a cone, a
    cylinder or a flat ring), up to 6 for a cubic. Its roots are found by bisection between their
    turning points, searched a hair past each piece's ends so nothing slips through where pieces
    join, then polished with Newton's method on the surface itself. A ray along the axis, which
    the squared form would only touch at a pole, is solved by the radius instead. Each piece is
    skipped unless the ray comes within its height and reach.
  - **Solid or shell.** A profile that starts and ends on the axis encloses a solid, and so does any
    profile with `capped`, whose open ends are closed by flat discs in to the axis. Its normals
    point out of the solid whichever way the profile runs. An open profile is a shell shaded on
    the side a ray sees.
  - **Part way round.** `sweep` (degrees, default 360) turns the profile only part way, from +x
    toward +z; a solid is closed by flat faces at both ends of the cut. A solid lathe works in a csg.
  - **Surface coordinates:** u around (0 to 1 over the sweep), v along the profile by length.
- **Extrusions (`extrusion`).** One `outline` or several `outlines` (holes found from how they nest)
  pushed `depth` back into a closed mesh, as text's letters are, with `bevel` and `backBevel`
  cutting the front and back edges at 45°, or `taper` (the scale at the back) and `twist` (degrees),
  both about the outline's origin. A twisted extrusion's sides are cut into slices, one each 2° of
  twist, with normals worked out from the twisted surface. `position` and `rotation` place it.
  Built when loaded (curves flattened to within 0.1% of the outline's size); it works in a csg.
- **Sweeps (`sweep`).** A tube: a circle of `radius`, or any `outline`, carried along a `path` of
  points through the scene, smooth (a Catmull-Rom curve through them, the default) or straight
  from point to point, open or `closed`. The cross-section is turned as little as it can be (a
  rotation-minimizing frame, by double reflection), so the tube doesn't twist; a closed path's
  frame is evened out so the tube meets itself. Built into a smooth mesh when loaded (`steps` along
  each span, `segments` around), its open ends capped unless `capped` is false. For springs, pipes,
  rails and, in 0.21, neon tubes.
- **Paths**, shared by all three: arrays of points `[x, y]` and curves `{ "quadratic": [...] }` and
  `{ "cubic": [...] }`, saved back as they were given (`core/src/Profile.cpp`).
- **Scenes and tests.** `scenes/lathe_test.ray` (a pawn, a rook and a queen, a glass goblet, an
  open terracotta vase and an orange with a quarter cut away) and `scenes/extrusion_test.ray` (a
  tapered star, a twisted column, a beveled frame with a hole, a spring, a closed loop of tube and
  a square rail), written by the new `tools/make_shape_scenes.py`, each with render, round-trip and
  network tests, reference renders, README previews and places in the Expected output table.
  `format_test` checks:
  - a straight profile against the cylinder and cone it makes, hits and normals, from outside and
    inside, down the axis and onto the rim where two pieces join;
  - normals pointing out whichever way a profile runs; open shells and `capped` solids;
  - a curved profile: 400 rays aimed along the normal at points of its surface, both pieces' ends
    and the poles included, all hit exactly there, and every hit lies on the surface (within
    1e-8 of the profile);
  - a partial lathe's end faces, its side within the sweep, and a miss through the cut;
  - a lathe and an extrusion each in a csg; saving a lathe's curves and sweep as given;
  - extrusions: faces and square corners, a hole, beveled front and back, a taper's leaning sides
    where they should be, a twist turned halfway at half the depth, and each watertight (every
    edge joining exactly two faces);
  - sweeps: a straight tube's radius and capped end, a capped spring and a tube round a closed path
    watertight (so the frame meets itself);
  - error messages for bad profiles, sweeps, outlines, paths and conflicting fields.

### Changed

- `.gitignore` ignores Python's `__pycache__/`.
- **Text shares the extrusion code.** Text's letters are now built by the same `Extruder` code as
  extrusions (moved out of `Text.cpp`, with a back bevel and tapered and twisted extrusions added).
  Text renders byte for byte as before.
- **The torture test** gains a glass goblet and a black queen turned on a lathe, a blue star tapered
  and twisted, and a steel spring, at the front. Its reference render, README preview and
  full-size image are regenerated; the full-size render (the adaptive command in `CLAUDE.md`) took
  65,259 CPU-seconds (1 h 32 min on a busy machine, about 68 minutes idle), 52% more than 0.17's
  42,865; the scene's own 5×5 sampler takes 8,123 CPU-seconds (about eight and a half minutes
  idle). The lens focuses farther back, so the new pieces at the front are soft.

  ![Before and after: the torture test at 2026-alpha-0.17 and 2026-alpha-0.18, whole and a full-size crop of the front](docs/images/changelog/torture-lathe.png)

  Look along the front: the goblet left of the ring, the spring between the ring and the gold
  torus, the queen beside the die, and the star at the right.

  ![The new shapes: the lathe test and the extrusion test](docs/images/changelog/lathe-extrusion.png)

## [2026-alpha-0.17] - 2026-11-21

Curved surfaces: Bézier patches and B-spline and NURBS surfaces, traced exactly rather than cut into
triangles, and the Utah teapot as Martin Newell's own 32 patches, now the teapot in the torture
test. Scenes without the new objects render byte for byte as before.

### Added

- **Bézier patches (`bezier`).** A surface of Bézier patches of any degree from 1 to 15 each way
  (bicubic is the usual), rational ones too: a control point may carry a weight, `[x, y, z, w]`.
  Patches are listed in the scene, each with its own `points` or with `indices` into the shape's
  own `points` (the way the teapot is usually written), or read from a `.bpt` file (`file`), which
  goes into a saved scene's archive and to networked engines inside the scene (as `data`), like a
  model file. `degree` is needed only when a patch's points aren't a square number; `uv`
  (`[u0, v0, u1, v1]`, default the unit square) lets a texture run across several patches; `scale`
  (a number or `[x, y, z]`), `center` (default the origin) and `rotation` place it; `closed`
  (default false) says the patches enclose a volume, normals outward, so a csg can use them.
  - **How a ray finds it.** Each patch is split by de Casteljau's algorithm until every piece is
    within 0.02% of the shape's size of flat, and the pieces' boxes (a patch lies inside the box of
    its control points) go in a tree. For each piece a ray reaches, the ray is crossed with the
    triangles of the piece's corners, which gives a starting (u, v, t) close to the surface, and
    Newton's method solves where it meets the patch itself (from the piece's middle too, if that
    start fails). A solution anywhere on the patch counts, not only inside the piece that found
    it, so no ray slips through the seams between pieces or between patches; the tree is walked
    nearer box first, and shadow rays stop at the first hit.
  - **Normals** are the cross product of the surface's slopes. Where it vanishes, at an edge that
    shrinks to a point (the teapot's knob and base), it is taken a hair inside the patch.
    Patches are open and shaded on the side a ray sees, unless `closed`.
  - **Cost.** The patch teapot alone takes about 28% more CPU than the 6,320-triangle mesh teapot
    (14.2 s against 11.1 s for 640×480 at 16 rays a pixel, one thread).
- **B-spline and NURBS surfaces (`bspline`).** A control net (`points`: rows along v, each an
  array along u, with weights for a NURBS surface), a `degree` each way (default `[3, 3]`) and knot
  vectors (`knotsU`, `knotsV`; default clamped and evenly spaced). It is traced as Bézier patches:
  knots are inserted by Boehm's algorithm, in homogeneous coordinates so the weights carry through,
  until every knot in the surface's range repeats as often as the degree, which cuts it into
  rational Bézier patches that are exactly the same surface, traced as above. Unclamped knot
  vectors work too. Surface coordinates run from 0 to 1 across the whole surface.
- **The Utah teapot as patches.** `scenes/models/teapot.bpt` holds Martin Newell's 1975 data, 32
  bicubic patches, public domain, without Blinn's later vertical squash: z up, the spout along +x,
  so `"rotation": [-90, 0, 0]` stands it like the mesh teapot. `tools/make_teapot_bpt.py` writes it
  from the copy of the data in three.js (credited in `NOTICE` and `scenes/models/README.md`).

  ![Before and after: the mesh teapot's lid rim and spout (left), faceted at the silhouette, and the teapot traced from its Bezier patches (right), smooth](docs/images/changelog/bezier-teapot.png)

  The same views of the mesh teapot and the patch teapot, lit the same way: the lid's rim and the
  spout, and, below, the spout's lip enlarged. The mesh's silhouette is a chain of straight edges;
  the patches' is the curve itself, at any size.
- **`scenes/patches_test.ray`** (the mesh teapot beside the patch teapot) and
  **`scenes/nurbs_test.ray`** (a NURBS torus made of rational quadratic circles in front of the
  analytic `torus` of the same size, and a waved bicubic sheet with `textures/uv_grid.ppm` running
  across all its patches and a noise bump), each with render, round-trip and network tests,
  references, README previews and places in the README's Expected output table.
- **New `format_test` checks:** rays down the seam between two patches, corners included, all hit;
  rays just past a patch's edge miss; 400 rays aimed at points worked out straight from a curved,
  turned patch meet it there with its own normal; surface coordinates are a patch's (u, v) for a
  point it didn't just hit; a finite unit normal where an edge shrinks to a point; a closed box of
  six patches is hit with outward normals and works in a csg with a sphere; a B-spline with uneven
  knots and a rational one with unclamped knots become patches that match the B-spline point for
  point (de Boor's algorithm) within 1e-12; every point of a NURBS torus is exactly the tube's
  radius from its center circle; shared points, indices, weights, degrees, `uv` and `scale` round
  trip; eleven error messages; `.bpt` reading and its mistakes. With `--textures`: the teapot's 32
  patches read and every corner has a unit normal, knob and base included; 600 rays from all round
  agree with a fine mesh of the patches; rays aimed at points on every patch's seams all hit.
- **Editors.** `ray-editor` draws patches in its preview and picks them with the ray tracer's own
  test; they are added through the JSON tab (the *Add* menu has no patch entry). The MFC editor
  lists them in its tree.

### Changed

- **The torture test's teapot is the patch teapot,** in the same polished marble under the same
  spot light and caustics, instead of the inline mesh. The scene file shrinks from 10,759 lines to
  1,195. Its reference render, README preview and full-size image are regenerated.

  ![Before and after: the torture test at 2026-alpha-0.16 with the mesh teapot (left) and at 2026-alpha-0.17 with the patch teapot (right), and a full-size crop of each](docs/images/changelog/torture-patches.png)

  Look at the teapot's silhouette, its spout and its lid in the crop below: smooth now, where the
  mesh's edges showed. The knob's flared underside is darker: the exact surface faces down there,
  away from the lights, which the mesh's averaged normals didn't show.
  - The test render (160×120, 5×5 stratified) takes about 12% more CPU (90 s against 80 s on a
    busy machine). The full-size image, rendered as `CLAUDE.md` says with the adaptive sampler, took
    42,865 CPU-seconds (58.7 minutes wall on a busy machine, about 44 minutes idle), 20% more than
    0.16's 35,724.
- A local shape can make `center` optional (`CLocalShape::CenterRequired`); patches whose points
  are already where they belong need none.

## [2026-alpha-0.16] - 2026-11-21

More shapes, and letters: tori, discs and annuli, paraboloids, hyperboloids, superquadrics and
rounded boxes, each worked out exactly (or, for pinched superquadrics, by careful stepping), and a
`text` object that sets a string in a TrueType font and extrudes it into a closed, beveled solid.
Plus a lint test that catches the Windows `min`/`max` macro mistake on every platform, and the
README's full-size torture image rendered with the adaptive sampler. Scenes without the new objects
render byte for byte as before.

### Added

- **Seven new shapes.** Each stands on its own +y before a `rotation` (degrees about x, then y,
  then z, as a box's) and is centered on `center`; each has surface coordinates, takes bump maps,
  textures and maps, and shows in `ray-editor`'s preview and *Add* menu (and the MFC editor's tree):
  - `torus` (`majorRadius`, `minorRadius`): a ring around +y. The quartic it solves is set up from
    where the ray enters its bounding sphere, so a torus a million units from the camera, or
    hundreds of thousands from the origin, is still hit to about 1e-9; each root is found by
    bisection between the turning points (`CLocalShape::PolynomialRoots`, roots of any degree,
    exact to rounding).
  - `disc` (`radius`, `innerRadius` default 0) and `annulus` (a disc whose `innerRadius` is
    required): flat, shaded on whichever side a ray sees.
  - `paraboloid` (`radius`, `height`, `capped` default false): a bowl from its lowest point up to
    its rim. `hyperboloid` (`radius` at the waist, `topRadius` at both ends, `height`, `capped`):
    one sheet, like a cooling tower.
  - `superquadric` (`radius`, one number or `[x, y, z]`; `e1`, `e2` default 1): from an ellipsoid
    through a rounded cube to a double cone and a pinched star. With both exponents at most 2 it is
    convex, so the lowest point of its field along a ray is found by golden-section search and the
    surface by bisection on either side: grazing rays are found, and both exponents 1 is exactly a
    sphere. Above 2 it is found by 256 steps through its box.
  - `roundedBox` (`size`, `radius` up to half the smallest size): exactly a smaller box grown by
    the radius, the union of three slabs, twelve edge cylinders and eight corner spheres; being
    convex, a ray is inside from the earliest of them it enters to the latest it leaves, so it is
    found with no stepping. Half every size is a sphere.

  The torus, superquadric, rounded box, and capped paraboloid and hyperboloid are solids, so a csg
  can use them. They share a new base class, `CLocalShape`, that turns rays into each shape's own
  frame and reads the fields every shape has.
- **Text from TrueType fonts.** A `text` object (`string`, `font`, `size` the em in scene units,
  `depth`, `bevel`, `align` left, center or right, `lineSpacing`, `kerning`, `position`,
  `rotation`) sets its string, `\n` for new lines, and extrudes it into a closed, double-sided mesh,
  so it takes any material, casts shadows and works in a csg:
  - `CFontFile` reads TrueType outlines (`.ttf`, or `.otf` with TrueType outlines): the cmap
    (formats 4 and 12), advance widths, simple and composite glyphs, line metrics, and kerning from
    the `kern` table (format 0) or OpenType GPOS pair adjustment (formats 1 and 2, through extension
    lookups). Fonts with CFF outlines and font collections are refused, saying why.
  - Curves are flattened to within 0.15% of the em; which outlines are holes comes from how they
    nest, not which way they run; each hole is joined to the outline around it by a cut to a vertex
    it can see (Eberly's method) and the face is cut into triangles by clipping ears (`Outline`).
  - The sides are smooth around curves and sharp at corners of more than 35°; `bevel` cuts the
    front edges at 45°. Surface coordinates are x and y in the text's plane, one unit per em.
  - The font file goes into a saved scene's archive and to networked engines inside the scene, like
    a model file. The sample font is Lato Bold (`scenes/fonts/Lato-Bold.ttf`), from the Google
    Fonts repository, unmodified, under the SIL Open Font License 1.1 (credited in `NOTICE` and
    `scenes/fonts/README.md`).

  ![The new shapes (left) and text set in Lato Bold, beveled, in two centered lines, and carved out of a slab with a csg (right)](docs/images/changelog/shapes-text.png)

  Left, every new shape: the red torus, the gold disc standing up, the blue annulus, the
  mirror-polished paraboloid dish, the green hyperboloid, the purple superquadric that is nearly a
  rounded cube, the orange pinched star and the rounded box. Right, the bevel's highlight along the
  gold letters' front edges, the kerned "Ra", the counters of the a, 0, 6 and o left open, and "CSG"
  cut through the slab.
- **`scenes/shapes_test.ray` and `scenes/text_test.ray`,** with `render_shapes`, `render_text`,
  their round-trip and network tests, references, README previews and places in the Expected
  output table. New `format_test` checks: the root finder; hits and normals for every shape against
  worked-out answers, from outside and inside, including a torus 300,000 units from the origin seen
  from a million units away, a superquadric grazed and one with both exponents 1 as a sphere, a
  rounded box's faces, edges and corners and one rounded to half its size as a sphere; each closed
  shape in a csg hit exactly where it is hit alone; every shape saved and read back; and the errors.
  With `--textures`: the font's metrics, glyphs (an o is two outlines, a B three), GPOS kerning of
  A and V; thirteen glyphs whose triangles cover exactly the area their outlines enclose; extruded
  text watertight (every edge shared by exactly two faces); a letter carved through a slab by a csg;
  text saved and read back; CFF, cut-off and non-font files refused; and the errors.
- **`lint_minmax` test.** Windows headers make `min` and `max` macros, which broke the MFC build in
  0.14 and 0.15. This fast-tier test scans `core/`, `src/`, `include/` and `editor/` for
  `std::min(`, `std::max(` and `numeric_limits<…>::max()` not wrapped in parentheses and fails,
  listing each file and line, so the mistake shows up on Linux before CI. Five editor files had such
  calls; they are wrapped now. `CLAUDE.md` has the rule.

### Changed

- **The torture test** gains a polished gold torus standing on its rim in front, and the word
  "RAY" in beveled red letters standing on top of the mirror frame. Its reference render, README
  preview and full-size image are regenerated.
- **The README's full-size torture image is rendered with the adaptive sampler** (at least 25 rays
  a pixel, up to 256 where they disagree, until the standard error is under 0.004):
  `raythrower scenes/torture_test.ray --aa adaptive:min=25,max=256,threshold=0.004 --png torture.png`.
  The full-size render took 35,724 CPU-seconds (44.5 minutes on this 16-core machine while it was
  busy with other work; about 37 minutes idle), about seven and a half times what the 5×5 stratified
  sampler costs on the same scene (measured at 256×192: 2,398 CPU-seconds against 314). The
  `render_torture` test still uses the scene's own 5×5 stratified
  sampler at 160×120, so the test costs what it did. `CLAUDE.md`'s torture rule gives the command.

  ![Before and after: the torture test at 0.15 (5×5 stratified) and at 0.16 (adaptive), with the gold torus and the RAY letters](docs/images/changelog/torture-shapes-text.png)

  Above, the whole frame: the gold torus in front and the red "RAY" on the frame are new. Below, a
  full-size crop: the frosted ball, the marble teapot, the glass cube and the floor are far smoother,
  because the adaptive sampler spends up to 256 rays on pixels whose rays disagree.

## [2026-alpha-0.15] - 2026-11-21

Textures everywhere: every number and color of a material, a bump map's depth and strength, and a
light's new `tint` and `intensity` can be a texture instead of a constant, read where it shades, so
glass can be frosted in places, a mirror polished in patches and sunlight broken by cloud shadows;
and glass whose absorption is a texture adds it up along the path inside, so solid textures color it
from within. Scenes without the new forms render byte for byte as before.

### Added

- **Texture maps for every setting.** A material's `color`, `influence`, a specular's `power` and
  `indexOfRefraction`, a reflective's `roughness` and `diffuseReflectivity`, a transparent's
  `indexOfRefraction`, `roughness`, `attenuationColor` and `attenuationDistance`, and a bump map's
  `depth` and `strength` each take a number (or color) as before, or a texture:
  - any texture or preset as it is (`"roughness": { "type": "cells", ... }`), or
  - one wrapped with `scale` (default 1), `offset` (default 0) and, for numbers, `channel`
    (`"average"` of red, green and blue, the default, `"luminance"`, `"red"`, `"green"` or `"blue"`):
    a number is offset + scale × the channel, a color the texture's color × scale + offset.

  The texture is read at the point being shaded, as a material's texture is, and what it gives is
  kept within the setting's range (roughness 0 to 1, an index 0.001 to 50); a constant is checked
  when read, as before. Constants are saved exactly as before. In the code each setting is a
  `CScalarMap` or `CColorMap` (`core/include/Maps.h`): constants cost nothing extra (the point to
  read a texture at, a `CMapPoint`, is worked out only when a texture asks), and they convert to and
  from plain numbers and colors, so the MFC editor's dialogs work unchanged.
- **Lights driven by a 3D texture.** Every light takes `tint` (a color, default white) and
  `intensity` (a number of 0 or more, default 1), constants or texture maps read **at the point the
  light falls on**, so what light arrives depends on where it arrives. They are in addition to
  0.14's `filter`, which colors the light by the direction it leaves in. Use solid textures: a lit
  point has no surface coordinates. A light without them shines exactly as before.
- **Textures inside glass.** A `transparent` material whose `attenuationColor` or
  `attenuationDistance` is a texture absorbs by the texture along the ray's path inside: from where
  the ray went in to where it comes out, `attenuationStep` (new, default 0.05 scene units) at a time,
  each step taking away −ln(color) × step / distance per channel, read at a point shifted within the
  step by the ray's sample (`PURPOSE_VOLUME`), so a pixel's rays read between each other's and the
  result is the same every run. A texture the same everywhere gives exactly the closed form
  (Beer–Lambert). That makes art glass (`marble` swirls), smoky quartz (`noise`), amber with dark
  inclusions (`cells`) and veins floating in a clear block. It works with rough glass, CSG and
  meshes; spectral dispersion uses the same absorption for every wavelength. Cost: one texture
  lookup per step, about 25 to 50 per ray through a ball in the test scene.
- **`scenes/maps_test.ray`** (a ball frosted in patches, a mirror polished in patches, glass whose
  index wanders from 1.1 to 1.9, a lace panel of glass and paint by `influence`, a floor whose bumps'
  depth varies, a spot light tinted by `marble` with a `cells` intensity) and
  **`scenes/volume_test.ray`** (art glass, smoky quartz, amber, a veined block), each with render,
  round-trip and network tests, references, README previews and Expected output entries.
  `format_test`'s new `MapChecks`: a map's scale, offset, range and channel; every material setting
  read as a texture, round-tripped, and saved as given; a varying influence; plain settings saved as
  plain numbers; a constant texture inside glass equal to Beer–Lambert to 1e-9; a checker inside
  glass converging to the exact absorption as the step shrinks, and the same every time; a light's
  tint and intensity read at the lit point; and the errors.

  ![Before and after: the maps scene with constants (left) and with texture maps (right); the volume scene with flat absorption and with textures inside; and the torture test at 0.14.1 and 0.15](docs/images/changelog/maps-volumes.png)

  Top: on the left every map replaced by a constant; on the right the ball is clear in some cells
  and frosted in others, the mirror is polished in patches, the third ball's refraction wanders,
  the panel is a lace of glass and blue paint, and the spot light's color and strength come from a
  marble and a cells texture where it lands. Middle: flat absorption against textures inside: the
  first ball swirls blue and red, the quartz is smoky in clouds, the amber has dark flecks and the
  clear block has gray veins inside. Bottom: the torture test, its mirror now frosted in patches,
  the green cube swirled inside, and cloud shadows from the sun across the floor.

### Changed

- **The torture test uses them.** The mirror wall's `roughness` is a `cells` texture (frosted in a
  third of its cells), the glass cube's `attenuationColor` is a green `marble` (swirls instead of an
  even tint), and the low sun's `intensity` is a `noise` texture read where it lands (cloud shadows).
  Its reference render, README preview and full-size `docs/images/torture_test.png` are
  regenerated. The full-size Release render took 4,695 CPU-seconds, against 4,210 for 0.14 (12% more; 6 min 20 s wall on a busy 16-core machine).
- `CLAUDE.md`: a convention that new material and light settings are `CScalarMap`/`CColorMap`.

### Fixed

- **`CMakePresets.json` loads.** 2026-alpha-0.14.1 wrote it as version 2, where every configure
  preset must name a generator, so CMake 3.28 refused it (`Preset "asan" missing field
  "generator"`). It is now version 3, where the generator is optional (CMake 3.21 or newer).

## [2026-alpha-0.14.1] - 2026-11-20

Faster tests and measured bounce light: the whole suite runs in about 45 seconds on a Release
build, where the releases had been running it for four to six minutes on Debug, the bounce test gathers 9 rays an object, chosen from a sweep of 1 to 64, and a
new test shows the `"hemisphere"` method beside it. Only `bounce_test`'s render changes; the
references of four tests are smaller images of the same scenes.

### Changed

- **The tests take under a minute.** The 2026-alpha-0.14 release ran the full suite on Debug, 8 at
  a time, in 6 min 20 s on a busy machine; it now takes about 45 s, and the fast tier about 30 s.
  Measured here, before (118 tests) and after (121), on 16 cores:

  | Run | Before | After |
  |---|---|---|
  | Every test, Release (`ctest --preset full`) | 89 s | 42 s |
  | Every test, Debug | 263 s | 139 s |
  | Every test but the slow ones, Release (`ctest --preset fast`) | — | 31 s |
  | The fast tier under the sanitizers, optimized (`ctest --preset asan-fast`) | 289 s | 173 s |
  | The same, unoptimized, as the releases ran it | over 17 min | — |

  What made the difference:
  - **Test optimized builds, as CI does.** The releases ran the suite on Debug and unoptimized
    sanitizer builds, three to six times slower than CI's Release and RelWithDebInfo ones. The new
    `CMakePresets.json` builds the same way CI does (`release`, `asan`, and `debug` for the
    debugger) and runs 8 tests at a time (`ctest --preset fast`, `full`, `asan-fast`,
    `asan-full`). `CLAUDE.md` has the new workflow: the touched tests and the fast tier while
    working, every test once before merging, every test under the sanitizers on CI.
  - **Networked tests render small and run side by side.** They checked that engines match threads
    byte for byte by rendering each scene at full size, one at a time (they shared a lock), after
    the full-size threaded render. That holds at any size, so each now renders its scene at 96×72
    in 16-pixel tiles, with threads and then with three engines, compares the two, and runs
    alongside the others (each has its own port). `ray_network_test()` in `tests/CMakeLists.txt`
    defines them; `RenderTest.cmake` has a `SELF_CHECK` mode and a `TILE` option. Every scene a
    networked test covered is still covered, and `bounce_hemisphere` is added.
  - **Three slow feature tests render at 160×120:** `render_soft`, `render_lights` and
    `render_environment`, the slowest under the sanitizers (111 s for `render_soft`). Their
    references are the same scenes, smaller; the README's feature images keep the 320×240 renders
    (`docs/images/soft.png`, `lights.png`, `environment.png`).
  - **ccache:** CMake compiles through `ccache` when it's installed (`-DRAY_USE_CCACHE=OFF` to stop it).
  - Only `render_torture`, `render_benchy` and `render_prism` are labelled `slow` now; the
    networked Benchy and prism tests are small enough to drop it.
  - Found but left alone: the master encodes the scene once for each engine, since each connection
    is its own SJSON stream, so a scene carrying a large model (Benchy's 11 MB) costs about a second
    of the master's time per engine before that engine can start.
- **The bounce test gathers 9 rays an object** (`samples` 9, was 2). `tools/bounce_sweep.py`
  (new) rendered `bounce_test` at 1 to 64 rays an object and measured each against a reference
  with 256, over the whole image and over the 2,727 pixels only bounced light lights (16 cores):

  | Rays an object | Rays a point | Wall | CPU | Noise, whole image | Noise, bounce-lit |
  |---|---|---|---|---|---|
  | 1 | 6 | 0.3 s | 2.3 s | 10.82 | 15.58 |
  | 2 (the old setting) | 12 | 0.4 s | 3.3 s | 7.26 | 10.47 |
  | 4 | 24 | 0.6 s | 5.5 s | 4.78 | 6.81 |
  | **9** | **54** | **1.0 s** | **10.6 s** | **2.68** | **3.74** |
  | 16 | 96 | 1.8 s | 17.8 s | 1.81 | 2.43 |
  | 25 | 150 | 2.8 s | 27.2 s | 1.40 | 1.83 |
  | 36 | 216 | 3.8 s | 37.6 s | 1.08 | 1.32 |
  | 49 | 294 | 5.5 s | 52.6 s | 0.83 | 0.99 |
  | 64 | 384 | 7.5 s | 69.4 s | 0.66 | 0.83 |

  Noise is the root mean square difference from the reference on a 0–255 scale. It falls about as
  one over the square root of the rays while the time grows with them: 9 rays costs 3.2 times the
  CPU of 2 for 2.7 times less noise, and is where the grain stops showing at the test's size; 16
  would cost 1.7 times more again for 1.5 times less.

  ![bounce_test at 1, 4, 9, 16, 25, 36, 49 and 64 rays an object, each labelled with its noise](docs/images/changelog/bounce-sweep.png)

  From top left, 1 to 64 rays an object: the grain over the white walls and in the shadows thins
  quickly up to 9 and slowly after.

  ![bounce_test before (2 rays an object) and after (9), and the hemisphere method at the same rays a point](docs/images/changelog/bounce-rays.png)

  Left, the old 2 rays an object; middle, the new 9; right, `"hemisphere"` at the same 54 rays a
  point. Look at the walls and the shadows under the block and the ball.
- **The torture test keeps 1 ray an object.** On it (160×120, against 49 rays an object) 1 ray has
  noise 2.23, 4 rays 0.95 for 1.85 times the CPU, and 9 rays 0.60 for 3.2 times: its 25 samples a
  pixel already average the bounce noise below what shows, and it is the slowest test and render.

### Added

- **`render_bounce_hemisphere`** (`scenes/bounce_hemisphere_test.ray`, with its round-trip and
  networked tests): `bounce_test` with the `"hemisphere"` method at 54 rays a point, the same as
  the `"objects"` method's 9 rays for each of the 6 objects in reach. In this closed room it is
  about three times smoother for the same rays, since every one of its rays hits something, and
  costs about twice the CPU (longer rays):

  | Rays a point | `"objects"` noise (bounce-lit) | `"hemisphere"` noise (bounce-lit) |
  |---|---|---|
  | 6 | 10.82 (15.58) | 3.23 (4.26) |
  | 24 | 4.78 (6.81) | 1.45 (1.93) |
  | 54 | 2.68 (3.74) | 0.79 (0.98) |
  | 96 | 1.81 (2.43) | 0.61 (0.74) |

  `"objects"` earns its keep in open scenes, where most hemisphere rays find nothing in reach.
  (Both measured against the same `"objects"` reference: the two methods estimate the same light.)
- **`tools/bounce_sweep.py`**, the measurement above, for any scene and counts.

### Decided against, after measuring

- **An even grid of bounce rays laid out by the sample's index** (one ray a cell, each of a pixel's
  samples taking a different place in every cell) was 10 to 20% noisier than the R2 sequence the
  rays already follow from each sample's point in its pixel (2.68 against 3.10 at 9 rays; 1.81
  against 2.26 at 16). That sample point already spreads a pixel's samples evenly over each
  object, as a rough mirror's does, so the rays were already "levelled".
- **A separate clamp on gathered rays** made no difference until it darkened the image (at 0.5,
  the bounce test lost 3% of its brightness and doubled its error; the torture test at 1.0 was
  unchanged at 2.25 against 2.23). The camera's `clamp` already limits every gathered ray.

## [2026-alpha-0.14] - 2026-11-20

Natural materials and shaped light: a library of thirty-one stones, woods, gems and metals that a
scene pulls in by name and then changes, two new solid textures (cellular flecks and underwater
caustics), beam profiles that shape a spot light like real fixtures with lenses, distance
attenuation, and filters a light shines through, projecting slides, gobos and caustics. Scenes
without the new fields render byte for byte as before.

### Added

- **A library of natural materials (presets).** `{ "preset": "carrara-marble" }` names one of 31
  presets, wherever a texture goes (a material's, a bump map's, a light's filter) or as an entry of
  an object's `materials`, where it stands for a whole finish: the preset's solid texture with
  ambient, diffuse, highlight and reflection set to suit it (polished, glossy, satin, matte, oiled
  wood or brushed metal). Fields given beside the name are laid over the preset's: as a texture,
  any texture field (`scale`, `colors`, `seed`, `axis`...); as a finish, `"texture"` over its
  texture and a material type (`"specular": { "power": 0.3 }`) over that material, added if it has
  none, or taken out with `null`. A scene saved again keeps the preset's name and only what was
  given beside it, as long as that still gives exactly what it did; once changed some other way
  (in an editor) the full texture or materials are saved, so nothing is lost.
  - Stones: `carrara-marble`, `black-marquina`, `verde-marble`, `rosso-marble`, `travertine`,
    `granite`, `black-granite`, `slate`, `sandstone`, `basalt`, `sand`, `concrete`, `terrazzo`.
  - Woods: `oak`, `pine`, `walnut`, `cherry`, `mahogany`, `ebony`, `birch`.
  - Gems: `jade`, `amber`, `obsidian`, `malachite`, `lapis-lazuli`.
  - Metals: `brushed-steel`, `brushed-gold`, `brushed-copper`, `rust`.
  - Other: `terracotta`, and `caustics` (a texture only, for a light's filter).
  - They follow the classic procedural recipes (Perlin 1985 and 2002; Worley 1996; Ebert et al.,
    *Texturing and Modeling*), with colors of our own. They live in `core/src/Presets.cpp`, so a
    scene that names one needs no file, and networked engines have them too.
  - `ray-editor`'s property grid offers the list for any `preset` field.
- **`cells` and `caustics` textures.** `cells` is Worley's cellular noise: `"flecks"` (one ramp
  color a cell, for granite and terrazzo), `"distance"` (spots) or `"edges"` (cracks), with
  turbulence bending the cells' sides. `caustics` draws the web of bright lines light makes under
  water (Worley cell edges bent by noise, in `layers` turned against each other, `width` wide),
  with a ramp that rises above white so the lines add light. Every solid texture also takes a
  `stretch` (`[40, 1, 1]` draws features forty times longer along x, for brushed metal), written
  only when it isn't `[1, 1, 1]`.
- **Beam profiles.** A spot light, and a rectangle light given a new `angle` (a softbox with a
  grid), take a `profile`: `"smoothstep"` (the default, exactly as before), `"linear"`,
  `"cosine"` (cos^`exponent`), `"gaussian"` (`spread`), `"fresnel"` (a full center out to
  `hotspot`, falling to `rim`: a stage Fresnel), or `"table"`, brightnesses from the axis to the
  edge like a photometric (IES) table. The shape multiplies the fading edge.
- **Attenuation.** Point, sphere, rectangle and spot lights take `attenuation`: `"none"` (the
  default, as before), `"inverse"` or `"inverseSquare"`, full strength at `distance`.
- **Filters a light shines through.** Every light takes a `filter`: `{ "texture": ..., "size": 1 }`,
  any texture or preset, that colors the light it sends each way. A spot projects it across its
  cone (a slide projector or a gobo), sunlight straight along its direction (the same all along
  it), a rectangle light along its facing, and a point or sphere light all around. With haze and
  the `caustics` preset, sunlight gives the rippling light seen under water.
- **`CLight::ShadeAt`** applies attenuation and the filter on top of `GetShade`; the tracer's lit
  shading and area-light shading call it.
- **New test scenes**, each with render, round-trip and network tests, a reference render, a README
  preview and a place in the Expected output table:
  - `materials_test.ray`: thirty spheres, one of each finish in the library.
  - `projector_test.ray`: six spots on a wall, one of each profile, a slide projected onto the
    floor, and a warm light that falls off with the square of distance.
  - `underwater_test.ray`: haze, sand, a few stones and caustics from the sun.
- **`format_test` checks** that every preset's texture and finish loads; that fields beside a preset
  replace its own; that presets are saved as written and read back the same, and saved in full once
  changed; the finish overlays (a type added, changed, or taken out with null) and their errors;
  that cells and caustics stay in their ramps, are the same every time, and that flecks are one
  color a cell; the exact value of every beam profile, and that the default is the smoothstep edge
  it always was; the three attenuations; that a spot projects its filter across its cone and that
  sunlight's filter is the same all along it; and the errors for bad profiles, tables, rims,
  attenuations and filters.

  ![Before and after: spot lights with plain edges against six beam profiles, a slide and an attenuated light; the underwater scene without and with caustics; and the torture test at 0.13 and 0.14](docs/images/changelog/presets-lights.png)

  Top, the projector scene with every spot's default edge and no filter or attenuation (so the warm
  light near the floor lights the whole wall), then as it is: from the left smoothstep, linear, cosine, gaussian, fresnel and a table with rings, the
  `uv_grid` slide projected onto the floor around the marble ball, and a warm pool from a light
  that falls off with distance. Middle, the underwater scene without and with the sun's `caustics`
  filter. Bottom, a full-size crop of the torture test: the mirror frame is now the `walnut` preset
  and the cone behind the teapot `malachite`, and the spot on the teapot has a `fresnel` beam and
  throws a dappled `caustics` pattern.

### Changed

- **Torture test:** the mirror frame uses the `walnut` preset (its grain turned along the frame),
  the hammered cone the `malachite` preset, and the spot light on the teapot a `fresnel` profile
  and a `caustics` filter. Its reference render, README preview and full-size image are
  regenerated; a full-size Release render took 4,210 CPU-seconds against 3,751 for 0.13 (12% more;
  432 s wall on a busy 16-core machine, about four and a half minutes idle).
- Material, bump-map and light-filter textures are all read and written by `CTexture::Read` and
  `CTexture::Write`, which handle presets; a texture without one is written exactly as before.
- A light's filter is looked up along the direction to the light's middle (its position, or along
  sunlight), not to the point of an area light a sample comes from, so a spot with a radius
  projects a sharp picture, as a projector's slide does, instead of grain.

## [2026-alpha-0.13] - 2026-11-20

Light between surfaces, and air: matte surfaces gather the light bounced off the surfaces near
them, so colors bleed and shadows get fill light, and a haze that far things fade into dims light
on its way to a surface, the same everywhere or lying low as ground mist. Scenes without the new
fields render byte for byte as before.

### Added

- **Indirect light, a "poor man's radiosity"** (`settings.indirect`: `method`, `bounces`,
  `samples`, `objects`, `distance`, `strength`; off unless `bounces` is set). At every point a ray
  hits on a surface with a `diffuse` material, light bounced off nearby surfaces is gathered and
  lights the point's diffuse materials like a light along its normal. Whatever a gathering ray
  meets sends back only the light it scatters diffusely: its diffuse materials lit by the lights
  (point and area, with shadows) and the sky, what glows (`ambient`, the new `CMaterial::Glows`),
  and its own gathered light while bounces are left; no highlights, reflections or refraction (rays
  carry `CRay::IsGather` and their bounce count). Two methods:
  - **`"objects"`** (the default): the nearby objects are treated as lights. `CScene::Nearby` walks
    the scene's bounding volume hierarchy for the objects whose bounds come within `distance`; the
    `objects` (default 8) that fill the most of the point's view each get `samples` rays aimed
    evenly over the cone their bounding sphere fills (a plane: the cone of its disc within
    `distance`). Each ray is traced normally and counts only if that object is the first thing it
    meets, so no direction counts twice, weighted by the cosine at the point and the solid angle it
    stands for, so the estimate is right whatever the number of rays. An object whose bounds hold
    the point (its room, its own mesh) is gathered from over the half above it instead, and a
    closed object lights itself from inside. Cost: at most `objects` × `samples` rays a diffuse
    hit, each shading what it meets with direct light only unless `bounces` is above 1.
  - **`"hemisphere"`**: `samples` rays spread by the cosine over the half above the point, each
    reaching `distance`; a ray that reaches nothing brings nothing. Cost: `samples` rays a hit.

  Both take their directions from the ray's sample point (`CRay::SamplePoint`, a new purpose
  `PURPOSE_INDIRECT`), so a stratified sampler spreads them evenly over a pixel's samples; both
  gather with `samples` rays at the first bounce and one at each bounce after, so the cost grows
  with bounces instead of multiplying; both respect the camera's `clamp`. Averaged over many rays
  they agree within a few percent (`format_test` holds them to 5%).
  - **Why no cache:** an irradiance cache filled as pixels are traced depends on which pixel asks
    first, so threads and networked engines (which trace tiles in any order) would disagree.
    Everything here is worked out from the ray alone, so every task gives exactly the same image,
    and the network tests hold it to that.
- **Haze** (the scene's `haze`: `color`, `density`, `heightFalloff`, `baseHeight`). Every ray is
  blended toward the haze's color by the transmittance `exp( -∫ density )` along it, as far as its
  hit or 1,000,000 units for a ray that leaves the scene, and light from a light to a surface is
  dimmed by the same transmittance along its path. With a `heightFalloff` the haze thins with
  height, like ground mist; its integral has a closed form, so haze is exact and nearly free.
  Sunlight (a `directional` light) isn't dimmed by haze that is the same everywhere, since its path
  would never end there.
- `scenes/bounce_test.ray` (a box room with red and green walls, one bounce aimed at the nearby
  objects) and
  `scenes/haze_test.ray` (an avenue of columns fading into ground mist), each with render,
  round-trip and network tests, reference renders, README previews and places in the Expected
  output table. `format_test` checks that bounces 0 traces exactly what no indirect light does;
  that a closed room glowing g and scattering a gives exactly g (1 + a + … + aⁿ) for n bounces
  (every gathering ray sees the same light there, so the answer is exact at any sample count), by
  both methods; that nothing comes back from beyond `distance`, or from an object farther than it;
  that the two methods agree on the red a wall adds beside it; the method and `objects` fields; that a red wall adds red, and only red, to the floor
  beside it; that indirect light is the same every time and in every copy of the scene; haze
  transmittance for constant density and against a fine numerical integral of height-falloff
  density; that haze dims the light on its way to a surface and the view of it exactly; that
  sunlight isn't dimmed by constant haze; editing haze as a part of the scene; round-trips; and the
  errors for bad settings.
- The scene editor (`ray-editor`) lists the haze in its tree, can add (Edit > Add Haze) and delete
  it; `indirect` shows with the other settings in the property grid once a scene has it (the JSON
  tab adds it).

### Changed

- **The torture test** has one bounce of indirect light by the `"objects"` method (`samples` 1 and
  `objects` 2: one ray a sample aimed at each of the two objects within 4 units that fill the most
  of the view, so 50 a pixel from its 5×5 sampler) and a light haze that thins with height, which
  fades the far floor and the horizon band into it. Its reference render, README preview and the
  full-size image are regenerated. A full-size Release render takes 3,751 CPU-seconds against 2,229
  before (68% more; 486 s wall on a busy 16-core machine), about four minutes on an idle one.

  ![Before and after: the bounce test without and with indirect light, the haze test without and with haze, and the torture test at 0.12.1 and 0.13](docs/images/changelog/bounce-haze.png)

  Top, the bounce test without indirect light and with one bounce gathered from the nearby objects:
  the ceiling and the shadows are no longer black, and the block and ball pick up red and green from
  the walls. Middle, the haze test in clear air and in ground mist: the far columns fade, their
  bottoms more than their tops. Bottom, the torture test before and after: the horizon band and the
  far floor fade into the haze, and the floor and the shadows are a little lighter.

  ![The bounce test without indirect light, by the objects method and by the hemisphere method](docs/images/changelog/bounce-methods.png)

  The two methods side by side on the bounce test at 320×240: the same light (the objects method in
  about half the time here), with grain from their few rays a sample.

## [2026-alpha-0.12.1] - 2026-11-20

Smoother spectral dispersion: a pixel's samples now take one each of as many wavelength strata,
shuffled per pixel, instead of wavelengths tied to where each sample falls in the pixel. Scenes
with `"dispersion": "rgb"` (the default) render byte for byte as before. Plus the first screenshot
of `ray-editor`.

### Added

- A screenshot of `ray-editor` on Linux (`docs/images/editor.png`: the textured teapot after
  *Render*), in the README's editor section and in `editor/README.md`.

### Fixed

- **Spectral dispersion was grainier than it had to be, and patterned.** Each sample's four
  wavelengths (one in each quarter of 380–720 nm, all at the same place in their quarters, as in
  Wilkie et al.'s hero wavelength sampling) took that place from where the sample fell in its
  pixel. So wavelength and position moved together, and through strongly dispersive glass, where
  a wavelength's change moves the image as much as a step across the pixel does, the two
  cancelled out in places: a pixel's samples kept looking at the same few points of the wall
  behind, and the grain stayed in fixed streaks however many rays a pixel. Now the place comes
  from which of its pixel's samples the ray is (`CRay::WavelengthOffset`): the samples take one
  each of as many equal strata, in an order shuffled by a hash of the pixel (Kensler's
  permutation, `RaySampling::Permute`), with a hashed place inside each stratum. Wavelength no
  longer has anything to do with position, and a pixel's wavelengths still cover the range evenly.
  - The samplers that make a fixed number of rays a pixel (`stratified`, `box`, `random`, and
    `adaptive`, out of its maximum) say which each ray is (`CRay::SetSampleIndex`); rays made from
    a ray keep it. With `corners` and `none` the place is a hash of the sample point.
  - Error against a 256-ray render of `prism_test`, in the rainbow (root mean square, 0–255):

    | Rays a pixel | 0.11.1 | Hashed place per sample | Shuffled strata (now) |
    |---|---|---|---|
    | 4 (the test's 2×2) | 30.0 | 31.6 | **23.7** (21% less) |
    | 64 | 6.24 | 8.12 | **4.58** (27% less) |

    A hashed place alone, without strata, was worse than before; the shuffled strata are better
    at every count. Over the whole image the error falls from 15.2 to 12.7 (4 rays) and 2.97 to
    2.26 (64 rays).
  - The red, green and magenta bands in `prism_test` are real: the wall's white bars are closer
    together than the spectrum each fans out to, so neighboring bars' spectra overlap. The
    256-ray render shows them too; what changed is the grain in them.
  - `prism_test`, `chromatic_test` and `torture_test` are regenerated, with their README previews
    and the full-size `docs/images/torture_test.png` (2,229 CPU-seconds, about the same as
    before). No other render changes.

  ![Before and after: prism_test at 4 and 64 rays a pixel, and the torture test's prism, with wavelengths tied to sample positions (left) and shuffled strata (right)](docs/images/changelog/spectral-strata.png)

  Look at the bars through the prism: at 4 rays a pixel the speckle is finer and less streaked, at
  64 the bands are clean, and the torture test's prism fringes are smoother.
- `format_test` checks that the shuffle puts every index in a different place for counts up to
  300, that a pixel's 25 samples (and the rays made from them) take one each of 25 wavelength
  strata, that a ray's offset is the same every time and in its copies, that neighboring pixels
  shuffle differently, and that a ray without a sample index takes a hashed offset.

## [2026-alpha-0.12] - 2026-11-20

A scene editor for every platform: `ray-editor`, built on wxWidgets for Windows, Linux and macOS,
with a scene tree, a property grid and JSON editing for every part of a scene, a shaded OpenGL view
that you orbit, pan, zoom and click to select in, and a Render button that ray-traces the view
progressively over it. Rendering doesn't change: every reference render is byte for byte as before.

### Added

- **`ray-editor`, the cross-platform scene editor** (`editor/`, built with
  `-DRAY_BUILD_EDITOR=ON`; see [`editor/README.md`](editor/README.md)). It sits beside the MFC
  editor, which is unchanged.
  - **Scene tree** on the left: the settings, the camera, the environment, the objects (each with
    its materials under it) and the lights.
  - **Properties** on the right, two ways: a property grid of the selected part's fields (numbers,
    switches, text, x/y/z or red/green/blue for vectors and colors, and its materials, texture,
    bump map, sampler, lens and so on as sections), and a JSON page for anything else. Every change
    goes through the scene's own reader; if it refuses, the reason shows and nothing changes.
  - **Shaded view** in the middle (`wxGLCanvas`): every object tessellated and lit by the scene's
    lights (up to eight; a lamp at the eye if there are none), glass see-through, a csg's parts
    faint, icons for every light and the camera's frustum, the selection outlined, and a wireframe
    overlay to turn on. Drag to orbit, right-drag to pan, wheel to zoom; a click picks the object
    under it with the tracer's own hit test. *Look Through Scene Camera* shows what the camera
    sees, and *Set Scene Camera to This View* moves the camera there.
  - **Render** (F5) ray-traces the view at its size over it, with the tracer's own thread task
    master: a quick pass (a ray a pixel at a quarter of the size), then the scene's sampler. Moving
    the view or changing the scene stops it; the finished image saves as a PNG.
  - **Editing:** undo and redo (whole-scene snapshots, up to 100 steps or 256 MB), new objects
    (sphere, box, plane, cylinder, cone, triangle), lights (point, spot, directional, sphere,
    rectangle) and a sky from templates, duplicate, delete, and STL or OBJ import (a mesh fitted
    to two units, standing on the floor).
  - **Files:** new, open (scene archives and JSON), and save as a `.ray` archive or as `.json`.
  - **How it's built:** the logic (`editor/logic/`: the document, tessellation, the view's camera,
    picking and the progressive render) uses no window toolkit and is always built; only
    `editor/gui/` uses wxWidgets. CMake uses an installed wxWidgets 3.1+ or fetches 3.2.9 (pinned
    by SHA-256) and builds only `base`, `core`, `gl` and `propgrid`, as static libraries (about
    five minutes on a 16-core machine). The view uses OpenGL 1.x fixed-function calls only, so it
    runs on Windows' `opengl32`, macOS's legacy 2.1 profile and Mesa alike.
- **`editor_logic` test** (`tests/editor_test.cpp`, 151 checks, no display needed): every
  template is a part the scene accepts; bad edits are refused with a reason and change nothing;
  undo and redo walk edits, additions, duplicates and deletions back and forth; spheres, boxes
  (turned as the tracer turns them), planes, cones and csgs tessellate correctly, and every object
  in the torture test draws; the view aims rays exactly as `CCamera::RayDirection` does (within
  10⁻⁹) and its OpenGL matrices put a point where the ray through it lands; picking finds the ball,
  the floor and the sky; models import, scenes save as archives and JSON and read back; and the
  progressive render finishes, matches a render without the quick pass, and stops at once when
  asked.
- **CI** builds `ray-editor` on Linux, macOS and Windows (the `editor` job, with wxWidgets'
  build cached between runs) and uploads it.
- **`CImageFile` can keep an image in memory** (`CImageFile( nWidth, nHeight )`, `GetMemory`),
  and `PutRGB` is virtual, so a subclass sees each pixel as it arrives: the editor's progressive
  render uses it.

### Fixed

- **Loading a scene file that isn't there no longer crashes.** IASLib's `CFile` throws when a file
  can't be opened, and `CScene::Load` let the exception escape; it now returns `BAD_FILE` with
  "the file can't be opened", as it always meant to. (`raythrower` with a wrong file name crashed
  the same way.)

## [2026-alpha-0.11.1] - 2026-11-20

Rainbows and lean meshes: dispersion can be traced wavelength by wavelength, so glass and a
chromatic lens smear colors into a continuous rainbow instead of three bars, and meshes keep their
faces as indices in one geometry every thread shares, so a large model costs its memory once.
Scenes without the new field render byte for byte as before.

### Added

- **Spectral dispersion** (`"dispersion": "spectral"` on the camera; the default, `"rgb"`, is the
  red, green and blue split of 2026-alpha-0.10). Where white light would split into colors, at
  dispersive glass or through a chromatic lens, it splits instead into four single wavelengths, one
  from each quarter of 380 to 720 nm, all at the same place in their quarters. That place comes
  from where the ray's sample falls in its pixel (`RaySampling::PURPOSE_WAVELENGTH`), so a pixel's
  samples spread evenly over the range and every run, thread and engine picks the same ones. (Four
  give a quarter of three's grain in red and a fifth in green, for a third more rays; picking
  wavelengths in proportion to their weights was tried and was grainier in red.) Each wavelength is bent by
  the Cauchy index at that wavelength, through `indexOfRefraction` and the Abbe number, sharing the
  lens's arithmetic (`CLens::IndexAt`; `DispersedIndex` now uses it for the C and F lines too, with
  the same results). What each sees is weighed by how its wavelength looks: the CIE 1931 color
  matching functions (Wyman, Sloan and Shirley's 2013 fit) turned to linear sRGB, each scaled so an
  even spread of wavelengths adds up to exactly white (`RaySpectrum::Weights`, in the new
  `Spectrum.h`). The smear is a little grainier than red, green and blue, so it wants many rays a
  pixel. Rays carry their wavelength in their channel
  (`CLens::WavelengthChannel`, to a hundredth of a nanometer); a lens traces it at its own index,
  and takes its share of light from the nearest of the red, green and blue tables. Nothing crosses
  the wire differently.

  ![Before and after: the prism test, the chromatic lens test and the torture test's prism traced in red, green and blue (left) and spectrally (right)](docs/images/changelog/spectral.png)

  Top, the prism test at 64 rays a pixel: the flint prism and ball split each white bar into three
  colored copies before, and fan it into a spectrum after, overlapping its neighbors' into a smear
  of every hue; the ball's edges fringe yellow, orange and blue instead of red, green and blue.
  Middle, the chromatic lens test (an uncorrected BK7 singlet), enlarged: the same fringes, a
  little grainier. Bottom, the torture test's prism at full size.

### Changed

- **`torture_test`, `prism_test` and `chromatic_test` trace their dispersion spectrally.** Their
  reference renders and README previews and the full-size `docs/images/torture_test.png` are
  regenerated; no other render changes. The full-size torture test takes 2,112 CPU-seconds against
  1,733 before (its chromatic lens now traces four wavelengths a sample instead of three
  channels), about two and a half minutes on an idle 16-core machine.
- **Meshes are lean, and shared between threads.** A mesh no longer makes a `CTriangle` object for
  each face: it keeps its vertices, normals and surface coordinates in arrays with three vertex
  indices a face, and its tree, and intersects the faces itself (`CTriangle::HitFace`, the
  triangle's own test, shared so the arithmetic is the same). A face hit is shaded through a
  stand-in triangle made for it on the spot; a csg asking for a mesh's part gets one stand-in per
  face, kept. Rays leaving a face skip only that face (`CObjects::MeshFaceOf`), and glass knows a
  ray came out through the same face it went in by (`CObjects::SameSurface`). All of it, the
  geometry and its tree, is built once and held in a `CMesh::SGeometry` that every mesh given the
  same shape shares: each thread's copy of a scene finds the one already built (by a hash of what
  it was made from, checked bit for bit), and it goes when the last mesh using it does. A model
  file's bytes are shared the same way. Every render is byte for byte as before.

  On a Release build here (16 cores, other work running; the torture test with its red, green and
  blue camera, so only the mesh change differs), the test renders' peak memory and time:

  | Render | Threads | Peak memory before → after | Wall time before → after | CPU time before → after |
  |---|---|---|---|---|
  | `render_benchy` (320×240) | 4 | 1256 MB → 288 MB | 4.5 s → 3.5 s | 12.1 s → 10.5 s |
  | `render_benchy` (320×240) | 16 | 4274 MB → 793 MB | 6.3 s → 2.3 s | 39.5 s → 17.5 s |
  | `render_torture` (160×120) | 4 | 1328 MB → 357 MB | 9.8 s → 10.0 s | 31.0 s → 34.4 s |
  | `render_torture` (160×120) | 16 | 4517 MB → 933 MB | 11.8 s → 8.4 s | 66.9 s → 46.7 s |

  More threads now make the Benchy render faster instead of slower, since they no longer each
  build its 225,706 faces. What memory is left per thread is mostly each copy of the scene
  reading its JSON text (with the model file's bytes inside) while it loads.

### Fixed

- The Windows CI job runs the tests labelled `slow` again (the Benchy load that timed out there was
  fixed in 2026-alpha-0.11); `ctest -LE slow` still skips them for a quick local run.
- The known issue of a large model costing memory once per thread is gone from `CLAUDE.md`.

## [2026-alpha-0.11] - 2026-11-20

Models and prints: meshes load STL (binary, ASCII and colored) and OBJ files into the scene and its
archive, with 3DBenchy as the sample; a layer-lines texture makes them look 3D-printed; the mesh
tree is built by the surface area heuristic and walked nearest first; and the scene editor can
edit, add, delete and import anything as JSON. Scenes without the new fields render byte for byte
as before.

### Added

- **Model files.** A `mesh` can take a `file` instead of `vertices` and `faces`: an STL, binary
  or ASCII (a binary one told by its size, since many begin `solid` as ASCII ones do; corners at
  the same place joined), or an OBJ (`v`, `vt`, `vn`, `f`; faces of any number of corners split
  into fans; negative indices; texture coordinates and normals kept where every corner has them;
  objects, groups and materials ignored). `ModelFile` reads them.
  - Placed by `scale` (a number or `[x, y, z]`; a negative one mirrors the model, its faces turned
    back to face out) or `fitSize` (evenly, to that width at its widest), `rotation` (degrees about
    x, then y, then z, as a box), `align` (`"center"`, or `"bottom"`: centered in x and z on
    y = 0) and `translation`, in that order. Most printable models stand on z, so
    `"rotation": [-90, 0, 0]` stands them on y.
  - The file goes into a saved archive and out beside `--save-json`, and into each engine's copy
    of the scene as `data`, through `RayJson::ReadSceneFile` and `SceneFileName` like texture
    images. It is read once, however many copies of the scene a render makes (a cache by the
    file's contents); each copy still builds its own faces, so a large model costs memory per
    thread (a known issue).
  - Textures and bump maps on a model are looked up in its file's own coordinates (each object can
    now have a texture frame, `CObjects::TextureSpace`, and textures get their point through
    `CObjects::TextureAt`), so they move, turn and grow with it.
- **Colored STL files** in both informal conventions: Materialise Magics (`COLOR=` in the header,
  bit 15 clear for a face's own color, red in the low bits) and VisCAM/SolidView (bit 15 set, blue
  in the low bits). The new **`faceColors` texture** shows each face's color (`default` where it
  has none), on whichever materials should show it, so a highlight can stay white.
- **The `layers` texture**: the rounded layer lines of a 3D print, one each `scale` (default
  `0.1`) along `axis` (default `[0, 0, 1]`, a model file's print direction), 0 at the seams and
  rising along a parabola to 1 in each layer's middle. As a color it darkens the seams; as a bump
  map's texture it gives each layer its rounded edge. With a model's textures in its file's
  millimeters, 0.1 is 0.1 mm, along the print axis however the model is turned.

  ![Before and after: 3DBenchy's bow in plain orange (left) and with printed layer lines as color and bump map (right); below, a full-size crop of the torture test before and after](docs/images/changelog/models-layers.png)

  Above, Benchy's bow and hawse hole in plain orange plastic, then printed: the layer lines run
  round the hull, catching the light on each rounded bead, and crowd together where the hull
  curves away. Below, a full-size crop of the torture test's foreground at 0.10 and 0.11: an
  orange Benchy and a ring from an OBJ file join the scene (a puzzle cube from a colored STL
  stands further to the right).
- **3DBenchy** (`scenes/models/3DBenchy.stl`): the 3D-printer test boat by Creative Tools, from its
  official repository, unmodified. It is dedicated to the public domain (CC0 1.0), which
  3dbenchy.com now states, so it can be included; `NOTICE` and `scenes/models/README.md` credit
  it. `tools/make_models.py` writes the other model files the tests use: a VisCAM-colored puzzle
  cube, a Magics-colored gem and an OBJ ring.
- **The scene editor edits anything as JSON.** `CScene::PartToJson` and `CScene::EditPart` give
  and replace one part of a scene (`settings`, `camera`, `environment`, `objects/N`, `lights/N`,
  or `objects/+` and `lights/+` to add one; empty text removes it), checked as a scene file is and
  leaving the scene as it was if the text is refused. In `Ray.exe` the tree's right-click menus
  use them through a new JSON dialog (`CJsonEditDlg`): *Edit as JSON* and *Delete* on any object
  or light, and on the scene *Edit Settings*, *Edit Camera* (sampler, color model, exposure,
  clamp, lens), *Edit Environment*, *Add Object*, *Add Light* and *Import Model (STL, OBJ)*. So
  every shape, light, texture, bump map and camera setting the core has gained can be added and
  edited, if not yet with a dialog of its own.
- **Tests.** `scenes/models_test.ray` (the cube, the gem and the ring) and
  `scenes/benchy_test.ray` (Benchy close up in orange plastic with layer lines), each with render,
  round-trip and network tests, reference renders, README previews and entries in the Expected
  output table. `format_test` checks binary, ASCII and colored STL (both conventions) and OBJ
  reading (quads, negative indices, mixed corners, every error), placement (scale, turn, move,
  `align`, `fitSize`, mirroring), that a placed model's textures are looked up at the point in
  its file, the `layers` and `faceColors` textures, editing parts of a scene, and every new error
  message; with `--textures` it loads Benchy and checks its size, that its tree finds exactly the
  hits testing every face does, the sample models' colors and texture coordinates, and that a
  scene's model files go into an archive and out beside a JSON file unchanged.

### Changed

- **A mesh's tree is built by the surface area heuristic and walked nearest first.** Each split is
  the one, of sixteen bins along each axis, that leaves a ray the fewest faces to test, weighing
  each side by its box's area; a node no split helps stays a leaf of up to sixteen faces, and past
  64 levels the tree splits at the median. The ray visits the nearer child first and skips a box
  it enters beyond the closest hit so far. The hit found is the same (the tests hold every ray to
  the face-by-face answer), and every render is byte for byte as before; on a Release build the
  teapot at 640×480 takes 22% less CPU time and the torture test 9% less.
- **The torture test** has a layer-lined orange 3DBenchy, a puzzle cube from a colored STL and a
  ring from an OBJ file on the floor in front. Its reference render, README preview and full-size
  image are regenerated.
- The slow render tests (`render_torture`, `render_benchy`, `network_benchy`, `render_prism`,
  `network_prism`) carry the CTest label `slow`, so `ctest -LE slow` runs only the quick ones. CI's Windows job
  skips them, as its runners are small; Linux, macOS and the sanitizer job still run them.
- `.gitignore` still ignores Visual C++ `.obj` files, but no longer OBJ models in `scenes/models/`;
  `.gitattributes` marks STL files binary and OBJ files text.

### Fixed

- `CMesh::Intersect` on a mesh with no faces read the first node of its empty tree; it now misses.
- Loading 3DBenchy took minutes on Windows: the hash that joins its corners left its low bits the
  same for every corner (a float made a double has 29 low bits of zeros), and MSVC's tables pick a
  bucket by the low bits, so all 225,706 went in one. The hash now mixes every bit. And each mesh
  holds the model it read, so the copies of a scene a render makes really do share one reading.

## [2026-alpha-0.10] - 2026-11-20

Solids and spectra: constructive solid geometry, which makes lens blanks, bowls and drilled dice
from spheres, boxes, cylinders, cones and meshes, and glass that splits light into colors by its
Abbe number. Plus a sample clamp on the camera that takes the bright specks out of rough glass and
area lights. Scenes without the new fields render byte for byte as before.

### Added

- **Constructive solid geometry** (`"type": "csg"`): a solid made from two or more closed shapes,
  its `objects`, by `operation`: `"union"` (inside any of them), `"intersection"` (inside all of
  them) or `"difference"` (inside the first and none of the rest). The shapes can be spheres, boxes,
  capped cylinders and cones, meshes (which must be closed) and other csgs; planes, triangles and
  open cylinders and cones are refused.
  - Along a ray the csg asks each shape for every crossing, from just past the one before, so an
    odd number ahead means the ray starts inside it. Walking the crossings in order, the first
    where the solid's inside changes is the hit, and the normal there is the crossed shape's,
    turned inside out on a subtracted shape. A shape's last hit part (a mesh's face, an inner
    csg's shape) is kept with each crossing, so nested csgs and meshes shade with the right
    normal.
  - It shades as one object with its own `materials` and `bump`, so glass made of parts is entered
    and left as one piece. With `"childMaterials": true` each surface is shaded with the materials
    of the shape it comes from (`CObjects` gained a list of materials to shade with, used by the
    csg only). Its surface coordinates are those of the shape each surface comes from, so image
    textures and normal maps work on it.
  - A ray leaving its surface (a shadow or a reflection) skips only that surface, so a bowl shades
    and reflects its own inside. Its bounding box (all its shapes' for a union, their overlap for an
    intersection, the first shape's for a difference) puts it in the scene's tree.
  - Each object can now give its outward normal at a point (`CObjects::SurfaceNormal`), the part
    its last hit was on (`HitPart`), and whether it is closed (`IsClosed`); shading is unchanged.
- **Glass that splits light into colors.** A `transparent` material takes an `abbe` number
  (default 0, no dispersion; otherwise at least 5). A ray traced in every color splits into three
  where it first meets such glass, red, green and blue, each bent by its own index from the same
  Cauchy curve the lens uses (now `CLens::DispersedIndex`, through `indexOfRefraction` at the
  d line and the Abbe number), and each keeping only its own color of what it sees. After that each
  stays in its color (rays now carry their channel, `CRay::GetChannel`, and rays made from them
  keep it), so further glass bends it by that color's index, and rays from a chromatic lens, which
  are already in one color, don't split again. A flint prism or ball fringes the edges of what is
  seen through it with color. Ray traces from the eye, so a prism casts no rainbow on the floor.
- **The sample clamp.** The camera's `clamp` (default 0, off) is the brightest any one sample's
  red, green or blue may be before the sampler averages it in. A rare ray that finds a light
  through rough glass, off a rough mirror or from an area light can be many times brighter than
  its pixel's other rays and show as a lone speck (a "firefly"); a clamp of 1.5 to 2 removes them,
  at the cost of a little of the brightest highlights.
- **`scenes/csg_test.ray`:** a glass lens blank, a bowl (blue outside, white inside, clay at the
  cut rim, by `childMaterials`), a die with drilled black pips (a rounded cube that is itself a
  csg) and a hammered gold capsule. **`scenes/prism_test.ray`:** a flint glass prism (an
  intersection of three turned boxes) and ball (index 1.62, Abbe number 20) before white bars.
  New tests: `render_csg`, `render_prism` (with reference renders and README previews),
  `roundtrip_csg_test`, `roundtrip_prism_test`, and `network_csg` and `network_prism`, which must
  match threads byte for byte. `format_test` checks where rays hit a union, an intersection, a
  difference and a nested csg, and the normals there, from outside, from inside and leaving the
  surface while ignoring the csg; the bounding boxes; that `childMaterials` shades each surface with
  its own shape's materials and that otherwise the csg's own shade it all; that a csg round-trips
  with its bump map, and that bad operations, too few shapes, open shapes and unknown types are
  reported. It checks that dispersed indices follow the Abbe number and match the lens's, that blue
  bends more than red, that a ray in every color sees exactly, channel by channel, what rays traced
  in each color alone see, that straight through the middle nothing changes, that glass without an
  Abbe number treats every color alike, and that the clamp caps each channel, is saved, and is
  copied with the camera.

### Changed

- **The torture test has a flint glass prism, a die with drilled pips, and a clamp.** A flint
  glass prism (a csg, Abbe number 20) stands before the mirror ball and splits what is seen through
  it into colors, a die (a csg with `childMaterials`) sits in front of the frosted ball, and each
  sample is clamped at 1.5, which takes the bright specks out of the frosted ball and the brushed
  tube. Its reference render, README preview and full-size image are regenerated. A full-size
  Release render does about 16% more work than 0.9's (25.5 against 22.0 CPU minutes here), a
  little under two minutes on an idle 16-core machine.

  ![Before and after: the prism test without and with an Abbe number; below, two crops of the full-size torture test at 0.9 and 0.10](docs/images/changelog/csg-dispersion.png)

  Top, the new prism test with its glass's Abbe number taken out, and as it is: the white bars seen
  through the prism and the ball break into red, green and blue. Middle, the torture test before
  and after: the new flint prism before the mirror ball, full of color. Bottom, the frosted ball
  without and with the clamp: the white specks are gone, and the die with its drilled pips sits in
  front.

## [2026-alpha-0.9] - 2026-11-20

Light and sky: spot lights with soft edges, directional sunlight whose shadows blur with distance,
and environment maps, a sky gradient or an HDR picture of the surroundings that shows behind the
scene, in mirrors and through glass, and can light it too. Scenes without the new fields render
byte for byte as before.

### Added

- **Spot lights** (`"type": "spot"`): a `position`, a `direction` and a `color`, shining in a cone
  out to `angle` degrees from its axis (default 30, under 90). The edge of the pool fades over the
  last `falloff` degrees inside it (default 5) along a smoothstep, so a falloff of 0 is a hard edge.
  With a `radius` (default 0) it is a glowing disc rather than a point, shaded from `samples` points
  on the disc it shows each surface, as a sphere light is, so its shadows are soft; without one it
  is exactly a point light inside its cone.
- **Directional lights** (`"type": "directional"`): sunlight, from so far away that it arrives
  everywhere along the same `direction` (the way the light travels) with the same `color`, casting
  shadows the size of what casts them. It has no position: a shadow ray toward it goes
  `RAY_FAR_AWAY` (10⁶) scene units. With an `angle`, its angular diameter in degrees (the sun is
  about 0.53), it is a disc in the sky shaded from `samples` directions, so its shadows are sharp
  near what casts them and blur farther away.
  - `CLight::ToLight` gives the vector a shadow ray follows: to the light's position, or back along
    a sun's direction. Point lights work it out exactly as before.
- **Environment maps** (a scene's `environment`): what a ray that leaves the scene sees, instead of
  the flat `background`, whether it is a camera ray that missed everything or a reflected or
  refracted ray that escaped (`CScene::Escaped`). Two kinds:
  - `"sky"`: a gradient by height from `horizon` to `zenith` above and to `ground` below, blended by
    the height raised to `exponent` (default 0.5).
  - `"image"`: an equirectangular (latitude-longitude) picture of the surroundings in a Radiance
    HDR file (`.hdr`, RGBE, flat or run-length encoded: `CEnvironment::ParseHdr`) or any image a
    texture can be (PNG, PPM, Ray raw), turned about +y by `rotation` degrees, looked up bilinearly
    and wrapped around its sides. HDR colors are linear and may be far brighter than white, so a
    sun in the sky stays bright in a mirror. The file goes into a saved scene's archive, and a
    scene copy sent to a task carries its bytes (`data`), so networked engines need no files and
    match threads byte for byte.
  - Both take an `intensity` (default 1).
- **Image-based lighting.** With `samples` (default 0, off), the environment lights diffuse
  surfaces too. The light a surface would get from the whole sky in front of it, for every way it
  could face, is worked out once when the scene loads (the sky averaged over a 64 × 32 grid, so a
  small bright sun counts in full, then weighed by solid angle and cosine into a 32 × 16 map), so
  it is smooth, with no grain. Each point a ray hits then sends `samples` shadow rays toward the
  sky, spread by the cosine and stratified like area lights' samples, and the share that get out
  scales that light, so corners, crevices and the ground under things are darker. Shiny materials
  (specular, reflective, transparent) take the sky as their reflections, not as light
  (`CMaterial::LitBySky`). It costs `samples` shadow rays at every point a ray hits.
- **`scenes/lights_test.ray`**: three spot lights (a warm one with a hard edge, a white one with a
  soft edge, and a blue soft-edged disc with soft shadows) and a low sun with an angle of 4°, on a
  box, a ball, a cone and two posts. **`scenes/environment_test.ray`**: the HDR sky behind a mirror
  ball, a glass ball, a white ball and a red one on a checkered floor, lit by the sky (`samples` 8)
  and by a sun along the sky's own. New tests `render_lights`, `render_environment` (with
  reference renders and README previews), `roundtrip_lights_test`, `roundtrip_environment_test`,
  `network_lights` and `network_environment`. `format_test` checks that a spot light's cone is full
  inside its falloff, empty outside it and a smoothstep between, on the floor too; that half a
  spot's disc hidden gives half its light; that sunlight is the same everywhere, falls along its
  direction and casts a shadow the size of what casts it, with a soft edge when it has an angle;
  that HDR files decode exactly, flat or run-length encoded, and that damaged ones are refused; that
  an environment shows each pixel along its own direction, wraps across its seam, turns with its
  rotation and scales with its intensity; that a sky blends as it should; that a uniform sky lights
  a surface facing any way the same, a half sky by how much of it a surface faces, and the foot of a
  wall with about half; that a specular material isn't lit by the sky; that the new fields read
  back the same; and that bad settings are reported.
- **`tools/make_textures.py`** also makes `scenes/textures/sky.hdr`: a 512 × 256 afternoon sky,
  run-length encoded, with clouds on a flat layer, low hazy hills, sandy ground and a sun 60 times
  brighter than white.

  ![Before and after: the lights test with point lights (left) and with spot lights and a soft sun (right); the environment test with a flat background (left) and an HDR sky (right); and a full-size crop of the torture test at 2026-alpha-0.8 and 2026-alpha-0.9](docs/images/changelog/lights-environment.png)

  Top, the lights test with each spot light as a point light at the same place and the sun as a
  far point light, and as it is: pools of light with hard and soft edges, the blue spot's soft
  shadows, and the sun's long shadows blurring away from the posts. Middle, the environment test
  with the flat background, and with the sky: clouds in the mirror ball, the sky bent through the
  glass, and the floor lit by the sky and darker under each ball. Bottom, a full-size crop of the
  torture test: the sky over the mirror wall and in the mirror ball, and the spot light's pool.

### Changed

- **The torture test uses the new features:** it is under `textures/sky.hdr`, turned so the sun
  stands over the key light, which shows in the mirrors and glass and lights the diffuse surfaces
  (`samples` 1), with a soft-edged spot light with a radius on the teapot and a low sun with an
  angle of 1.5° along the sky's. The other lights are dimmed to keep its brightness. Its reference
  render, README preview and full-size image are regenerated. Each new light, and the sky's light,
  adds a shadow ray at every point a ray hits, so a full-size Release render takes about 1.7 times
  as long as at 2026-alpha-0.8: about a minute and a half on an idle 16-core machine.

## [2026-alpha-0.8] - 2026-11-20

Surface detail: bump and normal maps that tilt the shading normal so surfaces look dented, grooved
or rough while their shapes stay smooth, and PNG image textures of every kind, read by Ray's own
decoder. Scenes without the new fields render byte for byte as before.

### Added

- **Bump and normal maps.** Any object takes a `bump`: a `texture` and a `mode`. In `"height"`
  mode (the default) the texture is read as heights (the average of its red, green and blue, times
  `depth`, default 0.05 scene units) and the normal tilts down their slope, found by looking the
  texture up `step` (default 0.001) either side of the point along the surface. Solid textures need
  no surface coordinates, so `noise` makes hammered metal or orange peel on anything, and an
  object's own wood or marble texture makes its grain stand out. In `"normal"` mode the texture is a
  tangent-space normal map (OpenGL convention: flat is (0.5, 0.5, 1), green toward increasing v),
  tilted by `strength` (default 1); the surface's u and v directions are worked out from its
  surface coordinates, so it works on every object that has them, across a sphere's seam too.
  - The bump map belongs to the object, not to one of its materials, so the diffuse shading, the
    highlight, and reflected and refracted rays all follow the same bumps; a mesh's faces share the
    mesh's, as they share its materials (`CObjects::BaseShade` tilts the normal once, before any
    material sees it).
  - A tilted normal that would face away from the ray, as at the rim of a sphere, is passed over
    for the smooth one, so a surface is never lit from behind.
  - Nothing new crosses the wire beyond the scene's own fields: images in a bump map travel inside
    the scene like any texture's, so networked engines match threads byte for byte.
- **PNG image textures.** An `image` texture (and so a normal map) can be a PNG of any kind:
  grayscale, RGB, palette, grayscale with alpha or RGBA, at 1, 2, 4, 8 or 16 bits a channel,
  interlaced or not (`CPngImage`). Low bit depths are scaled to the full range, 16-bit channels
  rounded to 8 bits, and alpha is ignored. The data is inflated by a small decoder of our own, so
  nothing new is needed to build; chunk CRCs and the zlib checksum are checked, and a damaged or
  truncated file is reported when the scene loads, never read past. A saved scene keeps the PNG
  file itself in its archive.
- **`scenes/bump_test.ray`**: a brick wall (a PNG color texture and an interlaced PNG normal map)
  lit from the side, a hammered copper ball and an orange-peel ball, a box embossed with bricks by a
  16-bit grayscale PNG height map, and a wood floor bumped by its own grain. New tests
  `render_bump` (with a reference render and a README preview), `roundtrip_bump_test` and
  `network_bump`. `format_test` decodes PNGs of every color type and bit depth, interlaced and
  not, with every filter type, exactly; refuses damaged CRCs, every truncation, palette indices past
  the palette and unknown critical chunks; inflates stored and dynamic Huffman blocks (one made by
  zlib) and catches a wrong checksum and damaged data; checks that a height ramp tilts the normal
  by exactly depth times its slope, that a normal map tilts it toward u by its red and toward v by
  its green times `strength`, that a flat map changes nothing on a sphere, that a normal facing away
  from the ray is passed over, that every object type saves and reads back its `bump` and a mesh's
  faces share it, and that bad settings are reported.
- **`tools/make_textures.py`** makes the three brick PNGs in `scenes/textures/` (color, normal map
  and 16-bit height map) with only the Python standard library.

  ![Before and after: the bump test with smooth surfaces (left) and with bump and normal maps (right); below, the torture test's foreground before and after](docs/images/changelog/bump-maps.png)

  Above, the new test scene with its bump maps taken out, and as it is: the copper ball is
  hammered, the orange has its peel, the plain box is embossed with bricks, the floor's grain
  stands out, and the bricks' edges catch the side light. Below, the torture test: the gold tube is
  hammered, and the box behind the teapot is now bricks, a PNG texture with a PNG normal map.

### Changed

- **The torture test uses the new features:** the textured box is bricks (`bricks.png` with the
  `bricks_normal.png` normal map), the gold tube and the green cone are hammered by `noise` height
  maps, and the mirror's wooden frame is bumped by its own grain. Its reference render, README
  preview and full-size image are regenerated.

## [2026-alpha-0.7] - 2026-11-20

Softness: frosted glass and brushed mirrors, and area lights that cast soft shadows, all picking
their directions and points from where each ray falls in its pixel, so a stratified sampler
smooths them and every render is the same each time. Scenes without the new fields render byte
for byte as before.

### Added

- **Rough glass and mirrors.** `transparent` and `reflective` take a `roughness` (default `0`, up
  to `1`). Each ray bends or reflects about a microfacet normal drawn from a GGX
  (Trowbridge–Reitz) distribution of that roughness about the surface's normal, so frosted glass
  blurs what is behind it and a brushed or satin mirror blurs its reflection; a microfacet that
  would send the ray the wrong way through the surface is passed over for the smooth direction.
  Smooth materials don't write a `roughness`, so existing scenes save as before.
- **Area lights: `sphereLight` and `rectangleLight`.** A glowing ball (`radius`) or panel (sides
  `edge1` and `edge2`, shining only to the side `edge1` × `edge2` points to), each with `samples`
  (default `1`, up to 256). Each point is shaded from that many points of the light, each with its
  own shadow ray and an even share of its color, so shadows are dark where none of the light can be
  seen and fade through a penumbra where some can. Like point lights they don't fall off with
  distance and the camera doesn't see them; point lights are unchanged.
- **Where the samples come from.** Each ray carries a sample point (where its primary ray fell in
  its pixel) and a key (from its pixel and the bounces since). A rough surface or an area light uses
  that point, shifted, turned and mirrored by a hash of the key, its depth and what it's for, so a
  sampler that spreads its rays evenly over a pixel (`stratified`, `adaptive`) spreads them evenly
  over the blur and the light. A ray made at a surface picks again from a point hashed from its
  parent's: reusing the same point there tied each bounce to the one before in a way fixed for the
  pixel, and frosted glass came out with a speckle that more rays never smoothed. Nothing is random,
  so networked engines match threads byte for byte; nothing new crosses the wire.
- **`scenes/soft_test.ray`**: three glass panes before a striped poster (clear, roughness 0.08 and
  0.3), a mirror ball and a brushed gold one, and soft shadows from a rectangle light and a sphere
  light, with a 6×6 stratified sampler. New tests `render_soft` (with a reference render and a
  README preview), `roundtrip_soft_test` and `network_soft`. `format_test` checks that the new
  fields read, save and read back, that bad values are reported, that GGX microfacets tilt as the
  distribution says (half within atan of the roughness), that a sphere light's points lie on the
  disc it shows, that a rectangle light shines only to its front, that hiding half of one gives half
  its light, and that rough glass is the same every time for the same ray.

  ![Before and after: the soft test with smooth glass and point lights (left) and with frosted glass, a brushed ball and area lights (right); below, the torture test before and after](docs/images/changelog/soft-lights.png)

  Above, the new test scene drawn with what the renderer had before (smooth surfaces, point lights
  at the area lights' centers) and as it is now: the middle and right panes blur the stripes behind
  them, the gold ball's reflection is brushed, and the shadows of the post and the red ball are soft
  at their edges. Below, the torture test: the glass ball is frosted, the gold tube brushed, and the
  shadows soften under the new sphere and rectangle lights.

### Changed

- **The torture test uses the new features:** the glass sphere is frosted (roughness 0.12), the
  gold tube brushed (0.15), the key light a sphere light of radius 3 and the overhead fill a 3 × 3
  rectangle light. Its reference render, README preview and full-size image are regenerated; its
  description in `scenes/README.md`, which still had the copper teapot and black frame, is brought
  up to date.
- **`CLAUDE.md`: every new feature goes into the torture test** in the same change, with its
  reference render, README preview and full-size image regenerated; and every release updates the
  release gallery.

## [2026-alpha-0.6] - 2026-11-20

Solid noise textures (marble, wood, and noise for granite and stone) and glass that absorbs light
by how far it travels inside, shown in a new test scene and worked into the torture test.

### Added

- **Solid noise textures: `marble`, `wood` and `noise`.** They fill space rather than lie on a
  surface, so an object looks carved from a block of the material and needs no surface
  coordinates. Each works out a value from Perlin gradient noise (his 2002 form, with a shuffle
  picked by `seed`) and looks it up in a ramp of `colors`. `marble` draws thin veins where bands
  across `axis` meet, bent by `turbulence`. `wood` draws rings about an axis, wobbled by noise.
  `noise` gives smooth layered noise, or sharp-creased turbulence for granite and stone. All take
  `scale`, `origin`, `turbulence`, `octaves` and `seed`; see `scenes/README.md`.
- **Glass that absorbs by the distance light travels inside it.** A `transparent` material's new
  `attenuationColor` and `attenuationDistance` give the color light is left after going that far
  through the object. Twice as far gives that color squared (Beer–Lambert). Thick glass is deeper
  in color than thin, and a glass ball is darker through its middle than at its rim. Each ray
  carries the transparent object it is inside (`CRay::GetInside`), so the surface where it comes
  out knows how far it went. A ray turned back inside past the critical angle keeps absorbing.
  Without the new fields nothing changes, and every existing render is byte for byte the same.

  ![Before and after: green glass slabs 0.15, 0.5 and 1.2 thick and an amber ball, tinted flat by color (left) and absorbing by distance (right)](docs/images/changelog/absorption.png)

  On the left, the old way: a flat tint at each surface, so all three slabs are the same green. On
  the right, absorption: the thin slab is pale and the thick one dark. The amber ball is deepest
  through its middle and lightens toward its rim.
- **The torture test uses them too.** The teapot is polished white marble instead of copper, the
  mirror's frame is wood (and a little wider, 16.2 by 5.6, so the grain shows round the mirror),
  and the glass cube is clear glass that turns green by the distance light goes through it. The
  `torture_test` reference render, its README preview and the full-size README image are
  regenerated.

  ![Before and after: the torture test with a copper teapot, a black frame and a flat green cube (left), and a marble teapot, a wooden frame and an absorbing glass cube (right)](docs/images/changelog/torture-materials.png)

  Look at the teapot's gray veins, the wood grain round the mirror, and the cube: deeper green
  where light crosses more glass.
- **`scenes/solid_textures_test.ray`** shows both: a white marble sphere, a green marble cube, a
  wooden log and floor, a granite wall, the three slabs and the amber ball. New tests:
  `render_solid_textures` (with a reference render and a README preview),
  `roundtrip_solid_textures_test`, and `network_solid_textures`, which must match threads byte for
  byte. `format_test` checks that the noise is smooth, within about −1 to 1 and 0 on its lattice;
  that each seed gives its own noise and always the same one; that the color ramp blends evenly;
  that every texture round-trips through JSON; and that bad settings are reported. It also checks
  that a ray through a glass ball keeps exactly `attenuationColor` to the power of its chord over
  `attenuationDistance`.

## [2026-alpha-0.5] - 2026-11-20

Faster: plain value types for vectors and colors, a bounding volume hierarchy over the scene,
shadow rays that stop at the first hit, and lens tables worked out once and saved with the scene.
Every render is byte for byte what it was; the full-size torture test takes about a minute on a
Release build. Plus the `adaptive` sampler.

### Added

- **The `adaptive` sampler** (`--aa adaptive`, or `{ "type": "adaptive" }` in a scene): each
  pixel gets at least `min` rays (default 9), then more, one at a time, until the standard error of
  its brightness is under `threshold` (default 0.01) or it has `max` (default 64). Rays follow the
  R2 low-discrepancy sequence, shifted for each pixel by a hash, so any number of them is spread
  evenly over the pixel and over a real lens, and the image is reproducible and the same in every
  task. On the torture test at 320×240, measured against a 144-ray render: the scene's 5×5
  stratified sampler (75 rays a pixel with the three channels) has an RMS error of 2.54 levels;
  `adaptive` has 2.23 with 18% fewer rays, and with `min` 16, 1.84 with the same rays. New tests:
  `render_sampler_adaptive` (with a reference render and a README preview) and
  `network_sampler_adaptive`, which must match threads byte for byte. Samplers now get each ray's
  color before making the next, which `CTileTracer` always did.
- **A lens's exit pupil tables are worked out before the scene is sent, and saved with it.** The
  master works them out once, on every core, when the scene is loaded; they go into the lens's
  record (`exitPupil`: the tables as exact base64 doubles, and a fingerprint of the setup they are
  for), so tasks and engines use them instead of working them out each, and a saved scene loads
  without working them out. If the lens, focus, aperture or sensor changes, the fingerprint no
  longer matches and they are worked out again. `lens_test`, `chromatic_test` and `torture_test`
  are re-saved with theirs; renders are byte for byte the same.

### Changed

- **Faster tracing, with every render byte for byte the same.** On a Release build, the torture
  test at 320×240 went from about 13.0 s to 6.7 s, and `scan_test` with 9 random rays a pixel at
  1280×960 from 7.3 s to 5.4 s:
  - `CVector` and `CColor` are plain value types: no virtual functions, and their small members
    are inline, so the compiler can keep them in registers. The biggest single gain.
  - The scene keeps its objects in a bounding volume hierarchy: each object reports a bounding box
    (`CObjects::GetBounds`; planes have none and are tested every time), and a ray tests only the
    objects in boxes it passes through. Of objects hit at exactly the same distance, the first in
    the scene wins, as when every object was tested in order; `format_test` checks that the tree
    and the plain loop find exactly the same hits and shadows.
  - Shadow rays stop at the first thing in the way: a mesh stops at the first face it finds in its
    tree (`CObjects::Occludes`), and the object that blocked the last shadow ray is tried first.
  - A chromatic lens no longer traces the sampler's own ray through the glass, which was only used
    for where the sample falls; it is made again for each color anyway (`CCamera::SetAimOnly`).
  - A lens works out the index of each glass in each color once, instead of in every step of every
    ray.
- `scenes/README.md` no longer says reflected rays keep their parent's influence: they carry it
  times their material's share, so rays off weakly reflective surfaces stop after a few bounces.
- `CLAUDE.md`: time renders with a Release build; bounded objects override `GetBounds`, and objects
  made of parts `Occludes`.

### Fixed

- Release builds warned that parts of a task's events and inbox messages might be used
  uninitialized when copied; they now start at defaults.

## [2026-alpha-0.4.1] - 2026-11-20

Real lenses cast blocked rays again, so lens renders have almost no grain from the lens.

### Changed

- **A real lens casts a blocked ray again instead of letting it go black, so lens renders have
  almost no grain from the lens.** Whether a ray gets through the lens depends only on the lens
  and where it starts on the sensor, never on the scene. So the lens now works out, once, the share
  of rays aimed at its rear element that get through, at each ring of the sensor and in each color.
  A ray the lens blocks is cast again at another point in the exit pupil (up to 64 times, at
  points hashed from the first, so every run and every task makes the same ones) until one gets
  through, and that ray counts for the share. Brightness and vignetting are as before, but how
  many of a pixel's rays happened to be blocked no longer shows as grain.
  - On a plain grey background through the double Gauss, the difference between neighboring
    pixels falls from 0.022 (2026-alpha-0.4) and 0.038 (2026-alpha-0.3) to 0.002. Brightness
    matches a 1,024-ray render of the old sampling within 0.3% (1.2% in the corners, within that
    render's own noise).
  - The share is measured on the same grid as the exposure, so the center of the image is exactly
    as bright as through a pinhole.
  - The `lens_test` and `torture_test` references are regenerated, with their previews in the
    README; `chromatic_test`, whose lens blocks nothing in its frame, is unchanged, as is every
    render without a lens. What grain is left comes from the scene: out-of-focus edges and
    textures blending.

    ![Before and after casting blocked rays again: lens_test, the torture test, and a full-size crop of it](docs/images/changelog/recast.png)

## [2026-alpha-0.4] - 2026-11-19

New shapes and a new way to share out the work: cylinders, cones and boxes; meshes with a bounding
volume hierarchy; a torture test of everything through a real lens; PNG and high dynamic range
output; and tasks that pull tiles of the image, so camera rays are made in parallel and engines can
come and go.

### Added

- **Cylinders, cones and boxes.** Three new object types for scene files (documented in
  `scenes/README.md`):
  - `cylinder`: `base`, `top` and `radius`.
  - `cone`: `base`, `top`, `baseRadius` and `topRadius` (default 0, a point). A cone with a
    `topRadius` is truncated.
  - `box`: `center`, `size` (one number for a cube, or `[x, y, z]`) and `rotation` (degrees about
    x, then y, then z).

  Cylinders and cones point any way, from `base` to `top`. They are capped by default; with
  `"capped": false` they are open shells that can be seen into and shadow and reflect themselves
  inside. All three have their own surface coordinates for textures.

  The new sample scene `scenes/primitives_test.ray` has its own reference render and tests:
  `render_primitives`, `roundtrip_primitives_test`, and `network_primitives`, which must match the
  threaded render byte for byte. Its preview is in the README's expected-output table. Look for:
  - the inside of the open yellow tube, dark except where light falls through its open end;
  - the image texture upright on each face of the cube and wrapped around the truncated cone, with
    the grid filling its top cap;
  - the floor seen through the turned glass box, bent by refraction.

  ![The new primitives_test scene](docs/images/tests/primitives_test.png)

  `format_test` checks where rays hit each shape and the normals there, open and capped ends, rays
  from inside, surface coordinates, and the errors for bad sizes and radii. No existing render
  changes. The scene editor shows the new objects in its tree but has no dialogs to add or edit
  them yet.

- **Torture test.** `scenes/torture_test.ray` uses everything at once: every kind of object (sphere,
  plane, cylinder, cone, box, triangle, and the teapot mesh), mirrors, glass, image and checker
  textures, a reflective floor and a black-framed mirror wall, seen through the double Gauss lens with a 5×5
  stratified sampler (25 rays a pixel, each traced in red, green and blue) at 1024×768. The
  `render_torture` test renders it at 160×120 and compares it with a new reference render, which is
  in the README's expected-output table; `roundtrip_torture_test` loads and saves it. The lens
  focuses on the teapot at f/2 with a scene unit of 5 cm, so the depth of field is shallow. Look
  for the teapot and the scene behind the camera in the mirror wall, blurred because their light
  travels farther than the teapot's; the floor bent through the glass sphere and the green glass cube; and the
  nearest checks of the floor out of focus. The grain is the lens's: each of the
  25 rays takes a different path through the glass.

  ![The torture test at 1024x768](docs/images/torture_test.png)

- **PNG and high dynamic range output.** `raythrower --png <file>` writes the image as a PNG, and
  `--hdr <file>` writes every pixel's linear, unclipped color as a Radiance HDR (`.hdr`, RGBE)
  file, so highlights brighter than white survive for image editors, Blender and HDR viewers. Both
  are written by the new `CImageExport`, with a small deflate encoder of its own for PNG, so no
  zlib is needed. The raw format is still what the trace writes.
- **The `hdr` color model** (`--color hdr`, or `{ "type": "hdr", "exposure": 1 }` in a scene):
  colors scaled by `exposure` go unclipped into `--hdr` files, and 8-bit files get them clipped
  and sRGB-encoded. Color models now give the linear color for HDR files (`ToLinear`); `reinhard`'s
  is scaled by its exposure, and the others' is the traced color as it is.
- New tests: `render_color_hdr` (with a reference render, the same as `srgb` at exposure 1), unit
  checks of RGBE encoding and the `hdr` model, and `image_output`, which renders `scan_test` with
  `--png` and `--hdr` and decodes both with `tools/check_image.py`. The PNG must match the raw
  image exactly, and the HDR file within RGBE's precision, with colors above 1. It runs when CMake
  finds Python 3.

### Changed

- **Real lenses aim their rays at the exit pupil, so lens renders are less grainy.** A ray from the
  sensor used to go toward any point of the lens's rear element, and many were blocked by the
  aperture stop, especially toward the edges where the lens vignettes: blocked rays come back
  black, and how many varied from pixel to pixel. Now, for each of 64 rings of the sensor out from
  the center, the lens works out the exit pupil: an ellipse on the rear element around everywhere
  light gets through, found by tracing a grid of rays (in every color, for a chromatic lens). Rays
  are aimed only inside it, and each counts for the ellipse's share of the rear element
  (`CRay::GetWeight`), so the image is exactly as bright as before on average.
  - On a plain grey background through the double Gauss, the pixel-to-pixel noise falls by about a
    quarter at the center and nearly 40% at the edges and corners. `lens_test` is about 37%
    smoother, and the torture test about 27%. Average brightness is unchanged (within 0.3%).
  - When light gets through the whole rear element (as in `chromatic_test`, whose last surface is
    the stop), the lens aims at all of it, as before.
  - The rings are worked out the first time a ray needs them, and shared by every copy of the lens
    in the program, so the worker threads split the work and the master does none.
  - The `lens_test`, `chromatic_test` and `torture_test` references are regenerated, with their
    previews in the README; no other render changes. Look for the finer grain across the frame and
    the cleaner edges:

    ![Before and after exit-pupil sampling: lens_test, chromatic_test, the torture test, and a full-size crop of it](docs/images/changelog/exit-pupil.png)
- **Tasks pull tiles of the image instead of being dealt batches of rays.** The master splits the
  image into tiles (32×32 pixels, `raythrower --tile` to change it) and keeps them in a queue. Each
  task, a thread or a networked `rayengine`, asks for a tile and traces it with the new
  `CTileTracer`: it runs the camera's pixel sampler for the tile, makes the camera rays itself
  (through the lens, once a channel for a chromatic one), traces them, and sends back the tile's
  linear pixels, then asks for the next. Faster tasks take more tiles.
  - Making camera rays was the master's job, on one thread. With a real lens that held the torture
    test to about 3 of 16 cores. Now it takes 3 min 46 s at 1024×768 instead of 13 min 44 s,
    using about 10 cores.
  - Renders are byte for byte what they were: all 36 reference renders, and the full-size torture
    test, match. Samplers sum in fixed point, and a ray two tiles share (a corner of the `corners`
    sampler) is traced by both and comes out the same.
  - **Engines can come and go.** With `--listen`, `-N` engines must connect before tracing starts,
    but more can connect at any time, even mid-render: they get the scene and start asking for
    tiles. An engine that drops out has its unfinished tiles handed to the others. A trace fails
    only if every engine is gone and none connects within the `--timeout`. The new `engine_churn`
    test runs one engine that quits after its first tile and another that joins mid-trace, and the
    image must match threads exactly.
  - The wire protocol is version 4: `MESSAGE_REQUEST`, `MESSAGE_TILE`, `MESSAGE_PIXELS` (the
    pixels as doubles) and `MESSAGE_STOP` replace the ray and color batches. Engines and masters
    must come from the same release.
  - `CPixelSampler::Begin` takes a tile (`left, top, width, height`), in image coordinates;
    `BeginImage( width, height )` samples a whole image. `CPixelWriter` is now an interface:
    `CImageWriter` writes the image through the color model, and `CTileTracer` keeps a tile's
    pixels.
- **Meshes are much faster.** A mesh keeps its faces in a bounding volume hierarchy, so a ray tests
  only the faces in boxes it passes through instead of every face. The teapot renders about 30
  times faster (41 s to 1.4 s at 320×240 on 16 cores). Renders are byte for byte the same: of faces
  hit at exactly the same distance, the tree picks the first in the mesh, as testing every face in
  order did. `format_test` checks that the tree and the plain loop find exactly the same hits.
- `.gitignore` ignores `nohup.out`.

### Removed

- `raythrower --batch` (rays per batch), and `CRayArray` and `CColorArray`, which carried the
  batches; `--tile` sets the work unit's size instead.

### Fixed

- `texture_checks` failed on Windows: it wrote the texture's absolute path into the test scene
  with backslashes, which JSON reads as escapes. It now writes the path with forward slashes.

## [2026-alpha-0.3] - 2026-11-19

The ray tracing has resumed: a corrected camera, anti-aliasing, color models, real lenses with
chromatic aberration, meshes and the Utah teapot, textures, corrected materials, and scenes saved
as JSON inside IASLib resource archives.

### Added

- **JSON scene files.** Scenes are saved as human-readable JSON (version 3 of the `.ray` format,
  same extension) that can be written and edited by hand. Only the camera is required; anything
  left out takes its default. Unknown fields are errors, so misspellings are caught, and every error
  says where it is (`objects[0].materials[1]: unknown field "colour"`). The format is documented in
  `scenes/README.md`. It adds the background color, the camera's sampler and color model, and
  triangle and mesh options to what the binary format held, and keeps every 1997 setting, the
  never-implemented ones under `settings.reserved1997`. Saved numbers are rounded to six decimal
  places, and angles are in degrees. Built on IASLib's JSON support, which the build now turns on.
  - Each scene class reads and writes its own fields (`ToJson`/`FromJson`); the object and material
    registries give each class a JSON `type` name and can create one empty.
  - `CScene::GetLoadError` says why a load failed; a binary scene from 1996–1999 is recognized and
    reported as no longer readable.
- **Pixel samplers.** A camera owns a `CPixelSampler` that makes its primary rays and turns their
  colors into pixels, so new anti-aliasing or ray generation schemes are new subclasses attached
  with `CCamera::SetSampler` or named in the scene. `CTaskMaster::TraceScene` just runs the camera's
  sampler. Samplers are listed by name in `PixelSampler.cpp`.
  - `none` (`CCenterSampler`, the default): one ray through each pixel's center, as before.
  - `corners` (`CCornerSampler`): the first anti-aliasing mode. It traces five rays for each pixel,
    one at each corner and one at the center, and averages them. Each corner is traced once and
    shared by the four pixels around it, so it costs about two rays per pixel instead of five.
    Rays are tagged with their position on a doubled sample grid, so `rayengine` needs no change,
    and samples are summed in fixed point, so threads and networked engines produce identical
    images.
  - `box` (`CBoxSampler`): four rays per pixel, each halfway from the center to one of its corners,
    averaged equally.
  - `random` (`CRandomSampler`): a ray through the center worth half the pixel, and N rays at random
    points in the pixel sharing the other half (`samples`, N, from 1 to 1024, default 4). The points
    come from a hash of the pixel, ray number and `seed`, so images are reproducible and threads and
    engines agree.
  - `CPixelAccumulator`: the weighted, fixed-point, order-independent averaging the samplers share.
- **Texture mapping** (`CTexture`): any material can have a `texture` that gives its color at each
  point. Textures: `checker` (two colors, in surface coordinates or `solid` in the scene) and
  `image` (PPM P6/P3 or Ray raw files, bilinear, with `scale`, `offset`, `repeat` and `srgb`).
  Objects give surface coordinates (`CObjects::SurfaceCoords`): spheres by longitude and latitude,
  planes along two axes across them, triangles and meshes from new optional `uvs`. Image pixels
  travel inside the scene when it is copied to a task (`RayJson::CEmbedData`, base64 `pixels`),
  so networked engines need no files and still match threads exactly. Image files are read
  relative to the scene file, and saved relative to wherever the scene is saved (absolute when
  the two share only the root). New `scenes/texture_test.ray` and `scenes/textures/uv_grid.ppm`.
  - UV mapper: a mesh without `uvs` can have a `uvMap` (`planar`, `cylindrical`, `spherical` or
    `box`, about an `axis`, with an optional `center` and `scale`) that works out each face's
    corner coordinates when the mesh is built. Faces across a cylindrical or spherical seam are
    unwrapped, and pole corners take their face's angle. New `scenes/teapot_textured.ray`.
- **Real camera lenses** (`CLens`): a camera can have a lens prescription, spherical glass surfaces
  listed front to back as in lens patents, and rays are traced from the sensor back through each
  surface out into the scene. Rays the barrel or the aperture stop blocks go dark, so depth of
  field, vignetting, and the lens's aberrations and distortion come from the optics. The lens's
  focal length and widest f-number are worked out, the sensor is placed to focus at
  `focusDistance` (default: the look-at point), and exposure is set so the image center is as bright
  as through a pinhole (`CPixelWriter` now takes an exposure). The ray's position in its pixel picks
  where it crosses the lens, with a per-pixel shift, so evenly spread rays sample the lens evenly.
  Built in: `double-gauss-50mm` (50 mm f/2, US 2,673,491, as tabulated by Kolb et al. 1995). The
  example prescription in the design brief this started from turned out to be a diverging lens
  (focal length −16 mm), which can't form an image; such lenses are rejected with that message.
  A camera without a lens is the same pinhole as before, byte for byte. New `scenes/lens_test.ray`.
  - Chromatic aberration: surfaces take an `abbe` number for the glass that follows. Each glass's
    index is fitted to a Cauchy curve through its d-line index and Abbe number, and each sample is
    traced three times, red at the C line (656.3 nm), green at the d line (587.6 nm) and blue at
    the F line (486.1 nm), each keeping only its channel; the task master recombines them. The
    channel travels in the top bits of the ray's tag, so engines and the wire format are
    unchanged and networked images still match threads. Green uses the index as given, so focus
    and exposure are unchanged. `"chromatic": false` turns it off. The built-in double Gauss has
    its Abbe numbers (from Kolb's table; three of its glasses match catalogue SF15, F5 and LaF3),
    and is corrected for color (red and blue focal lengths within 0.06 mm), so its fringes are
    faint; new `scenes/chromatic_test.ray` uses an uncorrected BK7 singlet, whose color focus
    shift (0.75 mm) matches the textbook f/V.
  - `stratified` sampler (`CStratifiedSampler`): an n×n grid of equally weighted rays per pixel,
    each at a random point in its cell (`grid`, n, default 4; `seed`). Equal weights matter with a
    lens, where the `random` sampler's half-weight center ray makes every blocked ray a dark speck.
- **Triangles work out their own normals** from their corners, instead of storing them, by the
  edge traversal in the 1997 code (which had been commented out) with its order reversed:
  (V2 − V1) × (V3 − V2). The 1997 order made faces of standard models such as OBJ files face
  inward. The corner order decides the front; the two 1997 triangle scenes had their corners
  reordered to keep facing the camera, and are double-sided. New `doubleSided` (a single-sided
  triangle can't be hit from behind; a double-sided one is shaded from the side it is seen from)
  and `smooth` flags. Optional `normals` override the corner normals smooth shading blends (and
  make the triangle smooth); `triangle2.ray` keeps its 1997 tilted normals this way, which are what
  light it.
- **Meshes** (`"type": "mesh"`, `CMesh`): a vertex list and faces given as vertex indices. The
  faces are `CTriangle`s that share the mesh's materials. In a smooth mesh each vertex's normal is
  the sum of the normals of the faces around it, and faces blend their corner normals by barycentric
  weights, so shared edges show no seam; optional `normals`, one per vertex, replace the summed
  ones. Rays that miss the mesh's bounding box skip all its faces,
  and rays leaving a face skip only that face (`CObjects::Intersect` now takes the object to
  ignore), so a mesh shadows and reflects itself.
- **The Utah teapot** (`scenes/teapot.ray`, 6,320 triangles), and `tools/obj_to_ray.py`, which turns
  OBJ models into meshes (with options to smooth, weld repeated vertices, and flip the odd model
  wound the other way).
- **Color models.** A camera owns a `CColorModel` that turns each pixel's linear color, of any
  brightness, into the image's bytes; samplers now hand over unclipped colors through a
  `CPixelWriter`. Color models are listed by name in `ColorModel.cpp`:
  - `clip` (the default): clip at 1 and truncate, exactly as the 1997 image writer did;
  - `gamma`: gamma encoding, with a `gamma` setting (default 2.2);
  - `srgb`: the sRGB curve;
  - `reinhard`: Reinhard tone mapping on luminance, with `exposure` and `white` settings, then sRGB.
- `raythrower` options: `--aa <sampler>`, `--color <model>` and `--size <w>x<h>` override the
  scene's choices, and `--aa`/`--color` take settings after a colon (`--aa random:samples=9`); `--save <file>` saves the scene and exits; `--help` lists the samplers and color
  models. It prints the rays traced and the rays per pixel, and says why a scene couldn't be read.
  The scene editor does not offer a sampler or color model yet.
- An "Expected output" section in the README showing every reference render the tests compare
  against, labelled with its test, and `tools/render_previews.py`, which makes those previews
  (`docs/images/tests/`) from `tests/reference/renders.tar.gz`.
- `CRay::CreateRayAt`, which casts a primary ray through any point on the image,
  `CImageFile::PutRGB`, `CVector::Cross`, and `CScene::GetObjectAt`.
- Tests: material checks (Snell's law in and out, total internal reflection, specular edge
  cases and default index, and that shading a plane leaves it unchanged); UV mapper checks (each projection, seam unwrapping, poles, errors) and a textured teapot
  render; a texture render and a networked one (the image must reach the engines), texture checks
  (embedding, loading a copy without the files, errors); lens and chromatic renders (and a networked chromatic render, which must match threads),
  checks of each lens's color focus shifts, a lens render and lens checks (the double Gauss's focal length, f-number and focus, and
  the errors for unusable lenses), the stratified sampler, four scenes rendered with corner
  anti-aliasing, one with `box` and with `random` at 2, 4
  and 9 rays (and networked `random`, which must match threads exactly), one with each color
  model, and the teapot
  (new references in `tests/reference/renders.tar.gz`); networked engines must match threads with
  anti-aliasing on; rays and colors must cross the wire exactly; JSON scenes with mistakes must
  fail with the right message and leave the scene untouched; triangles must cull back faces only
  when single-sided, and smooth mesh faces must agree on the normal along a shared edge.

### Changed

- **Saved scenes are IASLib resource archives** (`CResourceFile`): `scene.json` and every file the
  scene uses (texture images), under the names the scene gives them, so one `.ray` file carries
  the whole scene. Saving writes beside the file and renames it into place, so a failed save
  leaves the old file. Plain JSON `.ray` files still load (the sample scenes stay JSON), and new
  `CScene::SaveJson` / `raythrower --save-json` writes JSON for editing by hand, extracting the
  files beside it. Files a scene names are read from its archive first (`RayJson::ReadSceneFile`)
  and collected into it when saving (`RayJson::SceneFileName`); names outside the scene's
  directory are stored under `files/`. The round-trip tests compare scenes rather than bytes,
  since archives record when they were written.
- The default trace depth is 16 levels (`settings.maximumDepth`; the camera ray is level 1, so 15
  reflections or refractions), up from the 1997 default of 15, and every sample scene uses it.
  The deepest bounces in `reflection_test`, `reflect_me` and `reflect_test2` change their renders;
  their references and the README gallery were regenerated.
- The sample scenes in `scenes/` are now JSON, converted from the 1997 originals and rounded to six
  decimal places. Rounding moves a few pixels by one level, and `triangle2` now blends its corner
  normals by barycentric weights instead of the 1997 inverse-distance weighting; the reference
  renders were regenerated.
- The wire protocol (version 3): the scene is sent as SJSON, IASLib's compact binary JSON; ray
  and color batches are fixed-layout big-endian IEEE-754 doubles (72 bytes a ray, 32 a color),
  which `RayWire::ToReadable` can show as JSON. SJSON was tried for the batches too, in stream,
  stateless and schema modes, but it costs 30–45 µs a ray to encode, more than tracing it.
  Engines and masters must be from the same release.
- IASLib is pinned to commit `de038c0`, which added SJSON, until it tags a release with it. SJSON's
  optional LZ4 and zstd support is left off, so every build is the same.
- `CTaskMaster::ColorsFromTasks` no longer takes the image; colors go to the camera's sampler.
- `CImageFile::PutPoint` writes through the `clip` color model, which also treats negative
  channels as 0 (the 1997 code converted them to a byte without a check, which is undefined).
- `CRay::CreateRay( CScene &, ... )` takes pixel coordinates instead of angles, and the camera
  works out the direction (`CCamera::RayDirection`). `CTaskMaster::TraceScene` and the GUI preview
  loop no longer do their own angle stepping.

### Removed

- The binary scene format of 1996–1999 and `CRayStream`, with every class's stream operators,
  stream constructors and `Serialize`, and the registries' stream factories. The 1997 binary
  sample scenes are gone too (they are in the history); two of them could never be read anyway.

### Fixed

- **Material math** (`CTransparentMaterial`, `CSpecularMaterial`, `CReflectiveMaterial`,
  `CObjects::BaseShade`):
  - Refraction had the wrong sign on the cos θ₁ term of Snell's law in vector form, entering and
    leaving glass, so rays bent far too much (45° into glass of index 1.5 came out at 14.5°
    instead of 28.1°), and past the critical angle it took the square root of a negative number.
    It now follows T = ηV + (η cos θ₁ − cos θ₂)N with the normal facing the ray, and reflects
    inside on total internal reflection (`CTransparentMaterial::Refract`).
  - Materials were handed the surface normal by reference, and the diffuse material turned it
    toward the viewer in place. For a plane that was the plane's own normal, so shading changed
    the scene (and could flip a plane's texture), depending on which side the last ray came from.
    Each material now works on its own copies.
  - The specular (Cook–Torrance) material didn't turn the normal toward the viewer, and divided
    0 by 0 (a NaN, a black pixel) on the shadow line; it now has no highlight for lights behind or
    surfaces edge on. Its default index of refraction was 1.0, which makes the Fresnel term 0 and
    the highlight vanish; it is 1.5 now (the teapot shows its highlight). An index below 1 is
    treated as total reflection rather than a NaN.
  - Reflected and refracted rays now carry their parent's influence times the material's, so
    `depthThreshold` prunes rays that no longer matter; `BaseShade` no longer also multiplies its
    result by the ray's influence, which would have counted it again at every bounce.
  - The reflection direction is computed directly as V − 2(N·V)N (it was right, by way of a
    detour).
  - `scan_test`'s glass sphere had index 1.0, which looked like glass only because of the
    refraction bug; it, `lens_test`, `chromatic_test` and `axis_test`'s partly transparent sphere
    now use 1.5. Every reference render, preview and README image was regenerated.

    ![Before and after: scan_test's glass sphere, axis_test, triangle2, and the teapot's specular highlight](docs/images/changelog/material-fixes.png)

    Before: the 1997 refraction, and (teapot) the old default specular index of 1.0, which left no
    highlight. After: Snell's law, glass at 1.5, and the highlight.

- Camera rays were distorted. The camera was aimed by adding the difference between its view
  direction and +Z to every ray instead of rotating the rays, which sheared the image: spheres came
  out as tilted ellipses, horizons curved, a camera looking straight down saw a smear, and a camera
  turned to face -Z rendered a mirror image. Pixels were also spaced by equal angles rather than
  evenly across a flat image plane, and were not square unless the scene's two angles happened to
  match the image's shape.
  Primary rays now come from a proper camera basis (view direction, right, and up, from the stored
  up vector, with a fallback when looking straight up or down) through the center of each pixel on
  a flat image plane. The vertical angle sets the field of view and the horizontal one follows from
  the image's width and height, so pixels are square.
  The reference renders in `tests/reference/renders.tar.gz` and the README images were regenerated.

  ![Before and after the camera fix: axis_test, xxx and reflect_me](docs/images/changelog/camera-fix.png)

  Before: the six spheres of `axis_test` sheared into ellipses, `xxx` mirrored, and `reflect_me`
  (a camera looking straight down) smeared. After: round spheres, the right way round, and the
  view down onto two spheres.

## [0.2.0] - 2026-11-19

The code builds again, on Windows, Linux, and macOS, on top of
[IASLib v3.0](https://github.com/jnaujok/IASLib). The ray tracing logic is unchanged.

### Added

- `core/`: one ray tracing library shared by every program. It replaces the separate, drifted
  copies in the MFC application and in `rayengine/`.
- A TCP transport built on IASLib sockets (`CSocketTaskMaster`, `CSocketTaskSlave`, and a framed
  wire protocol in `WireProtocol.h`). It takes the place of PVM.
- `raythrower` options: `--listen [port]` to trace with networked engines, `--spawn` to start
  local `rayengine` processes, `-o` to choose the image file, `--ppm` to also write a viewable
  PPM image, `--batch`, `--timeout`, and `--tasks` (the original `-Nxxx` still works).
  Without `--listen` it traces with threads.
- `CScene::Load` and `CScene::Save`. `Load` reads version-1 and transitional scene files with the
  pre-April-1997 number format, which the 1997 code itself could no longer read.
- Regression tests (`ctest`): every readable sample scene is rendered and compared with a reference
  render, networked engines must produce exactly what threads produce, scene files must survive a
  load and save, and the serialization format is checked byte for byte.
- GitHub Actions CI: Linux (GCC and Clang), macOS, and Windows builds with tests, a Linux
  AddressSanitizer/UBSan job, and a Windows build of the MFC scene editor.
- `scenes/README.md`, describing the sample scenes and the file format history.

### Changed

- Uses IASLib's `CString`, streams, threads, mutexes, semaphores, sockets, and `TArray` instead of
  the project's own early versions of them. `CStream` is now `CRayStream`, a reader and writer of the
  original binary format on top of any IASLib stream.
- `CRayArray`, `CColorArray`, `CObjectsArray`, `CLightArray`, and `CMaterialList` are built on
  IASLib's `TArray`, with the same interfaces and ownership rules.
- `CThreadTaskMaster` uses IASLib threads and in-memory queues instead of named pipes and Win32
  semaphores. It is portable and part of the core.
- `raythrower` reuses `CTaskMaster::TraceScene` instead of its own copy of the ray loop.
- Built with CMake as C++17. IASLib is fetched by CMake at `v3.0.0`.
- The core's GUI code is keyed on `RAY_GUI` instead of `_WINDOWS`, which CMake defines for every
  MSVC build.
- The Visual C++ 6 project files moved to `legacy/msvc6/`; they cannot build the new code.

### Removed

- PVM: the bundled PVM 3 headers and libraries, `CPVMStream`, `CPVMTaskMaster`, `CPVMTaskSlave`.
- `CFileStream`, `CPipeStream`, `CSem`, and the engine's own `CString`, all replaced by IASLib.
- The Unix Makefiles, replaced by CMake.
- Stubs that were never compiled: `TraceEngine.h`, `TraceThread`, `ImageStream.h`, `DynMaterial.h`.

### Fixed

- `CRay` never initialized or copied its reflection depth, so every ray started with a garbage depth.
  Traces were not repeatable, and the reflection scenes overflowed the stack.
- The object class registry existed only in the GUI; every other program crashed on its first object.
- Loading a scene leaked the camera object. An unknown object class now fails the load instead of
  reading the rest of the file as garbage.
- `CObjectsArray::Delete` and `CLightArray::Delete` never reduced the count, leaving a duplicate
  pointer that was later deleted twice. `SetX`, `SetY`, and `SetInfluence` tested their index with
  `||`, so they wrote out of bounds. The arrays freed `new[]` memory with `delete`.
- `CMaterial` had no virtual destructor, though materials are deleted through it.
- `CColorArray( int )` and the other array constructors were implicit, so
  `oStream << COLOR_ARRAY_VERSION` called the array serializer.
- `CImageFile` called `setvbuf` on a file that failed to open, and wrote pixels at any coordinates
  it was given; out-of-range pixels are now refused.
- The ray thrower never sent the last partial batch of rays (so it waited forever), never told the
  engines to stop, dropped pixels after the first reply from each engine, and could divide by zero.
- `CTaskMaster::TraceScene` overflowed its progress value on images over about 200,000 pixels and
  left `IsTracing()` true after a trace.
- Scene files saved over a larger file kept the old file's tail. The GUI ignored load failures, and
  its display thread opened the image for writing while the tracer was writing it.
- Long values are written as 4 bytes on every platform, so scene files from 64-bit Linux and macOS
  match those from Windows.

## [0.1.0] - 2026-11-19

The first public import of the 1997 code base, reorganized into a modern project layout.
The ray tracing code itself is unchanged.

### Added

- `CMakeLists.txt` that builds the MFC scene editor with MSVC, plus the Unix PVM engine and thrower
  behind the `RAY_BUILD_PVM_TOOLS` option.
- Project documentation: `README.md`, `rayengine/README.md`, `raythrower/README.md`,
  `CHANGELOG.md`, `CONTRIBUTING.md`, `CLAUDE.md`.
- Apache License 2.0 (`LICENSE`) and `NOTICE`.
- `.gitignore`, `.gitattributes`, and a pull request template saying outside contributions
  aren't accepted.

### Changed

- Renamed every file from DOS upper case to modern names. Sources and headers are PascalCase after
  their class name (`ADDPLANEDLG.CPP` → `AddPlaneDlg.cpp`, `TRANSFRM.H` → `Transform.h`), and data
  files are snake_case (`INSIDE SPHERE.RAY` → `inside_sphere.ray`).
- Moved the code into `src/` and `include/` directories:
  - the MFC application went to the root `src/` and `include/`,
  - `RAYENGINE/` → `rayengine/{src,include}`,
  - `RAYTHROWER/` → `raythrower/{src,include}`.
- Renamed `.CC` sources to `.cpp`. RayThrower's Unix entry point is now `main_unix.cpp`.
- Moved resources to `res/`, WinHelp sources to `help/`, scenes to `scenes/`, PVM headers and
  libraries to `third_party/pvm3/`, and Visual C++ 4/5 project files to `legacy/`.
- Rewrote `#include` directives to match the new file names exactly, so they work on
  case-sensitive file systems. Replaced the path-relative includes
  (`"rayengine\cstring.h"`, `"..\globals.h"`, `"../pvm3/include/pvm3.h"`) with include paths.
- Pointed `Ray.dsp`, `Ray.clw`, `Ray.rc`, `makehelp.bat`, and the Unix Makefiles at the new paths.
- Converted sources, headers, resource scripts, and docs from CRLF to LF line endings. The Visual
  C++ 6 project files and batch files stay CRLF.

### Known issues

- The Unix sources don't compile cleanly with a modern GCC or Clang, mainly because `TRUE` and
  `FALSE` are expected to come from the platform headers.
- `rayengine/Makefile` doesn't list `src/PVMStream.cpp`. The original Makefile left it out too.
- The project files under `legacy/` still contain the pre-reorganization paths.

## [Historical] - 1996-1999

Original development of the distributed ray tracer: the MFC scene editor, the PVM ray engine, and
the ray thrower, built with Visual C++ 4–6 on Windows and with `make` on Unix.

[Unreleased]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.22.1...HEAD
[2026-alpha-0.22.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.22...2026-alpha-0.22.1
[2026-alpha-0.22]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.6...2026-alpha-0.22
[2026-alpha-0.21.6]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.5...2026-alpha-0.21.6
[2026-alpha-0.21.5]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.4...2026-alpha-0.21.5
[2026-alpha-0.21.4]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.3...2026-alpha-0.21.4
[2026-alpha-0.21.3]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.2...2026-alpha-0.21.3
[2026-alpha-0.21.2]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21.1...2026-alpha-0.21.2
[2026-alpha-0.21.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.21...2026-alpha-0.21.1
[2026-alpha-0.21]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.20.2...2026-alpha-0.21
[2026-alpha-0.20.2]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.20.1...2026-alpha-0.20.2
[2026-alpha-0.20.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.20...2026-alpha-0.20.1
[2026-alpha-0.20]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.19...2026-alpha-0.20
[2026-alpha-0.19]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.18...2026-alpha-0.19
[2026-alpha-0.18]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.17...2026-alpha-0.18
[2026-alpha-0.17]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.16...2026-alpha-0.17
[2026-alpha-0.16]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.15...2026-alpha-0.16
[2026-alpha-0.15]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.14.1...2026-alpha-0.15
[2026-alpha-0.14.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.14...2026-alpha-0.14.1
[2026-alpha-0.14]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.13...2026-alpha-0.14
[2026-alpha-0.13]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.12.1...2026-alpha-0.13
[2026-alpha-0.12.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.12...2026-alpha-0.12.1
[2026-alpha-0.12]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.11.1...2026-alpha-0.12
[2026-alpha-0.11.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.11...2026-alpha-0.11.1
[2026-alpha-0.11]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.10...2026-alpha-0.11
[2026-alpha-0.10]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.9...2026-alpha-0.10
[2026-alpha-0.9]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.8...2026-alpha-0.9
[2026-alpha-0.8]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.7...2026-alpha-0.8
[2026-alpha-0.7]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.6...2026-alpha-0.7
[2026-alpha-0.6]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.5...2026-alpha-0.6
[2026-alpha-0.5]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.4.1...2026-alpha-0.5
[2026-alpha-0.4.1]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.4...2026-alpha-0.4.1
[2026-alpha-0.4]: https://github.com/jnaujok/Ray/compare/2026-alpha-0.3...2026-alpha-0.4
[2026-alpha-0.3]: https://github.com/jnaujok/Ray/compare/v0.2.0...2026-alpha-0.3
[0.2.0]: https://github.com/jnaujok/Ray/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/jnaujok/Ray/releases/tag/v0.1.0
