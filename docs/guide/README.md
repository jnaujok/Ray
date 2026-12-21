# The Ray user guides

How to use Ray, step by step. The guides are for people rendering pictures with Ray. For how Ray
is built, see the [README](../../README.md). Every field of a scene is listed in the scene
reference, [`scenes/README.md`](../../scenes/README.md).

| Guide | What it covers |
|-------|----------------|
| [Getting started](getting-started.md) | Installing Ray, your first render, your first scene |
| [Writing scenes](scenes.md) | Objects, materials, textures, lights, the sky, models, animation |
| [Cameras, lenses and film](cameras.md) | Framing a shot, real lenses, camera bodies, film, tubes and sensors |
| [Rendering](rendering.md) | Samplers, color, the CPU, engines across machines, the GPU, long renders |
| [The editor](editor.md) | `ray-editor`: building and changing a scene, rendering in the window |
| [Ray in Unreal Engine](unreal.md) | The Ray Path Tracer plugin in the Movie Render Queue |

The commands in these guides are written for a shell on Linux or macOS. On Windows they're the
same in PowerShell or the Command Prompt, with `raythrower.exe` for `raythrower`.

The example scenes the guides build are in [`scenes/`](scenes/) here. The sample scenes that come
with Ray (the `scenes/` folder of a download, or `/usr/share/ray/scenes` after installing a
package) show every feature. [`scenes/README.md`](../../scenes/README.md) lists them.
