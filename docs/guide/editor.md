# The editor

`ray-editor` opens a scene in a window: the scene's parts in a tree, a shaded 3D view to move
around in, and the selected part's settings beside it. It ray-traces the view on request, so you
see the real render without leaving the window. It runs on Windows, Linux and macOS.

<img src="../images/editor.png" alt="ray-editor on Linux: the scene tree on the left, the textured teapot ray-traced in the view, and the settings in the property grid on the right" width="720">

## Starting it

```sh
ray-editor                              # a new scene
ray-editor scenes/torture_test.ray      # open a scene
```

- **Linux packages and the Flatpak** add *Ray Editor* to the desktop's menu
  (`flatpak run io.github.jnaujok.Ray` starts it from a terminal).
- **The Linux archive's** `ray-editor` checks that GTK 3 and OpenGL are installed, and if they
  aren't, it names what's missing and prints the command to install it.
- **macOS:** open `ray-editor.app`.
- **Windows:** run `ray-editor.exe`. It needs the Microsoft Visual C++ Redistributable (x64).

## The window

- **The scene tree** (left) lists the settings, the camera, the environment, the objects (each with
  its materials under it) and the lights. Click one to edit it.
- **The view** (middle) shows the scene shaded with OpenGL, with icons for the lights and the
  camera's frame. Textures show as one color: the view is a preview, and Render shows the real
  thing.
- **The properties** (right) show the selected part's settings as a grid. The **JSON** page shows
  it as the scene file holds it, for anything the grid doesn't show. Either way Ray's own reader
  checks a change, and if it refuses it, the reason shows under the panel and nothing changes.

## Moving around

| Do this | To |
|---------|----|
| Drag | Orbit round the scene |
| Right-drag (or Shift-drag) | Pan |
| Mouse wheel | Zoom |
| Click an object | Select it |
| Drag the selected object | Slide it over the floor |
| Ctrl-drag the selected object | Move it straight up or down |
| F | Frame the whole scene |
| C | Look through the scene's camera |
| W | Draw every triangle's edges over the shading |

To frame a shot, orbit and zoom until the view looks right, then choose *View > Set Scene Camera to
This View*. The scene's camera now sees what you see.

Lights can't be dragged yet, and objects can't be turned or scaled in the view: change their
position, `rotation` and size in the properties.

## Building a scene

- **Edit > Add Object** puts in an object (sphere, box, plane, cylinder, cone, torus, a csg, a mesh
  and many more), and its **Text...** sets text in a TrueType font you choose.
- **Edit > Add Light** puts in a point, spot, directional, sphere or rectangle light, and **Add
  Environment (Sky)** and **Add Haze** give the scene a sky and air.
- **File > Import Model** brings in an STL or OBJ file, fitted to two units and standing on the
  floor.
- **Edit > Duplicate** (Ctrl+D) and **Delete** do what they say. **Undo** (Ctrl+Z) and **Redo** (Ctrl+Y) go back through every
  change since the scene was opened.
- Select an object's material in the tree to change its look, or add materials and textures in the
  properties. [Writing scenes](scenes.md) explains them.

## Rendering in the window

**Render > Render View** (F5) ray-traces exactly what the view shows, at the view's size, coarse
to fine: a blurry whole picture first, sharpening pass by pass. It uses every processor and the
scene's own sampler, so the finished image is the same as `raythrower`'s. Moving the view or
changing the scene stops it (so does Esc). **Render > Save Render as PNG** saves the finished image.

**Render > On the CPU / On the GPU / On the GPU and CPU** picks what Render View runs on. The GPU
needs an editor built with CUDA and a scene the GPU can render; otherwise the render runs on the
CPU and the status bar says why.

**Render > On the Render Farm** (1.7.2) sends Render View to every machine on your network that runs
Ray's engine for your farm ([Rendering on a farm](rendering.md) says how to set one up), and the
status bar says how many engines and threads are drawing it. The image is the same as the CPU's.
**Render > Render Farm Settings...** has the farm's name, this editor's priority from 1 to 10 on
machines that have other renders too, and machines to ask by address, such as those beyond a router.
The farm's key goes in your own key file, as for `raythrower`. If no engine turns up within two
seconds, the render runs on the CPU and the status bar says why.

<img src="../gallery/images/a1.7.2-editor-farm.jpg" alt="ray-editor's Render menu with On the Render Farm picked, over a finished render; the status bar says it was finished on the farm by one engine with 16 threads" width="720">

**Render > Film and Lab...** sets the camera's film stock, the print's dye layers and the lab's
processes (push and pull development, printer lights, bleach bypass, cross-processing). Render View
then shows the view through that film.

## Saving

**File > Save** writes a `.ray` archive that holds the scene and every file it uses (textures,
models, fonts), so one file carries the whole scene to another machine. Saving as `.json` writes
plain JSON with the files beside it, for editing by hand.

**File > Export Object** saves the selected object as a scene of its own, for an `include` to bring
into other scenes: a prop built once and used everywhere.

Render the saved scene at full quality with `raythrower` (see [Rendering](rendering.md)).
