# Tools

## `check_image.py`

Checks `raythrower`'s PNG and Radiance HDR output against the raw image it wrote: the PNG must
decode (with Python's own zlib) to exactly the raw pixels, and the HDR file must have the same size
and, with `--clip`, colors that clipped at 1 match the raw bytes (the `clip` color model) within
RGBE's precision, with some brighter than 1. The `image_output` test runs it.

```sh
raythrower scenes/scan_test.ray -o scan.raw --png scan.png --hdr scan.hdr
tools/check_image.py scan.raw --png scan.png
tools/check_image.py scan.raw --hdr scan.hdr --clip
```

## `render_previews.py`

Writes a PNG preview of every reference render in `tests/reference/renders.tar.gz` to
`docs/images/tests/`, shrunk to at most 320 pixels wide, for the README's "Expected output"
section. It needs only Python 3. Run it from the repository root whenever the references change:

```sh
tools/render_previews.py
```

## `make_teapot_bpt.py`

Writes `scenes/models/teapot.bpt`, the Utah teapot's 32 Bezier patches, from the copy of Martin
Newell's data in three.js's `TeapotGeometry.js` (release r160): the coordinates as they are, in the
`.bpt` format the `bezier` object reads. It needs only Python 3, and the file once written needs
nothing:

```sh
curl -sLO https://raw.githubusercontent.com/mrdoob/three.js/r160/examples/jsm/geometries/TeapotGeometry.js
tools/make_teapot_bpt.py TeapotGeometry.js scenes/models/teapot.bpt
```

## `bounce_sweep.py`

Measures indirect light's noise and render time against its number of rays. It renders a scene
(`scenes/bounce_test.ray` by default) with the `"objects"` method at 1, 4, 9, 16, 25, 36, 49 and 64
rays an object, and with the `"hemisphere"` method at the same rays a point for a few of them, timing
each render and measuring its noise as the root mean square difference (0–255) from a reference with
256 rays an object, over the whole image and over the pixels only bounced light lights. It prints a
Markdown table and, with `--image`, writes a labelled grid of the renders (that needs Pillow).
`--scene`, `--size`, `--counts`, `--hemisphere` and `--reference` measure other scenes and counts.
It is a measurement, not a test; the 2026-alpha-0.14.1 changelog has its results.

```sh
tools/bounce_sweep.py build/raythrower --out sweep --image sweep/grid.png
tools/bounce_sweep.py build/raythrower --scene scenes/torture_test.ray --size 160x120 \
    --counts 1,4,9 --hemisphere 1,4,9 --reference 49 --out sweep-torture
```

## `bench.py`

Times `raythrower` on the scenes 2026-alpha-0.21 was tuned on (the torture test at 240×180 with the
full-size adaptive settings, Benchy, the depth-of-field chessboard, the fractals, the AS11-40-5903
recreation and a render by three networked engines) and prints each one's wall time, CPU time, peak
memory and an MD5 of the image, so a change can be checked both for speed and for giving exactly
the same bytes. It needs GNU time (`/usr/bin/time`). `--runs` keeps the fastest of several runs,
`--only` picks cases, `--tasks` sets the threads (default 16) and `--json` saves the numbers.

```sh
python3 tools/bench.py --runs 2 --json before.json
```

## `ray_cost.py`

Compares the torture test's ray counts at 160×120 (the `render_torture` test's render, which
writes them with `--stats-json`) with the last release's, kept in
`tests/reference/torture_ray_counts.json`, kind by kind, and fails when the total grows by more than
`--tolerance` percent (default 1). The `ray_cost_torture` test runs it after `render_torture`; both
are labelled `torture`, so only the `full` preset runs them, locally, never CI. `--raythrower`
renders the counts itself instead of reading `--stats`. Each release records its own counts as the
new baseline:

```sh
tools/ray_cost.py --stats build/tests/renders/torture_test_stats.json
tools/ray_cost.py --stats build/tests/renders/torture_test_stats.json --update --release 2026-alpha-0.25
```

## `adaptive_sweep.py`

Measures the adaptive sampler's noise against its cost, to choose its settings:

```sh
python3 tools/adaptive_sweep.py build/raythrower --scene scenes/torture_test.ray --size 240x180
```

Renders each scene with a reference sampler (256 rays a pixel) and with each `--sampler` (the
original rule and the confidence-aware, per-channel one at several settings by default), and prints
a table of rays a pixel, wall and CPU time, and the root mean square error against the reference,
over the whole image and its worst tenth of pixels. Each adaptive render also leaves a heat map of
its rays a pixel (`raythrower --ray-count`). It found the full-size torture test's settings in
2026-alpha-0.20.1.

## `make_showcase_scenes.py`

Writes `scenes/chess_dof_test.ray` (the Najdorf Sicilian on a full board in depth of field, the
position played out by python-chess: `pip install chess`), `scenes/as11_40_5903_test.ray` (the
AS11-40-5903 recreation) and the indirect-light study scenes in `scenes/studies/`.

## `make_lens_cutaways.py`

Writes `scenes/cutaways/<prescription>.ray`, every built-in lens built as glass (`lensElements`) and
cut away with its ray fans, and `scenes/lens_cutaway_test.ray`, the double Gauss small for the test
suite. It reads the prescription tables from `core/src/Lens.cpp` and frames each scene from the
lens's length and its paraxial back focal distance. It also writes two lenses behind their afocal
attachments (from the attachment table): the Speed Panchro behind the 2× anamorphic, shown in its
x-z section (`section: "x"`), and the Planar f/0.7 behind the Kollmorgen adapter, and the 4 × 5
view camera's Protar 200 mm focused at 1.9 m with fans from a table below it
(`zeiss-protar-200mm-view.ray` square to the film, `zeiss-protar-200mm-tilt.ray` tilted 18.5°
forward; drawn mirrored top to bottom so the table comes out below the lens), and the Speed
Panchro with a 3 mm N-BK7 filter plate behind it (`speed-panchro-50mm-rear-filter.ray`,
`rearFilter`). Only the Python standard library is needed.

## `make_lm5_eagle.py`

Writes `scenes/models/apollo/lm5_eagle.glb`, the LM-5 Eagle, from NASA's
`apollo_lunar_module.glb` (`pip install DracoPy numpy Pillow`): decodes it, turns round the faces NASA
wound against their own normals, and sorts every face into one of 16 named parts (the glTF
materials of the output, which a mesh's `materialMap` dresses) by its NASA material, its node, its
height and which way it faces. The ascent stage's skin is split by facing: low faces facing forward
are black Pyromark paint, low aft faces beside the RCS quads crinkled silver foil, sideways and aft
faces the champagne 5056 anodized panels, the rest the gray 2024 skin, and forward, high faces of
the window frames quartz; the secondary struts from the descent stage out to the legs are gold strut
wrap (`kapton_gold`). It works normals out with a
45° crease, scales the model by 1.4 to the real LM's leg span and its height by 0.948 more to the real proportions, shortens the primary struts' lower
sections so everything above the footpads comes down 15 cm, stands it on y = 0, splits the
anodized skin into flat panels (each bellied out by tilting its edge normals 5° away from its
middle), packs them into a texture atlas (`lm5_eagle_panels.png`: each panel's color, varied a
little, with its seam and rivets; `lm5_eagle_rivets.png`: the rivets' heights) and writes an
indexed, uncompressed glb with their texture coordinates. The same files come out every time.

## `make_eagle_scenes.py`

Writes `scenes/models/apollo/lm5_eagle.ray`, the Eagle prefab (one mesh with a `materialMap`, and a
camera and sun of its own), `scenes/as11_40_5927_test.ray`, the AS11-40-5927 recreation that
brings it in with an `include`, and `scenes/terrain/apollo11_bake.ray`, the scene its surroundings
are baked from (see [`../scenes/terrain/README.md`](../scenes/terrain/README.md)). The recreation
stands on the LROC terrain (`terrain/apollo11_inner.glb`) under the sun as it stood at GET
110:53:38 (14.96° up at azimuth 90.2°), with the baked surroundings as its `environment`, a rock
half sunk in the ground, a bag and a pole, the LM turned and tilted onto the ground and 4 cm down
(its footpads in the regolith), and the camera where `solve_5927_view.py` puts it, exposed as the
Apollo crews did down-sun (f/11 at 1/250 s). Only the Python standard library is needed.

## `solve_5927_view.py`

Solves the AS11-40-5927 view from the photograph: the LM's heading, the camera's azimuth and
distance from the LM, and its pan and tilt, by fitting the four footpads' places in NASA's
1950 × 1950 scan (Nelder–Mead from a grid of starts), with the camera held 1.03 m above the ground
under it and the LM tilted onto the plane it stands on, both read from
`scenes/terrain/apollo11_inner_crop.tif`. Prints the LM's rotation as Ray's x, y, z angles, the
camera's position and look-at, and each pad's place in the photograph and in the solved view,
which `make_eagle_scenes.py` copies. Needs numpy.

## `geotiff_terrain.py`

Crops a digital terrain model around a point and tessellates it into a glTF mesh:
`geotiff_terrain.py <model> --center LAT LON --radius METERS [--inner METERS] [--step N]
[--curvature] [--fill-center METERS] --out mesh.glb [--crop crop.tif]`. It reads PDS3 `.IMG`
products with an attached label (such as the LROC NAC DTMs: 32-bit floats on an equirectangular
grid) and plain GeoTIFFs (uncompressed, strips or tiles, float32 or int16, equirectangular or
geographic, with a nodata value). The mesh is in local meters (x east, y up, z north) about the
center, two triangles to each grid cell inside the radius (and outside `--inner`, for a ring that
goes round another mesh), every `--step`th post, with smooth normals and a regolith material; it
stops where the model has no data. `--curvature` drops the ground by d²/2R for the Moon's
curvature; `--fill-center` replaces the middle (where a lander shows as a bump) by the plane fitted
to the ground from that radius to twice it, and puts y = 0 on that plane under the center.
`--crop` writes the heights as a float32 GeoTIFF in the same local meters (which it reads back),
and `--sample LAT LON` and `--sample-local EAST NORTH` print the ground's height at points.
`--uv-extent METERS` adds texture coordinates that map the square ±METERS about the center onto an
image, north at the top (the albedo textures below). Needs numpy.

## `geotiff_albedo.py`

Makes an albedo texture for a terrain mesh from an orthoimage of the same place:
`geotiff_albedo.py <ortho> --dtm <model> --center LAT LON --extent METERS --size PIXELS
(--sun AZIMUTH ELEVATION | --fit-sun) [--highpass METERS] [--mask-lander METERS] [--destripe]
--out albedo.png [--report strip.png]`. It samples the orthoimage (PDS3 8- or 16-bit or float, or
GeoTIFF; only the rows it needs are read, so a partial download works) and the model on a square
grid ±`--extent` about the center, north up, which is what `geotiff_terrain.py --uv-extent` maps.
It divides out the sunlight's shading: the model's Lommel-Seeliger shading under the
orthoimage's sun (`--fit-sun` finds the sun whose shading best matches the image's detail), with
pixels on slopes that face away from it filled in from around them; then, with `--highpass`, a
Gaussian blur of that many meters, leaving the albedo's mottling. `--mask-lander` paints over a
lander and its shadow within that radius of the center; `--destripe` takes out north-south seams
between image strips; where the orthoimage has no data the texture fades to the mean. The output
is 8-bit linear gray, the albedo over its mean, halved (mean 128): a scene multiplies it back to
an albedo with a `combine` texture's `color`. `--report` writes the crop, the de-shaded image and
the texture side by side. Needs numpy and Pillow.

## `hdr_rle.py`

Rewrites a Radiance HDR file (`raythrower --hdr` writes flat pixels) with run-length encoded
scanlines, pixel for pixel the same: `hdr_rle.py in.hdr [out.hdr]`. A baked lunar panorama, half
black sky, comes out at under half the size. Only the Python standard library is needed.

## `compare_5927.py`

Puts NASA's AS11-40-5927 beside a render of `as11_40_5927_test.ray`, both at 512 × 512, labelled,
and prints a table of regions measured in linear light in each (the sunlit ground, the aft box's
face, the copper Kapton, the ground in the LM's shadow, the engine bell): `compare_5927.py
photo.jpg render.png [side_by_side.png]`. Needs Pillow.

## `make_icon.py`

Draws `packaging/io.github.jnaujok.Ray.png`, the 256×256 PNG of Ray's icon, the same picture as
`packaging/io.github.jnaujok.Ray.svg` (a lens bending three rays to a focus). Needs Pillow.

## `gltf_decompress.py`

Writes a Draco-compressed `.glb` back out with plain accessors (`pip install DracoPy numpy`). Ray
decodes Draco itself since 2026-alpha-0.20.2, so this is only needed to edit a model's vertices with
a plain script: `pose_astronaut.py` works on its output.

## `make_blend_fixtures.py`

Writes the small Blender files in `scenes/models/` (`blend_legacy.blend` and `blend_modern.blend`,
one in each of Blender's mesh layouts, and their gzip and Zstandard copies) for `format_test` and
`blend_test.ray`: a header, blocks and a structure catalog the way Blender writes them, the same
every time. Zstandard needs `pip install zstandard`.

## `changelog_section.py`

Prints a release's notes (`changelog_section.py <tag> [CHANGELOG.md] [owner/repo]`):
`docs/releases/<tag>.md` if there is one, else its section of `CHANGELOG.md`, with links and images made absolute to the files at that tag, for the GitHub
Release's notes; `.github/workflows/release.yml` uses it.

## `make_image_fixtures.py`

Writes the JPEG and WebP test images in `scenes/textures/formats/` for `format_test`, each with
Pillow's decode beside it (`<name>_ref.png`, and `<name>_alpha.png` for images with alpha), which
Ray's decoders are compared against: baseline and progressive JPEGs at 4:4:4, 4:2:2 and 4:2:0,
grayscale, restart markers, Exif orientations 3, 6 and 8 and a CMYK file (which Ray refuses);
lossless WebPs (every transform, palettes, alpha) and lossy ones (with and without alpha). The lossy
WebPs that need encoder settings Pillow doesn't offer (the simple loop filter, sharpness, several
token partitions, one segment) are written by a small C program it builds against the system's
libwebp (`libwebp-dev`), when there is one. It also writes `bricks.jpg` and `bricks.webp` from
`../bricks.png` for `images_test.ray`. Needs Pillow; the same files come out every time with the
same library versions.

## `pose_astronaut.py`

Lowers the arms of NASA's astronaut model (decompressed) from its T-pose, about the shoulders, for
the AS11-40-5903 recreation.

## `make_textures.py`

Makes the textures in `scenes/textures/`. The bricks, which `bump_test.ray` and the torture test use:
`bricks.png` (the color, 8-bit RGB, each row with a different PNG filter), `bricks_normal.png` (a
tangent-space normal map, OpenGL convention, Adam7-interlaced) and `bricks_height.png` (the height
field the normal map comes from, 16-bit gray). Between them they use most of what Ray's PNG reader
must handle. It also makes `sky.hdr`, which `environment_test.ray` and the torture test use as
their environment: a 512×256 equirectangular afternoon sky (blue overhead, pale at the horizon,
clouds on a flat layer, low hazy hills and sandy ground), a run-length encoded Radiance HDR file
whose sun, 38° up and turned 50° from +z toward −x, is 60 times brighter than white. It needs only
Python 3, and writes the same files every time:

```sh
tools/make_textures.py
```

## `make_models.py`

Makes the small model files in `scenes/models/` that `models_test.ray`, the tests and the torture
test use: `color_cube.stl` (a puzzle cube of colored stickers with black gaps, a binary STL colored
the VisCAM/SolidView way), `magics_gem.stl` (an octahedron colored the Materialise Magics way, four
faces with their own colors and four with the model's) and `ring.obj` (a torus of quads with
texture coordinates and normals, written with negative indices and with lines a reader ignores).
It needs only Python 3, and writes the same files every time:

```sh
tools/make_models.py
```

## `make_gltf_materials.py`

Writes `scenes/models/gltf_materials.glb` for `gltf_materials_test.ray`, `format_test` and the
torture test: seven spheres in a row, each a primitive with its own glTF material (plastic, gold, a
textured one with base color, metallicRoughness and normal images, an emissive one with an
emissive image and `KHR_materials_emissive_strength`, and one each with `KHR_materials_clearcoat`,
`KHR_materials_sheen` and `KHR_materials_iridescence`), its four images 64×64 PNGs. It needs only
Python 3, and writes the same file every time:

```sh
tools/make_gltf_materials.py
```

## `make_mannequin.py`

Writes `scenes/models/mannequin.glb`, a small wooden figure with a skeleton of 17 joints and two
animations (`Walk`, 1 second, and `Wave`, 2 seconds); `scenes/pose_test.ray`, which shows it in
four poses; `scenes/play_test.ray`, `scenes/stride_test.ray` and `scenes/arrive_test.ray`, in which it moves;
and `scenes/furred_test.ray`, in which it does so in fur. Its skin is found on a grid from rounded cones along its bones, and each point is held by
up to four joints. It needs Python 3 and NumPy:

```sh
python3 tools/make_mannequin.py
```

## `make_puppet.py`

Writes `scenes/models/puppet.glb`, a wooden puppet's head with five morph targets (`jawOpen`, `smile`,
`frown`, `browsUp`, `blink`) and an animation of them (`Talk`, 2 seconds), and `scenes/face_test.ray`,
which shows six of its faces. The torture test has one too. It needs Python 3 and NumPy:

```sh
python3 tools/make_puppet.py
```

## `fetch_khronos_models.sh`

Downloads the Fox and Cesium Man from Khronos' glTF sample models into `models/khronos/` (not in
git), for `scenes/khronos_poses.ray`:

```sh
sh tools/fetch_khronos_models.sh
```

## `historic_lenses.py`

Works out the historic lens prescriptions (2026-alpha-0.29.1, aspheric ones from 0.29.2) and writes them into
`core/src/Lens.cpp` between their markers (`--write core/src/Lens.cpp`): the patents' own examples
(Speed Panchro, Sonnar f/1.5, the Biotar as the Helios 40) and reconstructions of the rest,
optimized from a starting layout that follows each lens's construction (`--lm NAME` reruns one;
the results are written in the script, so the tables come out the same every time). It reports
each lens's focal length, back focus, distortion and spot. It shares its tracer and optimizer with
`apollo_lenses.py`, and needs Python 3 and NumPy:

```sh
tools/historic_lenses.py --write core/src/Lens.cpp
```

## `make_hair_scene.py` and `make_pbrt_hair.py`

`make_hair_scene.py` writes `scenes/hair_test.ray`, the `hair` material's test scene: seven hanging
locks, by pigment and by color.

`make_pbrt_hair.py` sets up the hair scene of [pbrt-v4-scenes](https://github.com/mmp/pbrt-v4-scenes)
for Ray, with pbrt's camera, light, exposure and hair settings, to lay Ray's picture beside the one
pbrt's authors publish. It reads a checkout of their repository and writes outside this one: nothing
of pbrt's belongs in it. pbrt's camera mirrors the picture, so flip Ray's left to right to compare.
Loading 3.3 million curves takes about 9 GB. The hair is by Cem Yuksel; a public page with a picture of
it must link to [his page](http://www.cemyuksel.com/research/hairmodels/). Needs NumPy and OpenEXR.

```sh
tools/make_hair_scene.py
tools/make_pbrt_hair.py PBRT_V4_SCENES OUTPUT --scene hair-actual-bsdf --size 512 --grid 8
```

## `make_monster.py` and `add_monster_to_torture.py`

`make_monster.py` writes `scenes/monster_test.ray`, the furry monster Mosswick, and the pictures its
groom is painted in (`scenes/textures/mosswick_*.png`). Given a file name, it writes the gallery's
larger scene instead, with four times the hairs. `add_monster_to_torture.py` puts a small Mosswick on
the torture test's mirror frame, in place of the one there. Neither needs anything but Python.

```sh
tools/make_monster.py
tools/make_monster.py hero.ray
tools/add_monster_to_torture.py
```

## `add_surfaces_to_torture.py`

Puts the features of 3.x and 2.3.1 in the torture test, in place of what it put there before: a brick pillar with a
smooth knob, a barked stump with a mop of hair, and a boulder. Given a file name, it writes the scene there instead.

```sh
tools/add_surfaces_to_torture.py
```

## `make_monster_walk.py`

Gives Mosswick a skeleton and a walk: writes `scenes/models/mosswick.glb` (his skin's parts and hard
parts from `make_monster.py`, held by 17 joints, with the clip `Walk`) and `scenes/monster_walk_test.ray`.
With `bog` it writes his film instead, `scenes/mosswick_bog.ray`, and the ground and trees it needs in
`scenes/models/bog/`, none of which are kept in git. Needs NumPy.

```sh
tools/make_monster_walk.py
tools/make_monster_walk.py bog
raythrower scenes/mosswick_bog.ray --frames 0-143 --device cuda --denoise optix:0.6 --png "bog_####.png"
```

## `make_subdivision_scene.py`

Writes `scenes/subdivision_test.ray`, which shows coarse meshes and the smooth surfaces a `subdivision`
cuts from them, and `scenes/models/mug.obj`, a mug's cage of four-sided faces with creases.

```sh
tools/make_subdivision_scene.py
```

## `make_detail_scene.py`

Writes `scenes/detail_test.ray`, which shows surfaces cut as finely as the camera sees them (a `subdivision`'s
`size`): a cobbled street between two stone walls.

```sh
tools/make_detail_scene.py
```

## `make_relief_scene.py`

Writes `scenes/relief_test.ray`, which shows the presets with a relief: brick, bark and rock.

```sh
tools/make_relief_scene.py [size] [grid]
```

## `make_displacement_scene.py`

Writes `scenes/displacement_test.ray`, which shows meshes pushed out by textures (`displacement`): a boulder,
a cobbled block, a brick chimney, a hammered ball and a figure in scales.

```sh
tools/make_displacement_scene.py
```

## `make_fur_scene.py` and `make_pbrt_fur.py`

`make_fur_scene.py` writes `scenes/fur_test.ray`, the `fur` object's test scene: six balls, a part of
the groom each.

`make_pbrt_fur.py` sets up the furry bunny of [pbrt-v4-scenes](https://github.com/mmp/pbrt-v4-scenes)
for Ray, with pbrt's camera, stage and light, wearing pbrt's own 1.5 million hairs (`--fur pbrt`) or a
groom of Ray's (`--fur ray`). The sun is taken out of the sky image and made a light of its own, so
that the floor isn't grainy. It reads a checkout of their repository and writes outside this one:
nothing of pbrt's belongs in it. The bunny is Stanford's (the Stanford 3D Scanning Repository), the
sky "Abandoned Tank Farm 03" from Poly Haven (CC0). `--fur ray` takes about 16 GB. Needs NumPy and OpenEXR.

```sh
tools/make_fur_scene.py
tools/make_pbrt_fur.py PBRT_V4_SCENES OUTPUT --fur ray --size 600 --grid 8
```

## `make_historic_scenes.py`

Writes `scenes/bokeh_test.ray` (the Helios 44-2 with a six-bladed iris),
`scenes/swirl_test.ray` (the Petzval on a quarter plate) and `scenes/flare_test.ray` (the Speed
Panchro uncoated, its ghosts traced) at 240×160, and `scenes/anamorphic_test.ray` (the Speed
Panchro behind the 2× anamorphic, 2.39:1) and `scenes/kollmorgen_test.ray` (the Planar f/0.7 behind the Kollmorgen adapter); `scenes/tilt_test.ray`, `scenes/rise_test.ray` and
`scenes/daguerreotype_test.ray` (a 4 × 5 view camera's front tilt and rise, and the Giroux
daguerreotype camera's mirror image, on its blue-sensitive plate since 0.29.6); `--size W H`
writes them larger, as the release renders were (the movement scenes take H as their height and
keep their own shapes), `--coated` also writes `flare_coated.ray`, the
same lens with a single coating, and `--compare` writes `tilt_none.ray` and `rise_aimed.ray`, the
same shots without the movements (the second aimed up at the tower instead), and
`daguerreotype_color.ray`, the daguerreotype in 0.29.4's full color, for the gallery. It needs only Python 3:

```sh
tools/make_historic_scenes.py
```

## `make_filter_scenes.py`

Writes the filter tests at 240×160 (2026-alpha-0.29.5): `scenes/filters_test.ray` (a farm on
Panatomic-X black-and-white film through a Wratten 25 red filter), `scenes/lamps_test.ray` (a
night street lit by lamps of six spectra and two neon sign tubes, through a star filter) and
`scenes/spectral_test.ray` (a color-uncorrected single lens through a blue gelatin behind it,
traced wavelength by wavelength). `--size W H` writes them larger, and `--gallery` also writes
the gallery's comparisons beside them: the farm through no filter and the 8, 58 and 47
(`bw_*`), a still life under tungsten lamps without and with an 80A and balanced for tungsten
(`tungsten_*`), the lamps through no filter and a diffusion filter (`lamps_*`), and the single
lens through no filter and a green one (`spectral_*`). It needs only Python 3:

```sh
tools/make_filter_scenes.py
```

## `make_emulsion_scenes.py`

Writes the emulsion, camera-tube and sensor tests (2026-alpha-0.29.6): `scenes/emulsions_test.ray`
(a still life in sunlight on orthochromatic Verichrome, printed in sepia), `scenes/tube_test.ray`
(a 1950s studio through a 405-line image orthicon, 320×240) and `scenes/sensor_test.ray` (a night
street through a CCD at ISO 800), at 240×160. `--size W H` writes them larger, and `--gallery`
also writes the gallery's comparisons beside them: the still life in color and on the
daguerreotype, a tintype, Verichrome, Super-XX and Kodachrome 25 (`emulsion_*`), Super-XX printed
neutral and toned in sepia, selenium and cyanotype (`tone_*`), the studio through each tube on 525
lines and the image orthicon on 405 (`tube_*`), and the street through a CCD and a CMOS sensor
(`sensor_*`). It needs only Python 3:

```sh
tools/make_emulsion_scenes.py
```

## `make_polaroid_scenes.py`

Writes the Polaroid test (2026-alpha-0.29.10), `scenes/polaroid_test.ray`: a birthday table on a
summer lawn (a cake and its candles on a checked cloth, balloons, a present, a picket fence)
through the folding SX-70 on its own film, the print forty years old, 132×160 with a 4×4
stratified sampler. `--size W` writes it W pixels wide (the height follows the print), and
`--gallery` also writes the same table through each Polaroid body on its own film, fresh
(`polaroid_swinger`, `polaroid_colorpack`, `polaroid_big_shot` a metre from the cake for its fixed
focus, `polaroid_sx70`), the SX-70 print forty years on and Polacolor fifty (`polaroid_sx70_aged`,
`polaroid_polacolor_aged`), a perfect print with no development marks (`polaroid_perfect`) and the
black and white pack films (`polaroid_type107`, `polaroid_type87`). It needs only Python 3:

```sh
tools/make_polaroid_scenes.py
```

## `make_historic_showcases.py`

Writes the polarizer test (2026-alpha-0.29.7), `scenes/polarizer_test.ray`: a mountain lake
from a bank under a high sun through a polarizer turned upright, 240×160, its mountains a
flat-shaded height field. `--gallery DIR` also writes into `DIR` the release's showcases, each
made with the 0.29 cameras, lenses, filters and emulsions in the manner of a famous picture
(`deep_focus`, `candlelight`, `moonrise`, `boulevard`, `tintype`, `helios`, `night_street`,
`studio`, `studio_d` (a junkyard on the BBC's Studio D floor in 1963, through the Pye Mk III on
405 lines), `control_room_vargr` (0.29.7's control room, laid out from Tony Farrell's measurements of the
set, written only with `--console DIR`: its console is Vargr's model, below; since 0.35 the
control room is `make_control_room.py`'s), and the lake on Kodachrome without and with the polarizer, `colorado` and
`colorado_polarizer`), and the polarizer comparison (`polarizer_none`, `polarizer_0`,
`polarizer_90`); `--size W` sets their width (default 960). Figures are plain mannequins, and
mountains are height fields of ridged noise split into forest, rock and snow by height. It needs
only Python 3:

```sh
tools/make_historic_showcases.py
```

## `make_control_room.py`

Writes the 1963 control room showcases (2026-alpha-0.35) into `OUT_DIR`, built from Tony
Farrell's research on the TARDIS Builders forum (his blueprints of the BBC's set, with the
principal control dimensions from Chris Petts), with no outside model: the console at his
dimensions (84 in across its corners, 42 in high, the plinth, skirt, rim, six sloping panels, the
dividing fins, the collar and the Perspex column with the column's workings inside), every control
on the six panels where his panel drawings put it and at their sizes (ping-pong lamps under chrome
hoods, red Wipac lamps in ring surrounds, the main levers with scalloped knobs, rows of secondary
levers, chrome levers, slide switches, the fast return switch, the red box, the meters with their
scales, the radiation meter, ventilation grilles, toggles and pointer knobs, black styrene strips
and domed screws) in the BBC's TX23 pale moss green, and the room from his floor plan (the fault
locator's bays with their downlighters and the scanner, the two columns, both hexagonal floor
plates, the canopy, the photo blow-up wall, the 3D roundel walls, the partitions and the doors).
`control_room` is the set on 405 lines through the Pye Mk III, `control_room_color` the same set
in color on Ektachrome, and `console_panels` the console close up over panels 4, 5 and 6;
`--size W` sets their width (default 960), `--quick` one ray a pixel for checking a layout. The
expanded metal and perforated grilles are two small pictures it draws beside the scenes. It needs
only Python 3:

```sh
tools/make_control_room.py OUT_DIR
```

## `assemble_vargr_console.py`

Sets together the 1963 parts of Vargr's "Sixties Tardis Console"
(https://www.thingiverse.com/thing:3025272, CC BY-NC) as OBJ files in Ray's frame, at full size
(the model is made for 5.5-inch figures, 1:12.74), for 0.29.7's control room showcase. The model is
not part of Ray and not in the repository: download its STL files yourself, and keep what you
render with it non-commercial and credited to Vargr. It needs only Python 3:

```sh
tools/assemble_vargr_console.py DOWNLOADED_STL_DIR models/vargr/assembled
tools/make_historic_showcases.py scenes --console models/vargr/assembled --gallery OUT_DIR
```

## `make_cloth_scene.py`

Writes the cloth test (2026-alpha-0.29.8), `scenes/cloth_test.ray`: a checked tablecloth dropped
over a round table, gold silk settled over a ball and a flag flying from a pole in a gusting wind,
each a `cloth` worked out as the scene loads, 160×120. `--size W H` writes it larger and `--grid N`
gives each cloth N masses across (default 36); `--satin` writes the gallery's dark blue satin
sheet over a ball instead. It needs only Python 3. The checked-in test scene carries its cloths'
baked points, so its reference render doesn't depend on how each compiler rounds (the simulation is
chaotic, and GCC 15 and Apple Clang bake a slightly different drape from GCC 13); bake it after
writing it:

```sh
tools/make_cloth_scene.py
build/raythrower scenes/cloth_test.ray --bake --save-json scenes/cloth_test.ray
```

## `cog.py`

Windowed reading of tiled, compressed GeoTIFFs (cloud-optimized GeoTIFFs: USGS 3DEP elevation
models, NAIP aerial imagery), imported by the landscape tools below. `GeoTiff(path)` reads only the
tiles a window needs (`window`, `sample`), LZW or Deflate with horizontal (including on floats) or
floating-point prediction, and places its pixels on the Earth: geographic (NAD83, WGS84) or UTM
(any zone, north or south). `utm_forward` and `local_to_latlon` convert positions. Needs numpy;
`tests/earth_tools_test.py` (the `earth_tools` test) checks it on synthetic files.

## `earth_terrain.py`

A terrestrial landscape mesh from one or more elevation models (2026-alpha-0.29.9):
`earth_terrain.py --dem FINE.tif [--dem COARSE.tif ...] --center LAT LON --radius METERS
--spacing METERS [--inner METERS] [--sector AZIMUTH HALF] [--curvature] [--datum METERS]
[--uv-extent METERS] --out mesh.glb`. Each point takes its height from the first model that has
it (so 1 m lidar where it covers, 1/3 arc-second elsewhere), in local meters about the center
(x east, y up, z north) less `--datum`, kept inside `--sector` (degrees east of north, plus or
minus a half width) when given, and dropped by d²(1 − 0.13)/2R for the Earth's curvature with
refraction. It writes glTF's own right-handed axes, so Ray's reader (which negates z) puts north
at +z. Needs numpy.

## `earth_ortho.py`

A texture for an `earth_terrain.py` mesh from aerial imagery: `earth_ortho.py --image NAIP.tif
[--image ...] --center LAT LON --extent METERS --size PIXELS --out texture.png [--nir nir.png]
[--dem DEM.tif ... --deshadow]`. It mosaics the images onto the square ±extent about the center,
north up. `--deshadow` lifts the photograph's shadows (whose sun is not the scene's): shadow is
found from color, then each shadowed pixel's colors are matched to the sunlit ones' within
elevation bands (forest, the zone above timberline, snow and rock). `--nir` writes the
near-infrared band, which says where the leaves are. Needs numpy.

## `make_tree.py`

Grows trees by recursive branching (an L-system tree): `make_tree.py --species NAME --out
TREE.glb [--seed N]` writes `TREE_trunk.glb` and `TREE_crown.glb` (and `TREE_tips.glb` where the
new growth is its own color), 1 unit tall, for instances to scale. A branch is a run of short
segments that bends toward the sky or the ground (tropism) and splits into shorter, thinner
children (their areas summing to the parent's, the da Vinci rule) until it is too small, where it
leafs. The species differ only in their numbers: `oak`, `birch`, `willow` (drooping whips),
`pine` and `spruce` (Engelmann: a leader with drooping whorls), `aspen` (a straight central leader
keeping 0.9 of its length a step, a bare lower half, sparse narrow limbs and small round leaves at
the tips) and `blue_spruce` (strict yearly whorls of 4–6 flat branches from the ground up,
fronds split ±25°, bottle-brush needles with silvery-blue tips), `shrub` (several stems from
the ground) and `grass` (a tuft of arching blades). `--list` prints them. Needs numpy.

## `make_sky_hdr.py`

A physically based HDR sky for an `environment` (2026-alpha-0.29.9): `make_sky_hdr.py --sun
AZIMUTH ELEVATION --out sky.hdr [--turbidity T] [--altitude METERS] [--clouds COVER] [--size W]
[--scale S] [--tint R G B] [--sky-elevation E]`. The sky's color in every direction is Preetham, Shirley and Smits's analytic daylight
model (SIGGRAPH 1999) for the sun's place and the air's turbidity (2 very clear, 3 clear, 6 hazy),
the air thinned for `--altitude`; the sun is a 0.53° disc as bright as the sun, its color worked
out from its path through the air (Rayleigh scattering and haze over Kasten and Young's air mass),
gold, then orange and red as it sinks. A sun below 30° also warms the sky round it and along the
horizon and raises the pink Belt of Venus opposite it, which Preetham's fit leaves out. `--clouds` (0 to
1) adds fair-weather cumulus 2 km up, lit in the sun's color on its side, gray beneath, and fading into the haze
toward the horizon. `--tint` (2026-alpha-0.29.9.1) multiplies every color, to warm or cool the whole sky past
the model, and `--sky-elevation E` draws the sky (its light everywhere, the low sun's glow, the
clouds) as it is with the sun E° up, keeping the disc where `--sun` puts it and the true sky's
brightness scale, so the sky is as deep as a lower sun's. It writes an equirectangular run-length encoded Radiance HDR laid out as Ray's image
environment reads it (azimuth east of north, north in the middle); give the scene a `directional`
light along the sun too. Needs numpy.

## `make_maroon_bells.py`

Builds the Maroon Bells scene (2026-alpha-0.29.9), `models/maroon/maroon_bells.ray`, from public
data: `make_maroon_bells.py [--data models/maroon] [--size W H] [--samples N] [--steps
terrain,ortho,trees,sky,scene] [--parts near,far] [--camera pinhole,fielder,adams]`. The ground near the lake (1.5 km at 2 m, from 1 m
lidar) and the mountains (10 km at 10 m), textured from 2013 NAIP imagery with its shadows lifted;
about 77,000 instances of five Engelmann spruce and five aspens from `make_tree.py`, planted where
the imagery shows forest out to 4.5 km (each its own height and width, through the instance's
per-axis scale, tilted up to 3°, one in seven a young tree), and about 47,000 grass tufts and 800 shrubs on the meadow round the
camera, each turned at random, the aspens in early October's bright yellow and gold, their thin leaves (and the grass blades) glowing a little in their own shade; the camera on
the north shore's meadow with the lake on the left and the Bells centered; a low sunrise sun
(13° up at azimuth 92°, where the east ridge dips) lighting the peaks and the valley floor in gold
and rose, warmer than the physics gives; an HDR sky from `make_sky_hdr.py` with fair-weather
cumulus, drawn as for a sun 4.5° up (`--sky-elevation`) and warmed with its `--tint`, and dimmer,
mauve air, so the lit peaks stand out against it; one bounce of light; a thin haze and a
still lake. `--camera` picks which scenes it writes: the pinhole (`maroon_bells.ray`), a 4×5
landscape kit like John Fielder's (`maroon_bells_fielder.ray`: the `view-4x5` body with the
`plasmat-150mm` at f/32 on `velvia-50`, 2.25 m up) and Ansel Adams's 8×10 (`maroon_bells_adams.ray`: the
`view-8x10` body's Cooke Series XV at f/64, a `wratten-15` filter, `super-xx` at ASA 64, toned
`selenium`, from 3.5 m up as from the platform on his car's roof); the view cameras' images are 5:4, as their sheets are. The data (about 1.5 GB) goes in
`models/maroon/`, which is never committed:

| File | From |
|------|------|
| `USGS_1M_13_x33y433_CO_SanLuisJuanMiguel_2020_D20.tif` | [USGS 3DEP 1 m](https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/1m/Projects/CO_SanLuisJuanMiguel_2020_D20/TIFF/) |
| `USGS_1M_13_x32y433_CO_WestCentral_2019_A19.tif`, `..._x32y434_...` | [USGS 3DEP 1 m](https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/1m/Projects/CO_WestCentral_2019_A19/TIFF/) |
| `USGS_13_n40w107_20260323.tif`, `USGS_13_n40w108_20261109.tif` | [USGS 3DEP 1/3 arc-second](https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/historical/) (`historical/n40w107/`, `historical/n40w108/`) |
| `m_3910657_{nw,sw,ne}_13_1_20130925.tif`, `m_3910764_{ne,se}_13_1_20130925.tif` | USDA NAIP 2013, through [The National Map](https://apps.nationalmap.gov/downloader/) |

All of it is public domain. Render it with `build/raythrower models/maroon/maroon_bells.ray -N16
--png maroon.png`.

## `publish_gallery_web.sh`

Publishes the release gallery to https://naujok.com/jeff/ray/: copies `docs/gallery/index.html`,
`gallery.css`, `gallery.js`, the version pages in `versions/`, the brag gallery and every image they
use (their `../images/` links rewritten to `docs-images/`) onto the content
volume of the site's `naujok-web` deployment on the Kubernetes cluster, through `kubectl` on a
cluster node over SSH (Eratosthenes by default; pass another host), and swaps the new copy in
whole. Run it after each release:

```sh
tools/publish_gallery_web.sh
```

## `make_instances_scene.py`

Writes `scenes/models/rock.obj`, a lumpy boulder, and `scenes/instances_test.ray`, which keeps it
and `ring.obj` in its `prototypes` and draws thirty rocks and three rings with `instance` objects,
each placed by a seeded random number generator, a few in materials of their own. It needs only
Python 3, and writes the same files every time:

```sh
tools/make_instances_scene.py
```

## `make_shape_scenes.py`

Writes `scenes/lathe_test.ray` and `scenes/extrusion_test.ray` from `shapes_test.ray`'s settings
(camera, lights, floor): chess pieces, a goblet, a vase and a cut orange turned on a lathe, and a
tapered star, a twisted column, a beveled frame, a spring, a closed loop and a rail. The star's
points, the spring's helix and the loop are worked out here. It needs only Python 3; re-save each
scene with `raythrower` afterwards so it is written the way Ray writes scenes:

```sh
tools/make_shape_scenes.py
build/raythrower scenes/lathe_test.ray --save-json scenes/lathe_test.ray
build/raythrower scenes/extrusion_test.ray --save-json scenes/extrusion_test.ray
```

## `make_math_scenes.py`

Writes `scenes/implicit_test.ray`, `scenes/blob_test.ray` and `scenes/fractal_test.ray` from
`shapes_test.ray`'s settings: implicit surfaces (a sphere's formula, a gyroid cut to a ball by a csg,
Taubin's heart), metaballs (a melted cluster and a dented ball) and fractals (a mandelbulb, a Menger
sponge and a Sierpinski tetrahedron). It needs only Python 3; re-save each scene with `raythrower`
afterwards:

```sh
tools/make_math_scenes.py
build/raythrower scenes/implicit_test.ray --save-json scenes/implicit_test.ray
build/raythrower scenes/blob_test.ray --save-json scenes/blob_test.ray
build/raythrower scenes/fractal_test.ray --save-json scenes/fractal_test.ray
```

## `obj_to_ray.py`

Turns a Wavefront OBJ model into a Ray mesh object (JSON), ready to put in a scene's `objects`
list. It needs only Python 3.

```sh
tools/obj_to_ray.py model.obj [--flip] [--smooth] [--double-sided] [--weld] \
                              [--scale S] [--translate X Y Z] > mesh.json
```

| Option | Meaning |
|--------|---------|
| `--flip` | Reverse each face's corners. Ray takes a face's front to be the side (V2 − V1) × (V3 − V2) points to, the rule OBJ files are made for, so this is only for the occasional model wound the other way. |
| `--smooth` | Shade as a smooth surface (per-vertex normals) rather than flat facets |
| `--double-sided` | Let faces be hit from behind, for open models you can see into |
| `--weld` | Merge vertices at the same position. Many models repeat vertices along the seams between their parts, which leaves visible seams in smooth shading. |
| `--scale`, `--translate` | Move the model into place |

Only vertices and faces are read; polygons are split into triangles. `raythrower --save` tidies the
layout of a scene the mesh has been pasted into. `scenes/teapot.ray` was made with
`--smooth --double-sided --weld`.

## `make_gallery_md.py`

Writes the release gallery as Markdown that GitHub renders: `docs/gallery/README.md`, from the
`TORTURE`, `VERSIONS` and `PLANNED` lists in `docs/gallery/index.html`, and
`docs/gallery/versions/<version>.md` for each version, from the releases (JSON) in its
`versions/<version>.html`:

```sh
tools/make_gallery_md.py [docs/gallery]
```

Run it after adding a release to the gallery.

## `fetch_mcguire_models.sh` and `make_mcguire_scenes.py`

Showcase scenes from Morgan McGuire's [Computer Graphics Archive](https://casual-effects.com/data)
(2026-alpha-0.33.2). The archive's scenes are not in git: only Ray's renders go in the gallery,
each credited as its license asks. `fetch_mcguire_models.sh` downloads them from the archive into
`models/mcguire/<scene>/` (all of them, or the ones named), and `make_mcguire_scenes.py` writes
`scenes/mcguire_<scene>.ray`:

```sh
sh tools/fetch_mcguire_models.sh
python3 tools/make_mcguire_scenes.py [--size 1920x1080] [breakfast_room sponza ...]
raythrower scenes/mcguire_sponza.ray --png sponza.png
```

Ray reads OBJ geometry, texture coordinates and normals itself, but not MTL materials, so the
script splits each scene's OBJ by its `usemtl` lines into one OBJ a material
(`models/mcguire/<scene>/ray/`, still OBJ; `mcguire_obj.py` does the splitting and reads the MTL
files), and each part becomes a mesh. Its materials come from its MTL entry (`Kd` or `map_Kd` as
a `pbr` color, `Ns` and `Ks` as its roughness, a black `Kd` under a bright `Ks` as a metal, `Ke` as
a `glow` that lights the scene, a low `d` as glass, `map_bump` as a height bump map), or are chosen
by hand for the parts the MTL says too little about: chrome and gold, glass, car paint under a clear
coat, skin. The OBJ files are right-handed and Ray's scenes left-handed, so every scene is mirrored
in z. Ray has no alpha cut-outs, so parts drawn through an alpha mask (Sponza's plants, thorns and
chains) are left out. A scene's split is redone only when its OBJ is newer than it.

The fetch script also downloads scenes no showcase uses yet (Erato, the Mori knob, the conference
room, the bedroom, Lost Empire, Sibenik, the hairball, the road bike, Serapis) for later ones.
