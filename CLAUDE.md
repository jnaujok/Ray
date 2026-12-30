# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Required on every check-in

**Every commit must keep `CHANGELOG.md` and `README.md` up to date.**

- Add an entry under `## [Unreleased]` in `CHANGELOG.md` for each change, using the Keep a
  Changelog sections (`Added`, `Changed`, `Fixed`, `Removed`, `Deprecated`, `Security`).
- Update `README.md` whenever a change affects anything it describes: features, layout, build
  steps, usage, status, or badges. If a sub-project changes, update `rayengine/README.md` or
  `raythrower/README.md` too.
- If a change really doesn't affect the README, say so in the commit message rather than skipping
  the check silently.
- Don't commit until both files have been reviewed and updated.

## Project overview

Ray is a distributed ray tracer from 1997, rebuilt on [IASLib](https://github.com/jnaujok/IASLib)
v3.0. It is made of three programs and a shared core:

| Part | Location | Platform |
|------|----------|----------|
| Ray tracing core: scene, objects (including meshes, Bezier patches and B-spline surfaces), materials, samplers, color models, JSON scene files, wire protocol, task masters | `core/` | all |
| `raythrower`: command-line master (threads, or engines over TCP) | `raythrower/` | Windows, Linux, macOS |
| `rayengine`: networked tracing task | `rayengine/` | Windows, Linux, macOS |
| `ray-editor`: cross-platform scene editor (wxWidgets) | `editor/` (`logic/` toolkit-free, `gui/` wxWidgets) | Windows, Linux, macOS |
| Ray Path Tracer: the Unreal Engine 5 Movie Render Queue pass (a plugin linking RayCore) | `integrations/unreal/` | Windows, Linux, macOS |

The core is two OBJECT libraries with a line between them (3.3.2). **`scene_core`** is everything that
reads and describes a scene, traces a ray through it and finishes a picture (loaders, shapes, materials,
lights, lenses, settings, photons, samplers, color models, `SceneSnapshot`, `core/shared`); Wave, a
separate renderer, is to link it too. **`ray_render`** drives Ray's own render (tiles, tasks, farm, wire,
`RenderBackend`, `core/cuda`). `scene_core` must use nothing of `ray_render`'s: `lint_core_line` checks its
includes, and `format_test` and `shared_test` link it alone. A new feature that describes a scene goes in
`scene_core`; one that drives a render goes in `ray_render`, its header in `RAY_RENDER_HEADERS`. `ray_core`
is the two together, used by the command-line programs and `ray-editor`.
Keep both OBJECT libraries: object and material classes register themselves from static
constructors, which a static library would let the linker drop. `RayCore` (`RAY_BUILD_LIBRARY`)
is the same objects as a shared library for programs that drive Ray themselves (Unreal's Movie
Render Queue pass); it exports only the C interface in `core/include/RayCoreApi.h` (bump
`RAYCORE_API_VERSION` for any change to it), built on `CFrameRenderer`. With it on, both and
IASLib compile position-independent with hidden symbols. Update `RAY_RELEASE` in `CMakeLists.txt`
each release (what `ray_version` returns). `RAY_OIDN` (off by default; on in `full.yml`'s Linux GCC and
Windows jobs and when staging RayCore for Unreal) downloads Open Image Denoise's release binaries,
pinned by SHA-256 in `CMakeLists.txt`; code using it is inside `RAY_HAVE_OIDN` and must fall back
to Ray's own denoiser without it. The core includes no toolkit
headers. The 1997 MFC scene editor (`Ray.exe`) was retired in 2026-alpha-0.21.2; its last version
is the `mfc-editor-final` tag, and the core no longer has its `RAY_GUI` tree-view and dialog code.

`ray-editor`'s logic (`editor/logic/`, the `ray_editor_logic` OBJECT library: document,
undo, tessellation, the view's camera, picking, the progressive render) includes no wxWidgets
headers, is always built, and is tested by `editor_test` without a display; only `editor/gui/`
uses wxWidgets. Its view's camera must aim rays exactly as `CCamera::RayDirection` does (the
scene's coordinates are left-handed); `editor_test` checks it. The view uses OpenGL 1.x
fixed-function calls only, so it runs on Windows' `opengl32`, macOS's legacy profile and Mesa.

## Building and testing

```sh
cmake --preset release          # or: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build --preset release
ctest --preset fast             # every test but the slow ones, 8 at a time
ctest --preset full             # every test
```

- IASLib is fetched by CMake (`FetchContent`, pinned to a commit: the one that added `TList`
  node managers, the one-thread `CMemoryFixedHeap` with its inline block calls, and faster number
  text and SJSON stream coding, until IASLib
  tags a release with it). To use a local checkout, pass
  `-DFETCHCONTENT_SOURCE_DIR_IASLIB=/path/to/IASLib`. SJSON's LZ4 and zstd support is kept off.
- The cross-platform editor: `-DRAY_BUILD_EDITOR=ON`, then build the `ray-editor` target. CMake
  uses an installed wxWidgets (`find_package`) or fetches 3.2.9 (pinned by SHA-256 in
  `cmake/RayEditor.cmake`) and builds only `base`, `core`, `gl` and `propgrid`, static. Linux needs
  `libgtk-3-dev` and `libgl1-mesa-dev`. `-DRAY_WXWIDGETS_URL=file:///…` fetches a local tarball.
  New editor source files go in `cmake/RayEditor.cmake` (GUI) or `editor/CMakeLists.txt` (logic).
- Time renders with a Release build (`-DCMAKE_BUILD_TYPE=Release`); a Debug build is several
  times slower and misleads.
- **Testing workflow.** Test optimized builds, as CI does: the Release preset for the tests and
  the `asan` preset (RelWithDebInfo with AddressSanitizer and UndefinedBehaviorSanitizer) for the
  sanitizers. A Debug or unoptimized sanitizer build runs the suite several times slower; keep it
  for the debugger. Always run ctest in parallel (`-j 8`, or the presets).
  - While working, run the tests you touched (`-R <regex>`) and the fast tier (`ctest --preset
    fast`, about a minute).
  - Before merging, run every test once (`ctest --preset full`) and the fast tier under the
    sanitizers (`ctest --preset asan-fast`) when the change touches `core/`. Don't rerun a suite
    that passed unless the code changed since.
  - **GitHub Actions is kept cheap** (Jeffrey, 2026-12-25): `build.yml` runs one Linux build and
    the `smoke` tests (`RAY_CI_SMOKE` in `tests/CMakeLists.txt`), on pull requests only. Never add
    a job, a platform or a `push` trigger to it. Everything else is in `full.yml`, which runs only
    by hand (`gh workflow run full.yml --ref <branch>`), when Jeffrey asks. Push once, when the work
    is ready. The full suite run locally is the real check before a merge.
  - The full run renders only the handful of scenes in `RAY_CI_RENDERS` (`tests/CMakeLists.txt`: the
    torture test at 160×120, the Tranquility showcase, animation, threaded engines, a networked
    checkpoint, ray counts); every other render test is labelled `extended` and it leaves those out
    (`ctest -LE extended`; the sanitizer job also leaves out `torture`). Run the extended renders
    on pico-dev before every merge (`ctest --preset extended`, or `full`). Tests that render
    nothing are all in the full run. Don't grow the list: a new feature goes into the torture test, and its
    own render test is extended. A change merges only when GitHub's quick check and the full
    suite, run locally, pass.
  - **No macOS on GitHub but in a release** (Jeffrey, 2026-12-14): `build.yml` builds Linux
    only, and `full.yml` Linux and Windows. During development, cross-compile for macOS on pico-dev
    to catch errors before merging: `tools/cross_macos.sh` (osxcross in Docker, Apple silicon and
    Intel, with Open Image Denoise, into `build-macos-arm64/` and `build-macos-x86_64/`). Run `tools/cross_windows.sh` too (MinGW-w64, with Open
    Image Denoise, into `build-windows/`; under wine it checks a render against Linux's byte for
    byte), so a Windows error is caught locally: GitHub's quick check doesn't build Windows. GitHub builds macOS only in a full release (`release.yml`, all
    three platforms), which runs only by hand when Jeffrey asks for one.
  - **Tags and releases** (Jeffrey, 2026-12-14): tag each minor release (`2026-alpha-0.36`, on the
    merge of the last step of its chain), not each patch step (0.36.x). A tag no longer starts the
    release workflow.
  - Tests that take minutes get `LABELS slow`. Keep new tests small: a render test needs only an
    image big enough to show its feature, and a networked test compares engines with threads at
    `RAY_NETWORK_SIZE` (`ray_network_test` in `tests/CMakeLists.txt`), never at full size.
- CMake compiles through `ccache` when it's installed (`-DRAY_USE_CCACHE=OFF` to stop it).
- **Every change that alters rendered output gets before and after images in `CHANGELOG.md`:** a
  side-by-side PNG in `docs/images/changelog/` (before on the left, after on the right, each
  labelled, for the scenes that changed most), linked under the change's entry with a line saying
  what to look for. Make the "before" from the reference renders in git history.
- **The torture test is rendered only when a series is done** (Jeffrey, 2026-12-28): at the end of a
  major version's plan (all of 3.x, say), not at each step or minor version. Until then leave its scene,
  reference, ray counts and full-size image alone, and run the tests before a merge without its renders:
  `ctest --preset full -E "render.*torture|ray_cost_torture"`. Each step still has its own test scene. The rules on the
  torture test below, here and in the gallery's, are for that last step.
- **Every new feature goes into the torture test** (`scenes/torture_test.ray`): add the series' features
  there in its last step, and regenerate its reference render, README preview and the full-size
  `docs/images/torture_test.png`. Render the full-size image with a Release build and the adaptive
  sampler, always the same way: `raythrower scenes/torture_test.ray --aa
  adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb --png docs/images/torture_test.png` (the `render_torture`
  test keeps the scene's own 5×5 stratified sampler at 160×120). Report its time in the changelog.
  The `render_torture` test (160×120) runs in `full.yml`'s Release jobs, labelled `torture` so the
  sanitizer job can leave it out. Never add a larger torture render to CI.
- **Ray cost:** `render_torture` writes its ray counts, and the `ray_cost_torture` test (also
  labelled `torture`, so in `full.yml`'s Release jobs) runs `tools/ray_cost.py` on them, failing when they grow more than 1% over
  the last release's (`tests/reference/torture_ray_counts.json`). A change that is meant to cost
  more says so in its changelog entry. Each release, after reporting the change against the last
  one, records its own counts: `tools/ray_cost.py --stats build/tests/renders/torture_test_stats.json
  --update --release <version>`.
- **Every release updates the release gallery** in `docs/gallery/`: add the release's full-size
  torture test (as `docs/gallery/images/a<version>-torture.jpg`, since `docs/images/torture_test.png`
  is replaced each release) to the `TORTURE` list in `docs/gallery/index.html`, and the release's
  entry, newest first, to its version's page, `docs/gallery/versions/<major.minor>.html` (the JSON
  in its `releases-data` script: the summary and changelog before and after images, with paths
  relative to `docs/gallery/`; point at `../images/...` for files that stay on `main`; copy into
  `docs/gallery/images/` anything a later release will replace). Touch only that page: the main
  page loads it when its version menu picks it. Update its line in `VERSIONS` in `index.html` (the
  count and dates); a new minor version copies a version page for its own and adds its line at the
  top of `VERSIONS`. Move the release out of `PLANNED`, then run `tools/make_gallery_md.py` to
  regenerate `docs/gallery/README.md` and the version's `versions/<version>.md`. A copy is also
  published as the claude.ai artifact https://claude.ai/artifact/XScoVjKwNUscrc3fhGN35Z, split the
  same way (its own `index.html`, `gallery.js` and `versions/` pages, images under `img/`).
  After each build or release, also publish the gallery to https://naujok.com/jeff/ray/ with
  `tools/publish_gallery_web.sh`: it copies `docs/gallery/index.html`, its version pages and script, the brag gallery
  `docs/gallery/brag.html` (at https://naujok.com/jeff/ray/brag/; add new showpiece renders to it)
  and every image they use onto
  the web volume of the `naujok-web` deployment on the Kubernetes cluster (Eratosthenes, cluster01,
  cluster02), not over SSH to naujok.com itself.
- If a change is meant to alter rendered output, regenerate `tests/reference/renders.tar.gz`,
  then run `tools/render_previews.py` to update the README's expected-output images
  (`docs/images/tests/`), and say so in the changelog. Otherwise a reference mismatch is a bug.
  A new reference render also needs a place in the README's "Expected output" tables.

## Rules for the code

- **Don't change the ray tracing logic** (intersection, shading, primary ray generation in
  `CRay::CreateRay`, `CCamera::RayDirection`, `CCamera::PrimaryRay`, `CLens`, and the pixel
  samplers) without being asked to. A camera without a lens must stay an exact pinhole.
  Fixing crashes and undefined behavior is fine.
- **Saved scenes are IASLib resource archives** (`CResourceFile`): `scene.json` (folder 1) and
  every file the scene uses (folder 2), under the names the scene gives them. Plain JSON `.ray`
  files load too, and the sample scenes in `scenes/` stay JSON so diffs stay readable;
  `--save-json` writes JSON with the files extracted beside it. Read a file a scene names with
  `RayJson::ReadSceneFile` (archive first, then disk) and write its name with
  `RayJson::SceneFileName`, so it goes into the archive, never with plain `fopen`.
- **The scene itself is JSON** (version 3; documented in `scenes/README.md`). Each scene class
  reads and writes its own fields in `ToJson`/`FromJson`, through the `RayJson` helpers in
  `SceneJson.h`; readers reject unknown fields and report errors with `RayJson::Fail`. Keep the
  format backward compatible: add optional fields with defaults, and bump `JSON_VERSION` in
  `Scene.cpp` only for a change old readers would get wrong. Update `scenes/README.md` with it.
- **The 1997 binary scene format is gone,** along with `CRayStream`. Don't bring back binary
  scene files.
- **Performance work keeps images byte for byte the same** unless a change is meant to alter them:
  check with `tools/bench.py` (it prints each image's MD5) and the reference renders, and record
  what was measured in `docs/performance.md`. No fast-math or other flags that reorder
  floating-point arithmetic.
- **The wire** (`WireProtocol.h`): the scene goes as SJSON; tiles and their pixels as fixed-layout
  big-endian numbers, the pixels as IEEE-754 doubles. Numbers must cross exactly, so networked
  engines match threads byte for byte; the `network_*` tests, `engine_churn` and `driver_test`'s
  wire checks hold you to it. Bump `RAY_WIRE_VERSION` for any change.
- **The work unit is a tile.** Tasks (threads or engines) pull tiles from the master's queue and
  trace them with `CTileTracer`, which runs the camera's sampler and lens for the tile, so camera
  rays are made in parallel. The master only hands out tiles and writes pixels. Splitting the image
  differently must not change it: samplers sum in fixed point, and a ray shared across a tile edge
  (a corner) is traced by both tiles and comes out the same.
- **Tracing only reads the scene.** Every task of a trace (`raythrower`'s threads, an engine's
  threads) shares one copy of the scene, so nothing a ray does may write to a scene object. What an
  object remembers between `Intersect` and `Shade` (the face or part it hit, whether it is flipped,
  the point and coordinates found) goes on the ray, in a linked stack whose records are blocks of the
  thread's fixed-size heap (make scratch rays once per search, not per part): `Intersect`
  records it with `CRay::RecordHit`
  only when it reports a nearer hit, so the winning chain's records are the newest, and `Shade`
  reads it with `oRay.HitOf( this )`. An object whose parts are tested on rays of their own (a csg's
  probes, a lens cutaway's tries, the scene's per-object copies) carries the winner's records over
  (`TakeHits`, which relinks the nodes). Point queries with no ray (`SurfaceNormal`, `SurfaceCoords`, `TextureSpace`, ...)
  look at `CRay::Shading()`, the ray being shaded, which `CShadingRay` sets; a mesh face's stand-in
  is made when needed (`MakePart`), not cached. Scratch space is
  a local or `thread_local`; ray counts go to the thread's counts (`CScene::CountRay`); and a cache
  built when first needed is built in the object's `PrepareToTrace` instead (an object made of parts
  prepares its parts), which `CScene::PrepareToTrace` calls before any task traces. Check with
  ThreadSanitizer: `cmake --preset tsan`, build, then `setarch -R ctest --preset tsan-fast` (TSan
  needs address randomization off on recent kernels).
- **If JSON output changes**, re-save the sample scenes with
  `raythrower scenes/<scene>.ray --save scenes/<scene>.ray` and check the renders still match.
- Use IASLib for strings, streams, files, threads, sockets, and JSON rather than adding new
  hand-written versions. In core headers write `IASLib::CString` in full.
- Avoid names that are Win32 macros (`SendMessage`, `GetMessage`, `CreateWindow`, ...).
- **Never call `min` or `max` unparenthesized.** Windows headers define `min` and `max` as macros,
  and IASLib's headers and the wxWidgets editor bring them into the Windows builds, so
  `std::min(a, b)`, `std::max(...)` and `std::numeric_limits<T>::max()` break there. Write
  `(std::min)(a, b)`, `(std::max)(a, b)` and `(std::numeric_limits<T>::max)()` in every file under
  `core/`, `editor/`, `raythrower/`, `rayengine/` and `tests/`. The `lint_minmax` test checks this
  on every platform.

## Conventions

- **File names:** source and header files are PascalCase after the class they define, without
  the class's `C` prefix (`CSphereLight` → `SphereLight.h`); `main.cpp` is the exception. Data and
  scene files are snake_case.
- **Extensions:** `.cpp` and `.h`.
- **Includes:** `#include` names must match the file name's case exactly, because Linux is
  case-sensitive. Use include paths rather than `..\` or `../` relative includes.
- **Line endings:** LF everywhere except `*.dsp`, `*.dsw`, `*.clw`, and `*.bat` (in `legacy/`),
  which must stay CRLF because Visual C++ 6 and `cmd.exe` need it. `.gitattributes` enforces this.
- **New ways of sampling pixels** (anti-aliasing and the like) are `CPixelSampler` subclasses
  attached to the camera, listed in the table in `core/src/PixelSampler.cpp`. They sample one
  tile at a time (`Begin( left, top, width, height )`) in image coordinates; keep sampling inside
  the samplers, not in `CTaskMaster`, `CTileTracer` or the transports.
- **New ways of turning pixel colors into bytes** (gamma, tone mapping, and the like) are
  `CColorModel` subclasses attached to the camera, listed in the table in
  `core/src/ColorModel.cpp`. Samplers hand linear, unclipped colors to the `CPixelWriter`.
- **New textures** are `CTexture` subclasses listed in the table in `core/src/Texture.cpp`.
  Materials read their color through `CMaterial::ColorAt`, so a texture applies to any of them.
  Anything a texture reads from a file must also be written into the scene when
  `RayJson::EmbeddingData()` is set, since engines may not have the file.
- **Decode images with `CImageTexture::SharedImage`** (PNG, JPEG, WebP, PPM and Ray raw, told by
  their contents), not by calling a decoder directly: every copy of a scene, and every object using
  one picture, then shares one decoded image. Ray's decoders are integer-only so engines match
  threads; keep them so.
- **Count every ray cast into the scene** (`CRayCounts`): pass its kind to `CScene::TraceRay`, or
  call `CScene::CountRay` before an `Intersect` or `ClosestHit` of your own. A new kind of ray gets
  its own entry in `RayCounts.h`, which changes the pixels message: bump `RAY_WIRE_VERSION`.
- **Objects that can be bounded** override `CObjects::GetBounds` (a box a little larger than the
  shape, since some hit tests allow a hair outside it) so the scene's tree can skip them, and
  objects made of parts override `Occludes` to stop at the first part a shadow ray hits. The tree
  must find exactly what testing every object in order does (`ClosestHitByEachObject`), ties
  included; `format_test` checks it.
- **New metals** go in the table in `core/src/MetalMaterial.cpp` (n and k at about 650, 550 and
  450 nm, with their source).
- **Model files** are read in `core/src/ModelFile.cpp` (STL, OBJ), `core/src/GltfFile.cpp`
  (glTF 2.0, with Draco through `core/src/DracoDecoder.cpp`) and `core/src/BlendFile.cpp` (Blender
  `.blend`, unpacked by `core/src/Decompress.cpp`). New formats are read in Ray, not by converting
  them with a script; a mesh reads every file a model names (a `.gltf`'s buffers) through
  `RayJson::ReadSceneFile` and writes it back with `RayJson::SceneFileName`, so it goes into the
  archive and to engines.
- **New afocal attachments** (anamorphics, wide-angle and tele adapters) go in the attachment
  table in `core/src/Lens.cpp` (`s_aoAttachments`), with the surface whose gap their focus ring
  moves (or -1); a lens takes one by name (`attachment`). `tools/make_lens_cutaways.py` reads it.
- **New film stocks** go in the table in `core/src/FilmColorModel.cpp`, **new camera bodies** in
  `CCamera`'s table in `core/src/Camera.cpp`, and **new Apollo lens prescriptions** in
  `tools/apollo_lenses.py`, which writes them into `core/src/Lens.cpp` (`--write core/src/Lens.cpp`)
  between its markers, and **historic lenses** in `tools/historic_lenses.py`, which does the same
  between its own; edit the scripts, not the generated tables. New glasses go in the Sellmeier table
  in `core/src/Lens.cpp` (and the script's copy of it), checked against the catalogue's nd and vd. A color model that needs the whole
  image (grain, the spread of light) says so with `NeedsWholeImage` and does it in `Finish`, which
  `CPictureFinish` calls last. What is done to a finished picture, and in what order, is
  `CPictureFinish`'s alone: `CTaskMaster::TraceScene` calls it once the image is traced.
- **New material presets** go in the table in `core/src/Presets.cpp`: a texture as JSON and,
  unless it is a texture only, a finish (a JSON array of materials whose textures name the preset).
  Read and write textures with `CTexture::Read` and `CTexture::Write`, never `CTexture::Create`
  and `ToJson` by hand, so presets work wherever a texture goes. List every preset in
  `scenes/README.md`.
- **Material and light settings are maps:** a new number or color setting is a `CScalarMap` or
  `CColorMap` (`Maps.h`), read with `Read`, written with `Write` and evaluated with `At` at the
  shading point (a `CMapPoint`), so a texture can drive it. Give a scalar map its valid range with
  `SetRange`, and check a constant's range only when it isn't mapped. A constant must save and
  shade exactly as a plain number did.
- **New object, light, or material classes** register a JSON `type` name in
  `DYNAMIC_IMPLEMENTS( CClass, "name" )` or `IMPLEMENT_MATERIAL( CClass, Name, "name" )`, and the
  macros make them implement `ToJson` and `FromJson`.
- **New shapes worked out in a frame of their own** (standing on +y, turned by a `rotation`) derive
  from `CLocalShape`: answer `LocalHit`, `LocalNormal`, `LocalCoords`, `LocalBounds` and
  `LocalTriangles` (for `ray-editor`'s preview) in that frame, and list their own JSON fields; the
  base class turns rays and points, and reads and writes `center`, `rotation`, `color`, `materials`
  and `bump`. Add the type to `editor/logic` (`Tessellator.cpp`, `EditorDocument.cpp`) too.
- **SIMD lane kernels** (2026-alpha-0.37.1) live in `core/src/simd/`: a kernel is written once in
  a `.inl` against `SimdLanes.h`'s `SLanes` and included by one source file a width
  (`*_sse2.cpp`, `*_avx2.cpp`, `*_avx512.cpp`), each inside a namespace of its own and compiled
  for its instruction set with `-ffp-contract=off` (`CMakeLists.txt`, x86-64 only). A kernel
  shares no inline code with the rest of Ray (take plain data, such as `LensPlan.h`), or the
  linker could hand an AVX-512 copy to code running on an older CPU. Each lane makes the scalar
  code's operations in its order, so every width gives the same images; callers dispatch on
  `RaySimd::Active()` and keep the scalar path for `off`, ARM and anything the kernel can't do.
  Test each kernel against the scalar code bit for bit at every level the CPU runs.
- **The GPU backend** (2026-alpha-0.38): `core/shared/` is header-only code both backends
  compile (`RAY_HD`), templated on the scalar: the CPU uses it in double and its images must stay
  byte for byte, so shared code makes the CPU's own operations in its order; the GPU uses it in
  float. Move a formula into it rather than writing it again in `core/cuda/`. Sample states
  (keys and points) stay in double on the GPU so it draws the CPU's numbers. `SSceneSnapshot`
  carries a scene to a backend: a class it can carry fills its own record (`Snapshot`,
  `SnapshotLight`), and anything else must be named in its unsupported list, never silently
  dropped. The GPU code (`core/cuda/`, `-DRAY_CUDA=ON`; `-DRAY_CUDA_HOST_COMPILER=g++-12` on
  pico-dev) is built by `full.yml` but run only on pico-dev: before merging a change to it or to
  `core/shared/`, build a CUDA tree and run `tools/gpu_check.py` (and ctest's `gpu` label), and
  add a case with its tolerances to `tests/reference/gpu_tolerances.json` for each new thing the
  GPU renders. NVIDIA's OptiX headers are fetched, never committed. Use pico-dev's RTX 3050, not
  Eratosthenes' GPU, unless Jeffrey says so.
- **Adding a source file:** add it to `SCENE_CORE_SOURCES` or `RAY_RENDER_SOURCES` in `CMakeLists.txt` (core), or to
  `cmake/RayEditor.cmake` / `editor/CMakeLists.txt` (editor).
- **Packaging:** `cmake/RayPackaging.cmake` installs everything in the `ray` component (so the
  packages leave out IASLib's and wxWidgets' own install rules) and configures CPack for `.deb`
  and `.rpm`; `packaging/` holds the desktop entry, icon and AppStream metadata (shared by the
  packages and the Flatpak, all named `io.github.jnaujok.Ray`), the Linux archive's `ray-editor`
  launcher and the Flatpak manifest. A new install rule needs `COMPONENT ray`. The release
  workflow tests the packages in clean containers; locally, `docker run` an `ubuntu:22.04` or
  `rockylinux:9` and install the package to check it.
- **Don't modify** `legacy/` (historical project files).
- **The Unreal plugin** (`integrations/unreal/RayRenderer/`) talks to Ray only through RayCore's C
  interface. Never commit Unreal assets (levels, sequences, configs, `.uasset`/`.umap`), the staged
  RayCore, or Unreal's build output; the test makes its own assets each run. Before merging a change
  to the plugin or RayCore's interface, run `integrations/unreal/test_mrq.sh` against the UE 5.8.4
  source build on pico-dev (`~/UnrealEngine`; build only the plugin's module, `-Module=RayRenderer`).
  CI has no Unreal Engine.

## Repository policy

- Licensed under Apache 2.0. Keep `LICENSE` and `NOTICE` intact. IASLib is LGPL-3.0.
- Outside contributions are closed (see `CONTRIBUTING.md`). Don't open or accept pull requests
  from people outside the project.

## Known issues

- Nothing platform-specific: the core, the command-line programs and `ray-editor` build on
  Windows, Linux and macOS.
