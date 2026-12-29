# Writing scenes

A Ray scene is a JSON file: settings, a camera, the objects with their materials, and the lights.
This guide goes through the parts a scene is usually built from. The scene reference,
[`scenes/README.md`](../../scenes/README.md), lists every field with its default.

<img src="images/tour.png" alt="A marble cube, a gold torus, a blue plastic cylinder, a green glass ball and a red block with a scoop cut out, on an oak floor under a soft sky" width="720">

*[`scenes/tour.ray`](scenes/tour.ray): every snippet below comes from this scene, which renders in
about 26 seconds on 16 threads.*

## The shape of a scene

```json
{
    "format": "Ray scene",
    "version": 3,
    "settings": { "imageWidth": 800, "imageHeight": 450 },
    "environment": { "type": "sky" },
    "camera": { "position": [0, 2.2, -8.5], "lookAt": [0, 0.8, 0] },
    "objects": [ ],
    "lights": [ ]
}
```

Only `format`, `version` and the camera are required. Anything left out takes its default.

- **Units.** A scene unit is whatever you decide. Ray's real lenses take it as a meter unless the
  lens says otherwise (see [Cameras, lenses and film](cameras.md)).
- **Axes.** Left-handed: x to the right, y up, z into the picture. Angles are in degrees, and a
  `rotation` turns about x, then y, then z.
- **Colors** are `[red, green, blue]`, linear, with 1 as full brightness. They may go above 1 (a
  bright light).
- **Errors.** A field Ray doesn't know is an error that names where it is, so a misspelling is
  reported rather than ignored.

Scenes saved by `ray-editor` or `raythrower --save` are archives that carry every file they use
(textures, models, fonts) inside one `.ray` file. `raythrower scene.ray --save-json out.ray` turns
one back into plain JSON with its files beside it, for editing by hand.

## Objects

Every object has a `type`, its own placing fields and a list of `materials`. Some of the shapes:

```json
{ "type": "sphere", "center": [2.8, 0.8, -0.5], "radius": 0.8 }
{ "type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0] }
{ "type": "box", "center": [-3, 0.6, 0.5], "size": 1.2, "rotation": [0, 30, 0] }
{ "type": "cylinder", "base": [1, 0, 0.5], "top": [1, 1.6, 0.5], "radius": 0.45 }
{ "type": "torus", "center": [-1, 0.25, -1], "majorRadius": 0.6, "minorRadius": 0.25 }
```

Ray has many more: cones, discs, paraboloids, hyperboloids, superquadrics, rounded boxes, text in
any TrueType font, lathes (a profile spun round an axis), extrusions and sweeps, neon tubes, cloth
draped under gravity, Bezier patches and B-spline surfaces, curves (strands for hair, grass and
wire), fur grown on a mesh, blobs, implicit surfaces written as a formula, and fractals. Give an object a `name` to find it again in the editor or with
`raythrower --save-object`.

**Solids from solids.** A `csg` combines closed shapes: a `union`, an `intersection`, or a
`difference`, the first shape with the others cut away:

```json
{ "type": "csg", "operation": "difference", "objects": [
    { "type": "box", "center": [0.1, 0.35, -2.3], "size": 0.7 },
    { "type": "sphere", "center": [0.1, 0.7, -2.3], "radius": 0.42 } ],
  "materials": [ { "type": "diffuse", "color": [0.85, 0.3, 0.2] } ] }
```

## Materials

An object's look is the sum of its materials, each scaled by its `influence` (default 1). The
common ones:

| Material | Looks like | Example |
|----------|------------|---------|
| `diffuse` | Matte paint, paper, plaster | `{ "type": "diffuse", "color": [0.8, 0.2, 0.15] }` |
| `pbr` | Plastic, paint or metal, glTF's metallic-roughness model | `{ "type": "pbr", "color": [0.1, 0.35, 0.8], "metallic": 0, "roughness": 0.3 }` |
| `metal` | A real metal, from its optical constants | `{ "type": "metal", "metal": "gold" }` |
| `reflective` | A mirror, blurred by `roughness` | `{ "type": "reflective", "color": [0.9, 0.9, 0.9], "roughness": 0.1 }` |
| `transparent` | Glass and water, bending light by its `indexOfRefraction` | below |
| `glow` | Something that gives off light: a lamp shade, a screen, neon | `{ "type": "glow", "color": [1, 0.8, 0.5], "intensity": 4, "samples": 8 }` |
| `layered` | A base under a clear coat, a thin film or a sheen: car paint, varnished wood, soap bubbles | see the reference |
| `hair` | Hair and fur, on the strands of a `curves` object, colored by melanin | `{ "type": "hair", "melanin": 0.3 }` |
| `subsurface` | Light wandering under the surface: wax, skin, jade, milk | see the reference |
| `printed` | A 3D-printed plastic part, layer lines and all | see the reference |

Colored glass is tinted by what it absorbs along the way, so thick parts come out deeper:

```json
{ "type": "transparent", "color": [1, 1, 1], "indexOfRefraction": 1.5,
  "attenuationColor": [0.6, 0.9, 0.7], "attenuationDistance": 1 }
```

A `glow` with `samples` lights the scene like a lamp of its own shape. Without them it only shines.

## Textures and presets

Any material can take a `texture` that gives its color at each point:

```json
{ "type": "diffuse", "texture": { "type": "checker", "colors": [ [0.85, 0.85, 0.85], [0.35, 0.35, 0.4] ] } }
{ "type": "diffuse", "texture": { "type": "image", "file": "textures/bricks.png" } }
```

The procedural textures are `checker`, `marble`, `wood`, `noise`, `cells`, `layers` (3D print
lines) and `caustics`. `image` reads PNG, JPEG, WebP or PPM, and `combine` multiplies or adds
textures. Almost any number or color of a material can also be a texture, so roughness or
reflectance can vary over a surface. A `bump` on an object tilts its shading with a height or
normal map.

**Presets** save building stone and wood by hand. Name one as a whole finish (texture and
materials), and change only what you need:

```json
"materials": [ { "preset": "carrara-marble" } ]
"materials": [ { "preset": "oak", "texture": { "axis": [1, 0, 0] } } ]
```

There are marbles, granites, slate and sandstone, seven woods, jade, amber, malachite and other
gems, brushed metals and rust. The reference lists them all.

Set `"textureFiltering": true` in the settings so checks and images fade evenly into the distance
instead of shimmering.

## Lights

```json
"lights": [
    { "type": "sphereLight", "position": [4, 7, -6], "radius": 1, "samples": 4, "color": [1.3, 1.2, 1.1] },
    { "type": "spot", "position": [-3, 5, -3], "direction": [0, -1, 0.6], "angle": 25, "falloff": 8,
      "color": [0.8, 0.8, 1.2] }
]
```

| Light | Gives |
|-------|-------|
| `point` | Sharp shadows from a point |
| `sphereLight` | Soft shadows from a glowing ball (`radius`, and `samples` shadow rays a point) |
| `rectangleLight` | Soft shadows from a panel, like a window or a softbox |
| `spot` | A cone of light; with a `radius`, soft-edged shadows |
| `directional` | Sunlight: parallel rays; with an `angle` (0.53 for the sun) its shadows blur with distance |

Lights don't fade with distance unless you give them an `attenuation` (`"inverseSquare"` is
physical). A light can also have a `spectrum` (`"tungsten"`, `"sodium-low"`, a `kelvin`
temperature), a `filter` it shines through like a slide in a projector, and a `tint` or
`intensity` that is a texture, such as drifting cloud shadows on sunlight.

In a scene with many lights, `"lightSampling": { "method": "weighted", "picks": 2 }` in the
settings shades each point from the two lights that matter most there. That's faster, and on
average the same picture.

## The sky and the air

The `environment` is what rays that leave the scene see: a `sky` gradient, or an `image`, an HDR
photograph of a real place. With `samples` it lights the scene too:

```json
"environment": { "type": "sky", "samples": 8, "intensity": 0.4 }
"environment": { "type": "image", "file": "textures/sky.hdr", "samples": 16 }
```

`haze` fills the scene with air that distant things fade into (fog, ground mist, haze that thins
with height). `volumes` add smoke and clouds in boxes of their own. Either can scatter light into
visible beams.

## Light between surfaces

By default a matte surface is lit only by the lights and the sky. Two settings add the light that
reaches it in other ways:

- **`indirect`** gathers light bounced off the surfaces around a point, so colors bleed and corners
  get fill light:
  `"indirect": { "method": "objects", "bounces": 1, "samples": 4, "objects": 4, "distance": 10 }`.
- **`caustics`** sends photons from the lights through glass and off mirrors, for the bright spot
  under a glass ball: `"caustics": { "photons": 200000 }`.

Both go in `settings`. For a reference image, `"integrator": { "method": "path" }` uses a path
tracer instead, which finds all of that light by itself but needs many rays a pixel (see
[Rendering](rendering.md)).

## Models

A `mesh` can load a model file: STL (colored STL too), OBJ, PLY, glTF and GLB, or a Blender
`.blend`. The file goes into the scene's archive when it is saved. Place the model without
working out its size first:

```json
{ "type": "mesh", "file": "models/3DBenchy.stl", "fitSize": 2, "rotation": [-90, 0, 0], "align": "bottom",
  "materials": [ { "type": "printed", "color": [0.95, 0.45, 0.1] } ] }
```

`fitSize` scales it to 2 units across, the rotation stands a model printed on z upright, and
`"align": "bottom"` puts it on the floor. A glTF model can wear its own materials
(`"modelMaterials": true`). To use one mesh many times, put it in the scene's `prototypes` with a
`name`, and place copies with `instance` objects. They share its triangles, so a forest of trees
costs little more memory than one tree.

A glTF character can stand in any moment of its own animations:

```json
{ "type": "mesh", "file": "models/mannequin.glb", "smooth": true, "modelMaterials": true,
  "align": "bottom", "pose": { "animation": "Walk", "time": 0.25 } }
```

`animation` is the animation's name or number, and `time` is seconds into it. A name the file doesn't
have gets an error that lists the ones it has. `"pose": {}` stands the character at rest.

A face made with morph targets (Blender's shape keys) takes its weights in the same place, by name:

```json
{ "type": "mesh", "file": "models/puppet.glb", "smooth": true, "modelMaterials": true,
  "pose": { "morphs": { "smile": 1, "browsUp": 0.4 } } }
```

A coarse mesh can stand for a smooth surface. `subdivision` cuts each face in four as many times as it
says and rounds the shape as it goes, the way animated films and Blender do:

```json
{ "type": "mesh", "file": "models/mug.obj", "subdivision": 3,
  "materials": [ { "type": "pbr", "color": "#D8D2C4", "roughness": 0.3 } ] }
```

Three is plenty for most things; each more makes four times as many triangles. Edges can stay sharp: use a
Blender file's own creases, list them in `creases`, or give a `creaseAngle`. A character with a `pose` is bent
first and smoothed after.

A bump map only makes a surface look rough. A `displacement` makes it so: each point of the mesh is pushed out by
a texture, and the bumps show in its outline and cast shadows. It needs plenty of points, so give the mesh a
`subdivision` too (`"scheme": "linear"` if it should stay flat):

```json
{ "type": "mesh", "file": "models/mug.obj", "subdivision": 5,
  "displacement": { "texture": { "type": "noise", "scale": 0.1 }, "depth": 0.02 },
  "materials": [ { "type": "pbr", "color": "#D8D2C4", "roughness": 0.6 } ] }
```

Brick, bark and rock are ready made. Name one twice, for the shape and for the materials:

```json
"subdivision": { "size": 2, "scheme": "linear" },
"displacement": { "preset": "old-brick" }, "materials": [ { "preset": "old-brick" } ]
```

There are `red-brick`, `old-brick`, `cobblestone`, `fieldstone`, `oak-bark`, `pine-bark`, `layered-rock`, `rough-rock` and
`cracked-earth`, in real sizes in meters. `"size": 2` in both places makes one twice as large.

For something long or large, such as a wall, a street or a field, say how fine it should look in place of how often to cut it:
`"subdivision": {"size": 2, "scheme": "linear"}` makes triangles about two pixels long, small near the camera and
large far away. Build a long wall from several squarish faces.

`depth` is how far white moves the surface; `"middle": 0.5` lets darker parts sink in. Use the same texture for
the color and the two line up.

An `include` object brings in another scene's objects, so a prop can be built once and used in
many scenes. In the editor, *File > Export Object* saves one for this.

## Motion and animation

- **Motion blur.** A `moving` object streaks between where it is and where it is going while the
  shutter is open. The camera's `move` blurs the whole picture.
- **Animation.** Give the camera `keys` and objects `animated` keys, then set the frames in
  `settings.animation`. `raythrower --frames 0-47` renders each frame into its own file (`#` in a
  file name becomes the frame number):

```json
{ "type": "animated", "keys": [
    { "frame": 0, "turn": [0, 0, 0] },
    { "frame": 24, "turn": [0, 360, 0] } ],
  "objects": [ { "type": "box", "center": [0, 0.5, 3], "size": 1 } ] }
```

- **Characters.** Add `play` to a glTF character's `pose`, and its animation goes on from frame to
  frame: `"loop"` starts it again when it ends and `"once"` stops there. `speed` makes it faster or
  slower, and `start` is the frame it starts at. `scenes/play_test.ray` has five:

```json
"pose": { "animation": "Walk", "play": "loop", "speed": 1.5, "start": 12 }
```

  With `settings.animation`'s `shutter` open, a character streaks as it moves, like anything else.
  `next` takes it on to another animation, blended over a few frames, and an `animated` object round the
  mesh carries it from place to place (`scenes/arrive_test.ray`):

```json
"pose": { "animation": "Walk", "play": "loop",
          "next": [ { "animation": "Wave", "frame": 31, "blend": 10, "play": "once" } ] }
```

## Learn from the sample scenes

Ray's 148 sample scenes are a library of working examples. Open one in `ray-editor` or a text
editor and copy what you need. A few good ones:

| Scene | Shows |
|-------|-------|
| `scan_test.ray` | The basics: shapes, matte and mirror materials, a point light |
| `soft_test.ray`, `lights_test.ray` | Area lights and soft shadows |
| `texture_test.ray`, `solid_textures_test.ray`, `materials_test.ray` | Image and procedural textures, materials and presets |
| `bounce_test.ray` | Bounce light in a closed room |
| `models_test.ray` | Model files placed with `fitSize` and `align` |
| `torture_test.ray` | Almost everything at once |

[`scenes/README.md`](../../scenes/README.md) lists every sample scene and what it shows.
