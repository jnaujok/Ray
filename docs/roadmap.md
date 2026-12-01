# Ray roadmap

What comes next, release by release. Each item says why it's worth doing and roughly what it
costs: **S** about a day, **M** about a release, **L** several releases. Items marked
**changes images** alter rendered output, which touches the ray tracing logic that `CLAUDE.md`
asks to be changed only on request; they are listed here as that request, item by item, once a
release takes them up. Items not so marked keep every image byte for byte the same.

The same plan, in short, is the "Coming releases" list in the [release gallery](gallery/README.md).
These steps came from a survey of the feature set at 2026-alpha-0.22.1 (2026-12-01).

## 2026-alpha-0.23: lights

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

## 2026-alpha-0.24: the rest of the survey

Everything else the survey suggested, by group, in priority order within each group. 0.24 may
well split into several releases; the order says which to take first.

### Performance

1. **Bounding boxes instead of spheres for the nearby-objects test of bounce light.** Long
   objects such as the mirror wall count as all around any point inside their bounding sphere,
   and that drives most of the bounce-light cost. *M, changes images.*
2. **An earlier stop for the lathe root finder.** Still the largest single cost in the torture
   test. *M, changes images.*
3. **Send large embedded files to engines outside SJSON.** Encoding the scene takes about 2.4 s
   for Benchy before any engine starts. *M.*
4. **SIMD traversal of the bounding volume hierarchy and its box tests.** A broad speedup with no
   visible change. *L.*

### Rendering quality

1. **Texture filtering and mipmaps, from ray differentials.** Fine textures such as the LROC
   albedo and the checkered floor alias in the distance. *M, changes images.*
2. **Motion blur.** The Apollo cameras already have shutter speeds; objects (and the camera)
   would take a motion over the shutter's time. *M, changes images.*
3. **A denoiser, with albedo, normal and depth passes.** Ray's own or an optional Intel Open
   Image Denoise, so a render needs fewer rays a pixel for the same quality. *M.*
4. **Layered materials: clear coat, sheen and thin-film iridescence.** Car paint, velvet, soap
   bubbles and oil slicks. *M, changes images* (only in scenes that use them).
5. **Uneven volumes:** smoke and clouds whose density is a texture, marched like the glass
   volumes. Today's haze is uniform or thins with height. *L.*
6. **Real caustics, by photon mapping.** Today they are a projected `caustics` pattern. *L.*
7. **Subsurface scattering:** wax, skin, jade and marble that light shines into. *L.*
8. **A path-tracing integrator as an option** beside the present one, for reference renders to
   check it against. *L.*

### Scene and format features

1. **OpenEXR output, with the denoiser's passes as layers.** The next step after Radiance HDR.
   *S to M.*
2. **Instancing:** one mesh drawn many times, each copy with its own transform and materials,
   costing its memory once. Rock fields and crowds; an `include` copies its contents today. *M.*
3. **Animation:** a keyframed camera and objects, and a frame range to render. The engine farm
   suits frame sequences. *M to L.*
4. **Fuller glTF materials:** metallic-roughness, normal maps, and emissive mapped to `glow`. *M.*
5. **A Tranquility Base showcase scene:** a large version of the 192×192 `tranquility_test.ray`
   on the LROC terrain with the Eagle. *M.* The licenses of any assets it adds must be checked
   first.

### Tooling

1. **Track render cost in CI:** compare the small torture render's `--stats-json` ray counts
   against the last release, so a change that costs more rays shows in its pull request. *S.*
2. **The editor's "Not yet" list:** moving objects by dragging them in the view (*M*), and adding
   csgs, meshes and text from the menus (*S*).
3. **Checkpoint and resume long renders:** save finished tiles, so an hour-long torture render
   survives a crash or a restart. *M.*
4. **Engine status in the master:** tiles and rays per second for each engine. *S to M.*
