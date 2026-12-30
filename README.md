<div align="center">

# Ray

**A distributed ray tracer from 1997: a scene editor on the front end and a farm of tracing engines on the back end.**

[![Build and test](https://github.com/jnaujok/Ray/actions/workflows/build.yml/badge.svg?event=pull_request)](https://github.com/jnaujok/Ray/actions/workflows/build.yml)
[![License: Apache 2.0](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C.svg?logo=cplusplus&logoColor=white)](#building)
[![CMake](https://img.shields.io/badge/CMake-3.18%2B-064F8C.svg?logo=cmake&logoColor=white)](#building)
[![Built on IASLib](https://img.shields.io/badge/built%20on-IASLib%203-8A2BE2.svg)](https://github.com/jnaujok/IASLib)
[![Since 1997](https://img.shields.io/badge/since-1997-yellow.svg)](#about)

[![Linux](https://img.shields.io/badge/Linux-GCC%20%7C%20Clang-FCC624.svg?logo=linux&logoColor=black)](#platforms)
[![macOS](https://img.shields.io/badge/macOS-Apple%20Clang-000000.svg?logo=apple&logoColor=white)](#platforms)
[![Windows](https://img.shields.io/badge/Windows-MSVC-0078D6.svg?logo=windows&logoColor=white)](#platforms)
[![Tested with ASan and UBSan](https://img.shields.io/badge/tested%20with-ASan%20%7C%20UBSan-success.svg)](#testing)
[![Contributions: closed](https://img.shields.io/badge/contributions-closed-red.svg)](CONTRIBUTING.md)
[![Last commit](https://img.shields.io/github/last-commit/jnaujok/Ray.svg)](https://github.com/jnaujok/Ray/commits/main)

<img src="docs/images/scan_test.png" alt="scan_test.ray: reflective and transparent spheres over a plane, anti-aliased" width="480">

</div>

---

## Table of contents

- [About](#about)
- [Showcase](#showcase)
- [Features](#features)
- [How it works](#how-it-works)
- [Platforms](#platforms)
- [Downloads](#downloads)
- [Building](#building)
- [Usage](#usage)
- [Testing](#testing)
  - [Expected output](#expected-output)
- [Repository layout](#repository-layout)
- [Scene files](#scene-files)
- [Project status](#project-status)
- [Changelog](#changelog)
- [Contributing](#contributing)
- [License](#license)

## About

Ray is a ray tracer written in 1996–1997 that splits rendering across a network of machines.
You build and edit scenes in the cross-platform scene editor, `ray-editor` (the original Windows
MFC editor was retired in 2026-alpha-0.21.2; its last version is the `mfc-editor-final` tag),
and the image is traced in parallel by engine processes on any number of machines, or by worker
threads on one.

It was originally written for [PVM](https://www.netlib.org/pvm3/) (Parallel Virtual Machine) on
a cluster of Unix workstations. The cross-platform library written for it grew into
[IASLib](https://github.com/jnaujok/IASLib), and the ray tracer now runs on IASLib 3: PVM is
replaced by plain TCP, and the command-line programs build on Windows, Linux, and macOS.
The ray tracing itself is the 1997 code.

<div align="center">
<img src="docs/images/gallery.png" alt="Anti-aliased renders of six of the sample scenes, including the Utah teapot" width="720">
</div>

**[User guides](docs/guide/README.md):** how to use Ray, step by step: [getting
started](docs/guide/getting-started.md), [writing scenes](docs/guide/scenes.md), [cameras, lenses
and film](docs/guide/cameras.md), [rendering](docs/guide/rendering.md) on the CPU, engines and the
GPU, [the editor](docs/guide/editor.md), and [Ray in Unreal Engine](docs/guide/unreal.md).

**[Release gallery](docs/gallery/README.md):** every release's pictures, from the 1997 code to
today, with the torture test version by version and a page for each version
([interactive version](docs/gallery/index.html), with a slider comparing any two versions of the
torture test and a menu that loads one version's releases, opening on the newest).

## Showcase

Four scenes built round public-domain (CC0) models from the Khronos Group's
[glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets), each arriving in its own
glTF materials (`modelMaterials`), and Tranquility Base (2026-alpha-0.32): the LM-5 Eagle on the
Lunar Reconnaissance Orbiter's terrain of the Apollo 11 site, with the flag, an astronaut and the
experiments, under the 15° sun of the first moonwalk, on Ektachrome. All are rendered at 3840×2160
(click for the full image). The scenes are `scenes/showcase_*.ray`, written by
`tools/make_model_showcases.py` and (Tranquility Base) `tools/make_eagle_scenes.py`; the models
and their credits are in [`scenes/models/README.md`](scenes/models/README.md), the terrain's in
[`scenes/terrain/README.md`](scenes/terrain/README.md).

<table>
<tr><td align="center"><a href="docs/images/showcase/lantern.jpg"><img src="docs/images/showcase/lantern.jpg" alt="Microsoft's Lantern at night by a brick wall, its glass glowing in a black haze, a pink and cyan neon sign mirrored in the puddles on wet cobbles" width="420"></a><br><b>Lantern</b> (<code>showcase_lantern.ray</code>)</td><td align="center"><a href="docs/images/showcase/toycar.jpg"><img src="docs/images/showcase/toycar.jpg" alt="The Toy Car on its red cloth in a gray studio, its clear-coated green paint mirroring the softbox, shot through the double Gauss at f/2.8 so the back of the car falls out of focus" width="420"></a><br><b>Toy Car</b> (<code>showcase_toycar.ray</code>)</td></tr>
<tr><td align="center"><a href="docs/images/showcase/chair.jpg"><img src="docs/images/showcase/chair.jpg" alt="Wayfair's orange velvet chair in a low sunbeam from a window, its sheen bright toward its edges, with Microsoft's BoomBox glowing blue on the oak floor" width="420"></a><br><b>Sheen Chair</b> (<code>showcase_chair.ray</code>)</td><td align="center"><a href="docs/images/showcase/helmet.jpg"><img src="docs/images/showcase/helmet.jpg" alt="The SciFi Helmet on a black marble plinth, its normal-mapped metal lit by a softbox and two neon rings, cyan and magenta, behind it" width="420"></a><br><b>SciFi Helmet</b> (<code>showcase_helmet.ray</code>)</td></tr>
<tr><td align="center" colspan="2"><a href="docs/images/showcase/tranquility.jpg"><img src="docs/images/showcase/tranquility.jpg" alt="The lunar module Eagle on the gray, cratered ground of Tranquility Base in low sunlight under a black sky, the flag and a saluting astronaut to its left, the seismometer and laser reflector in the foreground, long shadows to the west" width="848"></a><br><b>Tranquility Base</b> (<code>showcase_tranquility.ray</code>)</td></tr>
</table>

Render one at 4K with `raythrower scenes/showcase_lantern.ray --size 3840x2160 --png lantern.png`
(each scene carries its own adaptive sampler).

## Features

- **Primitives:** spheres, planes, cylinders, cones, boxes, tori, discs and annuli, paraboloids,
  hyperboloids, superquadrics, rounded boxes, triangles, and triangle meshes, typed into the scene
  or loaded from STL (binary, ASCII, or colored) and OBJ model files. A torus is found by a quartic
  set up close to it, so it keeps its precision far from the origin; a superquadric (from a sphere
  through a rounded cube to a pinched star) by golden-section search and bisection, grazing rays
  too; a rounded box exactly, as a smaller box grown by its radius.

  <img src="docs/images/tests/shapes_test.png" alt="A red torus, a gold disc, a blue annulus, a mirror-polished dish (a paraboloid), a green hyperboloid, a purple superquadric like a rounded cube, an orange pinched star and a rounded box on a checkered floor" width="320">
- **Text:** a `text` object sets a string in a TrueType font, its glyphs' curves flattened, holes
  found from how the outlines nest, and the faces cut into triangles, then extruded into a closed
  solid with smooth curved sides, sharp corners and an optional beveled front: any material, a
  csg (letters carved out of a slab), shadows. Lines can be set left, centered or right, and
  kerned with the font's own kerning (the `kern` table or OpenType GPOS pairs). The font goes into
  a saved scene's archive and to networked engines inside the scene.

  <img src="docs/images/tests/text_test.png" alt="Beveled gold letters reading Ray 0.16, two blue lines reading Typeset in Lato Bold, and the word CSG carved into a gray slab" width="320">
- **Curves:** a `curves` object is made of strands, each a list of control points joined by a
  Catmull-Rom curve, a cubic B-spline, Bezier pieces or straight lines, round with a width that
  can change along it (a hair tapering to its tip), or flat ribbons that face every ray. Each
  piece of a strand has its own box in a tree, and a ray is tested against the curve itself, not
  triangles. Textures run around a strand and from root to tip. On the GPU they are OptiX's own
  curves. Strands can also be read from pbrt's curve files. They are the first step toward hair
  and fur (1.8).

  <img src="docs/images/tests/curves_test.png" alt="Straight pieces, a Catmull-Rom curve and a B-spline through the same five points, a tapering spring, a tuft of grass and a tuft of striped ribbons" width="320">
- **Subdivision surfaces:** a mesh's `"subdivision"` (3.0.0) cuts a smooth surface from its coarse faces by
  Catmull and Clark's rule, as animated films and Blender do: faces with any number of corners, sharp
  and partly sharp edges (Blender's creases among them), open borders, and points and normals exactly on
  the surface. A character is bent first and smoothed after, and fur grows on its smooth skin. On the CPU and the GPU:

  <img src="docs/images/tests/subdivision_test.png" alt="Coarse meshes at the back and the smooth surfaces cut from them in front: two cubes, a jack, a mug, a sheet and a waving figure" width="400">
- **Bark, rock and brick:** nine presets (3.3.0) whose color, roughness and shape line up: `{ "preset": "oak-bark" }`
  in a mesh's materials and its displacement is all it takes. On the CPU and the GPU:

  <img src="docs/images/tests/relief_test.png" alt="A brick wall and a well, two trees, a cliff and a boulder" width="320">
- **Detail where it shows:** `"subdivision": {"size": 2}` (3.2.0) cuts a surface into triangles about two pixels
  long: small up close, large far off, with no gaps between and the same ones for a whole film. On the CPU and the GPU:

  <img src="docs/images/tests/detail_test.png" alt="A cobbled street between two stone walls" width="320">
- **Displacement:** a mesh's `"displacement"` (3.1.0) pushes its surface out by any texture or image, so bricks,
  cobbles and scales are in its shape: they show in its outline and cast shadows. Seams don't crack, sharp edges stay
  whole, colors stay lined up with heights, and bent characters keep their scales. On the CPU and the GPU:

  <img src="docs/images/tests/displacement_test.png" alt="A boulder, a cobbled block, a brick chimney, a hammered ball and a waving figure in scales" width="400">
- **Fur:** a `fur` object (1.8.3) grows hairs on a mesh when the scene loads, from a groom the scene
  gives: how many, how long, how they are combed or which hand-drawn guide hairs they follow, and how
  they clump, curl, frizz and droop. Textures can thin it, lengthen it, lay it flat and color it. Every
  engine of a farm grows the same hairs from the same seed, so only the settings are sent. With a
  `motion` (1.8.4) it hangs, blows in a gusty wind, lies on what it falls on, and swings on an animated
  body. Its hairs can push each other apart, and it meets what moves through it (2.3.1). A hair takes
  under a kilobyte (1.8.5), so millions fit, and `detail` grows fewer, wider hairs for fur far away, by
  itself with `"auto"`. Fur renders on the GPU too (1.8.7), millions of hairs on a 4 GB card. Mosswick (1.8.6, `tools/make_monster.py`) wears
  long and short fur, groomed by two small painted pictures, and walks in it (2.3.0, `tools/make_monster_walk.py`;
  [the film](docs/gallery/images/a2.3.0-mosswick.mp4)):

  <img src="docs/images/tests/monster_test.png" alt="A round, shaggy green monster with rust stripes, a cream face and front, and amber eyes on two furry stalks" width="240">

  <img src="docs/images/tests/fur_test.png" alt="Six furry balls: combed and patchy brown fur, clumped brown fur, blond curls, red fur swept round, fur in light and dark patches, and short frizzy teal fur" width="320">
- **Hair:** the `hair` material (1.8.2) scatters light as a real hair does, by the model of Chiang and
  others (2016): a white glint off its scales, light through its colored inside, and the light that
  bounces within it, losing only what the pigment takes. Hair is colored by its melanin and
  pheomelanin, or by a plain color, with its roughness along and around each strand; Kajiya and
  Kay's 1989 model is there for a cheaper, drawn look. Rays are aimed at the bright parts of an HDR sky, so
  sunlit hair comes out clean. Hair renders on the GPU too (1.8.7), matching the CPU.

  <img src="docs/images/tests/hair_test.png" alt="Seven hanging locks of hair: blond, red, brown, black, a smoother brown, a dyed blue and the same blue in the Kajiya-Kay model" width="320">
- **Bézier patches and B-spline surfaces:** a `bezier` object is made of Bézier patches of any
  degree, rational ones too, listed in the scene or read from a `.bpt` file; a `bspline` object is
  a B-spline or NURBS surface (so circles, spheres and tori come out exact), cut into Bézier
  patches by knot insertion. They are traced exactly, not as triangles: each patch is split into
  nearly flat pieces kept in a tree of boxes, and Newton's method finds where a ray meets the
  surface itself, with nothing slipping through the seams. The Utah teapot comes as Martin
  Newell's 32 bicubic patches (`scenes/models/teapot.bpt`), smooth at any size.

  <img src="docs/images/tests/patches_test.png" alt="Two red Utah teapots side by side: the mesh teapot and the teapot traced from its 32 Bezier patches" width="320"> <img src="docs/images/tests/nurbs_test.png" alt="A gold NURBS torus in front of an analytic torus, and a waved B-spline sheet with a rainbow grid texture across it" width="320">
- **Lathes, extrusions and sweeps:** a `lathe` spins a profile of lines and curves (or a smooth
  curve through points) around its axis, for vases, goblets, bottles and chess pieces. It is traced
  exactly, not as triangles: each piece of the profile meets a ray where a polynomial of degree 2 to
  6 is zero. A profile that closes against the axis (or `capped`) is a solid, and `sweep` turns it
  only part way round, closing the cut with flat faces. An `extrusion` pushes outlines (holes
  worked out from how they nest) back into a solid with beveled edges, or tapered and twisted; a
  `sweep` carries a circle or any outline along a path through the scene without twisting, for
  springs, pipes, rails and neon tubes. Extrusions and sweeps are built into meshes when loaded, as
  text is (text now shares the extrusion code).

  <img src="docs/images/tests/lathe_test.png" alt="A black pawn, a white rook and a black queen turned on a lathe, a glass goblet, a terracotta vase and an orange with a quarter cut away" width="320"> <img src="docs/images/tests/extrusion_test.png" alt="A gold star tapered to a point, a blue column twisted a third of a turn, a red beveled frame with a round hole, a steel spring, a green closed loop of tube and a brown zigzag rail" width="320">
- **Cloth:** a `cloth` is a sheet of masses joined by structural, shear and bend springs, worked out
  as the scene loads: it falls under gravity, blows in a gusting wind, hangs from pins, drapes over
  the scene's other objects and folds onto itself, and its last shape becomes a smooth mesh any
  material dresses. It bakes the same on every machine and goes to engines already baked;
  `raythrower --bake` saves it baked (2026-alpha-0.29.8). An XPBD solver (`"solver": "xpbd"`,
  2026-alpha-0.34.1) gives its threads and bends physical compliances and bends it by the angle
  across each edge, so a tablecloth's hem bunches into vertical folds instead of hanging in arches;
  it keeps the cloth between its masses clear of sharp edges too, so a table's rim doesn't show
  through (2026-alpha-0.34.2).

  <img src="docs/images/tests/cloth_test.png" alt="A checked tablecloth draped over a round table, gold silk over a blue ball and a flag flying from a pole" width="320">
- **Landscapes from real data:** `tools/cog.py` reads the tiles it needs from cloud-optimized
  GeoTIFFs (USGS 3DEP elevation, NAIP aerial imagery), `tools/earth_terrain.py` meshes the ground
  (1 m lidar near, 1/3 arc-second far, curving with the Earth), `tools/earth_ortho.py` textures it
  with the photograph's shadows lifted, and `tools/make_tree.py` grows trees, shrubs and grass by
  recursive branching (oak, birch, aspen, willow, pine, Engelmann and blue spruce) for instances to
  plant by the tens of thousands, and `tools/make_sky_hdr.py` writes an HDR daylight sky (Preetham's
  model, with cumulus) for any sun. `tools/make_maroon_bells.py` builds the Maroon Bells from Maroon
  Lake with them, also through a 4×5 landscape kit like John Fielder's (a new Plasmat 150 mm on a new
  Fujichrome Velvia 50) and Ansel Adams's 8×10 (his Cooke Series XV at f/64 on Super-XX)
  (2026-alpha-0.29.9).

  <img src="docs/images/maroon/maroon_bells.jpg" alt="The snow-dusted Maroon Bells in golden sunrise light across Maroon Lake, bright yellow aspens and dark spruce on the slopes, a sunlit golden meadow in front, cumulus over the peaks, all mirrored in the still water" width="480">
- **Polaroid instant pictures:** five instant films (Polacolor, Type 107, Type 87, the Swinger's
  Type 20 and SX-70) print in their white frames with the marks of the reagent that developed them
  (uneven development, roller streaks, blotches at the far edge, a ragged picture edge), narrow
  latitude, soft blacks and warm whites, and fade and stain with `age`; the Swinger, Colorpack,
  Big Shot and SX-70 bodies carry reconstructions of their lenses (2026-alpha-0.29.10).

  <img src="docs/images/historic/polaroids.jpg" alt="A birthday table on a lawn with balloons, a cake and a present as four Polaroid prints: a black and white Swinger print, a cyan-leaning Polacolor print from the Colorpack, a close Big Shot view of the cake's candles, and a warm SX-70 print in its frame with the wide lower edge" width="720">
- **Implicit surfaces, blobs and fractals:** an `implicit` surface is where a formula in x, y and z
  is zero (`"x^2 + y^2 + z^2 - 1"`, a gyroid, a heart), written in a small built-in language with
  parameters, functions and exact gradients for its normals; a ray finds it by stepping and
  bisection, faster with a Lipschitz bound. A `blob` is metaballs that melt together (negative
  strength dents), found exactly as a polynomial along the ray. A `fractal` is a mandelbulb, a
  Menger sponge or a Sierpinski tetrahedron, found by sphere tracing a distance estimate. Implicit
  surfaces and blobs are solids a csg can use.

  <img src="docs/images/tests/implicit_test.png" alt="A sphere from its formula beside a real sphere, a gyroid labyrinth cut to a ball, and a red heart" width="320"> <img src="docs/images/tests/fractal_test.png" alt="A mandelbulb, a Menger sponge and a Sierpinski tetrahedron" width="320">
- **More about the primitives:**
  Cylinders and cones run between any two points, capped or open (an open one can be seen into and
  shadows itself inside); a cone can be cut off flat at the top, and a box can be any size along
  each axis and turned any way. A triangle's normal comes from
  its corner order; it can be single- or double-sided, and flat or smooth, with corner normals that
  can be given to override the computed ones. A mesh shares vertices
  between faces, gives each vertex the sum of its faces' normals, and keeps its faces in a bounding
  volume hierarchy built by the surface area heuristic, so a ray tests only the few faces near its
  path, nearest first. Its faces are just three vertex indices each (about 50 bytes a face with the
  tree), and every thread's copy of a scene shares one copy of each mesh's shape, built once. The scene keeps its objects
  in one too (planes, which are infinite, are tested every time), and shadow rays stop at the
  first thing in the way.
- **Constructive solid geometry:** a `csg` object combines closed shapes (spheres, boxes, tori,
  superquadrics, rounded boxes, capped cylinders, cones and quadrics, text, closed patches, closed meshes, and other
  csgs) by union, intersection or difference: a lens
  blank from two balls, a bowl from a ball with a ball taken out, a die with drilled pips. It shades
  as one object with its own materials, or with each shape's own (`childMaterials`), shadows and
  reflects itself, and takes bump maps and textures like any object.

  <img src="docs/images/tests/csg_test.png" alt="A glass lens blank, a bowl blue outside and white inside, a gold capsule and a die with drilled black pips, all made by constructive solid geometry" width="320">

  <img src="docs/images/tests/primitives_test.png" alt="A capped cylinder, an open tube, a cone, a textured truncated cone, a textured cube, and a glass box on a checkered floor" width="320">
- **Lights:** point lights; spot lights, whose cone fades over a soft edge; directional lights
  (sunlight), the same everywhere; and area lights that cast soft shadows: a glowing ball
  (`sphereLight`), a glowing panel (`rectangleLight`), a spot light with a radius, and a sun with
  an angular size, whose shadows blur the farther they fall, each shaded from points spread over it.
  A spot light's beam (and a rectangle light's, given an angle) can take a profile like a real
  fixture's: linear, cosine, gaussian, a stage Fresnel's hot center, or a table of measured
  brightnesses. Lights can fall off with distance (`attenuation`), and any light can shine through
  a `filter`, an image or pattern it projects like a slide projector or a gobo: with haze and the
  `caustics` pattern from the sun, a scene looks under water. A scene with many lights can light
  each point from a few of them (`settings.lightSampling`, `"weighted"`), picked by how much each
  is likely to add, so the light stays the same on average for a fraction of the shadow rays.

  <img src="docs/images/tests/projector_test.png" alt="Six spot lights on a wall, each with a different beam profile, a colored slide projected onto the floor, and a warm pool of light" width="320"> <img src="docs/images/tests/underwater_test.png" alt="An underwater scene: blue-green haze, sand rippled with bright caustics, a boulder, a jade ball, a terracotta block and a column" width="320">

  <img src="docs/images/lights.png" alt="A warm spot with a hard edge on a box, a white spot with a soft edge on a ball, a blue spot with soft shadows on a cone, and a low sun casting long soft shadows" width="320">
- **Environment maps:** rays that leave the scene see a sky gradient or an HDR (or PNG) picture of
  the surroundings instead of a flat background, behind the scene, in mirrors and through glass,
  and it can light diffuse surfaces too (image-based lighting), smooth from a map of the sky's
  light worked out once, darker wherever shadow rays find the sky hidden. `tools/make_textures.py`
  makes an HDR sky for the tests.

  <img src="docs/images/environment.png" alt="An HDR sky with clouds behind a mirror ball, a glass ball, a white ball and a red ball on a checkered floor, lit by the sky" width="320">
- **Indirect light:** light bounced between surfaces (`settings.indirect`), a "poor man's
  radiosity", so a red wall tints the white floor beside it pink and shadows and ceilings get fill
  light. Each matte point treats the objects near it (found through the scene's tree) as lights
  and aims a few rays at each, or gathers over the whole half above it (`"hemisphere"`). The rays
  come from each sample's point in its pixel, so a stratified sampler smooths it, and every thread
  and engine gives the same image; there is no cache.

  <img src="docs/images/tests/bounce_test.png" alt="A white box room with a red left wall and a green right wall, a white block and ball, the walls' colors bleeding onto them" width="320">
- **Haze:** an atmosphere (`haze`) that far things fade into and that dims light on its way to a
  surface, the same everywhere or thinning with height into ground mist. With `scatter` it also
  catches light on the way (single scattering, forward-leaning by `anisotropy`): halos round lamps
  and glowing things, beams through the mist, shadows that cut through it.

  <img src="docs/images/tests/haze_test.png" alt="An avenue of colored columns and balls fading into ground mist under a blue sky" width="320">
- **Smoke and clouds:** a haze's density can be a texture, marched through a box or ellipsoid with
  soft edges, and a scene's `volumes` hold any number of them beside its haze: a bank of cumulus
  that the sun lights and that shades the ground below, a column of smoke caught in spot lights.

  <img src="docs/images/tests/clouds_test.png" alt="Cumulus clouds over a green meadow with a red ball and a pale box, their shadows on the grass" width="320">
  <img src="docs/images/tests/smoke_test.png" alt="A column of smoke rising from a dark dish in a dark room, lit warm from the left and blue from the right" width="240">
- **Caustics:** light that a glass ball focuses into its shadow, or a ring throws inside itself,
  by photon mapping (`settings.caustics`): before the trace each light sends photons at the scene's
  mirrors, metals and glass, follows them through reflections and refractions (rough, tinted,
  absorbing and dispersive), and keeps them where they land on matte surfaces; each shaded point adds
  those near it. The map is built the same way on every thread and engine.

  <img src="docs/images/tests/caustics_test.png" alt="A glass ball and a gold ring on a pale floor, lit from behind; a bright spot of focused light inside the ball's shadow" width="320">
- **A path tracer for reference renders:** `settings.integrator` `"path"` (or `raythrower
  --integrator path`) follows one random path a sample through every kind of surface instead of
  gathering, so light bounced any number of times, light through glass and off mirrors onto matte
  surfaces (caustics), and color bleeding all come out unbiased given enough samples: a reference to
  check Ray's own lighting against (since 2026-alpha-0.34).

  <img src="docs/images/tests/cornell_path.png" alt="The Cornell box with a mirror sphere and a glass sphere, path traced at one sample a pixel: grainy, with the glass sphere's caustic on the floor" width="160">
- **Subsurface scattering:** the `subsurface` material lets light into a surface to spread under it
  and come out nearby (Burley's normalized diffusion, sampled with probe rays through the object),
  each color as far as its `radius`: wax, skin, marble, jade. Light behind a thin part glows
  through, and shadow edges soften; a flat lit slab is exactly as bright as a matte one.

  <img src="docs/images/tests/subsurface_test.png" alt="A tan matte ball beside a glossy tan subsurface ball and a thin green pane, lit from behind" width="320">
- **Glowing objects:** any object can wear a `glow` material and give off light of its own, a lit
  panel or a glowing letter, whatever lights the scene. With `samples` it becomes a light: shadow
  rays are aimed at the shape itself (a ball's cone, a tube's length, a mesh's faces), so a glowing
  shape of any form lights the scene as itself, falls off with distance as a real lamp does and
  casts soft shadows. A `neon` tube is a sweep along a path that glows, brightest down its middle,
  and lights the scene as a line of light. The camera's `bloom` spreads the brightest light into a
  soft glow round it on the film.

  <img src="docs/images/glow.png" alt="A night street: a blue neon ring round a yellow neon bolt and glowing pink letters RAY on a brick wall, a lamp's glowing ball on a post, a box and a mirror ball on a wet floor, halos in the mist and bloom round the lights" width="320">
- **Materials:** ambient, diffuse, specular, reflective, transparent, metal, glow, subsurface, hair, glTF's metallic-roughness `pbr` and `layered`, mixed per object by
  influence. Transparent materials can absorb light by how far it travels inside (Beer–Lambert),
  so thick glass is deeper in color than thin, and a glass ball darker through its middle than at
  its rim. Glass and mirrors can be rough: frosted glass blurs what is behind it, and a brushed or
  satin mirror blurs its reflection (GGX microfacets), best with a sampler that traces many rays
  a pixel. Glass with an Abbe number disperses: a ray splits into red, green and blue at it, each
  bent by its own index, so a flint glass prism or ball fringes what is seen through it with color.
  With the camera's `"dispersion": "spectral"` it splits instead into four single wavelengths,
  weighed by the CIE color matching functions and spread over the range by a per-pixel shuffle of
  wavelength strata, so over a pixel's samples the colors smear into a continuous rainbow (yellows
  and cyans too) instead of three bars.
  An optional sample clamp on the camera keeps a rare very bright ray (a "firefly") from showing
  as a lone speck.

  <img src="docs/images/tests/prism_test.png" alt="A flint glass prism and ball before white bars on a black wall, fanning them out into a spectrum" width="320">

  <img src="docs/images/soft.png" alt="Clear, lightly frosted and heavily frosted glass panes before a striped poster, a mirror ball and a brushed gold ball, and soft shadows from a rectangle light and a sphere light" width="320">
- **Layered materials:** a `layered` material puts layers over any materials: a clear `coat` (car
  paint, varnish) that reflects by the exact Fresnel equations, sharply or blurred, tints and dims
  what is under it and catches each light's highlight; a `sheen` that brightens cloth toward its
  outline (velvet, satin); and a thin `film` whose colors come from real interference, worked out
  at 32 wavelengths and seen through the CIE color matching functions, so a soap bubble, an oil
  slick or a coated lens shifts color with thickness and angle. A texture can swirl a film's
  thickness or vary a coat's weight.

  <img src="docs/images/tests/layers_test.png" alt="Red paint under a clear coat, blue metallic paint under a coat, a red velvet ball with a pink sheen, a soap bubble with faint rainbow swirls and a black ball under an interference coating, on a checkered floor" width="320">
- **Textures:** any material's color can come from a texture instead: a checkerboard, on the
  surface or solid (carved from a checkered block), an image file (PNG of any kind, JPEG baseline
  or progressive, WebP lossless or lossy, PPM, or Ray raw, told apart by their contents and read by
  Ray's own integer-only decoders, which match libjpeg-turbo and libwebp pixel for pixel on the test
  images) laid over the surface, or a solid noise texture: marble, wood, or plain noise and turbulence (granite, stone,
  clouds), made from Perlin gradient noise and a ramp of colors. A `cavity` texture gives a mesh's
  grooves and hollows another color, worked out from the mesh's own curvature (the Stanford
  bunny's white slip in its terracotta, Suzanne's grime). Spheres, planes, cylinders, cones, and boxes have surface coordinates of their own; triangles and meshes take
  `uvs`, and a mesh without them can use a UV map (planar, cylindrical, spherical, or box
  projection) to work them out. Networked engines get the images inside the scene, so they need no
  files. With `settings.textureFiltering`, checkers and images average over the patch of surface
  each ray covers (a footprint that widens with distance, and mipmaps for images), so fine patterns
  fade evenly into the distance instead of breaking into moiré.

  <img src="docs/images/tests/filtering_test.png" alt="A fine checkered floor running to the horizon and a far wall tiled with a UV grid, both fading smoothly into the distance, with an image-textured sphere and a solid-checker sphere" width="320">

  <img src="docs/images/textures.png" alt="A checkered floor, an image texture on a wall and a sphere, and a solid checker sphere" width="320"> <img src="docs/images/teapot_textured.png" alt="The Utah teapot with an image texture, spherically UV-mapped" width="320">

  <img src="docs/images/solid_textures.png" alt="A white marble sphere, a green marble cube, a wooden log and floor before a granite wall, three green glass slabs that darken with thickness, and an amber glass ball" width="640">

  Solid textures also include cellular noise (`cells`: granite flecks, spots, cracks) and the web of
  light under water (`caustics`), and any of them can be stretched along an axis (brushed metal).
- **Texture maps for every setting:** any number or color of a material can be a texture instead of
  a constant (`"roughness": { "type": "cells", ... }`, or `{ "texture": ..., "scale", "offset",
  "channel" }`): a mirror polished in patches, glass frosted in places, an index of refraction
  that wanders, a lace of glass and paint by each material's `influence`, bumps whose depth
  varies. A light's `tint` and `intensity` can be textures read at the point it lights, so what
  light arrives depends on where (cloud shadows from a noise texture on sunlight). And when glass's
  absorption is a texture, it is added up along the path inside, a step at a time, so a solid
  texture colors the glass from within: art glass swirls, smoky quartz, amber with inclusions,
  veins floating in a clear block.

  <img src="docs/images/tests/maps_test.png" alt="A glass ball frosted in patches, a mirror ball polished in patches, a glass ball whose refraction wanders, a lace panel of glass and blue paint, under a spot light colored by a marble texture" width="320"> <img src="docs/images/tests/volume_test.png" alt="Art glass with blue and red swirls inside, smoky quartz, amber with dark flecks, and a clear block with gray veins inside" width="320">
- **Natural materials by name:** a library of 40 presets (brick, bark and rock with real relief, marbles, granites, slate, sandstone and
  other stones; oak, pine, walnut, cherry, mahogany, ebony and birch; jade, amber, obsidian,
  malachite and lapis lazuli; brushed steel, gold and copper, and rust) that a scene names as a
  texture (`{ "preset": "oak", "scale": 0.03 }`) or as a whole finish in an object's materials
  (`{ "preset": "carrara-marble", "specular": { "power": 0.3 } }`), changing any field. Saved
  scenes keep the name and the changes.

  <img src="docs/images/tests/materials_test.png" alt="Thirty spheres, one of each material preset: marbles, granites, stones, woods, gems and brushed metals" width="320">
- **Model files and printed plastic:** a mesh can load an STL, OBJ, Stanford PLY, glTF 2.0 (`.gltf` or
  `.glb`, Draco-compressed or not) or Blender `.blend` `file` and place it with a
  `scale` (or `fitSize`), `rotation`, `align` and `translation`; the file goes into the saved scene
  and, inside the scene, to networked engines. The classic test models (2026-alpha-0.33.1): Spot
  the cow, Suzanne and the Utah teapot in `classic_test.ray`, and the Stanford bunny, dragon, Happy
  Buddha and armadillo in `classic_scans.ray`, the bust of Nefertiti in `classic_nefertiti.ray` (turning a full circle, through a real lens, in
  the 240-frame `classic_nefertiti_turntable.ray`, 2026-alpha-0.33.1.2) and
  Autodesk's Revit sample house in `classic_revit_house.ray` (2026-alpha-0.33.1.1), all fetched from
  their sources by `tools/fetch_classic_models.sh` (their licenses keep them out of git); the Cornell box, with its blocks, spheres and caustic, and the
  Naujok box are written by `tools/make_cornell_scenes.py`. Eight showcase scenes from Morgan McGuire's
  Computer Graphics Archive (2026-alpha-0.33.2: the breakfast room, Salle de Bain, living room, fireplace room,
  Crytek Sponza, the BMW, the sports car and the LPS head) are written by `tools/make_mcguire_scenes.py`
  from the archive's OBJ files, which `tools/fetch_mcguire_models.sh` downloads (not in git). Leaves and other
  cards drawn through a mask are cut out (a mesh's `cutout`, 2026-alpha-0.33.5): an image's alpha or
  a black and white mask says where the face is, and every ray, shadow rays too, passes through the
  rest, so a leaf renders and casts its shadow as a leaf (`cutout_test.ray`); glTF's
  `"alphaMode": "MASK"` cuts the same way. That brought in San Miguel and the Amazon Lumberyard
  Bistro, whose foliage is all such cards. Colored STL files (the VisCAM/SolidView and
  Materialise Magics conventions) give each face its color through the `faceColors` texture. The
  `layers` texture draws the rounded 0.1 mm layer lines of a 3D print, as a color and as a bump map;
  a model's textures are looked up in its file's own coordinates (millimeters for a printable
  model), so the layers follow its print axis however it is turned. glTF models bring their node
  transforms, their UVs (so an `image` texture can lay the model's own picture over it, as the chess
  set's JPEGs are) and their materials' base colors, times a PNG, JPEG or WebP base color image
  (through `faceColors`, one color a face, or with `"sample": "uv"` the image itself, smoothly
  through each face's coordinates), and a mesh can pick one `node`
  (a chess piece from a whole set, in its own frame or, with `"nodeFrame": "world"`, where the file
  places it) or one material's primitives (`gltfMaterial`: a visor apart from
  its suit). With `modelMaterials` a glTF model arrives looking as its author made it: each
  material becomes Ray's `pbr` (glTF's metallic-roughness model, which scenes can use directly too),
  with its metallicRoughness image, its normal map as a bump map, its emission as a `glow`, and its
  clearcoat, sheen and iridescence extensions as a `layered` material. A model's parts (a glTF
  file's materials, a Blender file's material slots) can each wear their own materials and bump map
  (`materialMap`), and `creaseAngle` works smooth normals out
  from the faces, keeping edges sharper than it sharp. Draco-compressed glTF (`KHR_draco_mesh_compression`, as most of NASA's 3D Resources
  are) is decoded by Ray's own decoder. A glTF character bends with its skeleton into any moment
  of its own animations (`"pose": {"animation": "Walk", "time": 0.25}`, 2.0.0), on the CPU and the GPU,
  and its wood or marble stays with its skin; morph targets give it a face (`"morphs": {"smile": 1}`,
  2.0.1), and it moves through a scene's frames (`"play": "loop"`, 2.1.0), streaking when the shutter is open (2.1.1), walks
  from place to place and blends from one animation into the next (`"next"`, 2.1.2; [a short
  film](docs/gallery/images/a2.1.2-arrive.mp4)), in fur that stays on its skin and swings with
  its stride (2.2.0; [another](docs/gallery/images/a2.2.0-furred.mp4)). Blender `.blend` files from 2.8 to 4.x are read directly,
  gzip- or Zstandard-compressed or not: every mesh object (or one, by its `node` name) with its world
  placement, active UV map and material colors. The sample scenes include
  [#3DBenchy](https://3dbenchy.com) (225,706 triangles), Poly Haven's chess set and NASA's lunar
  module and astronaut.

  <img src="docs/images/tests/gltf_materials_test.png" alt="Seven spheres from one glTF file in their own materials: red plastic, gold, a checked sphere with metal bands and dimples, orange glowing bands, a clear-coated blue, a velvet and an iridescent black" width="320">
- **Prefabs:** any object can be saved as a scene of its own (`raythrower --save-object`, or the
  editor's Export Object), and an `include` brings a scene's objects into another, placed by its
  own `scale`, `rotation` and `position`; a saved scene keeps the include, and an archive carries
  the included scene with its files. Objects can have a `name`. The LM-5 Eagle is one:
  `scenes/models/apollo/lm5_eagle.ray`, NASA's lunar module cleaned up and split into named parts
  (blankets, foils, anodized skins, paint, the engine bell, the stainless RCS quads and their plume
  deflectors) by `tools/make_lm5_eagle.py`, its anodized panels bellied out, riveted and each a
  slightly different color through a texture atlas, each part dressed by a `materialMap`.
- **Instancing:** an `instance` draws a named mesh again with its own `position`, `rotation` and
  `scale` (one number, or one per axis), and its own `materials` if it gives them, without copying its faces or its tree: a field
  of a thousand rocks costs one rock. Meshes kept only to be copied go in the scene's `prototypes`,
  which are never drawn themselves. Each copy's textures move with it, and it shades, shadows and
  glows as a mesh standing there would.

  <img src="docs/images/tests/instances_test.png" alt="A field of thirty boulders from one shared rock mesh, gray granite with a few in green moss and striped sandstone, and three gold rings from one ring mesh" width="320">

  <img src="docs/images/changelog/lm5-eagle.png" alt="The LM-5 Eagle prefab from the front, far and near: anodized ascent stage, copper and gold Kapton blankets on the descent stage, silver and gold struts, the ladder" width="640">

  <img src="docs/images/tests/benchy_test.png" alt="3DBenchy in orange plastic, close up on its bow, with the layer lines of a print" width="320"> <img src="docs/images/tests/models_test.png" alt="A puzzle cube and a gem from colored STL files and a textured ring from an OBJ file on a checkered floor" width="320">
- **Bump and normal maps:** an object's `bump` tilts the normal it is shaded with, so it looks
  dented, grooved or rough while its shape stays smooth. A height map reads any texture as heights
  (a little noise makes hammered metal or orange peel; a wood or marble texture makes its grain
  stand out), and a normal map reads a tangent-space normal image in the common OpenGL convention.
  Every material on the object follows the bumps, highlights and reflections included.

  <img src="docs/images/tests/bump_test.png" alt="A brick wall with a PNG normal map, a hammered copper ball, an orange-peel ball, a box embossed with bricks by a height map, and a wood floor bumped by its grain" width="320">
- **Anti-aliasing:** the camera's primary rays come from a pluggable pixel sampler: `corners`
  (five rays per pixel, four of them corners shared with the neighbors, about two rays a pixel),
  `box` (four rays halfway from the center to each corner), `random` (a center ray worth half
  the pixel plus N random rays), `stratified` (an n×n grid of equally weighted rays, each at a
  random point in its cell; best for real lenses), or `adaptive` (at least 9 rays a pixel, then
  more only where they disagree: on the torture test, 28% less error than a 5×5 grid for the same
  rays; with `confidence` it trusts agreeing rays only once Student's t says they really agree, which
  halves the torture test's error (for about three times the rays), and with `"channels": "rgb"` it watches color as well as brightness). Random points
  are reproducible, so every run gives the same image. `raythrower --ray-count heat.png` draws how
  many rays each pixel took.
- **Camera:** pinhole camera with position, look-at point, up vector, and vertical field of view;
  square pixels at any image size.
- **Motion blur:** each camera sample is traced at its own time in the shutter, a pixel's samples
  spread evenly over it, and the camera can `move` while it is open. A `moving` object holds other
  objects that move and turn over the shutter: a ball rolls, a bar spins, and their shadows streak
  with them. The objects are placed again at evenly spaced times (32 unless the scene says), each a
  real object where it is, so shading, shadows and textures (which move with them) stay exact.
  Meshes move too, each place an instance sharing the mesh's faces.

  <img src="docs/images/tests/motion_test.png" alt="A red ball sliding, a blue checkered ball rolling and a yellow bar spinning over a checkered floor, each streaked by motion blur with its shadow" width="320">
- **Animation:** the settings' `animation` gives a run of frames, the camera's `keys` move it
  (position, look-at point, up and field of view) and an `animated` object moves and turns other
  objects, each along a smooth Catmull-Rom curve through its keys (or straight, or in steps), easing
  to a stop where a key says. A `shutter` blurs what moves within a frame. `raythrower --frames
  0-47` renders the frames into numbered files; engines read the scene once and step their own
  copy from frame to frame, and every frame comes out byte for byte as it does rendered alone. The
  master prints each engine's tiles and rays a second, at the end and with `--status` as it goes.

  <img src="docs/images/tests/animation_test.png" alt="One frame of the animation test: a red ball in mid-bounce, a blue box turning and a gold pyramid circling, each streaked" width="320">

  [The animation test as a film](docs/gallery/images/a0.30-animation.mp4) (1280×720, 24 frames; [lossless MKV](docs/gallery/images/a0.30-animation.mkv)).
- **Real lenses:** give the camera a lens prescription (spherical glass surfaces, front to back, as
  in lens patents) and rays are traced from the sensor back through each element. Rays the barrel or
  aperture stop blocks go dark, so depth of field, vignetting, and the lens's own aberrations and
  distortion come out of the optics. Give the glasses Abbe numbers and red, green and blue are
  traced at their own wavelengths, for chromatic aberration (or, with spectral dispersion, four
  single wavelengths a sample, so the fringes smear into a rainbow). Focus and exposure are worked out
  automatically; a 50 mm f/2 double Gauss is built in, and a 35 to 70 mm zoom of Ray's own design
  (`zoom-35-70mm`, 2026-alpha-0.38.4.20) whose front group moves with `focalLength`. Rays are aimed only at the part of the
  rear element light gets through to each point of the sensor (the exit pupil), and a ray the lens
  blocks is cast again, so no ray is wasted on the aperture stop and the lens adds almost no grain;
  vignetting comes from the measured share of rays that get through.

  <img src="docs/images/lens.png" alt="scan_test through a pinhole, and through the double Gauss at f/2 focused on the glass sphere" width="650">

  Depth of field through the double Gauss wide open: the Najdorf Sicilian (English Attack, after
  11...b5) on a full board, Poly Haven's chess set, focused on Black's e5 pawn, with lights behind
  the board blurring into bokeh discs (`scenes/chess_dof_test.ray` at 1024×768 with `--aa
  adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb`):

  <img src="docs/images/chess_dof.png" alt="A chessboard in the Najdorf Sicilian through a wide-open lens: the near white pieces blurred, the pieces in the middle of the board sharp, the far ones softening, and warm lights behind the board blurred into discs" width="720">

  Every built-in lens can also be built as glass in a scene (`lensElements`): its elements cut away
  to show their cross-sections, with fans of rays traced through the actual prescription to the
  film (on axis in red, green and blue, off axis in orange). One scene for each lens is in
  `scenes/cutaways/` (`tools/make_lens_cutaways.py`):

  <img src="docs/images/lens_cutaways.png" alt="The nine built-in lenses cut away in glass with their ray fans: the double Gauss, the Biogons 38 and 60 mm (and the 60 with its Réseau plate), the Planars 80 and 100 mm, the UV-Sonnar 105, the Sonnar 250 and the Tele-Tessar 500" width="720">
- **Historic lenses and the iris:** sixteen more built-in lenses from 1839 to 1971, for cinema,
  35 mm, view cameras and daguerreotypes: the Chevalier landscape lens and the Petzval portrait
  lens, the Zeiss Protar, Cooke Speed Panchro, Zeiss Sonnar 50 mm f/1.5, Helios 40 and 44-2 (the
  Biotar), Super Baltar, both Nikkor 105 mm f/2.5 designs, the 1958 Summicron 35 mm, the Planar
  50 mm f/0.7 of *Barry Lyndon*, the Goerz Artar, and the Cooke Series XV triple convertible with
  each cell alone. Three are their patents' own worked examples; the rest are reconstructions of
  each lens's published construction, optimized by
  [`tools/historic_lenses.py`](tools/historic_lenses.py) (see `scenes/README.md` for which is
  which). Glasses can be named from a table of Schott glasses traced by their Sellmeier formulas,
  keeping the partial dispersions an apochromat needs. A lens's `blades` close the stop to a
  polygon when it is stopped down, so out-of-focus highlights take the iris's shape; wide open
  they stay round. The cross-sections show the iris and the film. Surfaces can be aspheric (a conic
  and polynomial terms, met by Newton's method), which brings the Leica Noctilux 50 mm f/1.2 from
  its patent, the Noctilux f/0.95 and Canon's K35 55 and 85 mm. A lens can be coated (uncoated
  glass, a single MgF₂ layer with its purple-and-amber reflections, or a modern multicoat), and
  with `ghosts` a share of its rays are traced as reflections off two of its surfaces, so a bright
  light throws flare across the frame, as uncoated lenses did. A lens's `flare` (2026-alpha-0.33.4)
  traces it the other way, from the lights once the picture is made: every pair of reflecting
  surfaces throws a ghost, traced on a grid over the front element at a dozen wavelengths through
  thin-film coatings, and stray light scattered by the barrel and the iris veils the frame, at the
  brightness the light really has. The Nikon F2 body carries the single-coated Nikkor-P 105 mm of
  1971 to show it. Surfaces can be cylinders, and an
  afocal attachment can go in front of a lens: the Kowa-style 2× anamorphic, whose picture comes
  out unsqueezed (its out-of-focus lights tall ovals), and the Kollmorgen 0.73× adapter that made
  the Planar f/0.7 about 36.5 mm for *Barry Lyndon*.
- **Camera bodies and movements:** a lens can move as on a view camera (front rise, shift, tilt
  and swing; back tilt and swing), its bellows drawn out past infinity focus, onto curved film, so
  a forward tilt lays the plane of focus along a tabletop (Scheimpflug) and a rise keeps a tower's
  sides upright. Historic bodies (the Mitchell BNC, stock and as cut back for *Barry Lyndon*'s
  Planar f/0.7, the Leica M3, 4 × 5 and 8 × 10 view cameras, the Giroux daguerreotype camera with
  its mirror-image positives, and a 1950s image-orthicon studio camera) bring their formats and
  the room their shutters need behind the lens. Film can be exposed at the lens's working stop
  (the T-stop times the bellows factor), and `raythrower` reports the bellows factor and image
  circle.
- **Filters and light spectra:** lights, glowing surfaces and neon tubes can take a spectrum
  (daylight, tungsten, candle, black bodies, sodium, mercury, fluorescent, LED, neon,
  argon-mercury), and the camera a white balance. Every color stands for a spectrum, so the
  camera's filters act as real ones: 63 Kodak Wratten and Schott glass filters modeled from their
  published edges, neutral density, color conversion by mired shift, curves of your own, each
  with its filter factor, which the camera opens up for. A filter can go behind the lens, traced
  as a plate that moves the focus; star and diffusion filters spread the light. In the
  `spectral` mode every camera ray goes as four single wavelengths, so a filter also picks out
  its own wavelengths' focus through a chromatic lens.
- **Emulsions, camera tubes and sensors:** film stocks from the daguerreotype on, each exposed
  through its emulsion's spectral sensitivity: the daguerreotype's iodized silver (violet and blue
  only, a direct positive of silver-mercury highlights on a dark mirror), wet collodion (ambrotype,
  tintype and albumen prints), the gelatin dry plate, orthochromatic and panchromatic film (Kodak
  Verichrome, Super-XX, Tri-X), Kodachrome and Technicolor three-strip (a dye-transfer print over
  its silver key, 2026-alpha-0.38.4.20), whose four print layers (cyan, magenta and yellow dyes and
  the key) can be remixed, as can any color print's dyes (2026-alpha-0.38.4.22.1), and the lab's processes: pre-flashing, printer
  lights, bleach bypass, ENR and cross-processing (2026-alpha-0.38.4.22.2), in scenes, `--film`,
  ray-editor's Film and Lab dialog and the Unreal Ray Camera. Black-and-white prints can be toned (sepia,
  selenium, platinum, cyanotype, albumen), development pushes or pulls the contrast, and long
  exposures lose speed by Schwarzschild's law. The `tube` color model shows the picture as a
  1950s or 60s television camera did (the image orthicon's knee and dark halo, the vidicon's flat
  gamma, the Plumbicon), scanned in 405, 525, 625 or 819 lines through the video bandwidth; the
  `sensor` model as a CCD or CMOS chip behind a Bayer filter, with photon and read noise,
  blooming, smear and demosaicing.
- **A polarizer, and historic showcases:** a `polarizer` filter passes light by its polarization,
  worked out where it is polarized: in reflections off water, glass and lacquer (the Fresnel
  equations' s and p, none of p at Brewster's angle) and in the clear sky, polarized by the air
  most strongly 90° from the sun, so turned the right way it takes the glare off water and darkens
  the sky. Eleven showcase scenes use the 0.29 cameras, lenses, filters and emulsions in the manner
  of famous pictures: deep focus, candlelight at f/0.7, a moonrise through a G filter, a Colorado
  lake on a 4×5 with and without the polarizer, an 1840s boulevard on a daguerreotype, a tintype
  portrait, the Helios swirl, an anamorphic night street, a 1950s news set on an image
  orthicon, and a junkyard and a time machine's control room (around Vargr's CC BY-NC model of the
  console, in the gallery only) built in the BBC's Lime Grove Studio D in 1963, through the new
  `pye-mk3` body (its image orthicon on 405 lines) and its turret of Cooke Ortals (in 2026-alpha-0.35
  the control room was rebuilt from Tony Farrell's blueprints by `tools/make_control_room.py`: the
  console and all six of its panels, control by control and in color, and the room from the set's
  floor plan, with no outside model). Lenses
  stopped down no longer put faint rings on smooth surfaces: the share of light each point of the
  film gets is measured on a fine grid over the exit pupil.

  <img src="docs/images/historic/polarizer.jpg" alt="A mountain lake through no filter and a polarizer turned across and along the polarization: turned upright, the sky ahead darkens and the glare goes off the water" width="720">

  <img src="docs/images/historic/emulsions.jpg" alt="A still life of fruit, a green bottle and a blue vase in sunlight: in color, on a daguerreotype (the red apple black, the blue vase white, in silver on a dark mirror), a tintype, orthochromatic Verichrome, panchromatic Super-XX and Kodachrome" width="720">

  <img src="docs/images/historic/filters-bw.jpg" alt="A farm under a blue sky on black-and-white film through no filter and yellow, red and blue filters: the red darkens the sky and lightens the red barn, the blue lightens the sky and blackens the barn" width="720">

  <img src="docs/images/historic/movements-tilt.jpg" alt="A tabletop of checkered balls through a 4x5 view camera: square to the film only the middle balls are sharp; with the front tilted 18.5 degrees every ball from near to far is sharp" width="720">

  <img src="docs/images/historic/anamorphic.jpg" alt="Through the Speed Panchro behind a 2x anamorphic attachment, 2.39 to 1: a red-and-white ball in focus at 1 m before rows of lamps, each blurred into a tall oval" width="720">

  <img src="docs/images/historic/flare.jpg" alt="A bright lamp through the Speed Panchro, uncoated and with a single coating: the uncoated lens throws a wide flare across the frame opposite the lamp, the coated one far less" width="720">

  <img src="docs/images/historic/flare-nikkor.jpg" alt="Spot the cow in a meadow at sunset through the Nikon F2's Nikkor 105 mm, the sun in the frame: uncoated, single-coated as made and multicoated, the flare's ghosts and veil fading with each better coating" width="720">

  <img src="docs/images/historic/bokeh.jpg" alt="A red-and-white ball in focus before rows of out-of-focus lamps, each blurred into a hexagon by the Helios 44-2's six-bladed iris at f/2.8" width="720">

  <img src="docs/images/historic/swirl.jpg" alt="The same scene through the Petzval portrait lens wide open on a quarter plate: the blurred lamps stretch into ellipses that turn round the middle, the Petzval's swirl" width="720">

  <img src="docs/images/historic/cutaways.jpg" alt="The sixteen historic lenses cut away in glass with their ray fans and their film" width="720">
- **Color models:** the last step from pixel color to bytes is pluggable too: `clip` (the 1997
  look, and the default), `gamma`, `srgb`, `reinhard` tone mapping, `hdr`, and `film`.
- **The Apollo cameras:** the Hasselblads flown to the Moon, as camera `body` presets: the Electric
  Camera (80 mm Planar), the Data Camera (60 mm Biogon and its Réseau plate) and the
  Super-Wide-Angle Camera (38 mm Biogon). Seven Carl Zeiss lenses are built in, from the Biogon
  38 mm to the Tele-Tessar 500 mm: patent examples where Zeiss published one (US 2,721,499 for the
  Biogon, US 2,724,994 for the Planar) and labelled reconstructions where it didn't, including the
  UV-Sonnar's fused silica and calcium fluoride, traced with their Sellmeier formulas
  (`tools/apollo_lenses.py` measures every one). The `film` color model develops the image as a
  Kodak stock (Ektachrome MS and EF, Panatomic-X, High Speed Recording 2485): its characteristic
  curve, color response, grain, and the spread of light in the emulsion (irradiation and
  halation), with exposure from ISO, shutter and f-stop. The Data Camera's Réseau plate prints its
  5 × 5 crosses on every frame, and overexposed subjects bloom over them as on the real frames. A
  `regolith` material (Lommel-Seeliger with Hapke's opposition surge) lights lunar soil, and
  `tranquility_test.ray` shoots a lunar module on it with the Data Camera. `as11_40_5903_test.ray`
  recreates NASA photograph AS11-40-5903, Aldrin with Armstrong and the lunar module in his gold
  visor, from NASA's own astronaut and lunar module models, and `as11_40_5927_test.ray` recreates
  AS11-40-5927, Eagle under the sun as it stood at 110:53:38 (14.96°
  up, azimuth 90.2°), from the Eagle prefab, on the LROC NAC terrain of Tranquility Base, colored
  by the albedo of the LROC orthoimage with the sunlight's shading taken out and mottled down to
  centimeters, with its baked surroundings as the environment, the view solved from the four footpads and the LM's
  shadow, exposed at f/11 and 1/250 s (left: NASA's frame, public domain; right: Ray at 512×512;
  Aldrin, the PSEP and the flag are left out):

  <img src="docs/images/changelog/as11-40-5927-albedo.png" alt="NASA photograph AS11-40-5927 beside Ray's recreation on the LROC terrain with its albedo texture: the lunar module Eagle from the east-southeast, its aft equipment box to the right, its shadow to the left, mottled gray ground, Réseau crosses" width="720">
- **Panoramas and terrain:** an `"equirectangular"` camera `projection` renders the whole
  surroundings in one image laid out as an `environment` reads it, so `--hdr` bakes environment
  maps from scenes. `tools/geotiff_terrain.py` crops a digital terrain model (PDS3 `.IMG` or
  GeoTIFF, such as the LROC NAC DTMs) around a point and tessellates it into a glTF mesh, with the
  Moon's curvature and the lander's own bump flattened; `tools/geotiff_albedo.py` makes the
  ground's albedo texture from an orthoimage, the sunlight's shading divided out; `scenes/terrain/`
  holds Tranquility Base out to 2.4 km, its albedo and its baked surroundings. A `combine` texture
  multiplies or adds textures (mottling over an image, pebbles over undulation), and `regolith` can
  blend in Oren-Nayar's rough diffuse term.
- **Metals:** the `metal` material reflects by a conductor's exact Fresnel equations from its complex
  index n + ik in red, green and blue, so gold, copper, silver, aluminum, iron, chromium, titanium
  and platinum (presets, or your own n and k) shift color toward grazing as real metals do.

  <img src="docs/images/changelog/apollo-tranquility.png" alt="A lunar module on regolith in low sun, before (diffuse soil, sRGB) and after (regolith, the Data Camera's Biogon and Réseau crosses, Ektachrome MS)" width="650">
- **Image output:** PNG (`--png`) and PPM (`--ppm`) beside the original raw format, and high
  dynamic range: `--hdr` writes every pixel's linear color, unclipped, as a Radiance HDR file
  that image editors, Blender and HDR viewers open. With the `hdr` color model, its `exposure`
  scales the colors first. `--exr` writes an OpenEXR file (32-bit float, ZIP compressed, written by
  Ray itself) of the linear colors with three more layers, what each pixel's camera rays first meet:
  its albedo, its normal and its depth, the passes a denoiser or a compositor reads. Networked
  engines send the passes back with their tiles, exactly as threads make them.
- **Denoising:** the camera's `denoise` smooths the grain a few rays a pixel leave (soft shadows,
  frosted glass, glossy reflections, haze) once the image is traced, with Ray's own edge-avoiding
  wavelet filter guided by those passes, so edges, outlines and textures stay sharp while a
  render needs fewer rays a pixel. In a build with `RAY_OIDN`, `"method": "oidn"` uses Intel's
  Open Image Denoise instead, a neural network that cleans a path-traced image of 4 rays a pixel,
  and in a build with `RAY_CUDA`, `"method": "optix"` NVIDIA's OptiX denoiser on the GPU
  (2026-alpha-0.38.5.2; `raythrower --denoise optix`). `raythrower --fast` (1.5.0) sends about
  a quarter of the scene's rays a pixel and denoises the image, for a render that is close, not
  exact, in a half to a third of the time where pixels are slow.

  <img src="docs/images/changelog/oidn_cornell_path.jpg" alt="A path-traced Cornell box at 4 rays a pixel: as traced, with Ray's own denoiser, and with Open Image Denoise" width="640">
- **Progressive refinement:** a render someone is watching (the editor's *Render* view, and
  Unreal's viewport to come) traces coarse to fine: one pixel in every 16×16 block first, drawn as
  the whole block, then 8×8, 4×4, 2×2 and every pixel, so the whole picture shows at once, blurry,
  and sharpens pass by pass. The passes go out as tiles like any other, to threads and engines,
  and each pixel is traced once with its full sampler, so the finished image is byte for byte a
  top-down render's. Headless renders stay top-down; `raythrower --progressive <file>` opts in,
  rewriting a preview PNG after each pass. The editor's render can run on the GPU, or the GPU
  beside the threads (2026-alpha-0.38.5.3: *Render > On the GPU*), or on the render farm (1.7.2:
  *Render > On the Render Farm*).

  <img src="docs/images/progressive/torture_passes.jpg" alt="The torture test after each of the five progressive passes: 16 by 16 blocks, then 8, 4, 2 and every pixel" width="640">
- **Ray as a library:** `RayCore` (`libRayCore.so`, `libRayCore.dylib`, `RayCore.dll`) is the
  core as a shared library with a small C interface ([`core/include/RayCoreApi.h`](core/include/RayCoreApi.h)),
  for a program that drives Ray itself, such as the Unreal Engine Movie Render Queue pass to come.
  It loads a scene, steps it to a frame, and renders the frame into memory on a pool of threads,
  returning when it's done: linear RGBA floats, the color model's bytes (byte for byte what
  `raythrower` writes), and on request each pixel's albedo, world normal and depth. A frame and
  sample number seed the noise (`ray_renderer_set_seed`), so every frame of a sequence has noise
  of its own and renders the same every time, and a progressive frame calls back after each pass.
- **Unreal Engine's Movie Render Queue:** the [Ray Path Tracer plugin](integrations/unreal/README.md)
  adds Ray as a render pass in Unreal Engine 5's Movie Render Queue: each frame of a Sequencer shot
  is rendered by Ray and written by MRQ's own image and video outputs, with albedo, normal and depth
  passes beside it. Ray builds its scene from the level as each frame is evaluated (meshes, instances,
  the camera, motion blur, the lights and sky light in photometric units at Unreal's exposure, and
  materials baked by Unreal's material baker into Ray's metallic-roughness model), and Open Image
  Denoise cleans each frame; MRQ's EXR output writes the AOVs as layers of one multi-layer file. A
  Ray Camera component on a Cine Camera puts Ray's own camera bodies, real lenses and films on it.
  Emissive meshes can light the level as lamps of their own shape, and light can bounce between
  surfaces so colors bleed (Emissive Light Samples, Indirect Bounces): the test level's dolly
  rendered that way is [a 24-frame animation](docs/images/unreal/dolly_bounce.mp4).

  <img src="docs/images/unreal/ray_camera.jpg" alt="Unreal's Cine Camera beside the Ray Camera with a Summicron 35 mm on Kodachrome and as the BBC's Pye Mk III" width="640">

  <img src="docs/images/unreal/mrq_lit.jpg" alt="A test level rendered by Unreal's own pass and by Ray in the same Movie Render Queue job: the same red box, blue cone, gold sphere, glowing cube and lights" width="640">
- **Checkpoint and resume:** `--checkpoint <file>` keeps every finished tile in a file as it comes
  in; a render that crashes or is stopped picks up from it when run again with the same scene, and
  the image comes out byte for byte as one traced in one go.
- **Readable scene files:** scenes are JSON that you can write and edit by hand, with clear errors
  that say where a mistake is.
- **Cross-platform scene editor:** `ray-editor`, built on wxWidgets for Windows, Linux and macOS:
  a scene tree, a property grid (and the JSON text) for every part of the scene, checked by the
  scene's own reader, a shaded OpenGL view with a wireframe overlay that you orbit, pan, zoom and
  click to select in (dragging the selected object moves it), a *Render* button that ray-traces the view progressively over it, undo and
  redo, and STL and OBJ import. See [`editor/README.md`](editor/README.md).
- **Distributed rendering:** `rayengine` processes connect to the master over TCP and pull tiles of
  the image from its queue, trace them (camera rays, lens and sampling included) and send back the
  pixels; faster machines simply take more tiles. Engines can run anywhere that can reach the
  master, can join in the middle of a render, and if one drops out its unfinished tiles go to the
  others. One that hangs without closing its connection is caught too: an engine that misses its
  heartbeats (`--heartbeat`, 30 seconds) is dropped, and a tile not back within its time limit
  (`--tile-limit`, at least 60 seconds) goes to another engine. An engine traces on one thread for
  each CPU (`rayengine -N`), all sharing one copy of the scene, so one engine a machine uses every
  core even for a scene of gigabytes.
- **Local rendering:** the same master can trace with one thread per CPU instead, pulling tiles the
  same way; the threads share one copy of the scene.
- **Models:** meshes load STL, OBJ and PLY files directly; [`tools/obj_to_ray.py`](tools/obj_to_ray.py)
  can still turn an OBJ model into an inline mesh. The sample scenes include the Utah teapot and
  3DBenchy.

## How it works

```mermaid
flowchart LR
    subgraph Front["Front end"]
        UI["ray-editor<br/>scene editor"]
        CLI["raythrower<br/>command line"]
    end
    subgraph Master["Task master"]
        TM["CTaskMaster::TraceScene<br/>(threads or TCP)"]
    end
    subgraph Tasks["Tracing tasks"]
        E1[rayengine]
        E2[rayengine]
        E3["worker thread"]
    end
    UI --> TM
    CLI --> TM
    TM -- "1. scene" --> E1 & E2 & E3
    E1 & E2 & E3 -- "2. request" --> TM
    TM -- "3. a tile" --> E1 & E2 & E3
    E1 & E2 & E3 -- "4. its pixels" --> TM
    TM -- pixels --> IMG[(Image file)]
```

1. The master splits the image into tiles (32×32 pixels; `--tile` changes it) and sends each task
   its own copy of the scene, as JSON.
2. Each task asks for work, and the master hands it the next tile.
3. The task traces the tile with `CTileTracer`: the camera's pixel sampler picks the rays, the
   camera (and its lens) makes them, and the sampler turns their colors into the tile's pixels,
   which go back to the master as linear colors. The task asks for another tile.
4. The master writes each tile's pixels through the camera's color model into the image. A task
   that goes away has its unfinished tiles handed to the others, and so does an engine that stops
   sending heartbeats; a tile that takes far longer than tiles have been taking goes to another
   task too. When the image is done the master tells the tasks to stop.

The tiles go out in reading order, so the image fills from the top. A progressive trace (the
editor's, or `raythrower --progressive`) instead queues five passes: tiles whose `STile` step is
16 trace one pixel in every 16×16 block, then steps 8, 4, 2 and 1 with the coarser grid skipped,
each pass's tiles about as many pixels as a whole tile. A task traces a sparse tile's pixels as
runs of their own (a pixel alone, or a row), and the master paints each pixel's block until a finer
one comes in, calling back after each pass with the picture so far.

Which primary rays are made for each pixel, and how their colors become the pixel, is up to the
camera's pixel sampler ([`core/include/PixelSampler.h`](core/include/PixelSampler.h)). The default
casts one ray through each pixel's center; `--aa corners` attaches the anti-aliasing sampler.
The color model ([`core/include/ColorModel.h`](core/include/ColorModel.h)) then turns each pixel's
linear color into bytes. Both are set in the scene's camera, or with `--aa` and `--color`. The
sampler runs in the tasks, one tile at a time; the color model runs on the master.

Over TCP every message is framed as a tag, a length, and a payload. The scene is sent as an SJSON
packet (IASLib's compact binary JSON) of the scene file's JSON; the large files it uses (models,
images, fonts) go beside it as raw data messages, named in the scene by a hash of their bytes and
sent once to each engine, so they are never base64- or SJSON-encoded. Requests, tiles and pixels are
small fixed-layout binary messages, the pixels as IEEE-754 doubles, so they cross exactly and
networked engines of the same build make the same image as threads (Windows and Linux together can
differ in a few pixels, from their math libraries' rounding); `RayWire::ToReadable` turns a tile or its pixels
into JSON for reading. See [`core/include/WireProtocol.h`](core/include/WireProtocol.h). An engine
opens the connection with a hello carrying the protocol version (15).

## Platforms

| Part | Linux | macOS | Windows |
|------|:-----:|:-----:|:-------:|
| `raythrower`, `rayengine`, core | ✅ GCC, Clang | ✅ Apple Clang | ✅ MSVC |
| `ray-editor` scene editor (wxWidgets) | ✅ GTK 3 | ✅ Cocoa | ✅ MSVC |

A pull request is built and smoke-tested on Linux by GitHub Actions; the other builds run there only
by hand (`full.yml`, and `release.yml` for a release, the one that builds macOS).

## Downloads

Ready-built programs for each release are on the
[Releases page](https://github.com/jnaujok/Ray/releases), as prereleases until 1.0.0, from
2026-alpha-0.21.1 on: an archive for each system, and for Linux also a `.deb`, an `.rpm` and a
Flatpak bundle (from 2026-alpha-0.21.2); from 1.0.0-rc3 also a Windows installer, a macOS disk
image, and Linux and Windows builds with the NVIDIA GPU backend. Each archive holds the programs,
the sample scenes (`scenes/`, with their models, fonts and textures, so they render as they are),
the [user guides](docs/guide/README.md) (`guide/`, from 1.0.0-rc3), `README.md`, `CHANGELOG.md`,
`LICENSE` and `NOTICE`; the packages put the scenes in `/usr/share/ray/scenes`. From 1.0.0 the
Windows programs, installers (and the uninstaller they write) and the Unreal plugin's `RayCore.dll`
are signed, with HarvestWave, LLC as the publisher (`tools/sign_windows_release.sh`):

| File | What it is |
|------|------------|
| `ray-<tag>-linux-x86_64.tar.gz` | `raythrower`, `rayengine`, `ray-editor` (a launcher for `bin/ray-editor-bin`) |
| `ray-<tag>-amd64.deb` | Ubuntu 22.04 and later, Debian 12 and later: `sudo apt install ./ray-<tag>-amd64.deb` |
| `ray-<tag>.x86_64.rpm` | RHEL, Rocky and Alma 9 and later, Fedora: `sudo dnf install ./ray-<tag>.x86_64.rpm` |
| `ray-<tag>.flatpak` | Any Linux with Flatpak: `flatpak install ray-<tag>.flatpak` (the GNOME runtime comes from Flathub) |
| `ray-<tag>-linux-x86_64-cuda.tar.gz` | The same, with the NVIDIA GPU backend (`--device cuda`, `hybrid`, `auto`) |
| `ray-<tag>-macos-arm64.tar.gz` | `raythrower`, `rayengine`, `ray-editor.app` (Apple silicon) |
| `ray-<tag>-macos-arm64.dmg` | The same as a disk image, with an Applications link to drag `ray-editor.app` to |
| `ray-<tag>-windows-x86_64.zip` | `raythrower.exe`, `rayengine.exe`, `ray-editor.exe` |
| `ray-<tag>-windows-x86_64-setup.exe` | An installer for the same: Program Files, Start menu shortcuts, an uninstaller |
| `ray-<tag>-windows-x86_64-cuda.zip`, `-cuda-setup.exe` | The Windows archive and installer with the NVIDIA GPU backend |
| `ray-<tag>-unreal-plugin.zip` | The [Unreal Engine 5 plugin](docs/guide/unreal.md) with RayCore built for Windows, Linux and macOS (from 1.0.0-rc4) |
| `ray-<tag>-unreal-fab-ue5.8.zip` | The same plugin as a submission to Epic's [Fab](https://www.fab.com) store ([how it is checked](integrations/unreal/README.md#fab)) |

`SHA256SUMS.txt` (and a `.sha256` beside each file) has their checksums: `sha256sum -c
SHA256SUMS.txt`. Try one with `raythrower scenes/scan_test.ray --png scan_test.png`.

- **Linux archive:** built on Ubuntu (x86-64). `raythrower` and `rayengine` need only the C and C++
  runtime. `ray-editor` needs GTK 3 and OpenGL; it's a small script that checks for them (and for a
  display) before it starts the editor, and if any are missing it names them and prints the command
  to install them: `sudo apt install libgtk-3-0 libgl1 libglu1-mesa` (Debian, Ubuntu, Mint),
  `sudo dnf install gtk3 mesa-libGL mesa-libGLU` (Fedora, RHEL 8 and later) or
  `sudo yum install gtk3 mesa-libGL mesa-libGLU` (RHEL and CentOS 7). Most desktops have them.
- **`.deb` and `.rpm`:** made with CPack (`cmake/RayPackaging.cmake`), and installed and tried in
  clean containers (Ubuntu 22.04, Debian 12, Rocky Linux 9, Fedora) before each release. They
  name GTK 3 and OpenGL as dependencies, so the package manager installs them. The editor appears
  in the desktop's menu as *Ray Editor*.
- **Flatpak:** `io.github.jnaujok.Ray`, on the GNOME 50 runtime, with access to the home folder
  (for scenes and renders), the network (for `rayengine`) and the GPU. `flatpak run
  io.github.jnaujok.Ray` starts the editor; `flatpak run --command=raythrower io.github.jnaujok.Ray
  scene.ray --png out.png` renders. It isn't on Flathub.
- **macOS:** built for Apple silicon (arm64), and not signed or notarized, so Gatekeeper stops the
  programs at first: clear the quarantine flag on the unpacked folder with
  `xattr -dr com.apple.quarantine ray-<tag>-macos-arm64` (or `xattr -d com.apple.quarantine` on
  each program), or right-click a program and choose Open.
- **Windows:** x86-64. `raythrower` and `rayengine` are built with the static Visual C++ runtime
  and need nothing installed; `ray-editor.exe` needs the
  [Microsoft Visual C++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)
  (x64), which most Windows machines already have. The programs are signed from 1.0.0; if
  SmartScreen still warns, choose "More info", then "Run anyway". (The 1997 MFC editor, `Ray.exe`, was in the
  2026-alpha-0.21.1 archive, its last.) The installer (`packaging/windows/ray.nsi`, made with
  NSIS) puts them in Program Files with Start menu shortcuts for the editor, a command prompt with
  Ray on its PATH, the sample scenes and the guides; it changes no system PATH, and its uninstaller
  leaves files of your own in the folder.
- **NVIDIA GPU builds** (`-cuda`, Linux and Windows, from 1.0.0-rc3): the CUDA runtime is linked
  in (`-DRAY_CUDA_STATIC_RUNTIME=ON`), so they need only NVIDIA's driver (R570 or later, for
  OptiX 9). Without a driver or a GPU they render on the processor, byte for byte as the plain
  builds do. The first GPU render of a kind of scene compiles the GPU's program for what that
  scene has (about 20 seconds for most, a few minutes for one that uses nearly everything); the
  driver keeps it for later renders.

Everything is made by `.github/workflows/release.yml`, run by hand for a tag from the Actions page
(Release, Run workflow) or with `gh workflow run release.yml -f tag=<tag>`. The exceptions are
1.8.7 and 3.3, which were built by the same steps on Jeffrey's own computers: Linux in containers of the same
systems, Windows with Visual C++, and macOS cross-compiled on Linux. The release notes are
`docs/releases/<tag>.md` if there is one ([3.3](docs/releases/3.3.md), [1.8.7](docs/releases/1.8.7.md)), else that tag's section of the
changelog (`tools/changelog_section.py`). To build the packages yourself, see
[Packages](#packages) below.

## Building

You need CMake 3.18 or later and a C++17 compiler. CMake downloads
[IASLib](https://github.com/jnaujok/IASLib) itself (pinned to the commit that added SJSON, until
IASLib tags a release with it), and nothing else is required. SJSON's optional LZ4 and zstd
support is left off, so every build is the same.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

This builds `raythrower`, `rayengine` and the `RayCore` library. To build the cross-platform scene editor too, turn on
`RAY_BUILD_EDITOR`. CMake uses an installed wxWidgets if it finds one, and otherwise downloads
wxWidgets 3.2.9 and builds it (a few minutes, the first time). On Linux install the GTK 3 and
OpenGL development packages first (`sudo apt-get install libgtk-3-dev libgl1-mesa-dev`):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_EDITOR=ON
cmake --build build --target ray-editor --parallel
```

| Option | Default | What it does |
|--------|:-------:|--------------|
| `RAY_BUILD_EDITOR` | `OFF` | Build `ray-editor`, the cross-platform scene editor (wxWidgets) |
| `RAY_USE_SYSTEM_WXWIDGETS` | `ON` | Use an installed wxWidgets if CMake finds one, instead of downloading it |
| `RAY_BUILD_TESTS` | `ON` | Build the regression tests |
| `RAY_BUILD_LIBRARY` | `ON` | Build `RayCore`, the core as a shared library with a C interface (see [Ray as a library](#ray-as-a-library)) |
| `CMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake` | | Cross-compile for Windows with MinGW-w64 (`tools/cross_windows.sh`); `tools/cross_macos.sh` cross-compiles for macOS in an osxcross container |
| `RAY_CUDA` | `OFF` | Build the NVIDIA GPU backend (`--device cuda`, 2026-alpha-0.38.2): CUDA 12 and OptiX 9.0 (needs an R570 or later driver). CMake fetches NVIDIA's OptiX headers (`optix-dev`, pinned to `v9.0.0`; `RAY_OPTIX_INCLUDE` points at a local SDK instead), and nvcc compiles the path tracer to PTX that is embedded in the programs. `RAY_CUDA_HOST_COMPILER` gives nvcc its host compiler (`g++-12` where the default GCC is newer than the CUDA release takes) |
| `RAY_OIDN` | `OFF` | Build with Intel Open Image Denoise 2.5.1 (CMake downloads its release, pinned by SHA-256), for the camera's `denoise` `method` `"oidn"` |
| `FETCHCONTENT_SOURCE_DIR_IASLIB` | | Use a local IASLib checkout instead of downloading it |
| `RAY_PACKAGE_VERSION`, `RAY_PACKAGE_STAGE` | `0.0.0`, empty | The version the `.deb` and `.rpm` carry (`0.21.2` and `alpha` for 2026-alpha-0.21.2; `1.0.0` and `rc1` for 1.0.0-rc1) |

### Ray as a library

`RayCore` is built from the same objects as the programs, so every object, material and texture
registers itself, and it exports only the C functions in
[`core/include/RayCoreApi.h`](core/include/RayCoreApi.h) (IASLib goes inside it), so a program
links it with nothing else of Ray's and any compiler:

```c
#include "RayCoreApi.h"

RayRenderer *renderer = ray_renderer_create( 0 );         /* a thread a processor */
ray_renderer_load_scene_file( renderer, "scenes/scan_test.ray" );
ray_renderer_set_frame( renderer, 12 );                    /* the scene's animation */
ray_renderer_set_seed( renderer, 12, 0 );                  /* frame 12, sample 0's noise */

RayFrameSettings settings;
ray_frame_settings_init( &settings );
settings.width = 1920;
settings.height = 1080;
settings.aovs = 1;                                         /* albedo, normal and depth too */
settings.samples = 16;                                     /* 4x4 stratified; 0 keeps the scene's sampler */

const RayFrame *frame = ray_renderer_render_frame( renderer, &settings );   /* blocks */
if ( frame )
    use( frame->beauty, frame->albedo, frame->normal, frame->depth );       /* RGBA, RGB, XYZ, depth */
else
    puts( ray_renderer_last_error( renderer ) );
ray_renderer_destroy( renderer );
```

`samples`, `max_bounces`, `denoise` and `denoiser` (`RAY_DENOISER_RAY`, `RAY_DENOISER_OIDN` or
`RAY_DENOISER_OPTIX`; `ray_has_oidn` and `ray_has_optix_denoiser` say whether the build has them) override the scene's own sampler, trace depth and
denoiser (and stay on it for the frames after). `device` (2026-alpha-0.38.5.4: `RAY_DEVICE_CPU`,
`RAY_DEVICE_GPU`, `RAY_DEVICE_AUTO` or `RAY_DEVICE_HYBRID`; `ray_has_gpu` says whether the build
has the GPU backend and an NVIDIA GPU is there) traces the frame on the GPU, or the GPU beside the
threads. `RAY_DEVICE_FARM` (1.7.2) sends it to the [render farm](docs/guide/rendering.md), the one
`farm`, `farm_engines`, `farm_key` and `farm_priority` describe (all optional), which keeps the scene
from frame to frame. The frame's `device` says what traced it and `device_why`, when that isn't what was
asked for, why. A frame's buffers stay until the next frame. The threads start once and serve every frame, and a
frame stepped to with `ray_renderer_set_frame` sends them only the step. Seed 0, 0 is the scene's
own noise; any other frame and sample give noise of their own (the scene's `noiseFrame` and
`noiseSample` settings), the same every time. `raycore_test` checks all of it through the C
interface alone, and that a frame's bytes are `raythrower`'s. Inside Ray, `CFrameRenderer`
([`core/include/FrameRenderer.h`](core/include/FrameRenderer.h)) does the same in C++.

### Packages

On Linux, `cmake --install` puts the programs in `bin/`, the sample scenes in `share/ray/scenes`,
the docs in `share/doc/ray`, and (with the editor) a desktop entry, an icon and AppStream metadata
under `share/`. CPack makes a `.deb` or an `.rpm` from that:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_EDITOR=ON -DCMAKE_INSTALL_PREFIX=/usr \
      -DRAY_PACKAGE_VERSION=0.21.2 -DRAY_PACKAGE_STAGE=alpha
cmake --build build --parallel
cd build && cpack -G DEB      # or: cpack -G RPM (needs rpmbuild)
```

The Flatpak is built from [`packaging/flatpak/io.github.jnaujok.Ray.yml`](packaging/flatpak/io.github.jnaujok.Ray.yml)
with `flatpak-builder` (the commands are at the top of that file).

## Usage

The [user guides](docs/guide/README.md) explain all of this step by step. In short:

**Trace with threads on this machine:**

```sh
raythrower scenes/scan_test.ray -o scan_test.raw --png scan_test.png
```

**Keep the highlights** in a high dynamic range file, as well as a PNG:

```sh
raythrower scenes/scan_test.ray --color hdr:exposure=1.5 --png scan_test.png --hdr scan_test.hdr
```

**Smooth the edges** with five rays per pixel:

```sh
raythrower scenes/scan_test.ray --aa corners --ppm scan_test.ppm
```

**Tone map** instead of clipping highlights:

```sh
raythrower scenes/scan_test.ray --color reinhard --ppm scan_test.ppm
```

**Shoot through a real lens** (the camera's `lens` in the scene; see
[`scenes/lens_test.ray`](scenes/lens_test.ray)):

```sh
raythrower scenes/lens_test.ray --aa stratified:grid=8 --ppm lens.ppm
```

**Shoot with an Apollo Hasselblad** (a camera `body`; see
[`scenes/tranquility_test.ray`](scenes/tranquility_test.ray)):

```sh
raythrower scenes/tranquility_test.ray --size 1024x1024 --png tranquility.png
```

**Render the Utah teapot** (6,320 triangles):

```sh
raythrower scenes/teapot.ray --aa corners --ppm teapot.ppm
```

**Render the torture test**, every kind of object (the teapot too, in marble, traced from its 32 Bézier patches, and a layer-lined
3DBenchy, a colored-STL puzzle cube, an OBJ ring, a gold torus that reflects as gold does (the `metal` material), "RAY" in beveled letters set in
Lato Bold on top of the mirror frame, a glass goblet and a black queen turned on a lathe, a twisted, tapered star, a steel spring
and a purple cluster of metaballs), mirrors, glass
(the cube with green swirls inside, the ball frosted, the mirror frosted in patches, a flint prism fanning colors into a spectrum), a die with drilled
pips (constructive solid geometry), textures and presets (a pine mirror frame, a malachite cone), a brushed
gold tube, soft shadows from a sphere light, a rectangle light, a spot light with a Fresnel beam
that projects dappled caustics onto the teapot, and a low sun under drifting cloud shadows (its intensity a noise texture), and an
HDR sky in the mirrors and glass that lights the scene too, light bounced between surfaces, a
light haze that thins with height, a small furry monster sitting on the mirror frame (`fur`, 1.8.6), a cyan neon wave over the frame and a glowing
lantern on the checkered pillar, smoke rising from it, that light the scene (the wave washes the frame behind it), filtered textures, so the floor's checks fade evenly toward the horizon, and bloom, through the double Gauss lens stopped down to f/8 so it is sharp from front to back, each ray traced at four wavelengths (spectral
dispersion) and clamped at 1.5. With the scene's own 5×5 stratified sampler (25 rays a pixel), its
full 1024×768 takes about eight and a half minutes on an idle 16-core machine with a Release build:

```sh
raythrower scenes/torture_test.ray --png torture.png --hdr torture.hdr
```

The image below is rendered with the adaptive sampler instead (at least 16 rays a pixel, up to 100
where Student's t says they don't yet agree, watching red, green and blue apart), which is much
cleaner: 69 rays a pixel on average, about 25 minutes on an idle 16-core machine (24,137
CPU-seconds in 2026-alpha-0.21, which spends more rays on bounce light around large objects;
2026-alpha-0.22's glows and scattering haze took it to about 1.4 times that; 2026-alpha-0.22.1
turns the scattering off; 2026-alpha-0.23's cheaper lights bring it to 16,420 CPU-seconds, and 2026-alpha-0.24's cheaper
bounce light and lathes to 15,301, and 2026-alpha-0.25 to 15,023 with filtered textures). The image is 1.8.6's with its glass box lifted 0.01 off the floor: a furry monster on a pine mirror frame washed by
the cyan neon wave, a haze that fades the distance without halos, and filtered textures:

```sh
raythrower scenes/torture_test.ray --aa adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb --png torture.png
```

raythrower prints how many rays a render cast, by kind, at the end (`--stats` prints it even with
`--quiet`, and `--stats-json <file>` writes it as JSON). The torture test at 240×180 with the
adaptive command above: at 2026-alpha-0.22.1 (1,667 CPU-seconds, 128 s on 16 threads), with
2026-alpha-0.23's shadow-ray skipping alone (1,195 s, 88 s), and as 0.23 renders it, with two
lights picked a point (955 s, 75 s; the shared machine's load varied between the runs):

| Kind | 0.22.1 | Skipping (every light) | 0.23 (two picks) | Change | Per pixel |
|------|-------:|-----:|-----:|-----:|-----:|
| camera | 12,563,332 | 12,563,332 | 12,681,664 |  | 294 |
| shadow (point light) | 28,916,986 | 16,734,613 | 8,042,311 | −72% | 186 |
| shadow (spot light) | 28,916,986 | 4,571,384 | 1,385,016 | −95% | 32 |
| shadow (sphere and rectangle lights) | 57,833,972 | 31,881,127 | 17,909,273 | −69% | 415 |
| shadow (sun) | 28,916,986 | 13,088,470 | 3,467,645 | −88% | 80 |
| shadow (sky) | 28,916,986 | 19,056,350 | 19,309,713 | −33% | 447 |
| shadow (glowing objects) | 31,290,685 | 31,290,685 | 2,611,115 | −92% | 60 |
| indirect (bounce) | 34,832,315 | 34,832,315 | 35,558,189 | +2% | 823 |
| reflection | 12,950,998 | 12,950,998 | 13,036,566 |  | 302 |
| refraction | 4,243,597 | 4,243,597 | 4,285,521 |  | 99 |
| total | 269,382,843 | 181,212,871 | 118,287,013 | −56% | 2,738 |

A point no longer casts a shadow ray at a light that can add nothing to it: one outside a spot's
cone, behind the side of the surface the viewer sees, or on a mirror or glass, which no light
shades directly. That leaves every image the same. The torture test also uses weighted light
sampling (`settings.lightSampling`), which picks two of its seven lights at each point by how much
each is likely to add (see [`docs/performance.md`](docs/performance.md)). Bounce light is now the
largest share. 2026-alpha-0.24 sizes up the objects that bounce light gathers from by their bounding
boxes instead of the spheres round them, which cuts its bounce rays by 31% (24,541,142 at 240×180)
and all its rays by 10% (106,661,710), and finds a lathe's hits with a Newton search that stops
early, which changes no image; together 11% less CPU.

<img src="docs/images/torture_test.png" alt="The torture test at 1024x768: a marble teapot among mirrors, glass, a flint prism, a drilled die, an orange 3DBenchy, a puzzle cube, a textured ring, a gold torus, a pebbled lump of regolith, textured shapes and a wood-framed mirror wall with RAY in red letters on top and a cyan neon wave above them, a glowing lantern on a checkered pillar, a wooden figure waving from the frame and a wooden puppet's head on the floor, a brick pillar, a barked stump with a mop of hair and a boulder of layered rock, under an HDR sky in a light haze, through a real lens" width="720">

**Bring in a model**: name an STL or OBJ file in a mesh, and place it (here a printable model,
which stands on z, turned to stand on y, 2 units across, on the floor):

```json
{ "type": "mesh", "file": "models/3DBenchy.stl", "fitSize": 2, "rotation": [-90, 0, 0], "align": "bottom",
  "materials": [ { "type": "diffuse", "color": [1, 1, 1], "texture": { "type": "layers" } } ] }
```

Or turn an OBJ model into an inline mesh (`--weld` joins repeated vertices so the surface is smooth
across seams):

```sh
tools/obj_to_ray.py model.obj --smooth --weld > model_mesh.json
```

**Trace with engines on this machine**, started for you:

```sh
raythrower scenes/scan_test.ray --listen --spawn -N8
```

**Trace across machines.** Start the master, then an engine on each machine:

```sh
raythrower scenes/scan_test.ray --listen 7997 -N48     # on the master
rayengine master.example.com 7997 -N16                  # on each of three 16-core machines
```

**Or leave an engine running on each machine**, and list the machines in a file (1.6.0):

```sh
rayengine --serve                                       # on each machine, once
raythrower scenes/scan_test.ray --engines farm.txt      # one host, or host:port, a line
```

**Or let it find them** on the local network (1.6.1):

```sh
raythrower --farm-list                                  # which engines there are
raythrower scenes/scan_test.ray --farm                  # trace with all of them
```

A standing engine traces for up to four masters at once (1.7.1), sharing its threads among them by
the `--priority` (1 to 10) each gives, and each render has a process of its own that takes its
memory and its files with it when it ends. It takes work from other machines only if they hold
its farm key (1.7.0), a small file `rayengine --make-key` makes, which goes on every machine of the
farm; without one it serves its own machine alone.
[`rayengine/README.md`](rayengine/README.md#the-farm-key) says where the file goes, and has the
engine's options and how to have it start with the machine (1.6.2): Ray installs a systemd unit on
Linux and a service on Windows, both switched off until you enable them, and the macOS archive has a
launchd agent.

**Or run a farm in containers** (1.8.8), on Kubernetes or AWS, that adds engines while there is work
and removes them after: [`packaging/container/`](packaging/container/README.md) has the Dockerfile, the
setup files and how to use them.

An engine traces on one thread for each CPU unless `-N` says otherwise, its threads sharing one
copy of the scene, and the master counts each thread as a task (`-N` on the master counts tasks).
Engines and `raythrower` trace at a lowered priority (nice 10 unless `--nice` says otherwise), so a
long render takes only the CPU time the machine's other work leaves.

| `raythrower` option | Meaning |
|--------|---------|
| `-N<count>`, `--tasks <count>` | Number of tracing tasks (default: one per CPU) |
| `-o`, `--output <file>` | Image file (default: the one named in the scene) |
| `--ppm <file>` | Also write the image as a PPM file |
| `--png <file>` | Also write the image as a PNG file |
| `--hdr <file>` | Also write the linear, unclipped colors as a Radiance HDR (`.hdr`) file, for high dynamic range |
| `--exr <file>` | Also write the linear colors as an OpenEXR (`.exr`) file, with albedo, normal and depth layers |
| `--checkpoint <file>` | Keep finished tiles in this file and pick up from it if it is there (the same scene and size), so a long render survives a crash or a restart; deleted once the image is written |
| `--stop-after <tiles>` | Stop the trace after this many tiles, as if it crashed (to test `--checkpoint`) |
| `--frame <n>`, `--frames <a>-<b>` | Render one frame, or a run of frames each into its own files (`#` in a name is replaced by the frame number), of the scene's animation |
| `--skip-done` | With frames, leave out those already written |
| `--status <seconds>` | Print the trace's progress and each engine's speed every so many seconds |
| `--listen [port]` | Use engines over TCP on this port (default 7997; 0 picks a free one) |
| `--engines <file>` | Trace with the standing engines (`rayengine --serve`) at the hosts in this file, one `host` or `host:port` a line, or `dns:name` for every engine a name leads to; starts with those that answer, and the rest join later |
| `--farm [name]` | Trace with every standing engine of this farm (default `default`) found on the local network, and those `RAY_ENGINES` names; one started later joins |
| `--farm-key <file>` | With `--farm` or `--engines`, the farm's key (default: this user's or machine's, [`rayengine/README.md`](rayengine/README.md#the-farm-key)) |
| `--farm-list [name]` | List the standing engines on the local network, of one farm or all, and end |
| `--spawn` | Start the engines on this machine: enough for `-N` tasks, `--engine-threads` each |
| `--engine-threads <count>` | With `--spawn`, how many threads (tasks) each engine runs, sharing one copy of the scene (default 1) |
| `--engine <path>` | The `rayengine` to start (default: the one next to `raythrower`) |
| `--nice <0-19>` | Trace at this priority, 0 (normal) to 19 (lowest), so the machine's other work, yours included, comes first (default 10; engines it spawns too) |
| `--timeout <seconds>` | How long to wait for engines to connect (default 60) |
| `--tile <pixels>` | Size of the square tiles tasks ask for (default 32) |
| `--heartbeat <seconds>` | With `--listen` or `--engines`, drop an engine silent this long (hung, or its machine off the network) and give its tiles to the others (default 30; heartbeats go both ways six times as often) |
| `--tile-limit <seconds>` | With `--listen` or `--engines`, give a tile not back in this long, or in 10 times what the slowest tile so far took for its size if that is longer, to another engine (default 60; 0 for no limit) |
| `--aa <sampler>` | Pixel sampler, instead of the scene's: `none`, `corners`, `box`, `random`, `stratified`, or `adaptive`; settings after a colon, as in `random:samples=9` or `adaptive:min=16,threshold=0.005` |
| `--color <model>` | Color model, instead of the scene's: `clip`, `gamma`, `srgb`, `reinhard`, or `hdr`; settings as for `--aa`, as in `reinhard:exposure=1.5` |
| `--size <w>x<h>` | Image size, instead of the scene's |
| `--save <file>` | Save the scene (with any `--aa`/`--color`/`--size`) as a scene archive, textures inside, and exit |
| `--save-json <file>` | Save it as plain JSON, with the files it uses beside it, and exit |
| `--bake` | With `--save` or `--save-json`, write each cloth's worked-out shape into the scene, so it loads without being worked out again |
| `--save-object <object> <file>` | Save one object (by its `name`, or its number from 1) as a scene archive of its own, for an `include`, and exit |
| `--save-object-json <object> <file>` | The same, as plain JSON with its files beside it |

Images are written in the original raw format: a 2-byte width, a 2-byte height (both big-endian),
then RGB bytes. `--png` and `--ppm` give copies any image viewer can open. `--hdr` keeps what the
8-bit formats lose: colors brighter than white, at floating-point precision (Radiance RGBE: a byte
each for red, green and blue and a shared exponent). It holds the color model's linear colors:
the traced colors as they are, or scaled by the `hdr` or `reinhard` model's `exposure`.

**Cross-platform scene editor:** run `ray-editor` (or `ray-editor scenes/torture_test.ray`). The
tree on the left lists the settings, camera, environment, objects (with their materials) and
lights; the panel on the right edits the selected one as a property grid or as JSON; the view in
the middle shows the scene shaded with OpenGL. Drag to orbit, right-drag to pan, use the wheel to
zoom and click an object to select it; drag the selected object to move it over the floor, or up and
down with Ctrl. *View > Wireframe Overlay* draws the triangles' edges,
*View > Look Through Scene Camera* shows what the camera sees, and *Render > Render View* (F5)
ray-traces the view over it, a quick pass first, on the CPU, the GPU, both (*Render > On the GPU*) or the render farm (*Render > On the Render Farm*), compiling the
GPU's program in the background as you add new kinds of things. *Render > Film and Lab* sets the camera's film
stock, print layers and lab processes. *Edit* adds objects (csgs, meshes and text among them), lights and a sky, and
*File > Import Model* brings in an STL or OBJ file. See [`editor/README.md`](editor/README.md).

<img src="docs/images/editor.png" alt="ray-editor on Linux: the scene tree on the left, the textured teapot ray-traced in the view after Render, and the settings in the property grid on the right" width="720">

## Testing

```sh
cmake --preset release && cmake --build --preset release
ctest --preset fast        # every test but the slow ones: about 35 to 55 s on 16 cores
ctest --preset smoke       # what GitHub checks on a pull request, a few seconds
ctest --preset ci          # what GitHub's full run (by hand) tests: all but the extended renders
ctest --preset extended    # only the extended renders, 16 at a time
ctest --preset full        # every test: about 4 minutes on 16 cores (more on a busy machine)
```

The presets (`CMakePresets.json`) build optimized, as CI does, and run 8 tests at a time; `ctest
--test-dir build -j 8 [-LE slow]` does the same without them. The torture test, the Benchy close-up
and the prism are labelled `slow`. `cmake --preset asan` and `ctest --preset asan-fast` run the fast
tests under AddressSanitizer and UndefinedBehaviorSanitizer (about 4 minutes). A Debug build runs
the suite about three times slower; use it for the debugger.

GitHub Actions runs little by itself, to keep its cost down: a pull request that changes more than
documentation gets one Linux build and the tests labelled `smoke` (every scene's round trip, the
format and wire checks, the lints, image output, the editor's logic and the animation render;
`RAY_CI_SMOKE` in `tests/CMakeLists.txt`). Run the full suite locally before every merge (`ctest
--preset full`, and `asan-fast` when `core/` changes).

*Full build and test* (`.github/workflows/full.yml`) is the wider run on GitHub: Linux with GCC and
Clang, Windows, the sanitizers, the CUDA build and the scene editor on Linux and Windows. It runs
only by hand, from the Actions page or with `gh workflow run full.yml --ref <branch>`, and uses
about 50 minutes of build time. It
renders only six scenes, which between them use most of Ray (`RAY_CI_RENDERS` in
`tests/CMakeLists.txt`): the torture test at 160×120 (every kind of
object, material, texture and light through a real lens, and its ray cost), the Tranquility Base
showcase, the animation test (engines stepped frame by frame), multithreaded engines against
threads on the glow scene, a networked checkpoint and resume with EXR passes, and the ray counts
of the environment scene on threads and engines. Every other render test is labelled `extended`
and runs locally before every merge (the `extended` and `full` presets), as does the landscape
tools' test. Every test that renders nothing (the format and wire checks, the scene round trips,
the editor's logic, image output, the lint) is in it too: `ctest -LE extended` on every
system, and `ctest -LE "extended|torture"` under the sanitizers, where the torture test is too
slow.

`tools/bench.py` times six fixed renders and checks their images' MD5s, for performance work; what
it found is in [`docs/performance.md`](docs/performance.md) (2026-alpha-0.21).
`tools/bounce_sweep.py` measures indirect light's noise and render time against its number of rays
(see the 2026-alpha-0.14.1 changelog; the scenes in `scenes/studies/` compare the two methods), and
`tools/adaptive_sweep.py` the adaptive sampler's noise against its cost (2026-alpha-0.20.1); they
are measurements, not tests. `tools/gpu_bench.py` times the GPU backend over 14 scenes, by the GPU's own clock, one build
against another (1.1.0). `tools/ray_cost.py` compares the small torture render's ray counts,
by kind, with the last release's (`tests/reference/torture_ray_counts.json`) and fails when they
grow by more than 1%; the `ray_cost_torture` test runs it after `render_torture` (2026-alpha-0.25),
and is in GitHub's full run too.

The tests render every sample scene and compare it with a reference render (four of them again with
corner anti-aliasing, one with each other sampler and color model, the teapot, two real lenses,
textures, solid textures and absorbing glass, rough glass and mirrors with area lights, bump and normal maps with PNG textures, spot and
directional lights, an HDR environment map, cylinders, cones, and boxes, constructive solid geometry, a dispersive prism, models from colored STL and OBJ files,
3DBenchy with printed layer lines, light bounced between surfaces, haze and ground mist, every material preset, beam profiles, a projected slide and attenuation, underwater caustics, texture maps on every material setting and on a light, textures inside glass, every new shape, text set in a TrueType font and carved with a csg, lathes, extrusions and sweeps, implicit surfaces, metaballs and fractals, the Apollo cameras (a Hasselblad and its lens, Kodak film with grain and halation, the Réseau crosses blooming over, and Tranquility Base on regolith), a chessboard in depth of field from glTF pieces, the AS11-40-5903 recreation with a gold metal visor, the AS11-40-5927 recreation from the included Eagle prefab, models read from Blender .blend files, textures from JPEG and WebP files beside their PNG original, a neon street at night lit by its glowing signs and lamp in scattering mist, checkers and images filtered over each ray's footprint, balls and a bar moving and turning over the shutter, a rock field drawn by instances of one mesh, hexagonal bokeh through a six-bladed iris and the Petzval's swirl, the ghost flare of an uncoated lens, a view camera's tilt and rise and a mirror-image daguerreotype on its blue-sensitive silver plate, a red filter on black-and-white film, lamps of six spectra and neon tubes through a star filter, a blue gelatin behind a color-uncorrected lens traced wavelength by wavelength, a still life on orthochromatic film printed in sepia, a 1950s studio through a 405-line image orthicon, a night street through a blooming CCD, a mountain lake through a polarizer, a tablecloth, silk and a flag worked out as cloth, and a torture test of all of them through a real lens, whose ray counts are checked against the last release's).
They also check the scene editor's logic without a display (`editor_logic`): editing parts as
JSON with undo and redo, the new-object templates, tessellation, that the view aims rays exactly as
the tracer's camera does, picking, model import, saving, and the progressive render.
They check that a lens has the focal length, f-number, focus and color dispersion its
prescription should, that
networked engines produce exactly the same bytes as threads (even when an engine drops out mid-render
and another joins, or an engine hangs without disconnecting), that a standing engine serves one
render after another, is found on the network and leaves no file of any (`standing_engine`), that a progressive trace's finished
image is byte for byte a top-down one's (`render_progressive_*` with every sampler, the denoiser's
passes, a lens and the torture test, `network_progressive` on engines and `checkpoint_progressive`
resumed from its sparse tiles), and that tiles and pixels cross the wire
exactly (including texture images embedded in the scene), that scene files survive a load and save, that mistakes in JSON scenes are reported where
they are, triangle sidedness and that smooth mesh faces agree along shared edges, where rays hit
cylinders, cones, and boxes and the normals there, and that a mesh's bounding volume hierarchy finds
exactly the hits testing every face does (on the teapot and on 3DBenchy), and that the scene's tree finds exactly the hits and
shadows testing every object does. They check that gradient noise is smooth, bounded and set by its
seed, and that glass absorbs exactly as Beer–Lambert says for the distance through it. They check
that rough surfaces draw their microfacets from the GGX distribution, that rough glass is the same
every time for the same ray, that a sphere light's points lie on the disc it shows, that a
rectangle light shines only to its front, and that hiding half of one gives half its light. They
check that PNG images of every color type and bit depth, interlaced or not, decode exactly, that
damaged or truncated ones are refused, that JPEGs (baseline, progressive, every common
subsampling, grayscale, restart markers, Exif orientations) decode as libjpeg-turbo decodes them
and lossy WebPs (alpha, the simple filter, several partitions, one segment) as libwebp does, that
lossless WebPs (every transform, palettes of 2 to 100 colors, alpha) decode exactly, that what isn't
read (CMYK, arithmetic coding, 12-bit, lossless JPEG, animated WebP) is reported, and that cut-off
or damaged images fail cleanly, that the rays a render casts, by kind, are the same with 4
threads, 2 threads and 3 networked engines (`ray_counts_*`), and that height and normal maps tilt the normal the way
and by the amount they should. They check that a spot light's cone fades along a smoothstep, that
sunlight is the same everywhere and casts shadows the size of what casts them (soft with an angle),
that HDR images decode exactly, flat or run-length encoded, that an environment shows each pixel
along its own direction and wraps around, and that the sky's light is right for a uniform sky, a
half sky and the foot of a wall. They check where rays hit a union, an intersection, a difference
and a nested csg and the normals there (inside out on a subtracted shape), from outside, inside and
leaving the surface, that each surface takes its own shape's materials with `childMaterials`, that
dispersive glass bends each color by the index a lens's glass would have, that a ray in every color
splits into exactly what rays traced in each color alone see, that spectral weights add up to
white over the visible range, that a wavelength bends as its line's index says and is picked the
same way every time, that a camera without dispersive glass sees the same in spectral mode, that
every thread's copy of a scene shares a mesh's geometry and lets it go with the last one, and that
the sample clamp caps each channel. With Python 3 installed, they also decode the PNG and
HDR output (with Python's own zlib) and check it against the raw image. All of it
runs locally; GitHub runs only the parts described above.

### Expected output

These are the reference renders the tests compare against, from
[`tests/reference/renders.tar.gz`](tests/reference/renders.tar.gz), each labelled with its test.
They are shown at up to 320 pixels wide; `tools/render_previews.py` makes these previews from the
archive, so run it whenever the references are regenerated. The networked tests (`network_*`)
render their scenes small with engines and with threads and must get exactly the same bytes, so they
have no images of their own. `render_bounce_hemisphere` is `render_bounce`'s room gathered with the
`"hemisphere"` method at the same 54 rays a point, for contrast.

**Sample scenes**, with each scene's own sampler and color model (one ray a pixel, `clip`).
`huh` and `ser_test2` have nothing in view. `triangle2`'s corners are given tilted normals that fake
a curve; they are what light it, since its lights lie in the triangle's own plane.

<table>
<tr><td align="center"><img src="docs/images/tests/axis_test.png" alt="render_axis_test" width="260"><br><code>render_axis_test</code></td><td align="center"><img src="docs/images/tests/huh.png" alt="render_huh (blank by design)" width="260"><br><code>render_huh (blank by design)</code></td><td align="center"><img src="docs/images/tests/inside_sphere.png" alt="render_inside_sphere" width="260"><br><code>render_inside_sphere</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/mat_test.png" alt="render_mat_test" width="260"><br><code>render_mat_test</code></td><td align="center"><img src="docs/images/tests/reflect_me.png" alt="render_reflect_me" width="260"><br><code>render_reflect_me</code></td><td align="center"><img src="docs/images/tests/reflect_test2.png" alt="render_reflect_test2" width="260"><br><code>render_reflect_test2</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/reflect_test3.png" alt="render_reflect_test3" width="260"><br><code>render_reflect_test3</code></td><td align="center"><img src="docs/images/tests/reflection_test.png" alt="render_reflection_test" width="260"><br><code>render_reflection_test</code></td><td align="center"><img src="docs/images/tests/scan_test.png" alt="render_scan_test" width="260"><br><code>render_scan_test</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/ser_test.png" alt="render_ser_test" width="260"><br><code>render_ser_test</code></td><td align="center"><img src="docs/images/tests/ser_test2.png" alt="render_ser_test2 (blank by design)" width="260"><br><code>render_ser_test2 (blank by design)</code></td><td align="center"><img src="docs/images/tests/spec_test.png" alt="render_spec_test" width="260"><br><code>render_spec_test</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/test.png" alt="render_test" width="260"><br><code>render_test</code></td><td align="center"><img src="docs/images/tests/triangle.png" alt="render_triangle" width="260"><br><code>render_triangle</code></td><td align="center"><img src="docs/images/tests/triangle2.png" alt="render_triangle2" width="160"><br><code>render_triangle2</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/xxx.png" alt="render_xxx" width="260"><br><code>render_xxx</code></td><td align="center"><img src="docs/images/tests/teapot.png" alt="render_teapot (160x120)" width="160"><br><code>render_teapot (160x120)</code></td><td align="center"><img src="docs/images/tests/lens_test.png" alt="render_lens (160x120)" width="160"><br><code>render_lens (160x120)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/chromatic_test.png" alt="render_chromatic (160x120)" width="160"><br><code>render_chromatic (160x120)</code></td><td align="center"><img src="docs/images/tests/texture_test.png" alt="render_texture" width="260"><br><code>render_texture</code></td><td align="center"><img src="docs/images/tests/teapot_textured.png" alt="render_teapot_textured (120x90)" width="120"><br><code>render_teapot_textured (120x90)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/primitives_test.png" alt="render_primitives" width="260"><br><code>render_primitives</code></td><td align="center"><img src="docs/images/tests/torture_test.png" alt="render_torture (160x120)" width="160"><br><code>render_torture (160x120)</code></td><td align="center"><img src="docs/images/tests/solid_textures_test.png" alt="render_solid_textures" width="260"><br><code>render_solid_textures</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/soft_test.png" alt="render_soft (160x120)" width="160"><br><code>render_soft (160x120)</code></td><td align="center"><img src="docs/images/tests/bump_test.png" alt="render_bump" width="260"><br><code>render_bump</code></td><td align="center"><img src="docs/images/tests/lights_test.png" alt="render_lights (160x120)" width="160"><br><code>render_lights (160x120)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/environment_test.png" alt="render_environment (160x120)" width="160"><br><code>render_environment (160x120)</code></td><td align="center"><img src="docs/images/tests/csg_test.png" alt="render_csg" width="260"><br><code>render_csg</code></td><td align="center"><img src="docs/images/tests/prism_test.png" alt="render_prism" width="260"><br><code>render_prism</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/models_test.png" alt="render_models" width="260"><br><code>render_models</code></td><td align="center"><img src="docs/images/tests/benchy_test.png" alt="render_benchy" width="260"><br><code>render_benchy</code></td><td align="center"><img src="docs/images/tests/bounce_test.png" alt="render_bounce (160x120)" width="160"><br><code>render_bounce (160x120)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/haze_test.png" alt="render_haze (160x120)" width="160"><br><code>render_haze (160x120)</code></td><td align="center"><img src="docs/images/tests/materials_test.png" alt="render_materials" width="260"><br><code>render_materials</code></td><td align="center"><img src="docs/images/tests/projector_test.png" alt="render_projector" width="260"><br><code>render_projector</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/underwater_test.png" alt="render_underwater" width="260"><br><code>render_underwater</code></td><td align="center"><img src="docs/images/tests/bounce_hemisphere_test.png" alt="render_bounce_hemisphere (160x120)" width="160"><br><code>render_bounce_hemisphere (160x120)</code></td><td align="center"><img src="docs/images/tests/maps_test.png" alt="render_maps" width="260"><br><code>render_maps</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/volume_test.png" alt="render_volume" width="260"><br><code>render_volume</code></td><td align="center"><img src="docs/images/tests/shapes_test.png" alt="render_shapes" width="260"><br><code>render_shapes</code></td><td align="center"><img src="docs/images/tests/text_test.png" alt="render_text" width="260"><br><code>render_text</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/patches_test.png" alt="render_patches" width="260"><br><code>render_patches</code></td><td align="center"><img src="docs/images/tests/nurbs_test.png" alt="render_nurbs" width="260"><br><code>render_nurbs</code></td><td align="center"><img src="docs/images/tests/lathe_test.png" alt="render_lathe" width="260"><br><code>render_lathe</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/curves_test.png" alt="render_curves" width="260"><br><code>render_curves</code></td><td align="center"><img src="docs/images/tests/hair_test.png" alt="render_hair" width="260"><br><code>render_hair</code></td><td align="center"><img src="docs/images/tests/fur_test.png" alt="render_fur" width="260"><br><code>render_fur</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/fur_motion_test.png" alt="render_fur_motion" width="240"><br><code>render_fur_motion (frame 12)</code></td><td align="center"><img src="docs/images/tests/monster_test.png" alt="render_monster" width="240"><br><code>render_monster</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/fur_touch_test.png" alt="render_fur_touch" width="240"><br><code>render_fur_touch (frame 18)</code></td><td align="center"><img src="docs/images/tests/fur_detail_test.png" alt="render_fur_detail" width="240"><br><code>render_fur_detail</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/subdivision_test.png" alt="render_subdivision" width="260"><br><code>render_subdivision</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/displacement_test.png" alt="render_displacement" width="260"><br><code>render_displacement</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/detail_test.png" alt="render_detail" width="260"><br><code>render_detail</code></td><td align="center"><img src="docs/images/tests/relief_test.png" alt="render_relief" width="260"><br><code>render_relief</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/extrusion_test.png" alt="render_extrusion" width="260"><br><code>render_extrusion</code></td><td align="center"><img src="docs/images/tests/implicit_test.png" alt="render_implicit" width="260"><br><code>render_implicit</code></td><td align="center"><img src="docs/images/tests/blob_test.png" alt="render_blob" width="260"><br><code>render_blob</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/fractal_test.png" alt="render_fractal" width="260"><br><code>render_fractal</code></td><td align="center"><img src="docs/images/tests/apollo_lenses_test.png" alt="render_apollo_lenses" width="160"><br><code>render_apollo_lenses</code></td><td align="center"><img src="docs/images/tests/film_test.png" alt="render_film" width="240"><br><code>render_film</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/reseau_test.png" alt="render_reseau" width="260"><br><code>render_reseau</code></td><td align="center"><img src="docs/images/tests/tranquility_test.png" alt="render_tranquility" width="192"><br><code>render_tranquility</code></td><td align="center"><img src="docs/images/tests/chess_dof_test.png" alt="render_chess_dof" width="260"><br><code>render_chess_dof</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/as11_40_5903_test.png" alt="render_as11_40_5903" width="192"><br><code>render_as11_40_5903</code></td><td align="center"><img src="docs/images/tests/blend_test.png" alt="render_blend" width="260"><br><code>render_blend</code></td><td align="center"><img src="docs/images/tests/images_test.png" alt="render_images" width="260"><br><code>render_images</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/lens_cutaway_test.png" alt="render_lens_cutaway" width="260"><br><code>render_lens_cutaway</code></td><td align="center"><img src="docs/images/tests/as11_40_5927_test.png" alt="render_as11_40_5927" width="192"><br><code>render_as11_40_5927</code></td><td align="center"><img src="docs/images/tests/panorama_test.png" alt="render_panorama" width="256"><br><code>render_panorama</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/glow_test.png" alt="render_glow (160x120)" width="160"><br><code>render_glow (160x120)</code></td><td align="center"><img src="docs/images/tests/filtering_test.png" alt="render_filtering" width="260"><br><code>render_filtering</code></td><td align="center"><img src="docs/images/tests/motion_test.png" alt="render_motion" width="260"><br><code>render_motion</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/denoise_test.png" alt="render_denoise" width="240"><br><code>render_denoise</code></td><td align="center"><img src="docs/images/tests/layers_test.png" alt="render_layers" width="240"><br><code>render_layers</code></td><td align="center"><img src="docs/images/tests/gltf_materials_test.png" alt="render_gltf_materials" width="280"><br><code>render_gltf_materials</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/pose_test.png" alt="render_pose" width="280"><br><code>render_pose</code></td><td align="center"><img src="docs/images/tests/face_test.png" alt="render_face" width="260"><br><code>render_face</code></td><td align="center"><img src="docs/images/tests/play_test.png" alt="render_play (frame 9)" width="192"><br><code>render_play (frame 9)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/stride_test.png" alt="render_stride (frame 6)" width="192"><br><code>render_stride (frame 6)</code></td><td align="center"><img src="docs/images/tests/arrive_test.png" alt="render_arrive (frame 34)" width="192"><br><code>render_arrive (frame 34)</code></td><td align="center"><img src="docs/images/tests/furred_test.png" alt="render_furred (frame 14)" width="192"><br><code>render_furred (frame 14)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/monster_walk_test.png" alt="render_monster_walk (frame 14)" width="160"><br><code>render_monster_walk (frame 14)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/showcase_lantern.png" alt="render_showcase_lantern (128x72)" width="256"><br><code>render_showcase_lantern (128x72)</code></td><td align="center"><img src="docs/images/tests/showcase_toycar.png" alt="render_showcase_toycar (128x72)" width="256"><br><code>render_showcase_toycar (128x72)</code></td><td align="center"><img src="docs/images/tests/showcase_chair.png" alt="render_showcase_chair (128x72)" width="256"><br><code>render_showcase_chair (128x72)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/showcase_helmet.png" alt="render_showcase_helmet (128x72)" width="256"><br><code>render_showcase_helmet (128x72)</code></td><td align="center"><img src="docs/images/tests/instances_test.png" alt="render_instances" width="240"><br><code>render_instances</code></td><td align="center"><img src="docs/images/tests/bokeh_test.png" alt="render_bokeh" width="240"><br><code>render_bokeh</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/swirl_test.png" alt="render_swirl" width="240"><br><code>render_swirl</code></td><td align="center"><img src="docs/images/tests/flare_test.png" alt="render_flare" width="240"><br><code>render_flare</code></td><td align="center"><img src="docs/images/tests/flare_nikkor_test.png" alt="render_flare_nikkor" width="240"><br><code>render_flare_nikkor</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/anamorphic_test.png" alt="render_anamorphic" width="240"><br><code>render_anamorphic</code></td><td align="center"><img src="docs/images/tests/kollmorgen_test.png" alt="render_kollmorgen" width="240"><br><code>render_kollmorgen</code></td><td align="center"><img src="docs/images/tests/tilt_test.png" alt="render_tilt" width="200"><br><code>render_tilt</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/rise_test.png" alt="render_rise" width="128"><br><code>render_rise</code></td><td align="center"><img src="docs/images/tests/daguerreotype_test.png" alt="render_daguerreotype" width="209"><br><code>render_daguerreotype</code></td><td align="center"><img src="docs/images/tests/filters_test.png" alt="render_filters" width="240"><br><code>render_filters</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/lamps_test.png" alt="render_lamps" width="240"><br><code>render_lamps</code></td><td align="center"><img src="docs/images/tests/spectral_test.png" alt="render_spectral" width="240"><br><code>render_spectral</code></td><td align="center"><img src="docs/images/tests/emulsions_test.png" alt="render_emulsions" width="240"><br><code>render_emulsions</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/tube_test.png" alt="render_tube" width="240"><br><code>render_tube</code></td><td align="center"><img src="docs/images/tests/sensor_test.png" alt="render_sensor" width="240"><br><code>render_sensor</code></td><td align="center"><img src="docs/images/tests/polarizer_test.png" alt="render_polarizer" width="240"><br><code>render_polarizer</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/cloth_test.png" alt="render_cloth" width="240"><br><code>render_cloth</code></td><td align="center"><img src="docs/images/tests/polaroid_test.png" alt="render_polaroid" width="132"><br><code>render_polaroid</code></td><td align="center"><img src="docs/images/tests/animation_test.png" alt="render_animation (frame 6)" width="160"><br><code>render_animation (frame 6)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/clouds_test.png" alt="render_clouds (160x90)" width="160"><br><code>render_clouds (160x90)</code></td><td align="center"><img src="docs/images/tests/smoke_test.png" alt="render_smoke (160x120)" width="160"><br><code>render_smoke (160x120)</code></td><td align="center"><img src="docs/images/tests/showcase_tranquility.png" alt="render_showcase_tranquility (128x72)" width="256"><br><code>render_showcase_tranquility (128x72)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/caustics_test.png" alt="render_caustics (160x120)" width="160"><br><code>render_caustics (160x120)</code></td><td align="center"><img src="docs/images/tests/subsurface_test.png" alt="render_subsurface (160x120)" width="160"><br><code>render_subsurface (160x120)</code></td><td align="center"><img src="docs/images/tests/cornell_box.png" alt="render_cornell_box (64x64)" width="128"><br><code>render_cornell_box (64x64)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/cornell_spheres.png" alt="render_cornell_spheres (64x64)" width="128"><br><code>render_cornell_spheres (64x64)</code></td><td align="center"><img src="docs/images/tests/cornell_caustic.png" alt="render_cornell_caustic (64x64)" width="128"><br><code>render_cornell_caustic (64x64)</code></td><td align="center"><img src="docs/images/tests/naujok_box.png" alt="render_naujok_box (64x64)" width="128"><br><code>render_naujok_box (64x64)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/classic_test.png" alt="render_classic (160x90)" width="160"><br><code>render_classic (160x90)</code></td><td align="center"><img src="docs/images/tests/cornell_path.png" alt="render_cornell_path (64x64)" width="128"><br><code>render_cornell_path (64x64)</code></td><td align="center"><img src="docs/images/tests/cutout_test.png" alt="render_cutout_test (160x120)" width="160"><br><code>render_cutout_test (160x120)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/cutout_path.png" alt="render_cutout_path (160x120)" width="160"><br><code>render_cutout_path (160x120)</code></td><td align="center"><img src="docs/images/tests/zoom_test.png" alt="render_zoom" width="160"><br><code>render_zoom</code></td><td align="center"><img src="docs/images/tests/technicolor_test.png" alt="render_technicolor" width="240"><br><code>render_technicolor</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/technicolor_remix_test.png" alt="render_technicolor_remix" width="240"><br><code>render_technicolor_remix</code> (and <code>render_technicolor_film_option</code>, the same remix by <code>--film</code>)</td><td align="center"><img src="docs/images/tests/lab_test.png" alt="render_lab" width="240"><br><code>render_lab</code></td><td align="center"><img src="docs/images/tests/lab_cross_test.png" alt="render_lab_cross" width="240"><br><code>render_lab_cross</code></td></tr>
</table>

**Samplers** (`--aa`): corner anti-aliasing on four scenes, and the `box`, `random`,
`stratified` (3×3) and `adaptive` samplers on `scan_test` (compare with `render_scan_test` above).

<table>
<tr><td align="center"><img src="docs/images/tests/scan_test_aa.png" alt="render_aa_scan_test (corners)" width="260"><br><code>render_aa_scan_test (corners)</code></td><td align="center"><img src="docs/images/tests/axis_test_aa.png" alt="render_aa_axis_test (corners)" width="260"><br><code>render_aa_axis_test (corners)</code></td><td align="center"><img src="docs/images/tests/triangle_aa.png" alt="render_aa_triangle (corners)" width="260"><br><code>render_aa_triangle (corners)</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/xxx_aa.png" alt="render_aa_xxx (corners)" width="260"><br><code>render_aa_xxx (corners)</code></td><td align="center"><img src="docs/images/tests/scan_test_box.png" alt="render_sampler_box" width="260"><br><code>render_sampler_box</code></td><td align="center"><img src="docs/images/tests/scan_test_random2.png" alt="render_sampler_random2" width="260"><br><code>render_sampler_random2</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/scan_test_random4.png" alt="render_sampler_random4" width="260"><br><code>render_sampler_random4</code></td><td align="center"><img src="docs/images/tests/scan_test_random9.png" alt="render_sampler_random9" width="260"><br><code>render_sampler_random9</code></td><td align="center"><img src="docs/images/tests/scan_test_stratified.png" alt="render_sampler_stratified" width="260"><br><code>render_sampler_stratified</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/scan_test_adaptive.png" alt="render_sampler_adaptive" width="260"><br><code>render_sampler_adaptive</code></td></tr>
</table>

**Color models** (`--color`) on `scan_test`. The 1997 scenes were lit for screens without gamma
encoding, so `gamma` and `srgb` look washed out; `reinhard` brings back clipped highlights. `hdr`
at its default exposure looks like `srgb` here: what it adds is the `--hdr` file.

<table>
<tr><td align="center"><img src="docs/images/tests/scan_test.png" alt="clip (the default)" width="260"><br><code>clip (the default)</code></td><td align="center"><img src="docs/images/tests/scan_test_gamma.png" alt="render_color_gamma" width="260"><br><code>render_color_gamma</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/scan_test_srgb.png" alt="render_color_srgb" width="260"><br><code>render_color_srgb</code></td><td align="center"><img src="docs/images/tests/scan_test_reinhard.png" alt="render_color_reinhard" width="260"><br><code>render_color_reinhard</code></td></tr>
<tr><td align="center"><img src="docs/images/tests/scan_test_hdr.png" alt="render_color_hdr" width="260"><br><code>render_color_hdr</code></td></tr>
</table>

## Repository layout

| Path | Contents |
|------|----------|
| [`core/`](core) | The ray tracer, built as two libraries: `scene_core` (what reads and describes a scene, traces a ray through it and finishes a picture; any renderer can link it) and `ray_render` (tiles, tasks, the farm and the choice of device), together `ray_core` (3.3.2). Scene, objects, materials, serialization, task masters, TCP transport, and `RayCore`'s C interface (`RayCoreApi.h`) and frame renderer; `core/shared/` holds the header-only code the CPU and the GPU backend both compile (2026-alpha-0.38.1), and `core/cuda/` the GPU backend (CUDA and OptiX, 2026-alpha-0.38.2) |
| [`raythrower/`](raythrower) | Command-line master |
| [`rayengine/`](rayengine) | Networked tracing task |
| [`integrations/unreal/`](integrations/unreal) | The Ray Path Tracer plugin for Unreal Engine 5's Movie Render Queue (`RayRenderer/`), the script that stages RayCore into it, and its headless test |
| [`editor/`](editor) | `ray-editor`, the cross-platform scene editor: `logic/` (no toolkit: the document, tessellation, the view's camera, the progressive render) and `gui/` (wxWidgets) |
| [`scenes/`](scenes) | Sample `.ray` scenes: the 1997 test scenes, as JSON, and newer ones (the Utah teapot, lenses, textures, models); `scenes/textures/` holds texture images, `scenes/models/` model files, among them 3DBenchy (CC0), `scenes/terrain/` the LROC terrain of Tranquility Base and its albedo (public domain), and `scenes/fonts/` fonts, Lato Bold (SIL Open Font License; see [NOTICE](NOTICE)) |
| [`tools/`](tools) | `obj_to_ray.py`, which turns OBJ models into meshes; `render_previews.py`, which makes the README's expected-output images; `check_image.py`, which checks PNG and HDR output; `make_textures.py`, which makes the brick textures and the sky; `make_models.py`, which makes the small model files; `make_lens_cutaways.py`, which writes the lens cutaway scenes; `make_lm5_eagle.py` and `make_eagle_scenes.py`, which make the LM-5 Eagle model, its prefab and the AS11-40-5927 scene; `solve_5927_view.py` and `compare_5927.py`, which solve that scene's view and measure it against the photograph; `geotiff_terrain.py`, `geotiff_albedo.py` and `hdr_rle.py`, which make terrain meshes and their albedo textures and pack baked panoramas; `make_icon.py`, which draws the icon's PNG; `make_gallery_md.py`, which writes the release gallery's Markdown page (see [`tools/README.md`](tools/README.md)) |
| [`packaging/`](packaging) | The desktop entry, icon and AppStream metadata, the Linux archive's `ray-editor` launcher and Debian `copyright` (`linux/`), and the Flatpak manifest (`flatpak/`) |
| [`tests/`](tests) | Regression tests and reference renders |
| [`cmake/`](cmake) | The scene editor's build, `RayEditor.cmake` (wxWidgets) |
| [`docs/`](docs) | The [user guides](docs/guide/README.md) (`guide/`, with their example scenes and images), README images, the changelog's before and after images, the performance notes (`performance.md`), [what renders on the CPU and the GPU](docs/gpu.md), the [roadmap](docs/roadmap.md), and the [release gallery](docs/gallery/README.md) |
| [`legacy/`](legacy) | Visual C++ 4, 5, and 6 project files, kept for history |

## Scene files

A saved `.ray` file is an [IASLib](https://github.com/jnaujok/IASLib) resource archive holding the
scene and every file it uses, such as texture images, so one file carries the whole scene. The
scene inside is JSON: render settings, the camera with its sampler and color model, objects with
their materials, and lights. Plain JSON `.ray` files load too (the sample scenes are kept that way),
and `raythrower --save-json` writes one, with the files it uses beside it, for editing by hand.
Only the camera is required; anything else left out takes its default.

```json
{
    "format": "Ray scene",
    "version": 3,
    "settings": { "imageWidth": 640, "imageHeight": 480, "imageFile": "ball.out" },
    "camera": {
        "position": [0, 1, -10],
        "lookAt": [0, 0, 0],
        "verticalAngle": 30,
        "sampler": "corners",
        "colorModel": { "type": "reinhard", "exposure": 1.5 }
    },
    "objects": [
        { "type": "plane", "position": [0, -1, 0], "normal": [0, 1, 0] },
        {
            "type": "sphere", "center": [0, 0, 0], "radius": 1,
            "materials": [
                { "type": "diffuse", "influence": 0.6, "color": [0.8, 0.2, 0.2] },
                { "type": "reflective", "influence": 0.4, "color": [1, 1, 1] }
            ]
        }
    ],
    "lights": [ { "type": "point", "position": [5, 8, -6], "color": [1, 1, 1] } ]
}
```

Numbers are written rounded to six decimal places. The binary files of 1996–1999 are no longer
read; the sample scenes were converted before that format was dropped.
[`scenes/README.md`](scenes/README.md) describes every field, lists the sample scenes, and gives
the format's history.

## Project status

The code builds and runs on current compilers, and work on the ray tracing has resumed: a corrected
camera, anti-aliasing, color models, meshes (with a bounding volume hierarchy), cylinders, cones
and boxes, solid marble, wood and stone textures, glass that absorbs by thickness, frosted glass
and brushed mirrors, area lights with soft shadows, bump and normal maps, PNG textures, spot and
directional lights, environment maps with image-based lighting, constructive solid geometry,
dispersive glass with spectral dispersion, STL and OBJ model files with printed layer lines and
lean, shared meshes, light bounced between surfaces, haze that scatters light into halos, glowing objects and neon tubes that light the scene, bloom, a library of natural material presets,
beam profiles, attenuation and projected light filters, texture maps for every material and
light setting, textures inside glass, tori, discs, quadrics, superquadrics and rounded boxes, 3D text
from TrueType fonts, Bézier patches and B-spline and NURBS surfaces traced exactly, solids turned on a lathe, extrusions
and sweeps along a path, implicit surfaces from formulas, metaballs and fractals, and JSON scenes
so far, and a cross-platform scene editor with a shaded OpenGL view and progressive rendering, which
reaches every feature through JSON editing. The Apollo cameras are in: the Hasselblad bodies,
seven Zeiss lenses, Kodak film with grain and halation, the Réseau plate, and lunar regolith,
and recreations of AS11-40-5903 and AS11-40-5927. Models load from glTF (Draco-compressed too) and Blender
`.blend` files as well as STL and OBJ. 2026-alpha-0.21 was a tuning release: frames split their last
tiles, scene copies share the files they carry, and networked engines share one encoding of the
scene (see [`docs/performance.md`](docs/performance.md)). 2026-alpha-0.21.1 reads JPEG and WebP images
with Ray's own decoders and counts every ray a render casts, by kind. 2026-alpha-0.21.2 builds any of its lenses
as glass with their ray fans, ships Linux `.deb`, `.rpm` and Flatpak packages, and retires the MFC
editor. 2026-alpha-0.21.3 adds prefabs (`include`, `--save-object`, Export Object), parts of a
model dressed by a `materialMap`, `creaseAngle`, a model's own base color image sampled through its
UVs, the LM-5 Eagle as Ray's own model, and a recreation of AS11-40-5927. 2026-alpha-0.21.4 adds
an equirectangular panorama camera, terrain meshes from digital terrain models, and puts
AS11-40-5927 on the real ground of Tranquility Base, its view solved and exposed as it was shot.
2026-alpha-0.21.6 colors that ground with the albedo of the LROC orthoimage, its shading divided
out and mottled down to centimeters, with a `combine` texture and an Oren-Nayar term for regolith. 2026-alpha-0.22 makes things glow: any object can be a light of its own shape, with
neon tubes, halos in scattering haze and bloom. 2026-alpha-0.22.1 tunes the torture test: no scattering in its haze, a
pine mirror frame and a brighter, cyan neon wave. 2026-alpha-0.23 makes lights cheaper: no shadow rays at
lights that can't add anything, and weighted light sampling, which halves the torture test's render time.
2026-alpha-0.24 makes bounce light and lathes cheaper: bounding boxes for the objects bounce light
gathers from, and a lathe root finder that stops early.
2026-alpha-0.25 filters checker and image textures over each ray's footprint, with mipmaps, so they
no longer alias in the distance, and checks each change's ray counts against the last release's.
2026-alpha-0.26 adds motion blur (a moving camera, and objects that move and turn over the shutter)
and OpenEXR output with albedo, normal and depth layers. 2026-alpha-0.27 adds a denoiser and
checkpoints that let a long render survive a crash, and 0.27.1 heartbeats and tile time limits so a
hung engine can't stall a render. 2026-alpha-0.28 adds layered materials (clear coat, sheen and
thin-film iridescence) and glTF models in their own materials (metallic-roughness, normal maps and
emission), and 0.28.1 four showcase scenes of public-domain glTF models at 4K (see
[Showcase](#showcase)). 2026-alpha-0.29 adds instancing (one mesh drawn many times, each copy placed
and dressed on its own) and sends large files to engines and threads beside the scene rather than
inside it, which more than halves Benchy's start-up over three engines. 2026-alpha-0.29.1 adds
sixteen historic lenses (patent examples and reconstructions, from the 1839 Chevalier to the 1971
Nikkor) and bladed irises, and 0.29.2 aspheric surfaces (the Noctilux f/1.2 from its patent, the
Noctilux f/0.95, Canon K35s) and lens coatings with traced ghosts, and 0.29.3 cylindrical surfaces
and afocal attachments (a 2× anamorphic and the Kollmorgen wide-angle adapter), and 0.29.4 camera
bodies and view-camera movements (tilt, swing, rise, shift, bellows, curved film, mirror-image
daguerreotypes), and 0.29.5 light spectra and photographic filters (Wratten, Schott, ND,
conversion, star and diffusion; a white balance; a spectral camera mode), and 0.29.6 emulsions by
their spectral sensitivity from the daguerreotype to Kodachrome, toned prints and reciprocity
failure, 1950s television camera tubes and CCD and CMOS sensors, and 0.29.7 a polarizer (Fresnel
reflections and the Rayleigh sky), the BBC's 1963 Pye Mk III camera with its Cooke Ortals, eleven
historic showcase scenes, and the end of the rings stopped-down lenses drew, and 0.29.8 cloth (springs,
wind, pins and collisions, baked as the scene loads), and 0.29.9 the Maroon Bells from real elevation data and
aerial imagery, planted with recursively grown trees, and 0.29.10 Polaroid instant films (framed prints
with their development marks and fading) and the Swinger, Colorpack, Big Shot and SX-70, and 0.29.11
a multithreaded `rayengine` (one engine using every core, all its threads sharing one copy of the
scene, as `raythrower`'s threads now do), and 0.29.11.1 what an object found kept on the ray itself
rather than for each thread, and 0.29.11.2 those records in a singly linked stack whose records come from each
thread's fixed-size block heap, so a ray carries only a head pointer, and 0.29.12 a parallel scene build (meshes
read and their trees built on every core, so the Maroon Bells loads twice as fast), and 0.29.13 a release gallery
page for each version, and 0.30 animation (a keyframed camera and objects, a run of frames rendered
by engines that read the scene once) and each engine's speed in the master, 0.31 dragging objects in
the editor's view and adding csgs, meshes and text from its menus, and 0.32 smoke and clouds (a
haze's density as a texture, and `volumes`) and a Tranquility Base showcase, and 0.33 caustics by
photon mapping and subsurface scattering, and 0.33.1 the classic test models (and PLY files) and
the Cornell boxes, with the bust of Nefertiti and the Revit sample house in 0.33.1.1, a `cavity`
texture for a mesh's hollows in 0.33.3, and 0.33.4 lens flare traced from the lights through the lens's own glass (ghosts and veiling glare), shown on the Nikon F2's Nikkor 105 mm, and 0.33.2 eight showcase scenes from McGuire's Computer Graphics Archive (Sponza, Bitterli's rooms, two cars and a scanned head) rendered by Ray as it is, 0.34 a path tracer and SIMD traversal, and 0.33.5 alpha cut-outs, so leaves drawn on cards are cut out (bringing in San Miguel and the Amazon Lumberyard Bistro), and 0.35 the 1963 console and its six panels, control by control, and the control room, rebuilt from Tony Farrell's blueprints, and 0.35.1 a CI trimmed to six renders that cover most of Ray, the rest run locally, and 0.34.1 an XPBD cloth solver, so a tablecloth's hem bunches into folds instead of hanging in arches, and 0.34.2 that cloth kept clear of a table's sharp rim, and 0.35.2 progressive coarse-to-fine rendering for a render someone watches, and 0.36.1 the core as a library, RayCore, with a C interface that renders a frame into memory, and 0.36.2 the Ray Path Tracer plugin, Ray as a render pass in Unreal Engine 5's Movie Render Queue, and 0.36.3 the Unreal level as Ray's scene each frame, with motion blur, and 0.36.4 its lights, sky light and materials, and 0.36.5 Open Image Denoise and multi-layer EXRs, and 0.36.6 the Ray Camera, Ray's camera bodies, real lenses and film stocks on Unreal's cine cameras, finishing 0.36, and 0.37.0 a 3D-printed material for any object, its layer height and direction settable, on a grey Benchy, and 0.37.1 SIMD lanes chosen at run time (SSE2, AVX2, AVX-512), rays traced through a real lens's elements 8 at a time, the same images, and 0.37.2 the camera's own rays through the lens in lanes (the anamorphic 29% faster), AVX2 the default, and 0.37.3 a profile-led speedup of the mesh tree and triangle test (the Benchy 9% faster), ending 0.37, and 0.38.1 the first step toward an NVIDIA GPU backend: the CPU's sampling, shapes, materials and lights moved into shared host/device code (`core/shared/`), a scene snapshot and a render backend interface with `--device`, every image byte for byte the same, and 0.38.2 the GPU backend's first light: the path integrator in OptiX on an NVIDIA GPU (`-DRAY_CUDA=ON`, `--device cuda`), drawing the CPU's own sample numbers in float, `cornell_path` matching the CPU within 0.1 of a level and nine times faster on a laptop's RTX 3050. and 0.38.3 highlights, metals, sun and spot lights, procedural, checker and image textures and environments on the GPU (37 of the sample scenes can render there), and 0.38.4 cones, cylinders, discs, annuli, paraboloids, hyperboloids and the corners sampler there (42 scenes), and 0.38.4.1 real lenses with the GPU, their rays traced through the glass by the CPU's own code (54 scenes), and 0.38.4.2 bump maps there, height and normal, and 0.38.4.3 meshes' parts, face colors, cut-outs and instances, and 0.38.4.4 glTF models in their own PBR materials and images, and 0.38.4.5 layered materials (clear coats, films and sheens; 61 scenes), and 0.38.4.6 to 0.38.4.18 the adaptive sampler, haze and its light, neon, and every analytic and procedural shape there, tori, csgs, lathes, fractals, blobs, implicit surfaces and Bezier and B-spline patches among them (85 scenes), and 0.38.4.19 real lenses traced through their glass on the GPU itself, in float, by the CPU's own lens code, and 0.38.4.20 Ray's first zoom lens, a 35 to 70 mm of its own design whose front group moves with `focalLength`, and Technicolor three-strip film, and 0.38.4.21 lights' slides and mapped strength and tint, and textured roughness, index and absorption in mirrors and glass, on the GPU, and 0.38.4.22 weighted light sampling, layered materials over a glow, cavity textures, texture filtering and the denoiser's passes there, and 0.38.4.22.1 Technicolor's four print layers (its dyes and silver key) remixed, in scenes, `--film` and the Unreal Ray Camera, and 0.38.4.22.2 the lab's processes for every stock (pre-flashing, printer lights, bleach bypass, ENR and cross-processing), with a Film and Lab dialog in ray-editor, and 0.38.4.23 motion blur (moving and animated objects, a moving camera), spectral tracing and glass's dispersion on the GPU, and 0.38.4.24 the printed, subsurface and regolith materials there, so nothing in the torture test is refused on the GPU, and 0.38.4.25 the whole torture test on the GPU, its teapot's patch code made several times faster there (full size: 46 minutes on the laptop RTX 3050 against 29 on 16 CPU threads with the same path tracer, and 0.37's 24 with Ray's own integrator), and 0.38.5.1 the GPU as one more tile engine beside the CPU's threads (`--device hybrid`), the tiles a patch surface shows going to the CPU first (the torture test at 320×240 in 130 s against 166 s on 16 CPU threads), and 0.38.5.2 NVIDIA's OptiX AI denoiser as a method of the camera's `denoise` and in the Unreal pass, and 0.38.5.3 the editor's progressive render on the GPU, or the GPU beside the threads, and 0.38.5.4 RayCore and the Unreal pass on the GPU (a Device setting, and the path tracer for levels), with a table of CPU-against-GPU timings, ending 0.38.5, and 0.38.6 a single-precision CPU build, measured and dropped (no faster, and float breaks csgs and fine geometry), ending 0.38, and 0.39.1 Ray's own integrator on the GPU (its direct light, mirrors and glass: 100 of the sample scenes now render there), and 0.39.2 its gathered bounce light there, by either method (108 scenes), and 0.39.3 its photon mapped caustics there, gathered from the photon map the scene builds (112 scenes), and 0.39.4 the camera's sample clamp on that bounce light there, so the whole torture test renders on the GPU with Ray's own integrator (115 scenes; [what renders where](docs/gpu.md)). and 0.39.5 the full-size torture test rendered on the GPU with Ray's own integrator (32 minutes on the laptop RTX 3050 against 11 on 16 CPU threads, 9.8 with both, and 0.37's 24), ending 0.39, and 1.0.0-rc1, Ray out of alpha. Next, the bundled releases and user guides for 1.0.0; see the [roadmap](docs/roadmap.md).

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## Contributing

This repository is **not accepting outside contributions**. Please don't open pull requests.
See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Licensed under the [Apache License, Version 2.0](LICENSE). See [NOTICE](NOTICE) for attribution.
The build uses [IASLib](https://github.com/jnaujok/IASLib), which is licensed under the LGPL-3.0.

Copyright © 1997–2026 Jeffrey Naujok.
