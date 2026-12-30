# Ray roadmap

What comes next, release by release. Each item says why it's worth doing and roughly what it
costs: **S** about a day, **M** about a release, **L** several releases. Items marked
**changes images** alter rendered output, which touches the ray tracing logic that `CLAUDE.md`
asks to be changed only on request; they are listed here as that request, item by item, once a
release takes them up. Items not so marked keep every image byte for byte the same.

The same plan, in short, is the "Coming releases" list in the [release gallery](gallery/README.md).
These steps came from a survey of the feature set at 2026-alpha-0.22.1 (2026-12-01). Each release
adds at most two items, so each stays small enough to test, render and review on its own. The
order follows the survey's priorities, with items that build on each other kept together (the
denoiser after OpenEXR output, which carries its passes; animation after instancing).

## 2026-alpha-0.23: lights (released 2026-12-01)

*Done: both items shipped in 2026-alpha-0.23 (see `CHANGELOG.md`). Weighted light sampling is the
`settings.lightSampling` setting; only the torture test uses it, and the full-size torture test
fell to 16,420 CPU-seconds.*

0.22 made every glowing object a light, and seven rays in ten are already shadow rays (see the
ray counts in [`performance.md`](performance.md)); the full-size torture test took 31,127
CPU-seconds at 0.22.1. Scenes with more neon will only cost more, so this release makes lights
cheaper, in this order:

1. **Skip shadow rays a light can't use.** A point outside a spot light's cone, or facing away
   from a light, still casts its shadow ray today. Skipping it when the light's contribution is
   zero leaves every image the same. *S, images unchanged.* `performance.md` names it the
   obvious next step.
2. **Many-light sampling.** Instead of one shadow ray to every light from every shaded point,
   choose the lights to sample by how much each is likely to add (its power, distance and
   angle, with a light tree or weighted choice for scenes with many glowing objects), so a
   scene full of glow and neon costs little more than one with a few lamps. *M, changes images*
   (noise moves; brightness stays the same on average). Measure it on the torture test and
   `glow_test.ray` with `--stats`, and keep a setting that traces every light as today.

## 2026-alpha-0.24: faster bounce light and lathes (released 2026-12-01)

*Done: both items shipped in 2026-alpha-0.24 (see `CHANGELOG.md`). The lathe change turned out to
leave every image byte for byte the same; the bounce-light change moves noise only.*

1. **Bounding boxes instead of spheres for the nearby-objects test of bounce light.** Long objects
   such as the mirror wall count as all around any point inside their bounding sphere, and that
   drives most of the bounce-light cost. *M, changes images.*
2. **An earlier stop for the lathe root finder.** Still the largest single cost in the torture
   test. *M, changes images.*

## 2026-alpha-0.25: texture filtering, and render cost (released 2026-12-02)

*Done: both items shipped in 2026-alpha-0.25 (see `CHANGELOG.md`). Texture filtering is the
`settings.textureFiltering` setting, a ray cone rather than full ray differentials; only the
torture test and the new filtering test use it, so every other image is unchanged. The ray-count
check runs on pico-dev with the torture render, not in CI: the runners must not render the torture
test.*

1. **Texture filtering and mipmaps, from ray differentials.** Fine textures such as the LROC
   albedo and the checkered floor alias in the distance. *M, changes images.*
2. **Track render cost in CI.** Compare the small torture render's `--stats-json` ray counts
   against the last release, so a change that costs more rays shows in its pull request. *S.*

## 2026-alpha-0.26: motion blur and OpenEXR (released 2026-12-05)

*Done: both items shipped in 2026-alpha-0.26 (see `CHANGELOG.md`). Objects move inside a `moving`
object, copied at evenly spaced times in the shutter, so shading stays exact; meshes can't move
yet. The camera can `move`. `--exr` writes the passes from engines as well as threads.*

1. **Motion blur.** The Apollo cameras already have shutter speeds; objects (and the camera) would
   take a motion over the shutter's time. *M, changes images.*
2. **OpenEXR output, with albedo, normal and depth passes as layers.** The next step after
   Radiance HDR, and what the denoiser reads. *S to M.*

## 2026-alpha-0.27: a denoiser, and resumable renders (released 2026-12-06)

*Done: both items shipped in 2026-alpha-0.27 (see `CHANGELOG.md`). The denoiser is Ray's own, an
edge-avoiding wavelet filter guided by the passes (the camera's `denoise`); Intel Open Image
Denoise could still be added as an option. Checkpoints are `raythrower --checkpoint <file>`; a
resumed render matches one traced in one go byte for byte.*

1. **A denoiser.** Ray's own or an optional Intel Open Image Denoise, guided by 0.26's passes, so
   a render needs fewer rays a pixel for the same quality. *M.*
2. **Checkpoint and resume long renders.** Save finished tiles, so an hour-long torture render
   survives a crash or a restart. *M.*

## 2026-alpha-0.27.1: engines that hang (released 2026-12-06)

*Done: both items shipped in 2026-alpha-0.27.1 (see `CHANGELOG.md`). The heartbeat is a small
message both ways (`MESSAGE_HEARTBEAT`), sent by a thread of its own on each side, so it works the
same on every platform without TCP keepalive's system settings.*

A point release on 0.27, since it makes long renders survive trouble too. Today the master learns
an engine is gone only when its connection closes. An engine that hangs, or a machine that drops
off the network, without closing its socket keeps its tile forever, and the render never finishes.
A message broker such as NATS JetStream would redeliver such a tile, but it would add a server to
run and a new C dependency, and the master would still hold the image; these two changes give the
same result on the direct connection:

1. **A time limit on each tile.** A tile whose pixels don't come back in time (a generous multiple
   of how long tiles have been taking) goes to another engine; the master already ignores pixels
   for a tile it no longer expects from that engine. *S, images unchanged.*
2. **A heartbeat.** TCP keepalive, or a small message both ways when the line is quiet, so the
   master drops an engine that stops answering and hands its tiles to the others. *S, images
   unchanged;* a new message bumps `RAY_WIRE_VERSION`. Test it in `engine_churn` with an engine
   that stops without disconnecting.

## 2026-alpha-0.28: layered materials and glTF materials (released 2026-12-06)

*Done: both items shipped in 2026-alpha-0.28 (see `CHANGELOG.md`). Layers are the `layered`
material (a `coat`, `sheen` and `film` over any `base` materials; the film's colors from real
interference at 32 wavelengths); glTF's metallic-roughness model is the `pbr` material, and a mesh's
`modelMaterials` builds a model's materials from its file, its clearcoat, sheen and iridescence
extensions included. glTF's occlusion and transmission, alpha and `KHR_texture_transform` are not
read yet.*

1. **Layered materials: clear coat, sheen and thin-film iridescence.** Car paint, velvet, soap
   bubbles and oil slicks. *M, changes images (only in scenes that use them).*
2. **Fuller glTF materials.** Metallic-roughness, normal maps, and emissive mapped to `glow`, so
   models arrive looking as their authors made them. *M.*

## 2026-alpha-0.28.1: model showcases (released 2026-12-06)

*Done, asked for after 0.28: four showcase scenes of public-domain (CC0) glTF models from the
Khronos sample set in their own materials, rendered at 3840×2160 (`scenes/showcase_*.ray`, written
by `tools/make_model_showcases.py`). Making them showed what glTF reading still lacks:
transmission (the toy car's glass is dressed by hand), alpha and `KHR_texture_transform` (the
chair's velvet tiles at the wrong scale), and a light can't shine out of a model's solid glass (the
lantern's flame is four small lights round its head).*

## 2026-alpha-0.29: instancing and lighter scene transfer (released 2026-12-06)

*Done: both items shipped in 2026-alpha-0.29 (see `CHANGELOG.md`). Instancing is the `instance`
object, which copies a named mesh (kept in the scene's new `prototypes`, or among its objects) with
its own placement and, if it gives them, materials; the copy turns rays into the mesh's frame, so
it costs no faces or tree of its own. Large files now travel beside a task's copy of the scene, to
threads and engines alike, as raw data an engine keeps by hash: Benchy over three engines traces
in 2.1 s instead of 5.0 s. An instance's scale is the same along every axis, an instance can't move
in a `moving` object yet, and the editor doesn't list the prototypes.*

1. **Instancing.** One mesh drawn many times, each copy with its own transform and materials,
   costing its memory once: rock fields and crowds. An `include` copies its contents today. *M.*
2. **Send large embedded files to engines outside SJSON.** Encoding the scene takes about 2.4 s
   for Benchy before any engine starts. *M.*

## 2026-alpha-0.29.1 to 0.29.10: historic optics, cloth, Colorado, and Polaroids

Asked for on 2026-12-06: historic cinema and still lenses, the large-format lenses of Ansel Adams
and John Fielder, camera bodies where the film's place behind the lens changes the picture, lens
filters with real spectral responses, and emulsions from digital sensors back to the
daguerreotype, and (added 2026-12-07) the tube television cameras of the 1950s and 60s. The research, sources and open questions are in
[issue #20](https://github.com/jnaujok/Ray/issues/20). It is split into seven point releases, two
items each, every one opt-in: no existing scene or reference render changes. An eighth, 0.29.8,
adds cloth (asked for on 2026-12-07), a ninth, 0.29.9, makes the classic Maroon Bells view in John
Fielder's manner from real terrain and imagery, and a tenth, 0.29.10, Polaroid instant film and its
cameras (both asked for on 2026-12-08). The 1963 console's panels, asked for the same day, have
a release of their own, 0.35, until the forum's pictures can be fetched.

- **0.29.1: historic lenses I and aperture blades** *(released 2026-12-07: sixteen lenses, three
  of them their patents' own examples and the rest reconstructions, a Schott glass catalogue and
  bladed irises; see `CHANGELOG.md`)*. Bladed stops (polygonal bokeh), and the
  spherical historic prescriptions written by a new `tools/historic_lenses.py` with a real glass
  catalog: Petzval 1840, Chevalier 1839, Cooke Speed Panchro, Sonnar 50/1.5, Biotar 58/2 (the
  Helios 44-2), Helios 40 85/1.5, both Nikkor 105/2.5 designs, Summicron 35/2 (1958), Super Baltar,
  Planar 50/0.7, Cooke Series XV, Goerz Artar, Zeiss Protar. *M.*
- **0.29.2: aspherics, and coatings and flare** *(released 2026-12-07: aspheric surfaces, the Noctilux f/1.2 from its patent and three aspheric reconstructions, coatings, T-stops and traced ghosts; see `CHANGELOG.md`)*. Aspheric surfaces (the Noctilux 50/1.2 and 0.95,
  the Canon K35 set); per-surface coatings as T-stop loss, veiling glare and optional ghosts
  (uncoated against coated, as on *Citizen Kane*). *M to L.*
- **0.29.3: anamorphic** *(released 2026-12-07: cylindrical surfaces, a pupil grid for
  anamorphic lenses, the Kowa-style 2× anamorphic focusing both its planes, the Kollmorgen 0.73×
  adapter, and the picture unsqueezed on output; see `CHANGELOG.md`)*. Cylindrical surfaces and exit-pupil tables over the whole sensor
  instead of rings; the Kowa 2× and front afocal attachments (the Planar 0.7's Kollmorgen
  adapter), desqueezed on output. *M to L.*
- **0.29.4: camera bodies and movements** *(released 2026-12-07: front rise, shift, tilt and swing
  and back tilt and swing, bellows extension and factor, curved film, the image circle, seven
  historic bodies with the room their shutters need, mirror-image positives and lens-stop
  exposure; the view-camera bodies use the large-format lenses already built in, with no new
  prescriptions, and back rise and shift are left out as the same as the front's; see
  `CHANGELOG.md`)*. Shift, rise and fall, tilt and swing at either standard
  (Scheimpflug), bellows extension, image-circle coverage, curved film; bodies with their formats
  and flange distances (the Mitchell BNC, modified for the Planar 0.7's rear element 4 mm from the
  film, Leica M3, view cameras, the Giroux daguerreotype camera, an image orthicon studio
  camera), mirror-image direct positives, the large-format lenses, and exposure from the real
  T-stop and bellows factor. *M to L.*
- **0.29.5: the spectral path and filters** *(released 2026-12-07: light spectra for lights,
  glows and neon tubes, a white balance, the matrix and spectral camera modes, 63 Wratten and
  Schott filters modeled from their published edges, ND and conversion filters, filter factors, a rear
  gelatin or glass traced as a plate in the lens, star and diffusion filters; a light's spectrum
  gives it a color rather than being traced through the scene, which waits for spectral
  shading; see `CHANGELOG.md`)*. Light spectra, RGB-to-spectrum upsampling, and a
  matrix mode (free) and a spectral mode for the camera; Wratten, Schott, ND and color-balancing
  filters with filter factors, a filter behind the lens traced as a plate, diffusion and star
  filters. *L.*
- **0.29.6: emulsions, tube cameras and digital sensors** *(released 2026-12-07: spectral
  sensitivities for nine new stocks from the daguerreotype to Kodachrome 25, plate and print
  tones, development and reciprocity failure; the image orthicon, vidicon and Plumbicon on 405,
  525, 625 and 819 lines with bandwidth and aperture correction; CCD and CMOS sensors with Bayer
  demosaicing, noise, blooming and smear. The vidicon's lag, the Plumbicon's comet tails and the
  difference between interlaced fields need moving pictures, so they wait for 0.30's animation;
  see `CHANGELOG.md`)*. Spectral sensitivities and curves for
  the daguerreotype, wet collodion (ambrotype, tintype), dry plates, orthochromatic, panchromatic
  and color stocks; development, printing and reciprocity failure. Electronic pickups: 1950s and
  60s television tubes (the image orthicon's knee, dark halo round highlights and noisy shadows,
  the vidicon's 0.65 gamma and lag, the Plumbicon's comet tails) with interlaced 405, 525 or
  625-line scan, bandwidth blur and aperture correction; CCD and CMOS with Bayer filters and
  blooming. *L.*
- **0.29.7: a polarizer, and showcases** *(released 2026-12-07: a `polarizer` filter worked out
  where light is polarized, in reflections off dielectrics (Fresnel's s and p) and in the clear
  sky (Rayleigh, from the environment's `sun` or the first directional light); eleven showcases,
  two through the BBC's 1963 Pye Mk III (`pye-mk3`, on 405 lines) and its Cooke Ortal turret,
  added at Jeffrey's request; and a fix for the faint rings stopped-down lenses drew.
  Light polarized and then reflected again, or seen through glass, is taken as unpolarized: a
  full Stokes-vector tracer would need every material to carry polarization; see
  `CHANGELOG.md`)*. A polarizing filter (s and p Fresnel, a Rayleigh sky),
  and showcase scenes in the manner of Kane's deep focus, Barry Lyndon's candlelight, an 8×10
  moonrise with a G filter, a Colorado 4×5 landscape, an 1840s daguerreotype, a tintype, a Helios
  swirl, an anamorphic night street, and a 1950s live studio set through an image orthicon. *M.*
- **0.29.8: cloth** *(released 2026-12-08: a `cloth` object of masses joined by structural,
  shear and bend springs with a strain limit, moved by gravity, drag against a gusting wind and
  pins, colliding with the scene's objects and itself, baked when the scene loads and sent baked
  to tasks and engines, saved baked with `raythrower --bake`; intermediate frames for motion blur
  wait for 0.30's animation; see `CHANGELOG.md`)*. A `cloth` object: a grid of masses joined by structural, shear and bend
  springs with a strain limit, integrated at a fixed step under gravity, wind (gusting from a
  noise texture), drag and pins, colliding with the scene's objects and itself, and baked once
  (when the scene loads or with `raythrower --bake`) into a smooth mesh that any material dresses.
  The baked vertices go with the scene to engines, so they never simulate; intermediate frames
  serve motion blur and 0.30's animation. *M to L.*
- **0.29.9: a Colorado landscape from real data** *(released 2026-12-08: the Maroon Bells from
  Maroon Lake, also through a 4×5 kit like Fielder's on a new Velvia 50 and Adams's 8×10 with his
  Cooke Series XV on Super-XX; see `CHANGELOG.md`)*. The classic view of the Maroon Bells across Maroon Lake (Jeffrey's
  choice; John Fielder himself passed it over for harder-to-reach places, so it is made in his
  manner rather than copied from a photograph of his), built from public data: the ground from USGS
  3DEP elevation models (1 m lidar near the lake, 1/3 arc-second for the mountains) read by a new
  windowed GeoTIFF reader, `tools/cog.py`, and meshed by `tools/earth_terrain.py`; colored from
  2013 NAIP aerial imagery with its shadows lifted (`tools/earth_ortho.py`); and planted with about
  77,000 instances of spruce, aspens, shrubs and grass grown by a recursive branching tree
  generator, `tools/make_tree.py`, where the imagery shows them. *M to L.*
- **0.29.10: Polaroid instant pictures** *(released 2026-12-08: five instant stocks with their
  frames, development marks and fading, four Polaroid bodies and reconstructions of their lenses;
  see `CHANGELOG.md`)*. The instant films and cameras of the 1960s and 70s, so
  their pictures can be recreated, faults and all: peel-apart pack film (Polacolor's muted,
  cyan-leaning color and black-and-white Type 107 and 87) and SX-70 integral film, with their
  narrow latitude, soft blacks, warm highlights, uneven development and reagent marks toward the
  edges, the white frame round the picture, and how the dyes fade and shift with age; and bodies
  and lenses for them: the Swinger's single plastic lens, the Colorpack's simple triplet, the
  Big Shot's fixed-focus portrait lens and the folding SX-70's glass lens with its mirror. The
  films' published curves and the lenses' designs are to be researched; where none is published,
  the release says what is a reconstruction. *M.*

**No torture render in 0.29.x** (Jeffrey, 2026-12-07): each of these releases renders a sample
scene of what it adds, with a cross-section of the lens, camera and film, instead of the
full-size torture test; 0.29.8 renders a sample cloth scene, 0.29.9 the Colorado landscape, and 0.29.10 Polaroids.

## 2026-alpha-0.29.11: a multithreaded rayengine (released 2026-12-08)

*Done: both items shipped in 2026-alpha-0.29.11 (see `CHANGELOG.md`). `rayengine -N` runs one
task a CPU by default; objects keep what they remember between hit and shade per thread
(`TPerThread`), and `CScene::PrepareToTrace` builds every lazy cache first. The Maroon Bells take
4.8 GB in one 32-thread engine on Eratosthenes, where 32 single engines would have needed some
155 GB; the full-size render across Eratosthenes and pico-dev matched threads bit for bit.
Measured against 32 engines on one node by working out a copy's cost (1.9 GB) rather than running
them, which would not fit. Asked for next: a parallel scene build, 0.29.12.*

Asked for on 2026-12-08. Each `rayengine` process runs one tracing task and builds its own copy of
the scene, so using every core of a machine means starting one engine per core, each holding the
whole scene. The Maroon Bells scene is about 5 GB, so Eratosthenes, cluster01 and cluster02 (32
cores each) can't run 32 engines, and most of their cores sit idle on the big scenes.

*History.* The engine has never been multithreaded: the 1997 engine was a PVM worker running one
task, and every `rayengine` since the 2026 port has been one `CSocketTaskSlave`. What runs several
tasks in one process is `raythrower`'s own thread mode (`-N`, and the 1997 `Ray.exe`'s thread task
master before it), and even there each thread builds its own copy of the scene from its JSON
(`CThreadTaskMaster::SceneToTask`); only decoded images and the large files are shared.

1. **Threads in one engine.** `rayengine -N<count>` (default: one per CPU) runs that many tracing
   tasks over its one connection: the engine asks the master for as many tiles as it has idle
   tasks and sends each tile's pixels back as it finishes, and one heartbeat thread speaks for all
   of them. The master counts the engine's tasks (its hello says how many), so `-N` on the master
   and `--tile-limit` work per task, and a dropped engine gives back every tile it held. Images
   must stay byte for byte the same as threads and single-task engines: the `network_*` tests
   compare a threaded engine against both. Bumps `RAY_WIRE_VERSION`. *M.*
2. **One scene for all of an engine's tasks.** The engine reads the scene once and its tasks
   trace that one copy, so memory no longer grows with the thread count. This needs everything a
   trace touches to be read-only or per task: per-ray scratch, counters (`CRayCounts`), the
   samplers' and lights' random state, and any cache built lazily during a trace move into the
   task (a `CTileTracer`-owned context), and lazily built caches are built before tracing starts.
   `raythrower`'s thread mode then shares its scene the same way, which a ThreadSanitizer run of
   the suite checks. Measured on the Maroon Bells: memory and time for one 32-thread engine
   against 32 engines on one cluster node. *M.*

## 2026-alpha-0.29.11.1: the hit on the ray (released 2026-12-08)

*Done: shipped in 2026-alpha-0.29.11.1 (see `CHANGELOG.md`). Each ray carries a fixed table of 8
hit records (`SRayHit`); an object records one only when its `Intersect` finds a nearer hit, so
nested objects' records come before the outer one's and the nearest hit's are always the newest.
Point queries with no ray read the ray being shaded (`CRay::Shading`). `TPerThread` and
`PerThread.h` are gone; every image is byte for byte the same.*

Asked for on 2026-12-08. What an object remembers between `Intersect` and `Shade` (a mesh's face,
a csg's part, whether it is flipped and its materials) only matters to the ray being traced, so it
belongs on the ray, not in a `TPerThread` for each object.

1. **A hit stack on the ray.** A small fixed-size stack (no allocation) on the ray: an object
   pushes an entry (object, part, face, flags) as it tests a part and pops it as it leaves, since
   objects nest (a mesh inside a csg inside a moving object); when a hit is nearer than the best so
   far, the stack is kept as the best hit's, so a farther object tested later can't overwrite it.
   `Shade` reads its entry from there. `Intersect` stops taking the ray read-only, in every object
   class, and `TPerThread` goes. Images stay byte for byte the same. *M, images unchanged.*

## 2026-alpha-0.29.11.2: a pooled hit stack (released 2026-12-09)

*Done: shipped in 2026-alpha-0.29.11.2 (see `CHANGELOG.md`). The ray holds one pointer to a singly
linked stack of hit records, each a block of the thread's one-thread `CMemoryFixedHeap`; the
winner's records are relinked onto the ray, not copied. IASLib gained the one-thread heap with
inline block calls, per-thread blocks of object IDs, and `TList` node managers and `Splice` (used
by a first, doubly linked version). Every image is byte for byte the same.*

Asked for on 2026-12-08: a fixed table of 8 records spent about 540 bytes on every ray, most of
which carry none. Use IASLib's linked list with nodes from a fixed-size block service, so the ray
has only a head pointer while recording stays as quick as a static table. *S, images unchanged.*

## 2026-alpha-0.29.12: a parallel scene build (released 2026-12-10)

*Done: shipped in 2026-alpha-0.29.12 (see `CHANGELOG.md`). Meshes among the objects and prototypes
are read at once on every core; a mesh of 65,536 faces or more builds its tree a subtree to a core,
laid out as one thread lays it out; the threads' copy of the scene is read from its JSON tree, not
its text; IASLib writes numbers and codes SJSON faster. The Maroon Bells reaches its first pixel in
22.8 seconds with threads (45.1 before) and 55.6 with one engine (80.6). Images are byte for byte
the same. The scene's own tree and the instances were left on one thread: they took little of the
time.*

Asked for on 2026-12-08, after the Maroon Bells' distributed render. Reading and building a big
scene runs on one thread: the master takes about a minute of one core over the Maroon Bells, and
each engine about 33 seconds to decode it, while every other core waits.

1. **Build the scene on every core.** Find where the time goes (parsing the JSON, building meshes
   and their trees, the instances, the scene's tree), then build the independent parts in
   parallel: models and meshes read and tree'd at once, the scene's tree split by subtree. The
   scene must come out the same, so images stay byte for byte the same. *M, images unchanged.*

## 2026-alpha-0.29.13: a gallery page for each version (released 2026-12-10)

*Done: shipped in 2026-alpha-0.29.13 (see `CHANGELOG.md`). Each minor version has its own page in
`docs/gallery/versions/`, and the main page's menu loads one into itself, opening on the newest
(falling back to a frame where it can't fetch). The main page went from 98 KB to 17 KB and opens on
0.29's 17 releases rather than all 61. `make_gallery_md.py` writes a Markdown page per version,
and naujok.com and the claude.ai gallery are split the same way.*

Asked for on 2026-12-09. The release gallery is one long page holding every release, which is
slow to load, long to scroll, and slow to update on each release.

1. **One page per version.** Split the gallery into a page for each minor version (0.23, 0.24,
   ... 0.29.x and on), each holding that version's releases, torture image and changelog images.
   The main gallery page keeps the coming releases and a dropdown of versions; choosing one loads
   that version's page into the main page (a `div`), and it opens on the newest. A release then
   adds or edits only its own page and the dropdown's list. The naujok.com mirror gets the same
   pages, and the claude.ai gallery artifact follows as far as an artifact allows. *S to M,
   images unchanged.*

## 2026-alpha-0.30: animation, and engine status

*Done: both items shipped in 2026-alpha-0.30 (see `CHANGELOG.md`). The settings' `animation`
gives the frames; the camera's `keys` and the `animated` object move things by Catmull-Rom curves
(or straight lines, or steps) with easing, and a `shutter` blurs what moves within a frame. Meshes
can move now, as instances. `raythrower --frames` renders a run of frames, sending the scene to
engines once and only a frame number after; each engine steps its own copy, and stepped frames are
byte for byte the same as frames rendered alone. The master keeps each engine's tiles, rays and busy
seconds, prints them as a table at the end (and every few seconds with `--status`) and writes them
in `--stats-json`.*

1. **Animation.** A keyframed camera and objects, and a frame range to render. The engine farm
   suits frame sequences. *M to L.*
2. **Engine status in the master.** Tiles and rays per second for each engine, which a long
   animation render needs. *S to M.*

## 2026-alpha-0.31: the editor's "Not yet" list

*Done: both items shipped in 2026-alpha-0.31 (see `CHANGELOG.md`). Dragging the selected object
moves it over the floor (or up and down with Ctrl), as one change for undo, through whatever places
it in its JSON; the Add Object menu adds a csg, a mesh and text in a font you pick.*

1. **Moving objects by dragging them in the view.** Positions are edited in the properties today.
   *M.*
2. **Adding csgs, meshes and text from the menus.** Today another object is added and its JSON
   changed. *S.*

## 2026-alpha-0.32: uneven volumes and a Tranquility Base showcase

*Done: both items shipped in 2026-alpha-0.32 (see `CHANGELOG.md`). A haze's density can be a
texture, marched through a box or ellipsoid with soft edges, and a scene's `volumes` hold any number
beside its haze (smoke, clouds); `showcase_tranquility.ray` puts the Eagle, the flag, an astronaut
and the experiments on the LROC terrain, every asset public domain.*

1. **Uneven volumes.** Smoke and clouds whose density is a texture, marched like the glass
   volumes. Today's haze is uniform or thins with height. *L, changes images (only in scenes that
   use them).*
2. **A Tranquility Base showcase scene.** A large version of the 192×192 `tranquility_test.ray` on
   the LROC terrain with the Eagle. The licenses of any assets it adds must be checked first. *M.*

## 2026-alpha-0.33: caustics and subsurface scattering

*Done: both items shipped in 2026-alpha-0.33 (see `CHANGELOG.md`). `settings.caustics` sends
photons from each light through the scene's mirrors, metals and glass into a photon map that matte
surfaces gather from; the `subsurface` material spreads light under a surface by Burley's
normalized diffusion, found with probe rays through the object.*

1. **Real caustics, by photon mapping.** Today they are a projected `caustics` pattern. *L,
   changes images.*
2. **Subsurface scattering.** Wax, skin, jade and marble that light shines into. *L, changes
   images (only in scenes that use it).*

## 2026-alpha-0.33.1: the classic test models and the Cornell box

*Done in 2026-alpha-0.33.1 (see `CHANGELOG.md`). Ray reads PLY; `classic_test.ray` holds Spot,
Suzanne and the Utah teapot and `classic_scans.ray` the Stanford bunny, dragon, Happy Buddha and
armadillo (fetched by `tools/fetch_classic_models.sh`, Lucy with `--lucy`); `tools/make_cornell_scenes.py`
writes the Cornell box, its spheres, its caustic and the Naujok box. Left out for their licenses:
the Neues Museum's Nefertiti scan (CC BY-NC-SA) and Autodesk's Revit sample house.*

1. **The famous sample models** (added 2026-12-08, from
   [e-verse's list](https://e-verse.com/learn/famous-3d-sample-models/)): the Stanford bunny,
   dragon, Happy Buddha, armadillo and Lucy, the Utah teapot, Blender's Suzanne, the cow, the
   Nefertiti bust (from the Neues Museum's 2008 scan) and the Revit sample house. Each scanned one
   is shaded to look like the object that was scanned, matched to photographs of it, and each gets
   a small reference render. *M.*
2. **The Cornell box tests** ([Wikipedia](https://en.wikipedia.org/wiki/Cornell_box)): the
   standard box with its red and green walls and ceiling light, with the two blocks, with the
   mirror and glass spheres, and the caustic test (the glass sphere focusing the light on the
   floor), against the measured Cornell data where it exists. *M.*
3. **The Naujok box:** the Cornell box with a blue fourth wall behind the camera, which never
   appears directly: it shows only in the indirect light it throws and its reflections in the
   objects. *S.*

## 2026-alpha-0.33.2: scenes from McGuire's Computer Graphics Archive

*Done in 2026-alpha-0.33.2 (see `CHANGELOG.md`) for eight scenes: the breakfast room, Salle de
Bain, living room, fireplace room, Crytek Sponza, the BMW, the sports car and the LPS head, at
1920×1080, with no engine changes. The rest of the list below (San Miguel, Bistro, Rungholt and
the others, some fetched by `tools/fetch_mcguire_models.sh` already) is left for later showcases;
the scenes that lean on alpha-masked foliage (San Miguel, Bistro, the trees) wait for alpha
cut-outs in Ray.*

1. **Reference scenes rendered by Ray** (added 2026-12-08), from Morgan McGuire's
   [Computer Graphics Archive](https://casual-effects.com/data) (OBJ and PNG). The scenes are not
   added to the repository: only Ray's renders, at 2K, go into the gallery as showcase images, each
   credited as its license asks and the archive cited. Licenses as the archive gives them
   (checked 2026-12-08):
   - **Free to render and show (CC0, public domain or CC BY):** BMW, the clouds, the cube, the
     geodesics, the sphere, the teapot and the scrub pine (CC0 or public domain); Amazon
     Lumberyard Bistro, Erato, the road bike and the sports car (CC BY 4.0); the breakfast room,
     the Cornell box, Crytek Sponza, the fireplace room, the hairball, the holodeck, the living
     room, Lost Empire, the LPS head, the Mori knob, Rungholt, the Salle de Bain, San Miguel 2.0
     and Vokselia Spawn (CC BY 3.0); the Serapis bust (CC BY 2.0).
   - **Share-alike (the render shares the license):** the bedroom and the Hallwyl Museum gallery
     (CC BY-SA 4.0), the Indonesian statue (CC BY-SA 2.5).
   - **Credit required:** the conference room (Anat Grynberg and Greg Ward).
   - **Non-commercial or restricted, put back in at Jeffrey's request (2026-12-08; the gallery is
     non-commercial):** Dabrovic Sponza and Sibenik Cathedral (CC BY-NC), the white oak
     (CC BY-NC-SA), the Mitsuba knob (restricted), the power plant (a custom UNC license) and the
     horse chestnut (Xfrog's royalty-free terms). Each render's license and credit are shown with
     it in the gallery; the Stanford scans belong to 0.33.1.
   Each scene's materials are translated to Ray's (the OBJ's MTL files, with Ray's own glass,
   metals and lights where the scene calls for them). *M.*

## 2026-alpha-0.33.4: lens flare traced from the lights

*Done in 2026-alpha-0.33.4 (see `CHANGELOG.md`).*

1. **A physically real lens flare** (asked for 2026-12-11), shown on a real camera: every light
   in front of the camera traced forward through the lens's own surfaces to the film, its ghosts
   (each pair of reflecting surfaces, through thin-film coatings at a dozen wavelengths) and the
   veiling glare scattered by the barrel and the iris, at the light's true strength. Shown on the
   Nikon F2 with the 1971 Nikkor-P Auto 105 mm, uncoated, single-coated and multicoated. *L.*

## 2026-alpha-0.33.5: alpha cut-outs for foliage

*Done in 2026-alpha-0.33.5 (see `CHANGELOG.md`): a mesh's `cutout` (an image's alpha, luminance or
one color channel, and a cutoff) and glTF's `alphaMode` `MASK`, tested in the mesh's face test, so
every ray passes through a cut-away texel; `tools/make_mcguire_scenes.py` writes them from the MTL's
`map_d` or `map_Kd` alpha. San Miguel and the Bistro exterior are in the gallery.*

Added 2026-12-12 by Jeffrey (the plan is [issue #56](https://github.com/jnaujok/Ray/issues/56)),
so the McGuire scenes 0.33.2 left out can be rendered: San Miguel 2.0 and Amazon Lumberyard
Bistro model their leaves, fronds and plants as flat cards with a texture whose alpha (or an MTL
`map_d` mask) says where the leaf is, and Ray draws the whole card today.

1. **Masks from OBJ/MTL and glTF.** `map_d`, or the alpha of `map_Kd` when there is no `map_d`,
   and glTF's `alphaMode: MASK` with its `alphaCutoff`, written into a new cut-out setting of the
   scene's materials (blended transparency stays out). *S to M.*
2. **The alpha test in the mesh's face test and every any-hit ray.** A hit whose texel falls below
   the cutoff is rejected and traversal goes on behind it, through the BVH and 0.34's SIMD box
   tests, for camera, shadow, bounce, photon and subsurface rays, under both integrators, so leaves
   cast leaf-shaped shadows. *M, changes images (only in scenes with a mask).* Done when San
   Miguel and Bistro render at 1920×1080 with their foliage cut out and go into the gallery with
   their credits.

## 2026-alpha-0.34: a path tracer and SIMD

*Done in 2026-alpha-0.34 (see `CHANGELOG.md`): `settings.integrator` `"path"` and `raythrower
--integrator`; two-box SSE2/NEON tests in the scene's and meshes' trees, and an early miss in the
mesh face test, every image unchanged.*

1. **A path-tracing integrator as an option beside the present one.** Reference renders to check
   the present integrator against. *L.*
2. **SIMD traversal of the bounding volume hierarchy and its box tests.** A broad speedup with no
   visible change. *L.*

## 2026-alpha-0.34.1: an XPBD cloth solver

*Done in 2026-alpha-0.34.1 (see `CHANGELOG.md`): `"solver": "xpbd"` with compliances for the
threads and bends, dihedral (signed, by `atan2`) or isometric bending, substeps solved forward and
backward in turn, surface contacts held in every substep with Coulomb friction, and a hashed rumple
so a squeezed sheet buckles; the cloth test and a napkin in the torture test use it. Graph-colored
batches weren't needed: the solve stays on one thread, in a fixed order.*

*Fixed in 2026-alpha-0.34.2 (Jeffrey spotted it in the gallery's tablecloth): the table's sharp rim
showed through, since only the masses were kept off it; the spans between them are now lifted
clear too (`edgeContacts`).*

1. **Extended position-based dynamics for cloth** (added 2026-12-08; the plan is
   [issue #34](https://github.com/jnaujok/Ray/issues/34)), a second solver beside 0.29.8's:
   each constraint has a compliance (its stiffness in physical units) and a Lagrange multiplier,
   so stiffness no longer depends on the iterations or the step; distance constraints for the
   threads and dihedral-angle bending across each edge, which doesn't resist a squeeze in the
   plane as 0.29.8's distance springs do. It should let a tablecloth's hem bunch into folds
   instead of hanging in arches. Isometric bending and graph-colored batches (in a fixed order,
   so a bake stays deterministic) are options. *M.*

## 2026-alpha-0.35: the 1963 console's panels and the control room

*Done in 2026-alpha-0.35 (see `CHANGELOG.md`): `tools/make_control_room.py` builds the console at
Farrell's dimensions with every control of its six panels where his drawings put them, in color,
and the room from his floor plan, with no outside model; the control room on 405 lines, in color
and the console close up are in the gallery. The reference pictures stay out of the repository.*

1. **The 1963 console's panels and the control room revamp** (moved from 0.29.9 on 2026-12-08,
   while the forum's pictures can't be fetched). Proper colors and textures for the six control panels of
   the control room showcase's console, from Tony Farrell's research on the
   [tardisbuilders forum](https://tardisbuilders.com/index.php?threads/the-original-tardis-interior-blue-prints.4825/)
   (posts 3 and 4): the panels and fins in the BBC's TX23 pale moss green (Mylands' Silvan Green
   the likely paint), black styrene strips and domed black screws, bakelite knobs, 1.5-inch
   ping-pong lamps in their surrounds, red Wipac 267 lamps in ring surrounds, the large grey
   lever, the bank of five small levers, slide switches on finger plates (dummies on panel 2), the
   fast return and stasis switches, the main meters with Barry Ward's graphics, the ventilation
   grilles, and the Perspex column's bevelled top. The forum's pictures need a sign-in, so they
   come from Jeffrey once his forum account is approved; the full floor plan, when it comes, refines the room's layout. Like the
   console model, the panel pictures stay out of the repository. *M.*

## 2026-alpha-0.35.1: a lighter CI

*Done in 2026-alpha-0.35.1 (see `CHANGELOG.md`), added 2026-12-14 by Jeffrey:* CI renders six
scenes that between them use most of Ray (`RAY_CI_RENDERS` in `tests/CMakeLists.txt`, the torture
test at 160×120 among them) and every test that renders nothing; the other render tests are
labelled `extended` and run on pico-dev before each merge (`ctest --preset extended`).

## 2026-alpha-0.35.2: progressive refinement, coarse to fine

*Done in 2026-alpha-0.35.2 (see `CHANGELOG.md`): `CTaskMaster::SetProgressive` hands out each pass
as sparse tiles (a step and a skip on `STile`, wire version 15), draws each pixel's block as it
comes in, and calls `SetPassDone`'s callback after each pass; `ray-editor`'s Render view uses it in
place of its quick pass, and `raythrower --progressive <file>` opts in. Moved from 0.35.1 on
2026-12-14, when 0.35.1 went to the lighter CI.*

Added 2026-12-11 by Jeffrey, for the Unreal Engine renderer (0.36), so a user sees the whole
picture at once, blurry, and watches it sharpen, rather than watching it fill in from the top.

1. **Passes from coarse to fine.** Instead of finishing tiles top-down, the render first traces
   one pixel in every 16×16 block and draws the block filled with that pixel's color, then one in
   every 8×8 (only the pixels not traced yet: three of each four), then 4×4, 2×2 and finally every
   pixel, each pass sharpening the picture already shown. A pass is handed out as tiles like
   today, so threads and engines share it. Each pixel is traced once, with its full sampler, so
   the last pass leaves the image byte for byte as a top-down render makes it (the sampler's
   randomness is keyed to the pixel, not the order). *M.*
2. **Showing the passes.** A callback in the core (what the 0.36 Unreal pass draws from) after
   each pass with the current blocky image; `ray-editor`'s Render view shows the passes in place
   of its quarter-size quick pass. *S to M.*
3. **Only where someone is watching.** Progressive is the default only when the render goes to a
   visible window (the editor's view, Unreal's viewport); headless renders (`raythrower`,
   engines, batch and Movie Render Queue output) keep today's top-down tiles, and
   `raythrower --progressive <file>` opts in, rewriting a preview image after each pass.

## 2026-alpha-0.36.1 to 0.36.5: Ray in Unreal Engine's Movie Render Queue

Ray-UE, an offline Movie Render Queue (MRQ) render pass for Unreal Engine 5 (added 2026-12-08;
the plan is [issue #22](https://github.com/jnaujok/Ray/issues/22)), in five steps that follow the
issue's phases. No live viewport: as MRQ steps through a Sequencer shot, the pass renders each
evaluated frame synchronously and deterministically and hands the pixels to MRQ's own writers
(EXR, PNG, video). Done when Ray appears as a pass in the MRQ settings and renders a Sequencer shot
into an image sequence.

- **0.36.1: the core as a library.** *Done in 2026-alpha-0.36.1:* `RayCore`, a shared library
  from the core's own objects exporting only a C interface (`core/include/RayCoreApi.h`), so
  Unreal's build tool links it with nothing else of Ray's; a blocking `ray_renderer_render_frame`
  (`CFrameRenderer::RenderFrame` inside Ray) on threads that serve every frame; a linear RGBA float
  frame with albedo, world normal and depth buffers beside it and the color model's bytes; and
  seeds set per frame and sample (`noiseFrame`, `noiseSample`). *L.*
- **0.36.2: the plugin scaffold.** *Done in 2026-alpha-0.36.2:* `integrations/unreal/RayRenderer/`
  (a `.uplugin` depending on MovieRenderPipeline, its `Build.cs` linking RayCore), a
  `UMoviePipelineRayRenderPass` with samples a pixel, bounces, denoising, Ray's color model and AOV
  settings in the MRQ window, and Ray's frame (and its albedo, normal and depth passes) handed to
  MRQ's output builder; for now it renders a Ray scene file with its own camera.
  `integrations/unreal/test_mrq.sh` renders a shot headless against UE 5.5.1. *M.*
- **0.36.3: the scene from each frame.** *Done in 2026-alpha-0.36.3:* static and skinned meshes
  (deformed vertices, normals and UVs) and instances, Unreal's left-handed z-up centimeters turned
  into Ray's left-handed y-up meters, meshes written once a shot and only placed each frame (Ray
  shares their trees), MRQ's camera, and motion blur from MRQ's first and last temporal samples.
  Tested against Unreal's own render of the same level. *L.*
- **0.36.4: lights, sky and materials.** *Done in 2026-alpha-0.36.4:* Unreal's directional, point,
  spot and rect lights in photometric units and its sky light's captured sky mapped to Ray's, at
  Unreal's exposure, and materials' base color, metallic, roughness, normal and emissive baked by
  Unreal's material baker into Ray's `pbr`. Still to come: an override putting Ray's own materials
  (spectral glass, subsurface) on an actor. *L.*
- **0.36.5: denoising and multi-layer EXR.** *Done in 2026-alpha-0.36.5:* Open Image Denoise 2.5.1
  (`RAY_OIDN`, the camera's denoise `method` `"oidn"`) on the beauty with the albedo and normal
  buffers, in RayCore and the plugin, and each AOV as its own MRQ pass, so MRQ writes multi-layer
  EXRs for compositing. *M.*
- **0.36.6: Ray's cameras in Unreal.** *Done in 2026-alpha-0.36.6.* (Added 2026-12-14 by Jeffrey.) A Ray Camera component on
  a Cine Camera actor picks one of Ray's camera bodies (the Hasselblads, the Mitchell BNC and the
  other historic bodies), real lenses (the Apollo Zeiss prescriptions, the historic lenses,
  anamorphic and other attachments) and film stocks, sensors or camera tubes, with filters and
  the polarizer, from Ray's own tables; focus distance and aperture follow the Cine Camera, so
  Sequencer animates focus pulls, and each camera in a shot keeps its own look. With Apply Ray
  Color Model the film's look reaches MRQ's output; without it, the clean linear image. *M.*

## 2026-alpha-0.37.0: a 3D-printed material

*Done in 2026-alpha-0.37.0.* (Asked for 2026-12-14 by Jeffrey.) A `printed` material for any
object: plastic of a color in layers of a settable height (default 0.2 mm) stacked along a settable
axis (default the scene's y), each a rounded bead whose seams darken and whose edges tilt the
normal. The `layers` texture takes `layerHeight` and `space` too. The Benchy is reprinted in grey
filament at its true 60 mm. *S.*

## 2026-alpha-0.37.1 to 0.37.5: SIMD, the primary speed track

Added 2026-12-13 by Jeffrey, building on 0.34's two-box SSE2/NEON tests (the plan is
[issue #59](https://github.com/jnaujok/Ray/issues/59)). Aimed at 2 to 4 times less CPU on mesh
scenes on every machine Ray runs on, with every image byte for byte the same: the lanes hold
doubles (2 in SSE2 and NEON, 4 in AVX2, 8 in AVX-512), each making exactly the scalar code's
operations. Kernels are written once against a lane type and built for each width; CPUID picks
the widest at run time, `raythrower --simd sse2|avx2|avx512|off` forces one, and CI requires the
same MD5s from every width as from `off`.

- **0.37.1: lanes and dispatch.** *Done in 2026-alpha-0.37.1:* lane types over SSE2, AVX2 and
  AVX-512 (`core/src/simd/SimdLanes.h`), run-time dispatch from CPUID (`SimdLevel.h`),
  `raythrower --simd` and `RAY_SIMD`, and as the first kernel, at Jeffrey's asking, the lens trace:
  rays from the film stepped through the elements 2, 4 or 8 at a time, for the lens's pupil and
  exposure tables (the anamorphic test 2.5 times faster). Unit tests compare every width with the
  scalar code bit for bit. 0.34's two-box test stays as it was (already SSE2 and NEON); ARM keeps
  the scalar code, since its compilers fuse multiply-adds in it. *S to M.*
- **0.37.2: wide trees.** *Tried and dropped (2026-12-14):* byte-identical, but slower than the
  binary tree on pico-dev (Benchy 48.6 CPU s with AVX2, 53.7 with AVX-512, against 46.0). *Done
  instead in 2026-alpha-0.37.2:* the camera's rays through a real lens in lanes, a pixel's first
  tries together and each blocked ray's retries four at a time (the anamorphic at 1280×960 29%
  faster with AVX2), and AVX2 as the default level.
- **0.37.3 to 0.37.5: triangle blocks, ray packets, shading loops.** *Dropped (2026-12-14, Jeffrey:
  "if they don't help, they don't stay"):* a leaf's triangles turned away in lanes was slower at
  every width (Benchy 51.5 to 59.9 CPU s against 46.4), and packets through the trees and lanes
  across boxes or triangles cost about what they save with one ray at a time in doubles. The
  experiment branches are deleted. *Done instead in 2026-alpha-0.37.3:* a speedup led by profiles:
  the mesh tree's box tests multiply by the direction's inverse, and the triangle test takes its
  corners by reference (Benchy 46.8 to 42.8 CPU s), every image the same. 0.37 ends there.

## 2026-alpha-0.38.1 to 0.39.4: an NVIDIA GPU backend, path tracer first

Added 2026-12-13 by Jeffrey (the plan is [issue #60](https://github.com/jnaujok/Ray/issues/60)):
an optional CUDA backend on OptiX's hardware ray cores, for previews (0.35.2), the Unreal pass
(0.36) and fast renders, with the CPU renderer staying the reference. Built for the least code
written twice:

- **Shared host-and-device code** (`core/shared/`, a `RAY_HD` macro): math templated on the scalar
  (doubles on the CPU, so its images stay byte for byte, floats on the GPU), and every material's
  evaluation and sampling, the procedural textures, the analytic shapes' intersections, light
  sampling, the cameras and real lenses, the samplers and the color pipeline as plain functions
  over plain structs. The CPU classes keep their JSON, editor and network roles and call them.
- **A backend-neutral scene snapshot** of flat arrays (0.37's triangle blocks among them), also
  what 0.36's Unreal pass fills each frame.
- **A backend interface** both tracers implement, `settings.device` and `raythrower --device
  cpu|cuda|auto`; the GPU can also join a render as a tile engine beside the CPU threads.
- **One test suite** rendering each reference scene on both backends and comparing with
  tolerances (mean error, PSNR, a cap on outlying pixels), run on pico-dev before each GPU release;
  CI, without a GPU, builds the shared code and the CUDA sources.

Built off by default (`-DRAY_CUDA=ON`). Developed on pico-dev's GPU (an RTX 3050 Laptop, 4 GB, by
`nvidia-smi`; OptiX 9.0 suits its R580 driver); a scene that won't fit in the card's memory renders
on the CPU under `auto`. Eratosthenes' RTX 3090 is used only if Jeffrey says so.

- **0.38.1: shared code and the snapshot.** The shared headers, the snapshot and the backend
  interface, with the first materials, shapes and lights moved in; no GPU code yet, every image
  unchanged. *L.* *Done in 2026-alpha-0.38.1:* `core/shared/` (sampling and the
  stratified sampler's points, sphere/plane/box hits, matte, mirror, glass and glow math, area
  light points, aiming at glowing objects), `SSceneSnapshot`, `IRenderBackend` with the CPU tracer
  behind it, `settings.device` and `--device`; every reference render byte for byte the same.
- **0.38.2: the path tracer's first light on the GPU.** The OptiX pipeline, triangle meshes and
  instances on the hardware tree, the shared materials, pinhole and thin-lens cameras, `--device`;
  done when `cornell_path` matches the CPU within tolerance. *L.* *Done in 2026-alpha-0.38.2:* `-DRAY_CUDA=ON` builds the OptiX
  path tracer (`core/cuda/`): mesh triangles on the hardware tree, spheres, planes and boxes as
  custom primitives over the shared hit tests, the matte, mirror, glass and glow materials,
  point, sphere and rectangle lights and glowing objects, the pinhole and the stratified sampler,
  drawing the CPU's own sample numbers. `cornell_path` at 512x512, 64 samples a pixel: 41.7 dB
  against the CPU, 11.0 s against 97.5 s on 16 CPU threads. Thin-lens cameras and instances move
  to 0.38.3 and 0.38.4 with the rest of the materials and the real lenses.
- **0.38.3: materials, textures and lights.** The rest of the materials and textures, image
  textures, alpha cut-outs, every light type, sky and environment. *L.* *Done in 2026-alpha-0.38.3:* specular, metal and ambient
  materials; noise, marble, wood, cells, checker and image textures (unfiltered); spot and
  directional lights with beam profiles; gradient and HDR environments with sky light; the "none"
  sampler. PBR, layered, regolith and printed materials, meshes' parts and cut-outs, and the
  combine, layers and cavity textures move to 0.38.4.
- **0.38.4: shapes, lenses and media.** Analytic shapes as custom intersection programs over the
  shared code (CSG, blobs and implicit surfaces last), the real lens systems, haze and volumes,
  the color pipeline. *L.* *Started in 2026-alpha-0.38.4:* cones, cylinders, discs, annuli,
  paraboloids, hyperboloids and the corners sampler. *2026-alpha-0.38.4.1:* real lenses, their
  camera rays traced by the CPU's own lens code. *2026-alpha-0.38.4.2:* bump maps, height and
  normal. *2026-alpha-0.38.4.3:* meshes' parts, face colors, cut-outs and instances.
  *2026-alpha-0.38.4.4:* glTF's PBR materials, model images, combine textures and textured number
  settings. *2026-alpha-0.38.4.5:* layered materials (coat, film, sheen). *2026-alpha-0.38.4.6:* the adaptive
  sampler (through a pinhole). *2026-alpha-0.38.4.7:* the adaptive sampler through a lens, in rounds.
  *2026-alpha-0.38.4.8:* textured material influences. *2026-alpha-0.38.4.9:* haze and volumes
  (dimming and tinting). *2026-alpha-0.38.4.10:* the lamp, sun and glow light haze scatters toward
  the eye (beams and halos). *2026-alpha-0.38.4.11:* neon tubes' light aimed at along their middle
  line, as on the CPU. *2026-alpha-0.38.4.12:* the torus, its quartic solved in double by a root
  search shared with the CPU. *2026-alpha-0.38.4.13:* constructive solid geometry made of analytic
  shapes and other csgs, every part's crossings walked as the CPU walks them.
  *2026-alpha-0.38.4.14:* rounded boxes and superquadrics (their hit tests moved into the shared
  code) and single triangles. *2026-alpha-0.38.4.15:* lathes, their profile's pieces solved in
  double by code shared with the CPU, the GPU finding each root in float first.
  *2026-alpha-0.38.4.16:* fractals (the Mandelbulb, Menger sponge and Sierpinski tetrahedron,
  sphere traced in float) and blobs, their shared code the CPU's own.
  *2026-alpha-0.38.4.17:* implicit surfaces, their formulas' programs run on the GPU by the CPU's
  own stack machine, now shared.
  *2026-alpha-0.38.4.18:* Bezier patches and B-spline surfaces, through the CPU's own piece tree
  and Newton's method, shared; the GPU searches in float and finishes in double. Patches are the
  one shape the GPU is slower at (about half the speed of 16 CPU threads): 0.38.5 sends the tiles a
  patch surface covers to CPU threads first. *2026-alpha-0.38.4.19:* a real lens's rays traced
  through its glass on the GPU, in float, by the CPU's own lens code (moved into the shared code,
  `SharedLens.h`), where they were made on the CPU and handed over (bokeh 3.3 times faster, the
  anamorphic as fast). Lenses with ghosts and a mirror with no lens still make their rays on the
  CPU. *2026-alpha-0.38.4.20:* Ray's first zoom lens, `zoom-35-70mm` (Ray's own two-group
  design, f/3.5 to 5.4), whose front group moves with a `focalLength` setting, on the CPU and the
  GPU alike, and a Technicolor three-strip film stock (dye transfer over a silver key, its deep reds
  and greens) in the film table (both added at Jeffrey's ask, 2026-12-16). Then the torture test on the GPU with the path tracer
  (Jeffrey, 2026-12-18), in steps that close what it still lacks there.
  *2026-alpha-0.38.4.21:* lights' slides (filters, the caustics web now shared code) and mapped
  strength and tint, and mirrors' and glass's textured roughness, glass's textured index and
  textured absorption. *2026-alpha-0.38.4.22:* weighted light sampling, a layered material over a
  glow, cavity textures, texture filtering (checker and image textures over each ray's footprint,
  kept on the hit shape's copy so OptiX doesn't inline the texture code), and the denoiser's passes.
  *2026-alpha-0.38.4.22.1:* a print's layers remixed (Jeffrey, 2026-12-18): Technicolor's cyan,
  magenta and yellow dyes and its silver key each scaled (`cyan`, `magenta`, `yellow`, `key`), in
  scenes, by `raythrower --film` and on the Unreal Ray Camera. *2026-alpha-0.38.4.22.2:* the lab
  processes used on the other stocks, all opt-in: bleach bypass (skip bleach), ENR, cross-processing,
  pre-flashing and printer lights (print timing), in scenes, `--film`, ray-editor's new Film and Lab
  dialog and the Unreal Ray Camera, for a cinematic look in Unreal.
  *2026-alpha-0.38.4.23:* motion blur (moving and animated objects' copies, each there only in its
  step of the shutter, and a moving camera), the sample's shutter time and wavelengths drawn by the
  CPU's own formula (now shared), a chromatic lens traced spectrally (its four wavelengths' rays
  made on the host), and glass's Abbe dispersion splitting a ray into colors or wavelengths.
  *2026-alpha-0.38.4.24:* the printed material (its layers texture and the bead's tilted normal),
  the subsurface material (its probes traced through their own shape, each point lit as white
  matte) and the regolith material on the GPU, their formulas now shared code; nothing in the
  torture test is refused there now. *2026-alpha-0.38.4.25:* the torture test rendered on the
  GPU; adding its objects one at a time found the teapot's patch code the GPU's worst cost
  (footprint searches, local-memory arrays), fixed (126 s to 67 s at 160×120). Full size, path
  tracer: the GPU 2,786 s, the CPU 1,756 s, against 0.37's 24 minutes with Ray's own integrator;
  the rest of the GPU's gap is the 1.1 work.
- **0.38.5: where it pays off.** GPU progressive previews in the editor and Unreal, the GPU as a
  tile engine beside CPU threads, OptiX's denoiser as an option, and CPU-against-GPU timings. *M.*
  *2026-alpha-0.38.5.1:* `--device hybrid`, the GPU as one task beside the CPU's threads: it takes
  big tiles (`--gpu-tile`, 128 pixels), the threads split the rest to their own size, and a ray
  through each 8×8 block finds where a patch surface shows, whose tiles go to the CPU first. The
  torture test at 320×240 took 130 s against 166 s on 16 CPU threads (158 s without the patch
  probe). *2026-alpha-0.38.5.2:* NVIDIA's OptiX AI denoiser as the camera's `denoise` `method`
  `"optix"` (its AOV model, guided by the albedo and normal passes), `raythrower --denoise`, and a
  choice in RayCore and the Unreal pass; on `denoise_test` it came 30.0 dB from a 1,024-ray image,
  against 26.8 for Ray's own filter. *2026-alpha-0.38.5.3:* ray-editor's progressive Render View on
  the GPU or the GPU beside the threads (*Render > On the GPU*, *On the GPU and CPU*), falling
  back to the CPU, and saying why, where the build or the scene can't. *2026-alpha-0.38.5.4:*
  RayCore's frames and the Unreal pass on the GPU (*Device*, and *Path Tracer* for levels), and a
  table of CPU-against-GPU timings in `docs/performance.md`: at full power the GPU beside the
  threads is 1.2 to 3.0 times as fast as the threads alone (no faster on the torture test), the
  GPU alone up to 2.4 times on simple scenes but a third as fast on the torture test.
- **0.38.6: a single-precision CPU mode.** `--precision float`: the CPU traces in float through the
  same shared code the GPU uses, for previews and drafts; the default stays double and byte for
  byte. Kept only if it measures faster. Then 0.38 is tagged. *M.* *2026-alpha-0.38.6: measured
  and dropped.* The whole CPU tracer built with `FLT` as float (its double-only shared calls and
  lens lanes bridged) was no faster: the Cornell box 55 s either way at 640×480, the materials
  test 12 s either way, the patches, Tranquility and Benchy tests as fast or slower, and the csg
  test 7.5 times slower (99 s against 13 s), its surfaces lost to float's coarser steps. Scalar
  float and double cost the same on x86-64, and the tracer's epsilons are double's. The code
  wasn't kept; the numbers are in `docs/performance.md`. 0.38 is tagged here.
- **0.39.1: Ray's integrator, direct light and mirrors.** Shadow rays, area light samples, and
  reflection and refraction as an explicit stack in place of recursion, with the adaptive sampler.
  *L.* *2026-alpha-0.39.1: done.* The GPU's tracer already had these, made for the path
  tracer; Ray's own integrator is that tracer without the path bounce and with the ambient term.
  100 of the sample scenes render on the GPU, matching the CPU at 38 to 99 dB; the GPU is up to
  3.5 times the 16 threads on scenes that cast many rays a pixel.
- **0.39.2: gathered bounce light and ambient.** *M to L.* *2026-alpha-0.39.2: done.* Both
  methods, `"hemisphere"` and `"objects"`, as `CObjects::IndirectShade` gathers: a gathering
  point on the GPU's stack makes its rays one at a time, its targets kept in a frame for its
  bounce, and the scene's objects' bounds and planes go to the GPU. (The ambient term came with
  0.39.1.) 108 of the sample scenes render on the GPU; the 14 that gather and could be compared
  match the CPU at 49 to 82 dB. Still on the CPU: `clamp` with bounce light, more than 4 bounces
  or 16 `objects`.
- **0.39.3: photon mapped caustics.** Photons traced on the GPU and gathered from a hash grid with
  the CPU's own gather kernel. *L.* *2026-alpha-0.39.3: done, in part.* The photons are still
  shot on the CPU, as the scene is prepared (the same map on every engine and thread); the GPU
  reads that map, photons by cell and an open-addressed table of the cells, and gathers from it
  as `CPhotonMap::Irradiance` does, so the five caustics scenes match the CPU at 81 to 83 dB.
  Shooting the photons on the GPU, which would only speed up preparing a scene, is left for the
  speed releases after 1.0.
- **0.39.4: the rest, and parity.** Subsurface scattering, glow and neon, lens flare, and a table of
  which backend renders which feature; under `auto`, a scene using a CPU-only feature renders on
  the CPU. *L.* *2026-alpha-0.39.4: done.* Subsurface, glow, neon and lens flare had come in
  0.38.4; the last gap was the camera's sample clamp on gathered bounce light, which the GPU now
  applies to each gathering ray's light as `CObjects::GatherAlong` does, so the torture test
  renders on the GPU with Ray's own integrator (56.5 dB against the CPU at 160×120). The table is
  [docs/gpu.md](gpu.md); what is left on the CPU (a panorama, camera filters, the random sampler,
  `SpecularMaterial`, `Include`, `LensElements`, text in a csg) falls back under `auto`.
- **0.39.5: the torture test on the GPU with Ray's own integrator.** The full-size torture render
  on the GPU, its wall time against the CPU's and 0.37's (Jeffrey, 2026-12-18). *S to M.*
  *2026-alpha-0.39.5: done.* At 1024×768 with the adaptive sampler: the laptop RTX 3050 in 1,899 s,
  16 CPU threads in 658 s, both together in 586 s, against 0.37's 24 minutes on the CPU and the
  GPU path tracer's 46 (0.38.4.25). The GPU's image matches the CPU's at 56.6 dB. The threads
  still beat the laptop GPU on this scene; closing that gap is 1.1 to 1.5. 0.39 is tagged here.

## 1.0.0: the first release

When 0.39 is done, Ray leaves alpha: the next version is 1.0.0 RC1, and versions drop the
`2026-alpha-` prefix (Jeffrey, 2026-12-17). 1.0 is about shipping what is there (Jeffrey,
2026-12-18):

- **Bundled releases.** `raythrower`, `rayengine` and `ray-editor` packaged for Windows, Linux and
  macOS (installers and archives, the `.deb`, `.rpm` and Flatpak), and the Ray Path Tracer plugin
  for Unreal Engine packaged with its RayCore for each platform, ready to drop into a project.
- **User guides.** Getting started, writing scenes, cameras, lenses and film, rendering on the
  CPU, engines and the GPU, the editor, and Ray in Unreal's Movie Render Queue.
- **Release candidates** until the bundles and guides hold up, then 1.0.0.

*1.0.0-rc1, 2026-12-20: tagged.* 0.39.5's code under its new name, tagged when 0.39 was done
(Jeffrey, 2026-12-20). The bundles and guides come in the next candidates.

*1.0.0-rc2, 2026-12-20: the user guides* ([`docs/guide/`](guide/README.md)): getting started,
writing scenes, cameras, lenses and film, rendering on the CPU, engines and the GPU, the editor,
and Ray in Unreal's Movie Render Queue. Still to come: rc3, a Windows installer, a macOS disk
image and CUDA builds in the release; rc4, the Unreal plugin bundled with RayCore for each
platform.

*1.0.0-rc3, 2026-12-20: installers and GPU builds.* The release workflow makes a Windows installer
(NSIS), a macOS disk image, and Linux and Windows builds with the NVIDIA GPU backend, the CUDA
runtime linked in. Still to come: rc4, the Unreal plugin bundled with RayCore for each platform.

*1.0.0-rc4, 2026-12-20: the Unreal plugin* in the release, with RayCore prebuilt for Windows,
Linux (both with the GPU backend) and macOS. Every piece planned for 1.0.0 is now in; 1.0.0 itself
waits for Jeffrey's release run.

*1.0.0, 2026-12-22: released.* rc4's renderer, with the Unreal plugin moved to Unreal Engine 5.8.4,
a Fab package of it and install steps in its zip, and the Windows files signed (HarvestWave, LLC).

## 1.1 to 1.5: the speed push

From the speed-up research of 2026-12-16 (GPU and CPU; its gains are estimates, not yet
measured). Every step keeps the default images byte for byte, except 1.5's.

- **1.1: GPU quick wins.** *Being worked on.*
  1. **1.1.0: profile first.** `RAY_GPU_TIMES` and `tools/gpu_bench.py`. The GPU is busy 99% of the
     time on any scene that takes long, so overlapping the CPU's work with its launches has almost
     nothing to win; and any-hit programs off for opaque triangles, tried, was slower on 13 of 14
     scenes and dropped (see [performance.md](performance.md)).
  2. **1.1.1: the GPU's program compiled for the scene.** Not in the research's plan, and the
     largest gain so far: 1.1 to 2.4 times as fast on 13 of 14 scenes, and the first compile down
     from 11 minutes to about 20 seconds. The torture test, which uses nearly everything, gains 1%.
  3. **1.1.2: pixels in blocks, and bigger launches.** Up to 1.25 times as fast, and nothing
     slower; scenes with photon mapped caustics keep their rows.
  4. **1.1.3: the photons' places packed together.** Photon mapped caustics 4 to 5% faster, the torture
     test 4%. Finer cells for the photon map sped the torture test up but slowed other scenes, and
     were dropped.
  5. **1.1.4: compiling ahead of time** (Jeffrey, 2026-12-22). `raythrower --warm-up`; `ray-editor`
     compiling in the background as new kinds of objects are added; one compile for a whole
     animation; and up to ten threads for each compile.
  6. **1.1.5: almost no allocations while tracing**, brought forward from 1.2: the CPU 6% faster on
     the torture test.
  7. **1.1.6: noise, photon lookups and tube lights on the CPU**, brought forward from 1.4: another 6%
     off the torture test's CPU time.
  8. **1.1.7: triangle hits, pictures and the closest-hit search on the CPU**: 8% off the chess
     scene's CPU time.
  9. **1.1.8: a tree of four for meshes on the CPU**: 15% off Benchy's CPU time.
  10. **1.1.9: loading big scans**: the Nefertiti scan in 30 seconds instead of 51.
  11. **1.1.10: rays read in place on the CPU**: about 10% off the Cornell scenes' CPU time.
  12. **1.1.11: shadow rays toward glowing objects stop early on the CPU**: 7% to 16% off the Cornell scenes' CPU time.
  13. **1.1.12: a tile the GPU fails goes to the CPU**, or fails the render, and is never left black.
  14. **1.1.13: compacted trees on the GPU**: a mesh's tree in 43% to 46% of the memory.
  15. **1.1.14: less local memory for each GPU thread**: the GPU 2% to 8% faster.
  16. **1.1.15: rays that miss a torus found in float on the GPU**: a scene of toruses 1.23 times as
      fast. An intersection program for each kind of shape was left out: the program is already compiled for
      the kinds a scene has, and the torture test could gain at most 8%.
- **1.2: hybrid CPU and GPU.** CPU threads and the GPU on one render as a matter of course. (Fewer
  allocations while tracing came early, in 1.1.5. Link-time optimization was timed again on 1.1.13's
  code, gave no clear gain on any scene, and was dropped.) In steps:
  1. **1.2.0: the GPU's last tiles, and the tiles it shares.** *Done.* The GPU alone keeps its last
     tiles whole (1.17 to 2.56 times as fast where pixels are slow); in `--device hybrid` the GPU
     takes the biggest tile left and a thread with nothing left takes over the GPU's tile (up to
     19% faster than it was).
  2. **1.2.1: bigger tiles for a quick GPU** was tried and dropped: tiles that grow to 512 pixels
     while the GPU is quick made hybrid about 25% faster on scenes that take a second, still
     behind the GPU alone there, and 7% to 10% slower on heavy scenes. `--device auto` stays the
     GPU alone.
- **1.3: keeping the GPU full.** In steps:
  1. **1.3.0: threads that take the next pixel.** *Done.* Where pixels are slow a launch has
     fewer threads than pixels, and a thread whose pixel is done takes the next: 1.10 to 1.19
     times as fast on scenes with slow pixels, the same images.
  2. **1.3.1: a wavefront path tracer.** *Not built in Ray* (Jeffrey, 2026-12-24). What it
     could win was measured (see `docs/performance.md`): at most about twice on heavy scenes
     and likely 1.2 to 1.5 times, for a second GPU integrator kept in step with the first. The
     design is written up as a possible project of its own, "Wave":
     https://github.com/jnaujok/Wave (private for now)
- **1.4: the CPU's own.** *Closed, with no release of its own.* Faster noise came early, in 1.1.6.
  For the scene's tree, testing a node's box by multiplying with the ray's inverse direction, not
  dividing six times a step, was tried on four scenes and gave no gain (0.93 to 1.09 times,
  which is noise; the same images), and was not kept. Float nodes were then not built: the tree
  holds a scene's objects, not a mesh's triangles, and is too small for smaller nodes to matter.
- **1.5: faster images that differ.** Multiple importance sampling, a light tree and the GPU's
  denoiser, all behind one opt-in `raythrower` flag (`--fast`) that trades exact images for
  speed; without it renders are as before (Jeffrey, 2026-12-17). In steps:
  1. **1.5.0: the flag, fewer rays and a denoiser.** *Done.* `--fast` sends about a quarter of
     the rays a pixel and denoises the image (NVIDIA's denoiser on the GPU, else Open Image
     Denoise, else Ray's own): a half to a third of the time where pixels are slow.
  2. **1.5.1: the lights that matter.** *Done.* `--fast` turns on weighted light picking (four
     a point) in scenes with more than four lights: 1.8 times faster again on `lamps_test`. A
     light tree was not built: it speeds the choosing among hundreds of lights, and Ray's scenes
     have eight at most; it can come back with a scene that needs it.
  3. **1.5.2: the denoiser on every thread.** *Done.* Ray's own denoiser ran on one thread and
     took about a second at 640×480, most of what `--fast` cost on the CPU; it now filters a
     row a job on every core, with the same images.
  4. **1.5.3: multiple importance sampling** between light and surface sampling. *Tried for
     matte surfaces and not kept:* the error at 4 rays a pixel was the same with it (see
     `docs/performance.md`). Rays aimed at a glowing object already sample a matte surface's
     light well, and most of a path-traced image's noise is bounce light, which this doesn't
     touch. *Glossy surfaces are open:* Ray lights a glossy surface with a highlight from each
     light and, apart from that, a traced reflection, not as one surface with a chance for each
     direction. Weighing the two against each other needs every
     glossy material (`pbr`, `metal`, `reflective`, `layered`) to give that chance, on the CPU
     and in the GPU's program, and changes how those materials look with `--fast`. *Not
     done:* 1.5 closes here (Jeffrey, 2026-12-24).

## 1.6 and 1.7: a render farm on the network

Jeffrey, 2026-12-21: a shop with 100 machines on its network should be able to fire off a render
from any box and have it use every machine there, with no list of hosts to keep. Today none of
that happens on its own. The box sending the render runs `raythrower --listen -N<tasks>` and waits.
Each render machine has to be started by hand with `rayengine <master-host>`, naming that one
master. The master waits for exactly `-N` tasks before it traces, an engine serves one master and
exits when the render ends, and nothing stops anyone on the network from sending an engine a
scene. The engines already do the hard parts: they join mid-render, keep large files by hash,
heartbeat, and give back tiles when they drop. So the farm is mostly about how engines and masters
find each other and share. None of it touches tracing: every step keeps images byte for byte.

**1.6: engines that stay up and can be found.** In three steps:

- **1.6.0: standing engines.** *Done.* `rayengine --serve` and `raythrower --engines <file>`, each
  render in a process and a scratch folder of its own, `--threads`, `--max-load` and
  `--lock-memory`. Large files stay in memory, as in any engine, so a scene must fit there:
  spilling them to the scratch folder is not done, and only a scene's archives go through it.
- **1.6.1: discovery.** *Done.* Engines announce themselves by multicast, broadcast and DNS-SD;
  `raythrower --farm`, `--farm-list` and `RAY_ENGINES`. The messages have a version of their own,
  so `RAY_WIRE_VERSION` stays 16.
- **1.6.2: services.** *Done.* The systemd unit, the Windows service and the launchd agent, installed
  switched off until 1.7's farm key, and the 1,000-render soak test.

1. **Standing engines.** `rayengine --serve [port]` runs as a service (a systemd unit in the
   `.deb`, `.rpm` and Linux archive, a Windows service from the installer, a launchd agent on
   macOS). It listens on TCP 7997 and a master connects to it, the reverse of today's dial-in
   (which stays, for engines behind a firewall that can only call out). Between renders it keeps
   running, idle at `--nice 19`. `--threads` and a `--max-load` (stop taking tiles while the machine's
   own work keeps it busy) keep a workstation usable while it serves. *M.*

   **No leaked memory, and no data left once a render is done** (Jeffrey, 2026-12-21). A standing engine may serve
   thousands of renders without a restart, so each render must leave nothing behind, in memory
   or on disk. Each render's scene, its files, task state and buffers live in a render worker
   process that the service starts for that render and that exits when the render ends, so the
   operating system takes back every byte, even what a bug forgot. The service itself holds only
   its sockets and settings, never a scene. A remote render's data may go to disk when it needs to
   (Jeffrey, 2026-12-21), such as large files or a scene bigger than memory, but only into a scratch
   folder of that render's own (made readable only by the service's account), and it is deleted
   when the render is complete. The service deletes the folder itself once the worker has exited,
   so a worker that crashes or is killed still leaves nothing, and at start it deletes any scratch
   folder a power cut left behind. Nothing else is written: no images, no file cache that outlives
   the render, core dumps off (a crash would otherwise write the scene to disk outside the
   folder), and the service's log names the master and counts tiles but records nothing of the
   scene. `--lock-memory` keeps the worker's memory out of swap too, for shops that want that.
   An animation is one job, not one render a frame (Jeffrey, 2026-12-21): its worker and scratch
   folder last from its first frame to its last, so caches persist between frames. The large
   files, the scene as read, its textures and mipmaps, the scene's tree for objects that don't
   move, and anything else a frame can reuse are built once and kept for the next frame, as an
   engine already keeps the scene across a film's frames today; all of it is deleted when the
   job ends, the master goes away or the job is cancelled. Large files are kept by hash only for the
   connection's life, as today, so a film's frames still send each model once, and nothing
   carries over to the next render. Tested three ways: CI runs a standing engine under
   LeakSanitizer through many renders and fails on any leak, and checks that once a render is complete,
   or its worker killed mid-render, no file of it is left (its scratch folder gone, nothing
   outside it written), and that an animation's caches last across its frames and go with its last; a soak test on pico-dev runs 1,000 renders of
   mixed scenes through one engine and fails if the service's resident memory ends more than a
   few MB above where it was after the first render; and `raythrower --farm-list` shows each
   engine's memory, so a farm that creeps shows it.
2. **Discovery.** A serving engine announces itself on the local network every few seconds and
   answers a master's query at once: a small UDP message on port 7998, sent by multicast
   (239.255.97.121, with broadcast as a fallback) and as DNS-SD (`_rayengine._tcp`) for networks
   that already run mDNS. The message carries its name, port, protocol version, thread count,
   whether it is busy, and its farm name (`--farm <name>`, default `default`), so two farms on one
   network stay apart. `raythrower --farm [name]` gathers the answers for a second, connects to
   every engine of its version and farm, starts tracing with whatever it has, and pulls in
   engines that announce later; `-N` becomes optional. Multicast stops at a router, so
   `--engines <file>` (one host a line) and a `RAY_ENGINES` setting cover farms across subnets.
   `raythrower --farm-list` prints what it hears: each engine, its threads, version and whether it
   is busy. *M; a new message bumps `RAY_WIRE_VERSION`.*

**1.7: sharing the farm, safely.** In three steps:

- **1.7.0: the farm key.** *Done.* `rayengine --make-key` and `--farm-key`; an engine and a master
  each prove to the other that they hold it. It doesn't encrypt what follows.
- **1.7.1: several masters at once,** and `--priority`. *Done.* Up to four renders an engine
  (`--max-renders`), each in its own process, with threads shared by priority and memory checked first.
- **1.7.2: "Render on the farm"** in the editor and the Unreal plugin. *Done.* Through RayCore too
  (`RAY_DEVICE_FARM`); with no engine to be found, the CPU renders and says why.

1. **Several masters at once.** An engine takes work from more than one master: each connection
   gets its own scene, and the engine's threads take tiles from its masters in turn, so two
   renders started at once each get about half the farm, and a render started while another runs
   picks up threads as the first one's tiles finish. A master's `--priority <1-10>` weights its
   share (a preview at 1 beside a final frame at 10), and the master's status lines show the
   share it is getting. Each master's scene has its own render worker, which exits with that master's render as in
   1.6, so sharing adds nothing that outlives a render, in memory or on disk. Memory is the limit, one scene per master, so an engine turns away a new
   master (it shows busy) once a scene would not fit beside the ones it holds. *M.*
2. **A farm key, and reach in the tools.** An engine that anyone on the network can send work to
   is an open door, so a serving engine needs a farm key (a shared secret in a file the installer
   writes, readable only by the service): a master proves it knows the key before it may send
   anything, and an engine without one refuses masters that aren't on its own machine. Then the
   editor gets "Render on the farm", and the Unreal plugin's Movie Render Queue setting can send
   its frames to the farm instead of rendering in the editor. *M.*

Test it with several engines on pico-dev and the other machines on the network: engines found
without a host list, one started mid-render, one pulled off the network, two masters at once, a
master with the wrong key turned away, and memory back where it started and no file left after
every render. CI can run all of it on one machine over loopback.

## 1.8.1 to 1.8.6: hair and fur

Jeffrey, 2026-12-21: fur like Sulley's in Monsters, Inc., in patch steps after the speed push and
the farm. Pixar's way, as published: artists groomed a sparse set of guide hairs, Fizt (Baraff,
Witkin and Kass) moved them as chains of segments that stretch, bend and collide, and gofur, a set
of RenderMan procedural plugins, grew the 2.3 million hairs between them as thin curves at render
time. Deep shadow maps (Lokovic and Veach, SIGGRAPH 2000) were made at Pixar for the shadows of
hair like this. Ray traces rays, so it takes the ray-traced route: real strands in the scene's
tree, lit by the integrator like everything else, with no shadow maps. Ray has none of it today:
a sweep is a tube, but it is built into a mesh, far too heavy for millions of hairs. Every step
adds a new kind of object or material, so existing scenes keep their images byte for byte.

- **1.8.1: a curve primitive.** *Done.* `"type": "curves"`: strands given as control points, a
  cubic B-spline or Catmull-Rom through them (or Bezier or straight pieces), round, with a width at
  each point so a hair tapers to its tip, and a `"flat"` option that faces the ray (a ribbon, as
  RenderMan's curves were). Each piece has its own box in the object's tree; a ray halves a piece
  in its own frame until it is straight, then solves the cone of Reshetov and Luebke's phantom
  intersector exactly (the halving replaces their iteration, which can fail on a tight bend). On
  the GPU, OptiX's own round cubic Bezier curves, for round strands. Surface coordinates: u around
  the strand, v from root to tip.
- **1.8.2: a hair material.** *Done, on the CPU.* `"type": "hair"`: the Chiang 2016 model (Marschner's R, TT and TRT
  lobes, energy conserving), its color from melanin and pheomelanin or a plain color, with
  roughness along and around the strand and the tilt of the cuticle's scales; and a cheap
  Kajiya-Kay mode for a drawn look. Hair is thin and many-layered, so light through it adds up:
  test it against a white furnace. *L.* Its strands can come from pbrt's curve files
  (`tools/make_pbrt_hair.py` sets up pbrt's hair scene to compare with). Still to do for the GPU: the
  material itself (its formulas are already in `core/shared/SharedHair.h`), the light aimed at an
  image's sun, and their cases in `tests/reference/gpu_tolerances.json`. Until then a scene with hair
  renders on the CPU, and hair stays out of the torture test, which the GPU checks need: it joins with
  the furry monster (1.8.6).
- **1.8.3: a groom, Ray's own gofur.** *Done, on the CPU.* `"type": "fur"` on a mesh: guide hairs given or grown from
  the mesh's normals, and hairs grown between them when the scene loads, by density (a number, or
  a texture), length, width, clumping, curl, frizz and a random seed, each hair's root kept to the
  surface and the guides' shape carried across. Grown on every engine from the same seed, so a
  farm sends the groom's settings, not its millions of hairs. *L.* Without guides, hairs are combed in a
  direction. `tools/make_pbrt_fur.py` sets up pbrt's furry bunny to compare with. Still to do for the
  GPU: textures read at a hair's root (`"coords": "skin"`), after the hair material.
- **1.8.4: hair that moves.** *Done, on the CPU.* A fur's `motion`: a few hundred plain hairs worked out as thin
  rods (bending solved exactly each step, then lengths put right as cloth's are), with gravity,
  gusty wind, collisions with the skin and the scene's still objects, and roots that follow an
  `animated` object. Worked out once a frame, saved with `raythrower --bake`, and the grown hairs
  bend as those round them do. Since then: a skin whose own shape changes (2.2), and hairs that push each
  other apart and meet objects that move (2.3.1). A GPU gets the grown hairs as it does still fur's. *M to L.*
- **1.8.5: millions of hairs in memory.** *Done, on the CPU.* Only each strand's points are kept (in
  double, so images don't change); its pieces and parts are worked out again when a ray needs them,
  and a fur's `detail` grows fewer, wider hairs for fur far away (after Cook and others 2007). About
  850 bytes a hair: 1.6 million in 2.2 GB at the peak, 8 million in 13.7 GB. Since 2.3.1
  `detail` can be chosen from the camera, and the GPU too takes only the hairs' points. *M.*
- **1.8.6: a furry test scene and the gallery.** *Done, on the CPU.* Mosswick, a furry monster of our own
  design (not Sulley), with long and short fur, a groom painted in two small pictures, and wind through it
  (`scenes/monster_test.ray`), and a small one in the torture test. *S to M.*

- **1.8.7: hair and fur on the GPU.** *Done.* The `hair` material (both models, each hair's own scattered
  ray, light from behind, the light aimed at a sky image), fur textured by its skin (`"coords": "skin"`)
  and round and moving fur render on the GPU and match the CPU, so the torture test, monster and all,
  goes to the GPU again; `tools/gpu_check.py` has their cases. A ray that starts on a strand meets
  nothing of its own strand until it is out of it, since OptiX's curve test finds false hits for a ray
  that starts inside one. The compact strands in the snapshot, for fur of millions of hairs on a 4 GB
  card, came with 2.3.1. *M.*

- **1.8.8: a render engine container.** *Done; the AWS template not tried on AWS.* Not hair, but asked
  for next: a Docker image of `rayengine` and `raythrower`, Kubernetes files that scale the engines with
  their load, a CloudFormation template for ECS on Fargate, and `dns:<name>` for a master to follow
  engines that come and go (`packaging/container/`). *M.*

Sources: Before & Afters on Monsters, Inc.'s fur (2021); CGW, October 2001; Pixar Technical Memo
07-09, "500 Million and Counting" (gofur); Lokovic and Veach, "Deep Shadow Maps" (2000); Chiang,
Bitterli, Tappan and Burley, "A Practical and Controllable Hair and Fur Model" (2016).

## 2.x to 5.x: what comes next

Jeffrey, 2026-12-28: the next four major versions, in this order: animated characters, then real
surface detail, then the sea, then fire and flowing fluids. Each minor version below is a release of
its own, tagged when its last step is merged. Snow came later the same day, and on 2026-12-29 he
split it into two sets of work: snow that lies and falls (3.4 and 3.5), once displacement is there
to shape it, and snow that flies (5.5), once 5.1's gas solver is there to carry it. Every one adds
new fields, objects or materials, so existing scenes keep their images byte for byte. As for hair
and fur, each step comes with a render, a test scene of its own, a place in the torture test when
its version's last step is in, and its cases in `tools/gpu_check.py` where the GPU can draw it.

## 2.0 to 2.3: animated characters

Ray can move things but not bend them. An `animated` object follows keyframes as one rigid piece,
the glTF reader drops skins, animations and morph targets, and fur's skin can't change shape
(1.8.4's "not yet"). Only the Unreal plugin draws a posed character, because Unreal bends the mesh
itself and hands Ray a new one for every frame. The goal at the end is a short film of Mosswick
walking.

- **2.0: skeletons and poses.** A glTF mesh takes a `"pose"`: one of the file's animations, by name
  or number, and a time in it. *M.*
  1. **2.0.0: skins.** *Done.* Joints, weights (eight a vertex, or four) and inverse bind matrices, and the
     animations' moves, turns and scales with step, linear and cubic spline keys. The mesh is bent
     when the scene loads, its normals with it; textures that are read in space stay with the skin.
  2. **2.0.1: morph targets,** *done,* for faces: their weights in the file, animated or set by the scene.
- **2.1: characters that move.** The pose follows the scene's `animation`: a clip that loops, holds
  or plays once, at its own speed, from a given frame. *M to L.*
  1. **2.1.0: a new pose every frame,** *done,* on threads, engines and the farm, which still get only a
     frame's number: each task bends its own copy, so nothing new crosses the network. The
     mesh's tree is built again, not refitted: bending and building four models of about 7,000 to
     20,000 triangles takes about 0.06 s of processor time a frame, too little to be worth another
     way of building it.
  2. **2.1.1: motion blur.** *Done.* The mesh is bent at several times while the shutter is open, as a
     moving object is copied in steps today, on the CPU and the GPU. A step's points are then its
     own, not shared, so the memory of a 4 GB card sets how many steps a large character can have.
  3. **2.1.2: walking somewhere.** *Done.* A character inside an `animated` object, so it bends and travels
     at once; blending from one clip to the next; and the pose in `ray-editor`'s view.
- **2.2: fur on a moving skin.** *Done.* Hairs are planted once, on the skin at rest, and each root
  then stays on its own spot of its own face as the face moves and turns. The hairs that are worked
  out as rods (1.8.4) are pulled along by their roots, so fur lags and swings with a stride, and are
  kept out of the body as it bends. Motion blur for the hairs too: while the shutter is open they go
  on with the skin, in the shape they have swung to at the frame. Not yet: swinging within the frame.
  Hairs meet other characters since 2.3.1.
- **2.3: Mosswick walks.** *Done.* A skeleton, weights and a walk for Mosswick, made by a script as his
  body and groom are (`tools/make_monster_walk.py`), then a short film: his walk through the bog, in fur,
  with motion blur. It was rendered on one graphics card; it is there as a first long job for the render
  containers.
- **2.3.1: the gaps in fur.** *Done.* What 1.8 left open: compact hairs on the GPU, `"detail": "auto"` from the
  camera, hairs that push each other apart (`push`), and moving fur that meets other things that move.
  Its scenes go into the torture test with the 3.x features. Still open: a fur that meets another fur. *M.*

## 3.3.2: a scene library Ray and Wave share

Jeffrey, 2026-12-29: before snow, the part of Ray that reads and describes a scene becomes a library,
`scene_core`, that Ray and Wave (his separate GPU path tracer) both link, so a new kind of scene is
written once. No picture may change on the way.

- **The line, drawn and kept by the build.** *Done in 3.3.2.* Two libraries, no files moved; device names
  and the order a picture is finished in cut loose from the render driver; photons on the core's side.
- **What a GPU can't trace, sorted.** Limits of Ray's own GPU backend move to a list it owns; things the
  flattened scene can't describe stay refusals in the core, and it grows where Wave patches it today.
- **Folders and Wave.** Once Wave matches Ray 3.3: the core in a folder of its own, and Wave linking it
  without a patch. After 4.0 it gets its own repository.

## 3.0 to 3.5: displacement, subdivision surfaces and snow

A bump map only tilts the normal: the outline stays smooth and nothing casts a shadow. A mesh is
drawn as triangles; before 3.0 the OBJ, PLY and Blender readers split larger faces as they read them, so a
model meant to be smoothed came in as its coarse cage.

- **3.0: subdivision surfaces.** *Done.* Meshes that keep their four-sided (and larger) faces,
  smoothed by Catmull and Clark's rule, with sharp and partly sharp edges and open borders, and
  exact normals at the limit. From OBJ and Blender files (with the creases a `.blend` holds) and
  from faces given in the scene; glTF holds only triangles, which are joined in pairs again. A character's cage is bent first and
  smoothed after, so 2.x's characters gain it. *M to L.*
- **3.1: displacement.** *Done. M.* Any texture, or an image, pushes the surface along its normal, in
  scene units, when the scene loads: the mesh is cut into triangles as fine as it is told to and
  each point is moved. Rays, shadows, bounce light and the GPU then see plain triangles. Cracks at
  the seams of an image's coordinates are the thing to get right.
- **3.2: detail where it shows.** *Done. L.* Triangles sized by how large they are in the picture, fine up
  close and coarse far off, held the same for a whole film so nothing shimmers; and a cheaper way to
  keep millions of them in memory: shared points kept once and nothing kept twice, which halved it and lost no
  speed. (Offsets from the coarse face, the first idea, would save more, but every ray would have to work the points out again.) A brute-force
  cut of a wall ran out of a 4 GB card long before the wall looked real.
- **3.3: bark, rock and brick.** *Done. S to M.* Textures made for height as well as color (brick courses,
  cracked bark, layered rock), as presets whose color, roughness and displacement line up, and a
  showcase scene.

Snow, the first set. Ray can already light shade blue from the sky and let light wander under a
surface (`subsurface`); it has no drifts, no snow on things, no tracks, no sparkle and no flakes.

- **3.4: snow that lies.** *L.*
  1. **3.4.0: a snow material.** Light that soaks in a few millimeters and loses its red on the way,
     crystal grain, and glints: tiny mirror faces fixed to the surface, after Jakob and others, that
     hold still from frame to frame and look right near and far. As a `snow` preset. The first test
     is a short camera move, since glints are what a denoiser most easily loses.
  2. **3.4.1: drifts.** A height texture for 3.1's displacement, shaped by the wind: long ramps, steep
     sheltered sides, worn ledges, and hollows round trees and posts.
  3. **3.4.2: snow on things.** A cover that names an object, as `fur` does, and grows a layer where
     the object faces open sky. Rays toward the sky find what is sheltered, and snow too steep to stay
     slides off, after Fearing.
- **3.5: a winter scene.** *L.*
  1. **3.5.0: tracks.** Objects and posed characters press into the snow and push up a rim; edges too
     steep to stand slump, and new snow slowly fills the marks. A frame depends on those before it,
     so tracks are worked out once and saved, as `--bake` does for moving fur. Cells of about a
     centimeter need 3.2's detail where it shows.
  2. **3.5.1: falling snow.** Flakes of many sizes, each with its own speed and sway, with motion blur.
     Their places come from a formula, so a farm can take frames in any order; 4.3's spray can use the
     same particles.
  3. **3.5.2: a winter sky.** A sky worked out from the sun's height, so shade changes color with the
     hour, and the ice halo: a ring 22 degrees round the sun, with sun dogs. Then a showcase scene.

## 4.0 to 4.3: oceans and moving water

Ray has the glass-like water of its transparent material, caustics by photons, and clouds of haze;
it has no waves. Water needs surfaces from 3.x that are fine near the camera and coarse at the
horizon.

- **4.0: the open sea.** *L.* An `ocean` object after Tessendorf: waves made from a wind's speed,
  direction and reach by a Fourier transform (Ray's own, so every machine gives the same sea), with
  choppy crests, moving with the scene's `animation`. Any frame is worked out alone, so a farm can
  take frames in any order. Several sizes of patch are laid over each other so no repeat shows out
  to the horizon.
- **4.1: water that looks like water.** *M.* Color by depth, from what sea water absorbs and
  scatters; foam where crests fold over, which stays and fades as it drifts; whitecaps by wind
  strength; light through the backs of waves; and caustics on a shallow floor.
- **4.2: water that meets things.** *L.* Ripples, wakes behind boats, waves that slow and steepen
  toward a beach and wash up it, and objects that float: a shallow-water solver on a height field,
  laid into the open sea.
- **4.3: spray, and a storm.** *M to L.* Droplets and mist thrown from breaking crests and bows,
  drawn as small spheres near the camera and as haze farther off, with motion blur; and a film of a
  ship in heavy seas.

## 5.0 to 5.5: explosions, flame, fluid flow and flying snow

Ray's volumes are smoke and clouds from a noise texture, lit by lamps and marched in steps. They
don't flow, give off no light of their own, and light scatters in them once.

- **5.0: volumes on a grid, that glow.** *L.* A volume read from a grid of density, temperature and
  fuel, most of it empty and skipped, on the CPU and the GPU; light given off by heat (a black
  body's color); fire that lights the scene round it; and light that scatters many times, which
  white smoke and clouds need. Reading OpenVDB files, what other programs save fluids in, belongs
  here if a small reader proves enough.
- **5.1: smoke that flows.** *L.* Ray's own gas solver on a grid: buoyancy, wind, swirls kept alive,
  and solid objects in the way, moving ones too. A solver's frames follow one from another, so it is
  worked out once, saved beside the scene (as `--bake` saves fur) and sent to a farm by the frame.
- **5.2: flame.** *M to L.* Fuel that burns, heats the gas and turns to soot: candles, torches and
  campfires, with a blue core where the burning is clean.
- **5.3: explosions.** *L.* Gas that expands as it burns, a shock that throws dust and burning
  pieces, and a fireball that cools into smoke. Finer swirls are added to a coarse run, so a big
  blast needn't be worked out at full detail.
- **5.4: liquids.** *L.* Pouring, splashing and filling: water carried by particles through a grid
  (FLIP), its surface rebuilt as a mesh for each frame, with thick liquids such as honey and lava.
  It takes over from 4.x's height field where water leaves the surface: falls, breakers and spilled
  glasses. Then a film with all of it.
- **5.5: snow that flies.** *M to L.* Snow, the second set, on 3.5's tracks and 5.1's solver: powder
  kicked up by feet and falling lumps, clumps that drag tails of dust which billow and settle, and
  spindrift, loose snow the wind streams along the ground and off the crests. Then a film: Mosswick
  walking through deep snow.

Sources: glTF 2.0's specification (skins, animations, morph targets); Catmull and Clark (1978);
DeRose, Kass and Truong, "Subdivision Surfaces in Character Animation" (1998); Tessendorf,
"Simulating Ocean Water" (2001); Fedkiw, Stam and Jensen, "Visual Simulation of Smoke" (2001);
Nguyen, Fedkiw and Jensen, "Physically Based Modeling and Animation of Fire" (2002); Feldman,
O'Brien and Arikan, "Animating Suspended Particle Explosions" (2003); Zhu and Bridson, "Animating
Sand as a Fluid" (2005). For snow: Fearing, "Computer Modelling of Fallen Snow" (2000); Jakob, Hasan,
Yan, Lawrence, Ramamoorthi and Marschner, "Discrete Stochastic Microfacet Models" (2014); and dxu's
[wobble-fx snow demo](https://github.com/dxu/wobble-fx/tree/main/snow) (MIT), whose list of twelve
layers this plan follows. Ray's version is to be written from the published methods.
