# ray-editor: the cross-platform scene editor

`ray-editor` edits Ray scenes on Windows, Linux and macOS. It's built on
[wxWidgets](https://www.wxwidgets.org/) 3.2 (native controls on each system: Win32, GTK 3,
Cocoa). It replaced the Windows-only MFC editor, `Ray.exe`, which was retired in 2026-alpha-0.21.2
(its last version is the `mfc-editor-final` tag).

<img src="../docs/images/editor.png" alt="ray-editor on Linux: the scene tree on the left, the textured teapot ray-traced in the view after Render, and the settings in the property grid on the right" width="720">

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_EDITOR=ON
cmake --build build --target ray-editor --parallel
build/editor/ray-editor scenes/torture_test.ray     # macOS: build/editor/ray-editor.app
```

- CMake uses an installed wxWidgets (3.1 or later, with `core`, `base`, `gl` and `propgrid`) if
  `find_package` finds one. Otherwise it fetches wxWidgets 3.2.9 and builds it as static
  libraries with only what the editor needs, which takes a few minutes the first time.
  `-DRAY_USE_SYSTEM_WXWIDGETS=OFF` always fetches it, and `-DRAY_WXWIDGETS_URL=file:///…`
  fetches from a local copy of the release tarball.
- Linux needs the GTK 3 and OpenGL development packages
  (`sudo apt-get install libgtk-3-dev libgl1-mesa-dev`). Windows needs MSVC, macOS Xcode's
  command-line tools.
- Without `RAY_BUILD_EDITOR`, the editor's toolkit-free logic still builds, and the
  `editor_logic` test checks it.

## Ready-built

The releases have it for Linux, macOS and Windows (see the README's Downloads section). On Linux:

- **The archive:** `ray-editor` is a small launcher script ([`packaging/linux/ray-editor.sh`](../packaging/linux/ray-editor.sh))
  for `bin/ray-editor-bin`. Before starting the editor it checks with `ldd` that GTK 3 and OpenGL
  are installed, and if not it names the missing libraries and prints the commands to install them
  (`apt` for Debian and Ubuntu, `dnf` for Fedora and RHEL 8 and later, `yum` for RHEL 7). Without
  that check a missing library stops the program before it can say anything. It also says so when
  there is no display (no `DISPLAY` or `WAYLAND_DISPLAY`). The `editor_launcher` test checks it.
- **The `.deb`, `.rpm` and Flatpak** bring GTK and OpenGL with them, and add *Ray Editor* to the
  desktop's menu (`io.github.jnaujok.Ray.desktop`).

## Using it

The window has the scene tree on the left, the view in the middle and the selected part's
properties on the right.

- **Scene tree:** the settings, the camera, the environment (if there is one), the objects (each
  with its materials under it) and the lights. Selecting one shows its properties; selecting a
  material shows its object with that material in view.
- **Properties:** a grid of the part's fields: numbers, switches, text, and x, y, z (or red,
  green, blue) for vectors and colors, with its materials, texture, bump map, sampler, lens and
  so on as sections. The **JSON** page shows the part as the scene file holds it, for anything
  the grid doesn't show (a mesh's vertices, a long color ramp) or a new `type`. Either way the
  scene's own reader checks the change, and if it refuses it, the reason shows under the panel
  and nothing changes.
- **View:** the scene shaded with OpenGL, lit by its lights (or a lamp at the eye if it has
  none), with icons for the lights (a star; a ring for a sphere light, the panel for a rectangle
  light, the cone for a spot, arrows for the sun) and the camera's frustum. Glass is drawn
  see-through, and a csg's parts are drawn faintly rather than the solid they make. Textures show
  as one color: this is a preview, not the render.
  - Drag to orbit, right-drag (or Shift-drag) to pan, and use the wheel to zoom. Click an object
    to select it: the tracer's own hit test picks what a render would show there.
  - **Drag the selected object to move it.** It slides over the floor, level with the point you
    grabbed, so it stays under the mouse; hold **Ctrl** to move it straight up or down instead
    (press or let go of Ctrl mid-drag to switch). The status bar shows how far it has gone, and
    letting go makes the move one change for undo. Whatever places the object moves: a center, a
    position, a cylinder's ends, a triangle's corners, a sweep's or neon tube's path, a mesh's
    vertices (or a model's `translation`), every part of a csg or `moving` object. A move the
    scene refuses (an include of things other than meshes) is reported, and nothing changes.
  - **View > Wireframe Overlay** (W) draws every triangle's edges over the shading.
  - **View > Look Through Scene Camera** (C) shows what the scene's camera sees. With a real lens
    the field of view comes from its focal length and sensor, so it's close but not exact.
    Dragging leaves it.
  - **View > Frame All** (F) and **View > Set Scene Camera to This View**.
- **Render > Render View** (F5) ray-traces exactly what the view shows, at the view's size,
  over it, coarse to fine: one pixel in every 16x16 block first, drawn as the whole block, then
  8x8, 4x4, 2x2 and every pixel, so the whole picture shows at once, blurry, and sharpens pass by
  pass (the status bar says which). Every pixel is traced once, with the scene's own sampler, so
  the finished image is the same as `raythrower`'s. It uses all the processors, through the same tile queue and worker threads as
  `raythrower`. Moving the view or changing the scene stops it (or press Esc). **Save Render as
  PNG** saves the finished image.
- **Render > On the CPU / On the GPU / On the GPU and CPU** (2026-alpha-0.38.5.3) picks what
  Render View runs on: the processor's threads, the NVIDIA GPU (the same five passes, each pass's
  pixels sent to the GPU at once), or the GPU beside the threads, as `raythrower --device hybrid`
  does. The GPU needs an editor built with `-DRAY_CUDA=ON` and a scene it can trace (Ray's own
  integrator, 2026-alpha-0.39.1, with its gathered bounce light since 0.39.2 and its photon mapped
  caustics since 0.39.3 and the sample clamp on that bounce light since 0.39.4, or the path
  tracer); otherwise the render runs on the CPU and the status bar says why ("Rendering on CPU
  (the GPU can't render camera filters yet)"; [docs/gpu.md](../docs/gpu.md) lists what renders
  where). The
  status bar always says where it ran.
- **Render > On the Render Farm** (1.7.2) sends Render View to every standing engine
  (`rayengine --serve`) on the local network that has the farm's name and [key](../rayengine/README.md#the-farm-key):
  the same five passes, drawn by all of them, and the same image. The status bar says how many
  engines and threads there are, and, with none to be found within two seconds, why the CPU renders
  instead. **Render Farm Settings...** has the farm's name, this editor's priority on engines that
  have other renders, and engines to ask by address (`host` or `host:port`); it is kept in the
  user's settings.
- **Render > Compile for the GPU in the Background** (1.1.4, on at the start): the GPU's program is
  compiled for the kinds of things a scene has, which takes from 20 seconds to several minutes the
  first time. While the GPU, or the GPU and CPU, is picked, the editor starts that compile a moment
  after an edit brings in a new kind of object, material, light or setting, at low priority, so
  Render View needn't wait for it; the status bar says when it is ready. Moving, copying or
  recoloring things compiles nothing.
- **Render > Film and Lab...** (2026-alpha-0.38.4.22.2) sets the scene camera's film: whether it
  records on film, the stock, a color print's layers (cyan, magenta and yellow dyes and Technicolor's
  silver key) and the lab's processes (push or pull development, pre-flashing, printer lights,
  bleach bypass, ENR and cross-processing). *As the Stock Comes* puts them all back; a setting at
  its default stays out of the scene. Render View then shows the view through that film.
- **Edit:** undo and redo (every change, back to the last open), add objects (sphere, box, plane,
  cylinder, cone, triangle, torus, disc, annulus, paraboloid, hyperboloid, superquadric, rounded box, implicit, blob, fractal, neon tube)
  a csg (a box with a hollow scooped out of it, ready to change) and a mesh (an octahedron, its
  vertices and faces in the JSON), **Text...** (pick a TrueType font file, then type the text;
  saving the scene as an archive takes the font into it) and lights (point, spot, directional,
  sphere, rectangle), add a sky,
  duplicate and delete.
- **File:** new, open (scene archives and JSON), save (a `.ray` archive with every file the scene
  uses, or plain `.json` with the files beside it), and **Import Model** (STL or OBJ), which adds
  a mesh fitted to two units and standing on the floor, and **Export Object**, which saves the
  selected object as a scene of its own (archive or JSON, as for save) for an `include` to bring
  into other scenes. What an include brought in shows in the tree and the view, and is edited
  through the include (or its file); deleting the include removes it.

## Not yet

- Textures, reflections and soft shadows in the shaded view (use Render).
- Dragging lights: move them in the properties (their icons can't be picked yet).
- Turning and scaling objects in the view: edit their `rotation` and size in the properties.
- Editing a scene's `volumes` (smoke, clouds): the editor keeps them, but they are changed in the scene file.

## How it's built

| Part | Files | Toolkit |
|------|-------|---------|
| Document: loading, saving, editing parts as JSON, moving objects, undo, templates | `logic/EditorDocument` | none |
| Tessellation of objects, light and camera icons | `logic/Tessellator` | none |
| The view's camera: orbit, pan, zoom, OpenGL matrices, the ray through a pixel | `logic/ViewCamera` | none |
| What kinds of things a scene has, for compiling in the background | `logic/ProgramMix`, `gui/WarmUp` | `gui/` only |
| The progressive render, picking, and the planes a drag moves in | `logic/RenderJob` | none |
| Window, tree, menus | `gui/MainFrame` | wxWidgets |
| Property grid and JSON page | `gui/PropertyPanel` | wxWidgets (`wxPropertyGrid`) |
| Shaded view | `gui/SceneCanvas` | wxWidgets (`wxGLCanvas`), OpenGL 1.x |

The view uses only OpenGL 1.x fixed-function calls (display lists, GL lighting, client arrays),
which every platform's OpenGL still has: Windows' `opengl32`, macOS's legacy 2.1 profile and
Mesa. The scene's coordinates are left-handed, as the tracer's camera takes them, and the view's
matrices match the tracer's camera exactly, so a render lines up with the view; `editor_logic`
checks this against `CCamera::RayDirection`.

The editor's logic files include no wxWidgets headers; only `gui/` does.
