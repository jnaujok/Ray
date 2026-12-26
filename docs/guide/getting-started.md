# Getting started

This guide installs Ray, renders a sample scene, and then builds a small scene of your own.

## Install Ray

Download Ray from the [Releases page](https://github.com/jnaujok/Ray/releases). Pick the file for
your system:

| System | File | How to install |
|--------|------|----------------|
| Ubuntu 22.04 or later, Debian 12 or later | `ray-<version>-amd64.deb` | `sudo apt install ./ray-<version>-amd64.deb` |
| Fedora, RHEL, Rocky or Alma 9 or later | `ray-<version>.x86_64.rpm` | `sudo dnf install ./ray-<version>.x86_64.rpm` |
| Any Linux with Flatpak | `ray-<version>.flatpak` | `flatpak install ray-<version>.flatpak` |
| Any Linux (x86-64) | `ray-<version>-linux-x86_64.tar.gz` | Unpack it anywhere |
| Any Linux (x86-64), with an NVIDIA GPU | `ray-<version>-linux-x86_64-cuda.tar.gz` | Unpack it anywhere |
| macOS (Apple silicon) | `ray-<version>-macos-arm64.dmg` | Open it and drag `ray-editor.app` to Applications; `raythrower` and `rayengine` are beside it |
| macOS (Apple silicon) | `ray-<version>-macos-arm64.tar.gz` | Unpack it, then `xattr -dr com.apple.quarantine ray-<version>-macos-arm64` |
| Windows (x86-64) | `ray-<version>-windows-x86_64-setup.exe` | Run it: it installs Ray in Program Files, with Start menu shortcuts |
| Windows (x86-64), with an NVIDIA GPU | `ray-<version>-windows-x86_64-cuda-setup.exe` | The same, with the GPU backend |
| Windows (x86-64) | `ray-<version>-windows-x86_64.zip` (or `-cuda.zip`) | Unpack it anywhere |

You get three programs:

- **`raythrower`** renders a scene file into an image, from the command line.
- **`rayengine`** helps `raythrower` render on other machines (see [Rendering](rendering.md)).
- **`ray-editor`** opens a scene in a window, to look at it, change it and render it (see
  [The editor](editor.md)).

The files marked *NVIDIA GPU* (from 1.0.0-rc3) can also render on an NVIDIA graphics card (see
[Rendering](rendering.md#the-gpu)); they need only NVIDIA's driver, R570 or later, and without one
they render on the processor like the others.

On Windows the installer's Start menu folder has *Ray Editor*, *Ray Command Prompt* (a command
prompt with `raythrower` and `rayengine` on its PATH), the sample scenes and these guides; Settings
> Apps uninstalls it, leaving anything of your own in its folder.

The archives hold the sample scenes in `scenes/`, and these guides in `guide/`. The `.deb` and `.rpm` put them in
`/usr/share/ray/scenes`, and the Flatpak in `/app/share/ray/scenes`.

The macOS programs aren't signed: the `xattr` command above clears the quarantine flag;
otherwise right-click a program and choose Open. The Windows programs and installer are signed by
HarvestWave, LLC (from 1.0.0); if SmartScreen still warns, choose "More info", then "Run anyway".
`ray-editor.exe` also needs the
[Microsoft Visual C++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)
(x64), which most Windows machines already have.

To build Ray from source instead, see [Building](../../README.md#building) in the README.

## Your first render

Open a terminal in the folder that holds `scenes/` and run:

```sh
raythrower scenes/scan_test.ray --png scan_test.png
```

`raythrower` reads the scene, traces it on every processor, and writes `scan_test.png`. It also
writes the image in Ray's own raw format, under the name the scene gives (`-o` names another file).
As it finishes, it prints how long the trace took and how many rays it cast.

A few options change the render without changing the scene:

```sh
raythrower scenes/scan_test.ray --size 1280x960 --png big.png        # a bigger image
raythrower scenes/scan_test.ray --aa stratified:grid=4 --png aa.png  # 16 rays a pixel, smoother edges
raythrower scenes/scan_test.ray --color reinhard --png soft.png      # tone mapped highlights
```

`raythrower --help` lists every option. [Rendering](rendering.md) explains them.

## Your first scene

A scene is a JSON file, written by hand or saved by `ray-editor`. Save this as `first.ray` (it's
also in [`scenes/first.ray`](scenes/first.ray) here):

```json
{
    "format": "Ray scene",
    "version": 3,
    "settings": { "imageWidth": 640, "imageHeight": 480, "imageFile": "first.out" },
    "background": [0.55, 0.7, 0.9],
    "camera": {
        "position": [0, 1.5, -6],
        "lookAt": [0, 0.5, 0],
        "verticalAngle": 35,
        "sampler": { "type": "stratified", "grid": 3 },
        "colorModel": "srgb"
    },
    "objects": [
        { "type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
          "materials": [ { "type": "diffuse", "color": [0.8, 0.8, 0.8] } ] },
        { "type": "sphere", "center": [-1.2, 1, 0], "radius": 1,
          "materials": [ { "type": "diffuse", "color": [0.8, 0.2, 0.15] } ] },
        { "type": "sphere", "center": [1.2, 0.7, -0.5], "radius": 0.7,
          "materials": [ { "type": "reflective", "color": [0.9, 0.9, 0.9] } ] }
    ],
    "lights": [ { "type": "point", "position": [4, 6, -5], "color": [1, 1, 1] } ]
}
```

```sh
raythrower first.ray --png first.png
```

<img src="images/first.png" alt="A matte red ball and a mirror ball on a grey floor under a pale blue background, with hard shadows" width="480">

Here's what each part does:

- **`settings`** gives the image's size and the file `raythrower` writes.
- **`background`** is the color of rays that hit nothing. Colors are red, green and blue, with 1 as
  full brightness.
- **`camera`** stands at `position` and looks at `lookAt`. `verticalAngle` is its field of view
  from top to bottom, in degrees. The `sampler` sends 3 × 3 rays through each pixel to smooth the
  edges, and the `colorModel` encodes the colors for the screen (`srgb`).
- **`objects`** are a floor (an endless `plane` facing up), a matte red ball and a mirror ball.
  Each object's look is the sum of its `materials`.
- **`lights`** hold one `point` light. A point light casts sharp shadows.

Ray's space is left-handed: x runs to the right, y up, and z away from you.

A field Ray doesn't know is an error, and the message names where it is
(`objects[1].materials[0]: unknown field "colour"`), so a typo never goes unnoticed.

## Make it look better

The first scene is plain: hard shadows, a flat color behind it and no light bounced between
surfaces. This version ([`scenes/second.ray`](scenes/second.ray)) changes five things:

```json
{
    "format": "Ray scene",
    "version": 3,
    "settings": {
        "imageWidth": 640, "imageHeight": 480, "imageFile": "second.out",
        "indirect": { "method": "objects", "bounces": 1, "samples": 4, "objects": 4, "distance": 10 },
        "textureFiltering": true
    },
    "environment": { "type": "sky", "samples": 8, "intensity": 0.5 },
    "camera": {
        "position": [0, 1.5, -6],
        "lookAt": [0, 0.5, 0],
        "verticalAngle": 35,
        "sampler": { "type": "stratified", "grid": 6 },
        "colorModel": { "type": "reinhard", "exposure": 1 },
        "clamp": 2
    },
    "objects": [
        { "type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
          "materials": [ { "type": "diffuse", "color": [0.8, 0.8, 0.8],
                           "texture": { "type": "checker", "colors": [ [0.85, 0.85, 0.85], [0.35, 0.35, 0.4] ] } } ] },
        { "type": "sphere", "center": [-1.2, 1, 0], "radius": 1,
          "materials": [ { "type": "diffuse", "color": [0.8, 0.2, 0.15] } ] },
        { "type": "sphere", "center": [1.2, 0.7, -0.5], "radius": 0.7,
          "materials": [ { "type": "transparent", "color": [1, 1, 1], "indexOfRefraction": 1.5 } ] }
    ],
    "lights": [ { "type": "sphereLight", "position": [4, 6, -5], "radius": 1, "samples": 4, "color": [1.4, 1.3, 1.2] } ]
}
```

<img src="images/second.png" alt="The same red ball and a glass ball on a checkered floor under a soft sky, with soft shadows" width="480">

- **A sky** (`environment`) shows behind the scene and in the glass, and with `samples` it lights
  the scene too, darkening the ground under the balls.
- **A sphere light** (`sphereLight`) is a glowing ball, so its shadows are soft. It traces
  `samples` shadow rays toward it from each point.
- **Bounce light** (`settings.indirect`) lets light reflect from one surface onto another, so the
  red ball tints the floor beside it.
- **Glass** (`transparent`, with an `indexOfRefraction` of 1.5) bends what is seen through it.
- **A checkered floor**, its checks averaged over each ray's footprint (`textureFiltering`) so they
  fade evenly toward the horizon instead of flickering.

Soft light needs many rays a pixel, so the sampler goes up to 6 × 6. The `clamp` keeps a rare,
very bright ray from leaving a speck, and the `reinhard` color model rolls off highlights instead of
clipping them. It renders in a few seconds on a 16-core machine.

## Where to go next

- [Writing scenes](scenes.md): more shapes, materials, textures, lights and models.
- [Cameras, lenses and film](cameras.md): real lenses, depth of field and film stocks.
- [Rendering](rendering.md): faster and cleaner renders, other machines and the GPU.
- [The editor](editor.md): build scenes in a window instead of by hand.
