# Sample scenes

The `.ray` files here are the test scenes from the original development in 1996–1997, converted
to JSON, and the Utah teapot. The regression tests render every scene and compare it with the
reference renders in [`tests/reference/`](../tests/reference). The binary originals were removed
when the binary format was dropped; they are in the repository's history.

| Scene | Saved in 1997 as | Notes |
|-------|------------------|-------|
| `axis_test.ray` | version 2 | Six colored spheres along the axes. One is partly transparent; its index was 1.0 in 1997 and is 1.5 now |
| `inside_sphere.ray` | version 2 | Camera inside a sphere |
| `mat_test.ray` | version 2 | Material test |
| `reflect_me.ray`, `reflect_test2.ray`, `reflect_test3.ray`, `reflection_test.ray` | version 2 | Reflection tests |
| `scan_test.ray` | version 2 | Reflective and transparent spheres on a plane. The glass sphere's index was 1.0 in 1997, which looked like glass only because refraction was computed wrong; it is 1.5 now (as in `lens_test` and `chromatic_test`) |
| `ser_test.ray`, `ser_test2.ray` | version 2 | Serialization tests (`ser_test2` renders blank: nothing is in view) |
| `spec_test.ray` | version 2 | Specular highlights |
| `test.ray` | version 2 | |
| `triangle.ray`, `triangle2.ray` | version 2 | Triangle primitives. `triangle2` gives its corners tilted normals, which fake a curve (and are what light it: its lights lie in the triangle's plane) |
| `xxx.ray` | version 1 | Read with the legacy number format |
| `huh.ray` | transitional | Version-2 header with legacy numbers; renders blank |
| `lens_test.ray` | | `scan_test` through a real lens: the built-in double Gauss wide open (f/2), focused on the glass sphere, with 1 scene unit = 10 cm and a 5×5 stratified sampler |
| `zoom_test.ray` | | `scan_test` through the zoom (`zoom-35-70mm`, 2026-alpha-0.38.4.20) at 35 mm and f/4.5, from the same place as `lens_test`, so more of the scene fits; focused on the glass sphere |
| `chromatic_test.ray` | | `scan_test` through an uncorrected BK7 singlet (stop behind it), whose colors focus apart: chromatic aberration (traced spectrally), plus the softness of one simple lens |
| `filtering_test.ray` | | Texture filtering (`textureFiltering`): a fine checkered floor running to the horizon, a far wall tiled with `textures/uv_grid.ppm`, the image on a sphere and solid checks on another, at one ray a pixel so aliasing would show |
| `denoise_test.ray` | | The denoiser (the camera's `denoise`): `soft_test.ray` at 240×180 with only four random rays a pixel, so its soft shadows, frosted glass and glossy reflections are grainy, smoothed by the denoiser at full strength while the checks, edges and outlines stay sharp |
| `motion_test.ray` | | Motion blur (`moving`): a red ball sliding to the right, a blue checkered ball rolling (moving and turning, its solid checks turning with it) and a yellow bar spinning about its middle, each with its shadow, at 16 rays a pixel |
| `animation_test.ray` | | Animation (2026-alpha-0.30, written by `tools/make_animation_scene.py`): 24 frames at 12 a second with a half-frame shutter, the camera swinging round on its `keys`: a red ball bouncing (eased at the top of each bounce), a blue box turning a whole turn at a steady rate and a pyramid, an instance of a mesh in the scene's `prototypes`, circling and spinning; each streaks as it moves. Render it with `raythrower --frames 0-23` |
| `layers_test.ray` | | Layered materials (`layered`): red paint under a clear coat, dark blue paint with rough aluminum flakes under a slightly rough coat, a deep red velvet with a pink sheen, a soap bubble (a free film over clear glass, its thickness from noise) and a black ball under an interference coating of index 2.2 whose thickness swirls, on a checkered floor; 240×80 |
| `gltf_materials_test.ray` | | glTF materials (a mesh's `modelMaterials`): `models/gltf_materials.glb`'s seven spheres dressed in their own materials, red plastic, gold, a textured sphere (base color, metallicRoughness and normal images: checks, bands of polished metal and rough paint, dimples), orange glowing bands (an emissive image), a clear-coated blue, a velvet with sheen and an iridescent black; 280×64 |
| `play_test.ray` | | Poses that `play` (2.1.0, written by `tools/make_mannequin.py`): a second at 24 frames a second of the wooden figure walking (a loop), a small instance of it, one walking backwards at half speed from frame 6, one waving once at twice its speed, and the puppet's head talking. Render it with `raythrower --frames 0-23` |
| `pose_test.ray` | | A mesh's `pose` (2.0.0): `models/mannequin.glb`, a small jointed figure written by `tools/make_mannequin.py` (as this scene is), four times over: at rest, at two moments of its walk, and waving. Its wood is a texture read in space, and stays with the skin as it bends |
| `face_test.ray` | | A pose's `morphs` (2.0.1): `models/puppet.glb`, a wooden puppet's head written by `tools/make_puppet.py` (as this scene is), with six faces: as its file has it, mouth open, smiling, asleep, cross, and part way through its `Talk` animation |
| `instances_test.ray` | | Instancing (`instance` and `prototypes`, written by `tools/make_instances_scene.py`): thirty boulders scattered over sandy ground, every one an instance of the one rock mesh (`models/rock.obj`, kept in `prototypes`) with its own position, turn and scale, most in the rock's noise-textured granite (the texture moves with each copy), a few in moss or sandstone of their own; three gold rings, instances of `models/ring.obj`, lie in front; 240×120 with a 2×2 stratified sampler |
| `bokeh_test.ray` | | A six-bladed iris (`blades`): a red-and-white ball in focus at 0.6 m before a wall of small lamps 10 m behind it, through the Helios 44-2 at f/2.8, so each lamp blurs into a hexagon; 240×160, a 5×5 stratified sampler. Written by `tools/make_historic_scenes.py`, like the next |
| `swirl_test.ray` | | The Petzval portrait lens wide open at f/3.6 on a quarter plate (108 mm wide): the lamps behind the ball blur into ellipses that turn round the middle, the Petzval's swirl, as the barrel cuts off the light toward the corners; 240×160 |
| `anamorphic_test.ray` | | An anamorphic attachment (a lens's `attachment`): the Speed Panchro at f/2 behind the Kowa-style 2× anamorphic on 35 mm film's 4-perf width (22 mm), 2.39:1 once unsqueezed, focused on a ball at 1 m, where the attachment squeezes 1.77×; the lamps 12 m behind blur into tall ovals; 240×100, a 5×5 stratified sampler. |
| `tilt_test.ray` | | A view camera's front tilt (a `view-4x5` body, the lens's `movements`): 0.6 m over a checkered table, looking down 18° at balls from 0.75 to 6 m through the Protar 200 mm at f/7.5, the front tilted 18.5° forward so the plane of focus lies along the table and every ball is sharp; 200×160, a 5×5 stratified sampler |
| `rise_test.ray` | | Front rise: an 8 m tower 13 m off from a level 4 × 5 camera 1.5 m up, the front raised 38 mm so the whole tower is in frame with its sides upright; 128×160 |
| `daguerreotype_test.ray` | | The Giroux daguerreotype camera (`giroux-daguerreotype`): the Chevalier landscape lens at f/15 on a whole plate, a mirror image, so the sign behind a ball and a box reads backward, on the plate itself since 0.29.6 (the `"daguerreotype"` stock, 15 minutes at the lens's stop): iodized silver sees only violet and blue, so the red checks come out dark, the blue ones nearly as pale as the white, and the gold sign dim, in silver-mercury highlights on the plate's dark mirror; 209×160 |
| `emulsions_test.ray` | | Emulsions (written by `tools/make_emulsion_scenes.py`, like the two below): a still life in sunlight (red, orange and yellow fruit, a green bottle, a blue vase, a purple plum and a gray scale) on Kodak Verichrome, an orthochromatic `film` blind to red, developed 1.2 times as long (`development`) and printed in sepia (`tone`): the apple comes out nearly black, the vase pale; 240×160, a 4×4 stratified sampler |
| `tube_test.ray` | | A camera tube (the `tube` color model): a 1950s television studio (a desk, a globe, a red vase with white flowers, a lit lamp before a dark curtain under a "RAY TV" sign) through an image orthicon on the 405-line standard: the lamp squeezed by the tube's knee with a dark halo round it, noise in the blacks, the 3 MHz bandwidth's softness and aperture correction's edges; 320×240 (too small for the lines themselves to show) |
| `sensor_test.ray` | | A digital sensor (the `sensor` color model): a street at night under sodium and LED lamps through a CCD behind a Bayer filter at ISO 800: the lamps bloom into vertical streaks and smear faintly along their columns, the bars of a fine grille pick up false color from the demosaicing, and the shadows are noisy; 240×160 |
| `filters_test.ray` | | Filters (written by `tools/make_filter_scenes.py`, like the two below): a farm under a deep blue sky with white clouds (a red barn, green trees, yellow flowers, a blue truck) on Kodak Panatomic-X black-and-white `film` through a Wratten 25 red filter, opened up by its filter factor: the sky goes dark and the clouds stand out, the barn pale and the trees dark; the sun a `"d65"` spectrum; 240×160, a 4×4 stratified sampler |
| `lamps_test.ray` | | Light spectra: a street at night lit by six `sphereLight`s of different `spectrum` (low- and high-pressure sodium, mercury, fluorescent, LED and tungsten), each over a colored box and a white ball, with `glow` bulbs of the same spectra and two `neon` sign tubes glowing `"neon"` and `"argon-mercury"`, through a six-point `star` filter; 240×160 |
| `spectral_test.ray` | | The camera's `"spectrum": "spectral"`: a single plano-convex N-BK7 element, uncorrected for color, at about f/8 on a frame 9 mm wide, focused on a checkered chart at 1.2 m, through a Wratten 47 blue gelatin behind the lens (a `rear` filter, traced as a plate): every camera ray goes as four single wavelengths, and only the blue ones reach the film, focused short of the yellow light the lens was focused in; 240×160 |
| `polarizer_test.ray` | | A polarizer (written by `tools/make_historic_showcases.py`): a mountain lake from a bank 9 m up, the sun high behind the camera, through a `polarizer` turned upright (`"angle": 90`): the sky ahead, about 90° from the sun, goes deep blue, and the reflections in the water and the cabin's window dim, the water now seen into (`layered` over a `transparent` base, its bed and stones under it); flat-shaded mountains from a height field; 240×160, a 3×3 stratified sampler |
| `cloth_test.ray` | | Cloth (written by `tools/make_cloth_scene.py`; added in 2026-alpha-0.29.8): a red-and-white checked tablecloth dropped over a round table, gold silk settled over a blue ball on the floor, and a blue-and-yellow flag pinned along its hoist to a pole, flying in a gusting wind, each a `cloth` of 36 masses across worked out as the scene loads (by the XPBD solver since 2026-alpha-0.34.1, baked into the scene); 160×120, a 3×3 stratified sampler |
| `kollmorgen_test.ray` | | A wide-angle adapter: the Planar 50 mm f/0.7 behind the Kollmorgen 0.73× adapter, wide open (f/0.72, 36.7 mm) on 35 mm film, as for *Barry Lyndon*'s candlelit scenes: the ball at 1.5 m sharp only at its middle, the lamps behind large discs that the adapter's edge cuts into cat's eyes toward the corners; 240×160 |
| `flare_test.ray` | | Ghosts and flare (a lens's `coating` and `ghosts`): a bright lamp up to the right over a gray bar through the Speed Panchro uncoated, as it was made in the 1930s, a third of its rays traced as ghosts; the flare lies across the frame, strongest opposite the lamp; 240×160, a 10×10 stratified sampler |
| `showcase_lantern.ray` | | Model showcase (written by `tools/make_model_showcases.py`, like the three below, at 1280×720; tested at 128×72 with a 2×2 stratified sampler): Microsoft's Lantern (CC0, `models/khronos/`) in its own glTF materials (`modelMaterials`), its glass glowing from the model's emissive image, at night by a brick wall (`textures/bricks.png` with its normal map) on wet cobbles whose puddles (a `noise` map on a mirror's `influence`, and the same noise taking out the stones' bumps) reflect a neon sign (the word "RAY" in Lato Bold wearing a pink `glow` in a cyan `neon` frame); the lamp's light comes from four small `sphereLight`s fading by the inverse square round its head (the model's glass is solid), and a black `haze` scatters it into halos (3 steps, `depth` 1); a walnut barrel with iron hoops; the adaptive sampler, `srgb`, `bloom` and `denoise` |
| `showcase_toycar.ray` | | Model showcase: the Toy Car (CC0) on its draped cloth in its own materials, its paint under the model's clear coat, its windows (`KHR_materials_transmission`, which Ray doesn't read) dressed by the `materialMap` as thin green glass, in a gray studio under a softbox (a `rectangleLight` with a glowing panel above it for the paint to mirror) and a blue rim light, through the double Gauss at f/2.8 with 30 mm a unit, so the 4 cm toy has a macro lens's shallow depth of field |
| `showcase_chair.ray` | | Model showcase: Wayfair's Sheen Chair (CC0) in its orange velvet (`KHR_materials_sheen`, a `layered` material's `sheen`) and Microsoft's BoomBox (CC0) glowing on the floor, in a room whose window lets in a low sun (a `directional` light with an angle) and the daylight of a `rectangleLight` across its opening, with one bounce of indirect light, an oak floor under a satin coat, a faint scattering haze that shows the sunbeam (3 steps), and `reinhard` |
| `showcase_helmet.ray` | | Model showcase: the SciFi Helmet (CC0) in its metallic-roughness and normal images on a black marble plinth (a `marble` texture under a clear coat) with a chromium cap, before two `neon` rings, cyan and magenta, that light it, on a black floor polished to a dark mirror, a soft key light whose glowing face the metal reflects, `reinhard` and `bloom` |
| `showcase_tranquility.ray` | | Tranquility Base showcase (2026-alpha-0.32, written by `tools/make_eagle_scenes.py`; 1280×720, tested at 128×72 with a 2×2 stratified sampler): the LM-5 Eagle prefab on the LROC terrain of the Apollo 11 site (`terrain/`) with its baked surroundings, under the 14.96° sun of AS11-40-5927, seen from 21 m south-southwest at eye height; the flag of 1969 (`textures/flag_1969.png`, drawn by the script) hanging from its crossbar 7.5 m west-northwest of the LM, an astronaut (NASA's model, as in `as11_40_5903_test.ray`) a step from it, the seismometer (a gold drum with two solar panels) and the laser reflector's tilted array of corner cubes in the foreground, and rocks half sunk in the regolith; the adaptive sampler, `denoise`, and Ektachrome MS at f/11 and 1/250 s. A layout after the Apollo 11 traverse map, not a survey |
| `texture_test.ray` | | Textures: a checkered floor, `textures/uv_grid.ppm` on a wall and a sphere, and a solid checker sphere |
| `primitives_test.ray` | | Cylinders, cones and boxes: a capped cylinder, an open tube lying on its side (lit only where light gets in), a cone, a truncated cone and a turned cube with `textures/uv_grid.ppm`, and a turned glass box |
| `torture_test.ray` | | Everything at once, at 1024×768: the teapot (polished marble, the Utah teapot's own 32 Bezier patches traced exactly) among a mirror sphere, a frosted glass sphere, a textured sphere, a solid-checker column, an open brushed and hammered gold tube, a hammered cone, a textured truncated cone, a glass cube with green swirls inside (its `attenuationColor` a `marble` texture), a brick box (a PNG texture with a PNG normal map), a textured triangle, a flint glass prism that splits what is seen through it into colors, and a die with drilled pips (both csgs), a gold torus (the `metal` material) standing on its rim, a purple cluster of four translucent metaballs (a `blob` with a `subsurface` material) behind the mirror sphere, the word "RAY" in beveled red letters (Lato Bold) standing on top of the mirror frame, on a reflective checkered floor before a mirror wall frosted in patches (its `roughness` a `cells` texture) in a wooden frame whose grain is bumped (the `pine` preset, turned along the frame), a malachite cone (a preset), lit by a sphere light, a point light, a rectangle light, a soft-edged spot light on the teapot with a `fresnel` beam that throws a dappled `caustics` pattern (its `filter`) and a low sun with an angle whose `intensity` is a `noise` texture, so cloud shadows lie across the floor, under the HDR sky `textures/sky.hdr` (turned so its sun is over the key light), which shows in the mirrors and glass and lights the diffuse surfaces, through the double Gauss stopped down to f/8 (200 mm a unit, focused at 18, so everything from the front row to the mirror is sharp) with a 5×5 stratified sampler (25 rays a pixel, each traced at four single wavelengths: spectral dispersion), each sample clamped at 1.5, with one bounce of indirect light (one ray a sample aimed at each of the two objects within 4 units that fill the most of the view) and a light haze that thins with height, so the far floor and the horizon fade into it (it scatters no light: halos cost too much render time here, and `glow_test.ray` shows them), a cyan `neon` wave over the mirror frame (intensity 8, with no red in its color so its core stays cyan instead of clipping to white), whose light washes the pale frame behind it, and a glowing box lantern on the checker column (both lights, a shadow ray each) and a touch of `bloom`, with `"weighted"` light sampling: two of its seven lights picked at each shaded point, and texture filtering (`textureFiltering`), so the floor's checks fade evenly toward the horizon, and a red-and-white checkered ball rolling to the right in front of the gold torus while the shutter is open (a `moving` sphere that moves and turns), so it streaks, and the camera's `denoise` at half strength, which smooths what grain the adaptive sampler leaves in the haze, glass and glossy surfaces, and three small rings at the front left, instances (silver, copper and the ring's own rainbow) of a ring mesh kept in the scene's `prototypes`, and the soap bubble rising and turning while the shutter is open: an `animated` object, at frame 12 of the scene's `animation` with a half-frame shutter, and smoke rising from that lantern (a `volumes` entry: a noise density in an ellipsoid with soft edges, thinning as it climbs and lit by the lantern and the scene's lamps, 2 steps on camera rays only), and caustics from a million photons sent at its mirrors, metals and glass, and Spot the cow standing on the green glass cube, read from her PLY file in her own texture, with dust in her creases (a `cavity` texture), and a blue-checked napkin draped across the bumpy yellow tube, a `cloth` worked out by the XPBD solver (baked into the scene, since 2026-alpha-0.34.1), and 3DBenchy, 2 units long, printed in orange plastic (the `printed` material, its 0.2 mm layers measured in the model file's own millimeters, since 2026-alpha-0.37.0), and a small furry monster sitting on the mirror frame (since 1.8.6; put there by `tools/add_monster_to_torture.py`: `fur` with a painted groom, wind and `detail` 0.3, its coat in the `kajiya-kay` hair model and its feet and tail tuft in `chiang`, and a `curves` smile), and two characters: a wooden figure on the frame (its `pose` part way from a walk to a wave, carried by an `animated` object, blurred by the open shutter, with a head of `fur` that goes with it and swings, 2.0.1 to 2.2.0) and a puppet's head that talks (2.0.1), and the surfaces of 3.x (3.3.1; put there by `tools/add_surfaces_to_torture.py`): a pillar of `old-brick` with a copper knob subdivided from a coarse cage on its cap, a stump of `oak-bark` with a mop of hair that pushes itself apart (`push`, `"detail": "auto"`) and a ball swung into it, and a boulder of `layered-rock`, all cut to 2 pixels |
| `solid_textures_test.ray` | | Solid textures and absorbing glass: a white marble sphere, a green marble cube, a wooden log and a wooden floor before a granite wall, three green glass slabs 0.15, 0.5 and 1.2 thick (the thicker, the darker), and an amber glass ball |
| `bump_test.ray` | | Bump and normal maps, and PNG textures: a brick wall (a PNG color texture and an interlaced PNG normal map) lit from the side, a hammered copper ball and an orange-peel ball (`noise` height maps), a box embossed with bricks by a 16-bit grayscale PNG height map, and a wood floor bumped by its own grain, with a 3×3 stratified sampler |
| `lights_test.ray` | | Spot and directional lights: a warm spot with a hard edge on a box, a white spot with a soft edge on a ball, a blue spot with a soft edge that is also a disc (`radius`), so the cone's shadows are soft, and a dim low sun with an angle of 4°, whose shadows blur the farther they fall, with a 4×4 stratified sampler |
| `panorama_test.ray` | | An equirectangular panorama (`"projection": "equirectangular"`), 128×64: four colored balls round the camera on a checkered floor, red ahead (+z) in the middle, green (+x) a quarter to the right, blue behind at both edges, yellow a quarter to the left, a turned slab overhead, a blue background for the sky |
| `environment_test.ray` | | An environment map: the HDR sky `textures/sky.hdr` behind the scene, in a mirror ball and through a glass one, lighting a white ball, a small red one and a checkered floor (`samples` 8, so the floor darkens under the balls), with a sun whose direction matches the sky's, with a 4×4 stratified sampler |
| `bounce_test.ray` | | Indirect light: a box room with a red wall on the left and a green one on the right, a white block and a white ball, lit only by a small rectangle light under the ceiling. One bounce of light gathered from the nearby objects (`"objects"`, 9 rays an object) bleeds red and green onto the white surfaces and fills the shadows and the ceiling, with a 3×3 stratified sampler at 160×120 |
| `bounce_hemisphere_test.ray` | | `bounce_test` gathered with the `"hemisphere"` method instead, at the same 54 rays a point (9 an object for the 6 objects in reach), for contrast: in a closed room none of its rays escape, so it is smoother for the same rays |
| `clouds_test.ray` | | Uneven volumes (2026-alpha-0.32): a bank of cumulus clouds over a meadow with a red ball and a pale box, a `volumes` entry 120 by 5 by 86 units whose density is `noise` stretched flat, thresholded by the map's `scale` and `offset` so it breaks into separate clouds; the sun lights them (`scatter` 1, `anisotropy` 0.45, 3 steps, camera rays only) and they dim it on its way to the ground, so they cast shadows across the meadow; 320×180, tested at 160×90 |
| `caustics_test.ray` | | Caustics (2026-alpha-0.33): a glass ball and a gold ring on a pale floor under one point light behind them; the ball focuses the light into a bright spot inside its own shadow and the ring throws a faint arc inside itself, from a million photons (`caustics`) gathered within 0.08; 320×240, tested at 160×120 |
| `smoke_test.ray` | | Smoke (2026-alpha-0.32): a column rising from a dark dish, a `volumes` entry with a turbulent `noise` density stretched upward, thinning as it rises (`heightFalloff`) and faded at its edges (`fade`), in a dark room; a warm spot light from the left and a blue one from the right light it from either side and cast its shadows; 320×240, tested at 160×120 |
| `haze_test.ray` | | Haze: an avenue of colored columns and balls receding along a checkered floor under a sky, fading into ground mist that thins with height (`density` 0.16, `heightFalloff` 0.7), lit by two point lights (one far down the avenue) and a sun, with a 2×2 stratified sampler at 160×120 |
| `glow_test.ray` | | Glowing objects: a night street, a wet reflective floor before a brick-colored wall, lit only by what glows (and a dim moon): a blue `neon` ring round a yellow neon bolt (`"smooth": false`), the word "RAY" in Lato Bold wearing a pink `glow` material with `samples`, and a lamp whose ball glows on a post, with a box and a mirror ball; black `haze` that `scatter`s their light into halos (`anisotropy` 0.35, 6 steps), `bloom` 0.12, a 3×3 stratified sampler and `srgb`; 320×240, tested at 160×120 |
| `materials_test.ray` | | The material presets: thirty spheres before a gray wall, one of each finish in the library (`{ "preset": name }`), in its order: the marbles, travertine, the granites, slate, sandstone, basalt, sand, concrete, terrazzo and terracotta, the seven woods, jade, amber, obsidian, malachite and lapis lazuli, the brushed metals and rust, lit by two point lights with the `corners` sampler |
| `projector_test.ray` | | Light profiles and filters: six spot lights on a wall, one of each beam `profile` (smoothstep, linear, cosine, gaussian, fresnel and a table with rings), a spot that projects `textures/uv_grid.ppm` onto the floor like a slide (its `filter`), a black marble ball in its beam, and a warm point light near the floor that falls off with the square of distance (`attenuation`) |
| `underwater_test.ray` | | Underwater: blue-green haze, a rippled sand floor (the `sand` preset and a stretched noise bump), a basalt boulder, a terracotta block, a jade ball and a travertine column, and sunlight that throws the `caustics` preset over everything (its `filter`) |
| `stride_test.ray` | | Poses that blur (2.1.1, written by `tools/make_mannequin.py`): 12 frames at 12 a second with the shutter open six tenths of each. The wooden figure walks fast, a smaller instance of it is carried along by an `animated` object, one waves, and one that hasn't started stays sharp |
| `subsurface_test.ray` | | Subsurface scattering (2026-alpha-0.33): a tan matte ball beside a `subsurface` one of the same color (red spreading furthest, then green, then blue) with a light gloss, and a thin green `subsurface` pane, lit mostly from behind by a sphere light, so light glows through the pane and softens the ball's shadow edge; 320×240, tested at 160×120 |
| `cornell_box.ray` | | The Cornell box (2026-alpha-0.33.1, written by `tools/make_cornell_scenes.py` from Cornell's measured data, a unit 100 mm): its white, red and green walls in their measured reflectances, the short and the tall block, lit only by its ceiling panel (a `glow` mesh with `samples`) with two bounces of indirect light, seen through the 35 mm lens on 25 mm film from 800 mm in front; 128×128, tested at 64×64 with one ray a pixel |
| `cornell_spheres.ray` | | The Cornell box with a mirror sphere and a glass sphere in place of the blocks, and the glass sphere's caustic from the panel's photons (`settings.caustics`) |
| `cornell_caustic.ray` | | The caustic test: the glass sphere alone, focusing the ceiling panel's light into a bright spot on the floor |
| `naujok_box.ray` | | The Naujok box: the Cornell box with the mirror and glass spheres, closed into a cube by a blue fourth wall across its open side, with the camera standing in that wall's plane, just inside it, behind an 80-degree lens (since 2026-alpha-0.33.3; before, the walls ran on back past the camera). The blue wall never shows directly, only in the light it throws back into the box and in the spheres |
| `cutout_test.ray` | | Alpha cut-outs (2026-alpha-0.33.5, written by `tools/make_cutout_scenes.py` with its two masks): a leaf (`textures/leaf.png`, cut out by its alpha) and a red lattice card (`textures/lattice.png`, a gray mask with round holes, cut out by its `luminance`) on flat cards over a checkered floor, lit by a low sun behind them and a dim lamp by the camera, so both cards and their shadows are cut out; 320×240, tested at 160×120 |
| `cutout_path.ray` | | The same with the path integrator (`settings.integrator` `"path"`, 4 bounces); 320×240, tested at 160×120 |
| `classic_test.ray` | | The freely licensed classic test models (2026-alpha-0.33.1, written by `tools/make_classic_scenes.py`) in a gray studio under a softbox: Spot the cow (`models/spot.ply`, Keenan Crane, public domain) in her texture (`textures/spot_texture.png`), Blender's Suzanne (`models/suzanne.obj`, subdivided twice, with grime in her creases from a `cavity` texture) and the Utah teapot (`models/teapot.bpt`) in white glazed porcelain; 320×180, tested at 160×90 |
| `classic_scans.ray` | | The Stanford scans, from `models/classic/` (run `tools/fetch_classic_models.sh` first; not in git, and not tested): the bunny in mottled dark terracotta with white slip in its hollows (a `height` cavity texture: white below the surface's local average, darkened above it where hands wore it, with a ragged edge), polished on those oiled tops (more height-mode cavity maps sharpen its sheen and cut its sand-grain bump there, and the slip has no sheen) and sand-grain bump, the dragon in carved jade (`subsurface`; the figurine's own material isn't recorded), the Happy Buddha in polished rosewood and the armadillo in an action figure's tan plastic, each mirrored in z into the scene's left hand; 640×360 |
| `classic_nefertiti.ray` | | The bust of Nefertiti (2026-alpha-0.33.1.1), the Neues Museum's 2008 scan from `models/classic/` (run `tools/fetch_classic_models.sh` first; CC BY-NC-SA, not in git, and not tested): 3.2 million vertices in the scan's own photographed colors, on a dark plinth before a dark backdrop, turned from the OBJ's z-up millimetres and mirrored in x; 480×640 |
| `classic_nefertiti_turntable.ray` | | The bust of Nefertiti turning a full circle (2026-alpha-0.33.1.2): `classic_nefertiti.ray` with the bust on an `animated` object turned 360° about her own axis over frames 0 to 239 (24 a second, ten seconds), seen through the Nikkor 105 mm lens at f/11 focused on her face, so the backdrop just softens, with a 4×4 stratified sampler (not tested: needs the fetched model); 720×960 |
| `classic_revit_house.ray` | | Autodesk's Revit sample house (2026-alpha-0.33.1.1), the glTF from e-verse's collection of famous sample models in `models/classic/` (fetched; not in git, and not tested): 444 meshes with no materials, so a white architectural model with its site cut out of the hill, seen from above; 640×360 |
| `khronos_poses.ray` | | Characters in poses from their own animations (2.0.0): Khronos' Fox looking round, running and walking, and Cesium Man, first as a file without a `pose` leaves him, then at rest and at two moments of his walk. From `models/khronos/` (run `tools/fetch_khronos_models.sh` first; not in git, and not tested). Fox: PixelMannen (CC0), rigged and animated by @tomkranis, made into glTF by @AsoboStudio and @scurest (CC BY 4.0). Cesium Man: Cesium (CC BY 4.0) |
| `mcguire_breakfast_room.ray` | | Scenes from Morgan McGuire's Computer Graphics Archive (2026-alpha-0.33.2, written by `tools/make_mcguire_scenes.py` from the archive's OBJ files, which `tools/fetch_mcguire_models.sh` downloads into `models/mcguire/`; not in git, and not tested), like the seven below, each OBJ split by material into OBJs Ray reads, each part wearing Ray materials translated from its MTL entry or chosen by hand. The breakfast room (Wig42, CC BY 3.0): low sun through the window blinds striping the table, the chairs and the wall, a sky, two bounces of light (`hemisphere`), `reinhard` and `denoise` |
| `mcguire_salle_de_bain.ray` | | The Salle de Bain (Nacimus Ait Cherif, CC BY 3.0): a wood vanity with bowl sinks and a sunken bath, lit by the archive's own window panel (a `glow` with `samples`) and two bounces |
| `mcguire_living_room.ray` | | The living room (Jay, "The White Room", CC BY 3.0): white sofas, a paper lantern and a fireplace, lit by the archive's four window panels and two bounces |
| `mcguire_fireplace_room.ray` | | The fireplace room (Wig42, CC BY 3.0): dark walls, arched windows (the archive's light panels), a round wooden table and a white sofa, two bounces |
| `mcguire_sponza.ray` | | Crytek Sponza (Frank Meinl, Crytek, CC BY 3.0), in metres: the sun falling into the atrium onto the floor between the curtains, the archive's height maps as bump maps; the plants, thorns and chains, drawn through alpha masks Ray didn't have in 0.33.2, are left out (as rendered then) |
| `mcguire_bmw.ray` | | The BMW (Mike Pan and Morgan McGuire, CC0), in metres: deep blue metallic paint under a clear `coat` (`layered`), chrome and glass, in a studio of glowing softboxes on a dark glossy floor |
| `mcguire_sports_car.ray` | | The sports car (Yasutoshi Mori, CC BY 4.0): red metallic paint under a clear coat, carbon and tinted glass, in the same studio |
| `mcguire_lpshead.ray` | | The LPS head (I-R Entertainment, Lee Perry-Smith's scan, CC BY 3.0): skin as `subsurface` over the scan's photographed color, its 16-bit height map (6000 × 6000) as a bump map, smoothed by `creaseAngle` (the OBJ has no normals), under a softbox key, a cool fill and a rim light |
| `mcguire_bistro.ray` | | Amazon Lumberyard Bistro, the exterior (Amazon Lumberyard, CC BY 4.0; 2026-alpha-0.33.5), in metres: a Paris street corner in the midday sun, the bistro's red awnings, its lamp post and planters. Its trees, hedges, ivy, flowers and chains are leaf cards cut out by their masks (a mesh's `cutout`, from the MTL's `map_d` or `map_Kd` alpha), so they shade the street as leaves; one bounce of light |
| `mcguire_san_miguel.ray` | | San Miguel 2.0 (Guillermo M. Leal Llaguno, CC BY 3.0; 2026-alpha-0.33.5), in metres: the hacienda's courtyard tables under its trees, the arcade beside them, the sun nearly overhead. Ten million triangles; the leaves of 95 of its 287 materials are cut out by their textures' alpha, so their shadows fall on the tables and tiles as leaves; one bounce of light |
| `soft_test.ray` | | Rough materials and area lights: three glass panes before a striped poster, clear, lightly frosted (roughness 0.08) and heavily frosted (0.3), a mirror ball and a brushed gold one (0.12), a post and a red ball casting soft shadows from a rectangle light overhead and a sphere light to the right, with a 6×6 stratified sampler |
| `csg_test.ray` | | Constructive solid geometry: a glass lens blank (two balls' intersection), a bowl (a ball with a smaller one and a turned box taken out, blue outside, white inside and clay at the cut rim, by `childMaterials`), a die (a rounded cube, itself the intersection of a cube and a ball, with six pips drilled in and painted black) and a hammered gold capsule (a cylinder and two balls, with a bump map), with a 3×3 stratified sampler |
| `models_test.ray` | | Model files: a puzzle cube from a VisCAM-colored STL, a gem from a Magics-colored STL (four faces with their own colors, four with the model's), both shown by the `faceColors` texture, and a ring from an OBJ file of quads with texture coordinates and normals, wearing an image texture, each placed by `fitSize` or `scale`, `rotation`, `align` and `translation`, with a 2×2 stratified sampler |
| `maps_test.ray` | | Texture maps: a glass ball frosted in patches (its `roughness` a `cells` texture), a mirror ball polished in patches (`noise` roughness), a glass ball whose index wanders from 1.1 to 1.9, a lace panel of clear glass and blue paint in a solid checker (each material's `influence` a texture), a floor bumped by noise whose `depth` varies by `cells`, and a spot light whose `tint` is a `marble` texture and whose `intensity` is `cells`, both read at the point it lights; a 3×3 stratified sampler |
| `spectral_lens_test.ray` | | `spectral_test`'s chromatic lens traced spectrally (`dispersion` `spectral`: four wavelengths a sample) from a camera that moves over the shutter (`move`), without its spectral filters: the GPU's check scene for them |
| `picks_test.ray` | | Weighted light sampling (`lightSampling` `weighted`, two picks among five lights) over the torture test's checkered floor, its coated UV-grid ball and velvet roll (layered materials over an `ambient` base), with `textureFiltering` and `denoise` on: the GPU's check scene for them |
| `volume_test.ray` | | Textures inside glass (`attenuationColor` as a texture): art glass with blue and red `marble` swirls, smoky quartz (`noise`), amber with dark flecks (`cells`), and gray veins floating in a clear block (`marble`); a 3×3 stratified sampler |
| `benchy_test.ray` | | 3DBenchy (`models/3DBenchy.stl`, 225,706 triangles) at its true size (60 mm long, 48 mm tall), printed in grey filament (#8E9089): the `printed` material with 0.2 mm layers stacked up the scene's y, 240 of them from keel to funnel; 1024×768 (its test renders it at 640×480), a 3×3 stratified sampler |
| `shapes_test.ray` | | The shapes of 0.16: a red torus tilted toward the camera, a gold disc standing up, a blue annulus on the floor, an open mirror-polished paraboloid (a dish), a capped green hyperboloid, a purple superquadric that is nearly a rounded cube (`e1` and `e2` 0.35), an orange pinched star (both 2.6) and a rounded box, with the `corners` sampler |
| `text_test.ray` | | Text from a TrueType font (`fonts/Lato-Bold.ttf`): "Ray 0.16" in beveled gold letters, "Typeset in / Lato Bold" in two centered lines, turned, and "CSG" carved out of a rounded slab (a csg difference), with the `corners` sampler |
| `patches_test.ray` | | Bezier patches: the Utah teapot as Martin Newell's 32 bicubic patches (`models/teapot.bpt`, traced exactly) on the right, beside the mesh teapot made from them on the left, in the same red glaze, with the `corners` sampler |
| `curves_test.ray` | | Curves (1.8.1): the same five points as straight pieces (red), a Catmull-Rom curve (green) and a cubic B-spline (blue), with small spheres on the points; a spring that tapers to a point; a tuft of 260 round blades of grass, each tapering to its tip; and a tuft of 120 flat ribbons with a checker texture along them. Made by `tools/make_curves_scene.py` |
| `hair_test.ray` | | Hair (1.8.2): seven hanging locks of 300 strands each in the `hair` material: blond, red, brown and black by their melanin and pheomelanin, brown again but smoother, a dyed blue given as a `color`, and that blue in the cheap Kajiya-Kay model; path traced, 320×160. Made by `tools/make_hair_scene.py` |
| `fur_test.ray` | | Fur (1.8.3): six balls with 7,000 hairs each. Back: combed down, half as thick in some patches by a `density` map; the same drawn into clumps; loose curls. Front: fur that follows five guide hairs; light and dark patches from a texture read at each hair's root, longer in the dark ones; and a short, frizzy coat. Made by `tools/make_fur_scene.py`. Path traced with 12 bounces |
| `fur_motion_test.ray` | | Fur that moves (1.8.4; made by `tools/make_fur_scene.py`): three balls with 9,000 hairs each, one blown by a gusty wind, one with limp hair long enough to lie on the floor, and one whose hair is flung out as it spins twice a second; frames 0 to 23; 240×160 |
| `fur_touch_test.ray` | | Fur that touches (2.3.1; made by `tools/make_fur_scene.py`): two balls in the same limp hair, the second one's pushing each other apart (`push`), and a fringe that a ball swings through; frames 0 to 23, best at 18; 240×160 |
| `fur_detail_test.ray` | | Fur as fine as the camera sees it (2.3.1; made by `tools/make_fur_scene.py`): seven balls further and further off, each asking for 60,000 hairs with `"detail": "auto"`; 240×160 |
| `subdivision_test.ray` | | Smooth surfaces cut from coarse meshes (3.0.0; made by `tools/make_subdivision_scene.py`): at the back the cages as they are, and in front the surfaces: a cube, a cube with a sharp top and a partly sharp foot, a jack, a mug from an OBJ file (`models/mug.obj`) with a checker on its surface coordinates, an open sheet that keeps its corners, and the mannequin waving, bent first and smoothed after. Path traced with 2 bounces; 400×200 |
| `displacement_test.ray` | | Meshes pushed out by textures (3.1.0; made by `tools/make_displacement_scene.py`): a boulder from a cube and noise, a cobbled block whose edges stay whole, a brick chimney from an image of heights and one of colors, a hammered ball pushed in, and the mannequin waving in scales. Path traced with 2 bounces; 400×160 |
| `detail_test.ray` | | Surfaces cut as finely as the camera sees them (3.2.0; made by `tools/make_detail_scene.py`): a cobbled street of twelve faces between two stone walls of eighteen, a pebble with a copy of it far off, and a post with sharp ends. Path traced with 2 bounces; 320×180 |
| `relief_test.ray` | | The presets with a relief (3.3.0; made by `tools/make_relief_scene.py`): an old brick wall that turns a corner, a round well of new brick, cobbles and dry earth, an oak and a pine, a cliff of layered rock, a boulder and a stone wall. Path traced with 2 bounces; 320×200 |
| `monster_test.ray` | | Mosswick, a furry monster (1.8.6; made by `tools/make_monster.py`): a long coat whose length, thickness and clumps come from the red, green and blue of `textures/mosswick_groom.png` and its color from `textures/mosswick_coat.png`, read at each hair's root on the skin, blown by a gusty wind; short fur on its feet and eye stalks. Path traced with 12 bounces; 240×192, a 4×4 stratified sampler |
| `curves_round_test.ray` | | The same scene with the last tuft round as well, so all of it renders on the GPU (which leaves ribbons to the CPU); `tools/gpu_check.py` compares the two there. Made by the same script |
| `nurbs_test.ray` | | B-spline and NURBS surfaces: a gold torus made of rational quadratic circles both ways (a `bspline` with weights) in front of the analytic `torus` of the same size, and a bicubic B-spline sheet, gently waved, with `textures/uv_grid.ppm` running across all its patches and a fine noise bump, with the `corners` sampler |
| `lathe_test.ray` | | Solids of revolution: a black pawn and a white rook (profiles of lines and curves), a black queen (a smooth profile through points), a glass goblet, an open terracotta vase (the `terracotta` preset; an open profile, a shell) and an orange with a quarter cut away (`sweep` 270), with the `corners` sampler |
| `extrusion_test.ray` | | Extrusions and sweeps: a gold star tapered to a point, a blue square column twisted 120 degrees, a red frame with a round hole beveled front and back, a steel spring and a green closed loop of tube (sweeps along smooth paths) and a brown zigzag rail with a square cross-section, with the `corners` sampler |
| `implicit_test.ray` | | Implicit surfaces: a sphere from its formula beside the sphere itself, a gyroid's labyrinth cut down to a ball by a csg, and Taubin's heart, with the `corners` sampler |
| `blob_test.ray` | | Metaballs: five blue balls melted together, and an orange ball dented by two of negative strength, with the `corners` sampler |
| `fractal_test.ray` | | Fractals by sphere tracing: a mandelbulb, a Menger sponge and a Sierpinski tetrahedron, with the `corners` sampler |
| `apollo_lenses_test.ray` | | The Hasselblad Electric Camera (`body`): the 80 mm Planar at f/4 on Ektachrome MS, looking at three balls and a checkered target in sunlight, with a 3×3 stratified sampler |
| `film_test.ray` | | Kodak Ektachrome MS (`film` color model) on a 20 mm piece of film: gray steps a stop apart from 0.02 to 1.28, red, green and blue balls, and a far overexposed lamp whose light spreads into a red-orange halo (halation), with grain |
| `technicolor_test.ray` | | `film_test` on Technicolor three-strip (2026-alpha-0.38.4.20), 1/30 s for its ISO 8: the balls' red, green and blue deep and pure, the gray steps darker in the shadows under the print's silver key, and almost no grain |
| `technicolor_remix_test.ray` | | `technicolor_test` with its print's layers remixed (2026-alpha-0.38.4.22.1): cyan 1.25, magenta 1.1, yellow 0.8 and half the silver key, so the gray steps lean blue and the shadows open up |
| `lab_test.ray` | | `film_test` through the lab (2026-alpha-0.38.4.22.2): pre-flashed (0.08), printed warm (printer lights red 23, blue 28) and half bleach-bypassed (0.6): the shadows lifted, the colors muted and warm |
| `lab_cross_test.ray` | | `film_test` cross-processed with ENR 0.5 (2026-alpha-0.38.4.22.2): the grays yellow-green, the balls garish, the shadows deep |
| `reseau_test.ray` | | The Hasselblad Data Camera's Réseau crosses (drawn wider than the plate's own, and with more spread, so they show at this size): a bright white ball blooms over the cross on it, while the cross on a gray ball stays sharp |
| `tranquility_test.ray` | | Tranquility Base: a lunar module built from boxes, a rounded box and cylinders (gold foil on four legs) beside a flag, on `regolith` in low sunlight (a 0.53° sun) under a black sky, shot with the Data Camera, its 60 mm Biogon, Réseau plate and Ektachrome MS; an imitation of the Apollo 11 views of the LM, not a recovered camera station |
| `chess_dof_test.ray` | | Depth of field: a full chessboard in the Najdorf Sicilian, English Attack, after 1.e4 c5 2.Nf3 d6 3.d4 cxd4 4.Nxd4 Nf6 5.Nc3 a6 6.Be3 e5 7.Nb3 Be6 8.f3 Be7 9.Qd2 O-O 10.O-O-O Nbd7 11.g4 b5 (FEN `r2q1rk1/3nbppp/p2pbn2/1p2p3/4P1P1/1NN1BP2/PPPQ3P/2KR1B1R w - - 0 12`), played out by python-chess, the pieces and board Poly Haven's Chess Set (CC0) read from its glTF (`node` picks each piece, and the board), lacquered and polished in the set's own JPEG textures (`image` textures through the models' UVs) on its marble board, through the double Gauss wide open (f/2.02) focused on Black's pawn on e5, with twelve small lights behind the board that blur into bokeh discs; 160×120, a 3×3 stratified sampler. Written by `tools/make_showcase_scenes.py` |
| `arrive_test.ray` | | Characters that go places (2.1.2, written by `tools/make_mannequin.py`): 60 frames at 24 a second with the shutter half open. The wooden figure walks in, carried by an `animated` object, and its `pose` goes on to a wave (`next`) as it stops and turns to the camera; a smaller one crosses behind it; and one in a `moving` object goes from a fast walk on the spot to a slow wave |
| `furred_test.ray` | | Fur on characters that move (2.2.0, written by `tools/make_mannequin.py`): 24 frames at 24 a second with the shutter half open, three figures of 24,000 hairs each. One walks in, carried by an `animated` object, in long limp fur that swings with its stride (`motion`); one walks on the spot in short fur that only goes with its skin; and one waves, its fur hanging from its arm |
| `monster_walk_test.ray` | | Mosswick walking (2.3.0, written by `tools/make_monster_walk.py`): the furry monster of `monster_test.ray` on a skeleton of 17 joints (`models/mosswick.glb`), carried along by an `animated` object at his walk's own pace, his coat groomed by the same painted pictures and swinging as he goes. 29 frames at 24 a second with the shutter half open; 160×100. `tools/make_monster_walk.py bog` writes the larger film, `mosswick_bog.ray` |
| `as11_40_5903_test.ray` | | A recreation of NASA photograph AS11-40-5903: Buzz Aldrin (NASA's public-domain astronaut model, its arms lowered by `tools/pose_astronaut.py`) in a white suit with a gold `metal` visor that reflects Neil Armstrong (a second copy, behind the camera) and the lunar module (NASA's model, its glTF base colors through `faceColors`), the Solar Wind Composition foil and the flag (from ALSJ dimensions), on regolith under a 15° sun and a black sky, with Earth small and high; shot on the Data Camera with its 60 mm Biogon, Réseau plate and Ektachrome MS, one bounce of indirect light; 128×128. Written by `tools/make_showcase_scenes.py`. The camera was placed by eye against the photograph, not from a recovered camera station |
| `as11_40_5927_test.ray` | | A recreation of NASA photograph AS11-40-5927 (Apollo 11, GET 110:53:38): the LM-5 Eagle (`models/apollo/lm5_eagle.ray`, brought in by an `include` and turned), its aft equipment bay to the right and its footpads 4 cm into the ground, a low rock half sunk in the foreground, a white bag and a pole, on `regolith` under the sun as it stood then (14.96° up at azimuth 90.2°, a 0.53° disc); shot on the Data Camera with its 60 mm Biogon, Réseau plate and Ektachrome MS at f/11 and 1/250 s; on the LROC terrain (`terrain/apollo11_inner.glb`), colored by its LROC albedo texture (`terrain/apollo11_inner_albedo.png`) mottled by noise at 2 m, 20 cm and 1.5 cm in a `combine`, with pebbles and grain in its bump and an Oren-Nayar blend in its regolith, with the baked surroundings `terrain/apollo11_surroundings.hdr` as its `environment`; two bounces of `"hemisphere"` indirect light at 16 rays a point; 128×128. Written by `tools/make_eagle_scenes.py`, the view solved by `tools/solve_5927_view.py` from the footpads and the LM's shadow. Buzz Aldrin, who stands at the bay in the photograph, the PSEP and the flag are left out |
| `lens_cutaway_test.ray` | | The double Gauss built as glass (`lensElements`), cut away to show its six elements and stop, with its ray fans: on axis in red, green and blue (the C, d and F lines), and 0.7 of the field in orange, coming to the film; 320×180, a 2×2 stratified sampler. `cutaways/` holds one such scene for every built-in prescription, at 960×540 (the historic lenses' with their film), and the Speed Panchro behind the 2× anamorphic (its x-z section) and the Planar f/0.7 behind the Kollmorgen adapter, and the 4 × 5 view camera's Protar 200 mm focused at 1.9 m with fans from a table below, square to the film and tilted 18.5° forward. Written by `tools/make_lens_cutaways.py` |
| `images_test.ray` | | JPEG and WebP textures: the bricks of `textures/bricks.png` on three boxes, from the PNG, from a JPEG (`textures/formats/bricks.jpg`, quality 85, 4:2:0) and from a lossy WebP (`textures/formats/bricks.webp`, quality 80) |
| `blend_test.ray` | | Models read straight from Blender `.blend` files: the red and blue cube of `models/blend_legacy_zst.blend` (Blender 2.93's mesh layout, Zstandard-compressed, its one object named by `node`) and the gold pentagon with its tetrahedron child from `models/blend_modern_gz.blend` (Blender 4.2's attribute layout, gzip-compressed), colored by their materials through `faceColors` |
| `prism_test.ray` | | Dispersion: a flint glass prism (an intersection of three turned boxes) and a flint glass ball (index 1.62, Abbe number 20) before white bars on a black wall, which they fan out into a spectrum (spectral dispersion), with a 2×2 stratified sampler |
| `teapot_textured.ray` | | The teapot with `textures/uv_grid.ppm`, spherically UV-mapped about its vertical axis |
| `teapot.ray` | | The Utah teapot (Martin Newell, 1975): a smooth, double-sided mesh of 6,320 triangles, from the triangulated model in [alecjacobson/common-3d-test-models](https://github.com/alecjacobson/common-3d-test-models), converted with `tools/obj_to_ray.py --smooth --double-sided --weld` |

Two 1997 files, `yyy.ray` (saved by an in-between build that wrote an extra, undefined field) and
`stream_test1.ray` (debug-heap fill bytes, not a scene), could never be read and were not
converted.

## Scene files

A saved `.ray` file is an IASLib resource archive (`CResourceFile`, starting `IASRES`): resource
1/1 is `scene.json`, the scene below, and folder 2 holds every file the scene uses (texture images),
each named as the scene names it. Files a scene names are looked for in its archive first, then on
disk relative to the scene file. A `.ray` file can also be the plain JSON itself, as the sample
scenes here are; `raythrower scene.ray --save-json out.ray` writes one from an archive, with the
files it uses extracted beside it, and `--save` turns it back into an archive. A file named outside
the scene's directory (absolute, or climbing out with `..`) is stored under `files/`.

## The JSON format (version 3)

A scene is one JSON object. Fields marked *required* must be there; any other field that is left
out takes the default shown. A field the program doesn't know is an error, so a misspelling is
reported rather than ignored, and every error names where it is (`objects[2].materials[0]: unknown
field "colour"`). Vectors and colors are `[x, y, z]` and `[red, green, blue]` arrays; colors are
linear, with 1 as full brightness, and may go above 1. Saved files round numbers to six decimal
places.

| Field | | |
|-------|-|-|
| `format` | required | `"Ray scene"` |
| `version` | required | `3` |
| `settings` | | Render settings, below |
| `background` | `[1, 1, 1]` | The color of rays that hit nothing, unless there is an `environment` |
| `environment` | none | What rays that leave the scene see instead: a sky gradient or an HDR image of the surroundings, which can also light the scene. Below |
| `haze` | none | An atmosphere: haze, fog or ground mist that what is far away fades into, and that dims light on its way to a surface. Below |
| `volumes` | `[]` | Smoke, clouds and other uneven or local volumes (2026-alpha-0.32): each a haze, written as `haze` is, kept inside its own `boundsMin` and `boundsMax`. Below `haze` |
| `camera` | required | Below |
| `prototypes` | `[]` | Objects that are never drawn themselves, only copied by `instance` objects (by their `name`): meshes, or includes that bring meshes. Written as the objects are |
| `objects` | `[]` | Spheres, planes, cylinders, cones, boxes, triangles, and meshes, below |
| `lights` | `[]` | Lights, below |

**`settings`**

| Field | Default | |
|-------|---------|-|
| `imageWidth`, `imageHeight` | `640`, `480` | Image size in pixels |
| `imageFile` | `"ray.out"` | Where `raythrower` writes the image, unless given `-o` |
| `colorDepth` | `8` | Bits per channel (kept from 1997; images are always 8-bit) |
| `maximumDepth` | `16` | How many levels deep a ray may be traced: the ray from the camera is level 1, and each reflection or refraction one more, so 16 allows 15 bounces |
| `depthThreshold` | `0.01` | A ray whose influence on its pixel falls below this is not traced further. A reflected or refracted ray carries its parent's influence times its material's share, so rays off a weakly reflective surface stop after a few bounces; between strong mirrors `maximumDepth` stops them |
| `indirect` | none (off) | Light bounced between surfaces, below |
| `caustics` | none (off) | Light focused by mirrors, metals and glass, by photon mapping, below (2026-alpha-0.33) |
| `lightSampling` | none (`"all"`) | Which lights each shaded point is lit from, below |
| `integrator` | none (`"whitted"`) | How light is gathered: Ray's own, or a path tracer for reference renders, below (2026-alpha-0.34) |
| `device` | `"cpu"` | Where `raythrower` traces the scene (2026-alpha-0.38.1): `"cpu"`, `"cuda"` (an NVIDIA GPU, in a build with `-DRAY_CUDA=ON`), `"hybrid"` (the GPU beside the CPU's threads, 2026-alpha-0.38.5.1) or `"auto"` (the GPU when it can render the scene, else the CPU). `--device` overrides it. The GPU's images match the CPU's closely, not byte for byte |
| `textureFiltering` | `false` | Whether `checker` and `image` textures average over each ray's footprint, below |
| `animation` | none (a still) | The frames of an animation, below (2026-alpha-0.30) |
| `passes` | `false` | Whether each tile also gathers every pixel's albedo, normal and depth (the layers of an OpenEXR file; `raythrower --exr` turns it on for its render, so a scene seldom needs it). Changes nothing in the image |
| `noiseFrame`, `noiseSample` | `0`, `0` | A noise seed: which frame and sample of a sequence this render is (0 to 2147483647 each), so each has noise of its own (where the sampler's rays fall in a pixel, where they cross the lens, and every area light, rough reflection and gathered-light sample after them) and the same frame and sample always render the same. Both 0 is the scene's own noise, as before; RayCore's `ray_renderer_set_seed` sets them. The photon map and lens flare don't change with it |
| `reserved1997` | | Settings the 1997 code defined but never implemented (anti-aliasing, caustics, focal blur, haze, and so on), kept so nothing is lost. Only the ones that differ from their defaults are written. The tracer ignores them. |

**`settings.animation`** (2026-alpha-0.30): a scene whose camera has `keys`, or that holds
`animated` objects or a character whose `pose` has a `play` (2.1.0), is an animation. These settings say which frames it has and which one the
scene shows:

| Field | Default | Meaning |
|-------|---------|---------|
| `start`, `end` | `0`, `start` | The first and last frames. `end` can't come before `start` |
| `step` | `1` | Frames from one rendered frame to the next (above 0; a part frame is fine) |
| `fps` | `24` | Frames a second, for whoever turns the frames into a film; the tracer doesn't use it |
| `frame` | `start` | The frame the scene shows when no frame is asked for (the editor, a plain `raythrower` run) |
| `shutter` | `0` | The share of a frame the shutter is open, from 0 to 1. Above 0, whatever moves between `frame` and `frame + shutter` streaks (motion blur, below), as a film camera's 180° shutter is `0.5` |

`raythrower --frame n` renders one frame and `--frames a-b` a run of them, each into its own
files (see `raythrower/README.md`). Keys before `start` or after `end` still shape the curve.

**`settings.caustics`** (2026-alpha-0.33): light that mirrors, metals and glass focus or bend
onto the surfaces around them (the bright spot in a glass ball's shadow, the arc inside a ring),
which shadow rays can't find, since glass and mirrors block them. Before the trace, each light sends
`photons` (required, 0 to 100,000,000; 0 for none) toward the scene's bounded objects that have a
`reflective`, `metal` or `transparent` material, shared evenly among them: a point or area light
into the cone each fills, sunlight as parallel rays across it, and (since 2026-alpha-0.33.1) a
glowing object that lights the scene (a `glow` with `samples`) from points of its surface as seen
from each object's middle, carrying the light that patch gives there. Each photon carries an even share of
the light's power and is followed through the scene, reflected by mirrors and metals (their tint,
the metal's Fresnel reflectance, and roughness) and bent by glass (its index, roughness, color and
`attenuationColor` over the distance inside; dispersive glass sends it on as one of red, green or
blue), choosing among an object's materials by Russian roulette, for at most `bounces` (default
`8`, 1 to 64) surfaces. Where one that has passed at least one such surface meets a surface with a
diffuse material it is kept. A shaded diffuse point adds the photons within `radius` (default
`0.05`, scene units; a cone filter, so a caustic's edge stays sharp) that arrived from its side,
times `strength` (default `1`, 0 to 100), as a light along its normal. A photon carries the light a
lamp gives at the first surface it meets, falling off with the square of the distance from there,
so the caustic of a lamp that fades with distance matches it. More photons and a smaller radius
give sharper, cleaner caustics; too few for the radius show as blotches. The photons are sent
once, as the scene is prepared, in runs on every core whose results are joined in a fixed order, so
every thread and engine builds the same map and the image is the same however it is split. They
are not in the ray counts. Only bounded objects are aimed at, so an infinite mirror plane casts no
caustics; a large mirror's photons spread thin over a wide area, so it adds a little light rather
than a caustic.

**`settings.indirect`**: light bounced between surfaces, a "poor man's radiosity": colors bleed
from one surface onto another, and shadows and corners get fill light instead of going black. It
works at every point a ray hits on a surface with a `diffuse` material. The light gathered there,
times `strength`, lights the point's diffuse materials as a light straight along the normal.
Whatever a gathering ray meets sends back only the light it scatters diffusely: its diffuse
materials lit by the lights (with shadows) and the sky, what glows (`ambient`), and, while
`bounces` are left, its own gathered light; reflections, highlights and refraction don't count. All
of it is worked out from the ray alone (its sample point in its pixel), with no cache, so a
stratified sampler smooths it and every thread and networked engine gives exactly the same image.
Gathered light respects the camera's `clamp`. Two methods:

- **`"objects"`** (the default): each object near the point is treated as a light. The scene's
  tree finds the objects whose bounds come within `distance`; of those, the `objects` that fill the
  most of the point's view (an object's share of it is the solid angle of the narrowest cone about
  the line to its bounding box's middle that holds the whole box; a plane's is the disc of it within
  `distance`) each get `samples` rays aimed evenly over that cone. A ray counts only if that object
  is the first thing it meets, so no direction counts twice, and it counts by the cosine at the
  point and the solid angle it stands for, so the answer is right whatever the number of rays. An
  object whose cone would be half the view or more (a point close beside a long wall) is gathered
  from over the whole half above the point with `samples` rays. An object the point is inside the
  bounding box of (the room it stands in, a mesh it is part of) is gathered from over the whole half
  above the point too, with four times `samples` rays (since 2026-alpha-0.21: spread that thin, one
  ray showed as speckles), and a closed object (a sphere, a box) lights itself when seen from
  inside. Until 2026-alpha-0.24 an object's share was the cone of its bounding sphere, and a point
  inside that sphere counted as inside the object, which gave the space all round a long object
  four times the rays.
  Cost: at most `objects` × `samples` gathering rays at each diffuse hit (four times that for an
  object around the point), each shading what it meets with direct light (more with `bounces`
  above 1), so it stays predictable however big the scene.
- **`"hemisphere"`**: `samples` rays spread by the cosine over the whole half above the point, each
  reaching `distance`. Nothing nearby is missed, but most rays in an open scene hit nothing. Cost:
  `samples` gathering rays at each diffuse hit. A ray that hits nothing in reach brings nothing:
  distant light is the sky's and ambient's to give.

With either, each sample gathers with `samples` rays (per object) at the first bounce and one at
every bounce after it, so the cost grows with `bounces` instead of multiplying; a scene with a 5×5
sampler and `samples` 1 still gathers 25 directions a pixel. One bounce is usually enough.

**`settings.lightSampling`**: which of the scene's lights and glowing objects (those with
`samples`) light each shaded point. `{ "method": "all" }`, the default (and what leaving it out
means), traces every one at every point. `{ "method": "weighted", "picks": 2 }` picks `picks`
(default 2, up to 64) of them at each point instead, each with a chance that follows a guess at how
much it adds there: its light toward its middle, unshadowed (with its cone, filter, tint and
attenuation), times the cosine there, and for a glowing object its glow times the solid angle it
fills. A tenth of every pick is shared evenly among them all, so one the guess misses still gets
picked now and then. A picked one is shaded as `"all"` would shade it (every sample of an area
light, every shadow ray toward a glowing object) and its light divided by the chance of picking it,
so the light is the same on average and only the noise moves; a light picked twice is shaded once
and counted twice. A point with no more lights that can reach it than `picks` traces them all. The
picks come from the ray's own sample point, so threads and engines trace the same image. Use it in
scenes with more lights than a point needs: the torture test (seven lights) traces two a point.
Lights that can add nothing at a point (behind every material there that takes light, outside a
spot's cone, on a mirror or glass) cast no shadow rays with either method. Haze scattering and the
environment's sky light always use every light.

**`settings.integrator`**: how light reaching a surface is found (since 2026-alpha-0.34).
`{ "method": "whitted" }`, the default (and what leaving it out means), is Ray's own: mirrors,
metals and glass send their reflected and refracted rays on, matte surfaces are lit by every light
and glowing object directly, by `indirect` gathering for light bounced between surfaces, and by
`caustics` for light focused by mirrors and glass. `{ "method": "path", "bounces": 8, "roulette": 3 }`
is a path tracer, for reference renders to check the other against. Each camera sample follows one
path: a matte surface is still lit by the lights directly, then sends one ray on in a random
direction, spread by the cosine over the half above it, and whatever that ray meets (another matte
surface, a mirror, glass, the sky) is shaded the same way, so light bounced any number of times and
through any surfaces comes back along it. A path ends after `bounces` bounces off matte surfaces
(default 8, up to 64); from the `roulette`-th on (default 3) each may end at random, with the
chance of going on its surface's brightest albedo (from 1 in 20 to certain), and what comes back is
divided by that chance. `indirect`, `caustics` and `ambient` materials (the stand-in for bounced
light) are left out, since the paths find that light themselves: caustics come from paths that
reach a glowing object through a mirror or glass (a point, spot or directional light, which no ray
can meet, throws no caustic). A glowing object with `samples`, or the environment's sky with
`samples`, already lit a matte surface directly and isn't counted again where a path leaving it
meets it; past the first bounce they, and area lights, are lit from one point a surface instead of
all their samples, since a pixel's many paths share the work. Haze adds its scattered light along
every ray of a path, as it does for reflections. A path tracer needs many samples a pixel for a
smooth image: a stratified sampler of 16 × 16 or more (`raythrower --aa stratified:grid=16`),
or `raythrower --integrator path` to trace any scene this way. The paths' random choices come from
each sample's own point, so threads and engines trace the same image.

**`settings.textureFiltering`**: `true` has `checker` and `image` textures average their color
over the patch of surface a ray covers, so fine checks and detailed images don't alias in the
distance or on a surface seen edge on (since 2026-alpha-0.25; off by default, which renders exactly
as before). Each camera ray carries a footprint that starts at the camera and widens by the angle
one pixel takes up; a reflected, refracted or bounce ray starts as wide as its parent had grown.
Where a ray meets a surface, the footprint is stretched along the ray's direction by how obliquely
it meets it (at most 16 times) and measured in surface coordinates and texture space. A checker
averages its two colors over a box that size exactly (`solid` checks over a cube in space); an
image looks the footprint up in its mipmaps, halved again and again in linear color, between the
two levels nearest its width. Other textures, light filters and bump maps look up the point alone.
It costs little (the torture test at 160×120 takes about 1.5% longer) and casts no rays, though
weighted light picks, which follow colors, move a little. The torture test and
`filtering_test.ray` use it.

A sample's rays start from its sample point (where it fell in its pixel, as a rough mirror's
direction does) and spread from there by the R2 sequence, so over a stratified sampler's samples
they cover each object's cone evenly: `samples` 9 with a 3×3 sampler gathers 81 directions an
object a pixel. (2026-alpha-0.14.1 measured an even grid of rays, one a cell, laid out by the
sample's index: it was 10 to 20% noisier than this.) Each gathered ray is limited by the camera's
`clamp`, as samples are.

How many rays: `tools/bounce_sweep.py` measures noise and time against `samples`. On
`bounce_test` (a closed room) the noise falls about as one over the square root of the rays and
the time grows with them: 1 ray an object is grainy, 9 halves the noise of 2, and past 25 each
step buys little. In a closed room `"hemisphere"` is several times smoother for the same rays a
point, since none of its rays escape; `"objects"` pays off in open scenes, where most of the
hemisphere's rays find nothing.

| Field | Default | |
|-------|---------|-|
| `method` | `"objects"` | `"objects"` or `"hemisphere"`, above |
| `bounces` | required | How many times light may bounce, 0 (off) to 8 |
| `samples` | `4` | Gathering rays at the first bounce (for `"objects"`, per object), 1 to 256 |
| `objects` | `8` | For `"objects"`: the most objects one point gathers from, 1 to 64 |
| `distance` | `10` | How near an object must be (`"objects"`), or how far a ray reaches (`"hemisphere"`), in scene units (more than 0, at most 1,000,000) |
| `strength` | `1` | A scale on the gathered light, 0 to 100 |

**`haze`**

A ray is blended toward the haze's `color` by how much light gets through the haze along it, the
transmittance `exp( -∫ density )`: as far as what it hits, or 1,000,000 units for a ray that leaves
the scene, so the sky is hazed too. Light from a light to a surface is dimmed by the same
transmittance along its path. Sunlight (a `directional` light) comes from outside the scene, so
in haze that is the same everywhere it isn't dimmed (its path would never end); with a
`heightFalloff` it is dimmed over its whole path up and out of the haze. The integral has a closed
form, so haze costs almost nothing.

With `scatter` the haze also lights up: light from every light and glowing object (`glow` with
`samples`) that reaches a point in the haze is scattered toward the eye (single scattering), so
lamps wear halos, spot lights show their beams and shadows cut through the mist. Along each ray
into the scene, `steps` points are chosen; for a light that fades with distance (or a glowing
object) they crowd toward it (equiangular sampling), for sunlight and lights that don't fade they
follow the haze (the transmittance), and from each a shadow ray goes to the light. The haze sends
light on by the Henyey-Greenstein phase function: `anisotropy` 0 scatters evenly every way,
toward 1 mostly onward (a halo seen looking at the light), toward -1 back. A scattering haze's
`color` is still what far things fade into, so a black haze lit only by its lamps is a night mist.
The scattered light is noise a pixel's samples average out; it costs a shadow ray a step for every
light, so `depth` can keep it to the camera's rays (`1`) and those a mirror or glass sends on.

| Field | Default | |
|-------|---------|-|
| `color` | `[0.7, 0.75, 0.8]` | What the haze looks like, and what far away things fade into |
| `density` | required | How thick it is, per scene unit, at `baseHeight` (0 to 1,000,000). It can be a texture (2026-alpha-0.32): uneven haze, below |
| `heightFalloff` | `0` | With 0 the haze is the same everywhere. Above 0 it thins by e for every 1 / `heightFalloff` units above `baseHeight` (and thickens below it), like mist lying on the ground. Up is +y |
| `baseHeight` | `0` | The height where the haze is `density` thick |
| `scatter` | `0` (off) | How much of the light the haze takes out it sends on, 0 to 1 (its albedo): the halos, beams and shafts above |
| `anisotropy` | `0` | Which way it scatters, from -0.95 (back) through 0 (evenly) to 0.95 (onward): Henyey-Greenstein's g |
| `steps` | `8` | Points along each ray it scatters from, 1 to 256 |
| `depth` | `0` (every ray) | How deep in reflections and refractions rays still gather scattered light, 0 to 1000: `1` is the camera's rays and what they meet in one mirror or pane |

| `boundsMin`, `boundsMax` | none (everywhere) | Opposite corners of a box the haze stays inside (2026-alpha-0.32); outside it the air is clear. Needed with a textured `density`, `shape` or `fade`, and in every `volumes` entry |
| `shape` | `"box"` | `"ellipsoid"`: only the ellipsoid the bounds hold, for a puff or a cloud (2026-alpha-0.32) |
| `fade` | `0` | How far in from the edge of the box or ellipsoid the density thins to nothing (smoothly), so the haze has soft sides (2026-alpha-0.32) |
| `step` | `0.1` | How far apart a marched haze is read, in scene units (2026-alpha-0.32) |

`scatter`, `anisotropy`, `steps` and `depth` are written only when `scatter` is on.

**Uneven haze: smoke and clouds** (2026-alpha-0.32). When `density` is a texture (see **Texture
maps**), it is read at each point in scene space, so the haze billows, drifts and breaks up; a
solid texture such as `noise` fits, with the map's `scale` and `offset` turning its 0 to 1 into a
density, and a negative offset cutting it off where it is low, so it breaks into separate clouds
or wisps (`"density": { "texture": { "type": "noise", "scale": 7, "stretch": [1, 0.45, 1] },
"scale": 6, "offset": -3.6 }`). A `stretch` over 1 on y draws its features taller, as rising smoke
has; under 1, flatter, as a bank of cloud. `heightFalloff` still thins it with height on top. There is no closed form then,
so the haze is marched like a textured glass volume: each ray takes the density `step` units at a
time, read at a place within each step that differs from ray to ray of a pixel, and adds them up.
The march needs an end, so a textured density needs `boundsMin` and `boundsMax`; so do `shape`
and `fade`, which also march. Shadow rays through it are marched too, so smoke and clouds shade
what is behind them from the light, and a sun shining through clouds dapples the ground. A ray
that misses the box costs nothing, but each one through it costs a texture lookup a step (and
with `scatter`, a march to each light from each of its `steps`): a step about a tenth of the
texture's features, a few octaves and few scatter steps keep it quick.

**`volumes`.** The scene has one `haze`, its atmosphere; `volumes` holds any number more, each
written as `haze` is and each with bounds: a cloud bank in the sky, a column of smoke, a pool of
fog in a hollow, all at once, with or without a haze round them. A ray is seen through each
volume it crosses, the farthest first, after the haze; light is dimmed by each on its way, and
each that scatters adds its own scattered light. A uniform volume (a plain `density` in a box)
keeps the closed form over the stretch of the ray inside it.

**`camera`**

| Field | Default | |
|-------|---------|-|
| `position` | required | Where the camera is |
| `lookAt` | required | The point at the center of the image |
| `up` | `[0, 1, 0]` | Which way is up; the image's top edge faces this way |
| `verticalAngle` | `30` | Vertical field of view in degrees. The horizontal one follows from the image's shape, so pixels are square. |
| `projection` | `"perspective"` | `"equirectangular"`: a panorama of the whole surroundings from `position`, laid out as an `environment` image reads it: the top row straight up (along `up`), the bottom straight down, `lookAt`'s direction (level, with any tilt toward `up` taken out) in the middle and the direction to its right a quarter of the way to the right, so the picture wraps round at the left and right edges. Make the image twice as wide as it is tall. `verticalAngle` doesn't apply, and a panorama can't have a `lens`, `body` or `reseau` (it is a pinhole all the way round). Render it with `--hdr` to bake an environment map from a scene (as `terrain/apollo11_bake.ray` does) |
| `horizontalAngle`, `aspectRatio` | `40`, `1.333…` | Kept from 1997; not used for rendering |
| `sampler` | `"none"` | How each pixel is sampled: `"none"` (one ray through its center), `"corners"` (five rays, at its corners and center, about two per pixel), `"box"` (four rays, halfway from the center to each corner), or `"random"` (a center ray worth half the pixel and N random rays sharing the other half), `"stratified"` (an n×n grid of equally weighted rays, each at a random point in its cell), or `"adaptive"` (more rays only where a pixel's rays disagree) |
| `lens` | none | A real lens, below; without one the camera is a pinhole |
| `body` | none | A camera body: `"hasselblad-hec"` (the Electric Camera: 80 mm Planar, 55 mm format), `"hasselblad-hdc"` (the Data Camera: 60 mm Biogon with its Réseau plate, 53 mm format, and the crosses) `"hasselblad-lswc"` (the Super-Wide-Angle Camera: 38 mm Biogon), or a historic body (2026-alpha-0.29.4): `"mitchell-bnc"` (35 mm Academy, 22 mm wide, the Speed Panchro 50 mm; its shutter needs 10 mm behind the lens, an estimate), `"mitchell-bnc-lyndon"` (the BNC cut back for *Barry Lyndon*, the Planar 50 mm f/0.7, 2.5 mm), `"leica-m3"` (24 × 36 mm, the 1958 Summicron 35 mm), `"nikon-f2"` (2026-alpha-0.33.4: 24 × 36 mm, the Nikkor-P Auto 105 mm f/2.5 of 1971, a Xenotar type; set its `coating` to `"single"` as made, or `"multi"` for the 1973 Nikkor-P.C, and `"blades": 7`), `"view-4x5"` (120 mm across, the Protar 200 mm), `"view-8x10"` (245 mm, the Cooke Series XV at 312 mm), `"giroux-daguerreotype"` (a whole plate, 216 mm, the Chevalier landscape lens, a mirror image) `"image-orthicon"` (a 1950s studio television camera's 32 mm raster, the Speed Panchro 50 mm) or `"pye-mk3"` (2026-alpha-0.29.7: the BBC's Pye Mk III, as at Lime Grove's Studio D in 1963, its image orthicon on 405 lines behind the Cooke Ortal 50 mm; the turret's other lenses are `cooke-ortal-75mm`, `-127mm` and `-203mm`). It fills in what the camera doesn't give: the lens (a `lens` without a `prescription` or `surfaces` keeps the body's and sets the rest), its `sensorWidth`, its medium as the color model (a `film` of Ektachrome MS at 1/250 s and f/11, or f/8 for the HEC; since 0.29.6 a `"daguerreotype"` plate exposed 15 minutes at f/16 for the Giroux camera, and an image orthicon `tube` at f/5.6 for the studio camera and the Pye Mk III, the Pye's on 405 lines), the Réseau plate, the `clearance` and `mirror`. Polaroid bodies (2026-alpha-0.29.10) make the whole print, frame and all, so their format is the print's width: `"polaroid-swinger"` (1965: the single-element plastic `swinger-100mm` on `type-20`, 83 mm, 1/200 s at f/62 for the film), `"polaroid-colorpack"` (1969: the `colorpack-114mm` triplet on `polacolor`, 108 mm, 1/250 s at f/8.8), `"polaroid-big-shot"` (1971: Warhol's portrait camera, the `big-shot-220mm` f/29 meniscus fixed at about 1 m, which the lens's `focusDistance` should give, on `polacolor` at 1/50 s, as by its flashcube) and `"polaroid-sx-70"` (1972: the four-element glass `sx-70-116mm` on `sx-70`, 88 mm, 1/150 s at f/16; its mirrors turn the picture right way round onto film exposed from the side it is seen from, so nothing is mirrored). A saved scene holds the camera the body made, not the body's name |
| `mirror` | `false` | A direct positive (a daguerreotype, a tintype): the picture seen from the side the light fell on, mirrored left to right |
| `clearance` | `0` | The least room, in mm, the body's shutter or mirror leaves from the lens's rear element to the film: a lens that comes closer is refused (`0`: any) |
| `reseau` | none | A Réseau plate's crosses, printed by the plate on every frame: `count` (default `5` on a side), `spacing` (`10` mm), `size` (`1.2` mm across each cross) and `lineWidth` (`0.05` mm). No light reaches the film under a cross, so the crosses come out black, but the film's spread of light (see `film`) fills them in where the picture is overexposed, as it did on the Apollo frames. Needs a lens (the crosses are placed in mm on the film). The plate's glass is part of the `biogon-60mm-reseau` prescription |
| `colorModel` | `"clip"` | How pixel colors become bytes: `"clip"` (clip at 1, as in 1997), `"gamma"`, `"srgb"`, `"reinhard"`, `"hdr"`, `"film"` (a film stock or plate, below), `"tube"` (a television camera tube) or `"sensor"` (a digital camera's sensor) |
| `dispersion` | `"rgb"` | How white light splits where it disperses (glass with an `abbe` number, a chromatic lens): `"rgb"`, into red, green and blue rays, or `"spectral"`, into four single wavelengths weighed by the CIE color matching functions, which smear into a continuous rainbow over a pixel's samples (see Dispersion, below). Scenes without dispersion render the same either way |
| `bloom` | none (off) | The brightest light spread into a soft glow round it, as in a lens or the eye: `{ "strength": 0.1, "radius": 0.02, "threshold": 1 }`. What any channel has above `threshold` (default `1`, the brightest the screen shows) is spread by `strength` (required, 0 to 1; 0 is off) of it over two Gaussians, a narrow one `radius` (default `0.02`, more than 0 and at most 0.1) of the image's width across and a wide one four times that; the rest stays where it was, so no light is lost. Applied to the whole image once it is traced, before the color model |
| `denoise` | none (off) | Ray's own denoiser, run on the whole image once it is traced, before `bloom`: `{ "strength": 1, "levels": 4, "color": 0.25 }`. An edge-avoiding wavelet filter, guided by each pixel's albedo, normal and depth (the scene's `passes`, which it turns on), smooths the grain of few rays a pixel: `levels` (1 to 8, default 4) rounds of a 5×5 blur, its taps twice as far apart each round, so it reaches about 2^(levels+1) pixels; neighbors whose normal, depth or albedo differ count for less, so edges and outlines stay sharp, and so do ones whose color differs by more than about `color` (0.01 to 10, default 0.25, on colors compressed to 0..1; smaller keeps more detail and more grain), the allowance halving each round. The light falling on a surface is smoothed, not its texture (colors are divided by their albedo first). `strength` (required, 0 to 1; 0 is off) mixes the result with the traced image. `method` (default `"wavelet"`; 2026-alpha-0.36.5): `"oidn"` denoises with Intel's Open Image Denoise instead (its RT filter, a neural network, on the colors with the albedo and normal passes beside them; `strength` mixes it in the same way, `levels` and `color` are the wavelet's only), in a build with `RAY_OIDN`; a build without it uses the wavelet filter. `"optix"` (2026-alpha-0.38.5.2) denoises with NVIDIA's OptiX AI denoiser on the GPU (its AOV model, the albedo and world-space normal passes as guides), in a build with `RAY_CUDA` on a machine with an NVIDIA GPU; elsewhere Open Image Denoise if the build has it, else the wavelet filter (raythrower says once on stderr why OptiX couldn't run) |
| `move` | `[0, 0, 0]` | How far the camera moves while the shutter is open, for motion blur: `position` is where it is when the shutter opens, and each camera sample is traced from where it is at its time in the shutter, looking the same way. Everything else in the scene stays where it is, so the whole picture streaks. See Motion blur, below |
| `keys` | none | Keyframes for an animation (2026-alpha-0.30), in order of their frames: each `{ "frame": 12, "position": [...], "lookAt": [...], "up": [...], "verticalAngle": 40, "ease": true }` with `frame` and any of the rest. Between keys each setting follows a smooth curve through the keys that give it (Catmull-Rom); `"ease": true` makes the camera slow to a stop at that key. Before its first key and after its last a setting holds still; a setting no key gives stays as the camera gives it. A camera with `keys` can't also have a `move`: with a `shutter` it moves by its keys while the shutter is open |
| `interpolation` | `"smooth"` | How the camera goes between its `keys`: `"smooth"`, `"linear"` (straight from key to key at a steady rate) or `"step"` (holding each key until the next) |
| `clamp` | `0` (off) | The brightest any one sample's red, green or blue may be before the sampler averages it in. A rare ray that finds a light through rough glass, off a rough mirror or from an area light can be far brighter than its pixel's other rays and show as a lone bright speck (a "firefly"); a clamp of 1.5 to 2 removes them, at the cost of a little of the brightest highlights. Can't be negative |
| `filters` | none | Filters over or behind the lens (2026-alpha-0.29.5), each an object with a `filter`: a Kodak Wratten gelatin (`"wratten-2b"`, `-3`, `-8`, `-9`, `-11`, `-12`, `-13`, `-15`, `-16`, `-21`, `-22`, `-23a`, `-25`, `-26`, `-29`, `-70`, `-87`, `-38a`, `-47`, `-47b`, `-58`, `-61`; the conversion and light-balancing `-80a` to `-80d`, `-81` to `-81ef`, `-82` to `-82c`, `-85`, `-85b`, `-85c`), a Schott colored glass (`"schott-gg395"`, `-gg400`, `-gg420`, `-gg435`, `-gg455`, `-gg475`, `-gg495`, `-og515`, `-og530`, `-og550`, `-og570`, `-og590`, `-rg610`, `-rg630`, `-rg645`, `-rg665`, `-rg695`, `-rg715`, `-bg3`, `-bg12`, `-bg18`, `-bg38`, `-vg9`, `-kg3`), neutral density (`"nd"` with a `density`, 0 to 6, or `"nd-0.9"`), `"conversion"` with a `mired` shift (-500 to 500: the ratio of two black bodies that far apart), or `"custom"` with a `transmission`, `[nanometers, share]` pairs (wavelengths rising, shares 0 to 1, between them in a line). The built-in curves are modeled from each filter's published 50% wavelengths and peak transmission, not measured. A color filter's `position` is `"front"` (default) or `"rear"`: a gelatin in a slot behind the lens, traced as a flat plate in the lens (`thickness`, mm, default 0.1 of gelatin of index 1.53, or 2 with a `glass` by name, as a lens surface takes it; `gap`, mm behind the rear element, default 1), which moves the focus back about a third of its thickness; at most one. Two filters spread light instead, once the image is traced: `"star"` (a cross screen: `points`, even, 2 to 16, default 4; `length`, a share of the image's width, default 0.08; `strength`, the share of each pixel's light above `threshold` sent along the streaks, defaults 0.05 and 1; `angle`, degrees; red reaches farther than blue) and `"diffusion"` (a mist or soft-focus glass: `strength`, default 0.2, of the light above `threshold`, default 0, spread `radius`, default 0.03 of the width). A `"polarizer"` (2026-alpha-0.29.7; linear or circular, which make the same picture) is a neutral gray of 0.38 to unpolarized light (filter factor 2.6, opened up for like any filter) whose transmission axis lies `angle` degrees (default 0: across the picture; turning counterclockwise) and which passes light polarized across it in the share 1 − `efficiency` (default 0.98): where camera rays meet a reflection in a dielectric (a `layered` coat or film, a `pbr` material's dielectric part, a `specular` highlight) the reflected light is polarized across the plane of incidence by the Fresnel equations, entirely at Brewster's angle, and the sky's light (an `environment` with a `sun`) is polarized across the plane through the sun, most strongly 90° from it, so a polarizer turned across that polarization takes the glare off water and glass and darkens the blue sky, and turned along it brightens them. Light reflected again, seen through glass, or from metals isn't polarized; at most one. Every scene color stands for a spectrum (see `spectrum`), so a filter acts on every color as a real one would |
| `spectrum` | `"matrix"` | How the camera sees through its filters (2026-alpha-0.29.5). Each scene color stands for a spectrum: D65 daylight times a mix of three smooth bands (blue, green and red) that is seen as that color again. `"matrix"`: the filters, worked out once over the visible range, make a 3 × 3 matrix every sample's color goes through (free). `"spectral"`: every camera ray is traced as four single wavelengths, one from each quarter of the range, each passed by the filters in its own share and weighed by how it looks; four rays a sample, the same image on average, but whatever depends on the wavelength (a chromatic lens's focus, dispersion) is filtered by it too |
| `filterCompensation` | `true` | Open up for the filters by their filter factor, as a photographer does; `false` leaves the image as dark as the filters make it |
| `whiteBalance` | none (D65) | Balance the picture for a light: a light spectrum's name (see **Light spectra**) or a temperature in kelvin (1000 to 40000), as a tungsten film or a digital camera's setting does. That light comes out white; others are seen relative to it |

A sampler or color model is a name, or an object with a `type` and its settings:
`{ "type": "random", "samples": 9, "seed": 0 }` (N from 1 to 1024, default 4; the same seed always
gives the same image), `{ "type": "stratified", "grid": 5 }` (n from 1 to 32, default 4),
`{ "type": "adaptive", "min": 9, "max": 64, "threshold": 0.01 }` (each pixel gets at least `min`
rays, then more until the standard error of its brightness, on the scale where 1 is white, is under
`threshold`, or it has `max`; rays follow a low-discrepancy sequence, reproducible like the others;
two opt-in refinements, added in 2026-alpha-0.20.1: `"confidence": 0.95` (default `0`, off; else 0.5
to 0.999) stops once Student's t for that confidence times the standard error is under `threshold`,
so a few rays that happen to agree must agree much more closely (t is 3.18 at 4 rays; keep `min` at
about 16 all the same, since rays that agree exactly have no spread for t to widen), and `"channels": "rgb"` (default `"brightness"`) measures red, green and blue apart
and uses the worst, so a pixel that changes color but not brightness keeps sampling),
`{ "type": "gamma", "gamma": 2.2 }`, or
`{ "type": "reinhard", "exposure": 1, "white": 4 }`
(`exposure` scales the colors first; with a `white` luminance, that and anything brighter maps to
white), or `{ "type": "hdr", "exposure": 1 }` (high dynamic range: the colors scaled by
`exposure` go unclipped into `raythrower --hdr` files; 8-bit files get them clipped and
sRGB-encoded).

**Film.** `{ "type": "film", "stock": "ektachrome-ms", "shutter": 0.004, "fStop": 11 }` develops the
image as a real film stock: each layer (one for black and white, three for color) is exposed by a
mix of the red, green and blue reaching it (for the stocks added in 0.29.6, worked out from the
emulsion's spectral sensitivity: see below), its density follows the stock's characteristic curve (a
positive: a slide, or a print of a negative), and the slide is shown, sRGB-encoded, with the clear
base as white. A linear value v gets exposure v × 256 × `shutter` × ISO / `fStop`², so by the
"sunny 16" rule (f/16 at 1/ISO seconds) a value of 0.18 develops to the stock's mid gray. A lens
keeps the image as bright as a pinhole whatever its own stop, so the film's `fStop` sets the
exposure. Once the image is traced the whole of it is developed again with the film's grain
(random in density, the same every run, its RMS growing with density and scaled from the stock's
48 µm figure to a pixel's width) and the spread of light in the emulsion: irradiation (scatter
between the grains) and halation (light reflected back from the base, reddest in color film), each a
share of the light carried off in a Gaussian. A bright area overexposes its surroundings by the
same share of its light, so the more overexposed it is, the farther its glow reaches past the
curve's shoulder. Grain and spread are done by whatever made the image (the master, for threads
and networked engines alike), so they need the whole image; HDR files get the linear colors.

| Field | Default | |
|-------|---------|-|
| `stock` | `"ektachrome-ms"` | A stock from the table below |
| `iso` | the stock's | The speed it is exposed (or pushed) at |
| `shutter` | `0.004` (1/250 s) | Seconds |
| `fStop` | `11` | The exposure's f-stop, or `"lens"`: the camera lens's working stop, its f-number over the root of its coatings' transmission (the T-stop) times its bellows factor |
| `width` | `55` | The image's width on the film, in mm (the grain and spread are in mm on the film) |
| `grain`, `spread` | `1`, `1` | Scales on the stock's grain and on its irradiation and halation; `0` turns them off |
| `seed` | `0` | Picks the grain |
| `tone` | the stock's | How a black-and-white image is shown, each a color for the black and one for the clear base mixed by the light the image passes: `"neutral"`, `"warm"` (warm-tone paper), `"sepia"`, `"selenium"` (purple-brown blacks), `"platinum"`, `"cyanotype"` (Prussian blue), `"albumen"` (purple-brown on yellowed paper), or a direct positive's look: `"daguerreotype"` (silver-mercury highlights on a dark mirror), `"ambrotype"` (cream silver on a black backing) or `"tintype"` (cream and brown on black-japanned iron). A color stock can't be toned |
| `development` | `1` | A scale on the stock's contrast, from 0.5 to 2: developing longer (pushing) steepens the curve, shorter (pulling) flattens it |
| `reciprocity` | `true` | Reciprocity failure: an exposure longer than the stock's time t0 acts as one of t0 (t / t0)^p, Schwarzschild's law, so a long exposure needs more time than the meter says; `false` turns it off |
| `age` | `0` | An instant (Polaroid) print's age in years, 0 to 100: each dye fades by its own share a decade and the white gains a yellow stain (2026-alpha-0.29.10) |
| `frame` | `true` | Whether an instant print's frame is drawn round the picture (2026-alpha-0.29.10) |
| `processing` | `1` | A scale, 0 to 3, on an instant print's development marks: uneven development, the rollers' streaks, the blotches the reagent leaves at the edge opposite its pod and the ragged edge where it stopped; `0` is a perfect print (2026-alpha-0.29.10) |
| `cyan`, `magenta`, `yellow`, `key` | `1` | A remix of a color print's layers, each 0 to 4 (2026-alpha-0.38.4.22.1): a scale on the density over the base of its cyan dye (from the red record), magenta dye (green) and yellow dye (blue), and on a dye-transfer print's silver key (Technicolor's; it has no effect on a stock without one). `1` is the stock's own and `0` leaves a layer out: less cyan warms a print toward red, `key` `0` lifts Technicolor's shadows and more deepens them. They do nothing to a black-and-white stock |
| `flash` | `0` | Pre-flashing, 0 to 1 (2026-alpha-0.38.4.22.2): a faint even exposure before the picture, as a share of mid gray's (0.05 to 0.2 is usual), lifting the shadows and lowering their contrast. Any stock |
| `printerRed`, `printerGreen`, `printerBlue` | `25` | Printer lights (print timing), 0 to 50 points (2026-alpha-0.38.4.22.2): 25 is the lab's neutral, and each point over it prints that layer 0.025 log exposure denser (12 points a stop), darkening its color: more red prints cooler, more blue warmer. Color stocks |
| `bleachBypass` | `0` | Bleach bypass (skip bleach), 0 to 1 (2026-alpha-0.38.4.22.2): the developed silver left beside the dyes, a neutral density following the image, deepest in the shadows: dense blacks, more contrast, the colors muted. Color stocks |
| `enr` | `0` | ENR, 0 to 1 (2026-alpha-0.38.4.22.2): Technicolor's partial bleach bypass, its silver kept mostly in the shadows, so they deepen while the highlights keep their color. Color stocks |
| `cross` | `0` | Cross-processing, 0 to 1 (2026-alpha-0.38.4.22.2): a slide film developed in a negative's chemistry, each layer steeper by its own amount and shifted, so the highlights go yellow-green and the shadows blue-cyan (representative, not measured). Color stocks |

| Stock | | Spectral sensitivity | Reciprocity (t0, p) |
|-------|-|----------------------|---------------------|
| `ektachrome-ms` | Kodak Ektachrome MS (SO-368), ISO 64 color reversal: Apollo's workhorse | its own red, green, blue mix | 0.1 s, 0.88 |
| `ektachrome-ef` | Kodak Ektachrome EF (SO-168), ISO 160 color reversal | its own mix | 0.1 s, 0.88 |
| `panatomic-x` | Kodak Panatomic-X (3400), ISO 80 fine-grain black and white | its own mix | 1 s, 0.82 |
| `high-speed-2485` | Kodak 2485, ISO 6000 black and white | its own mix | 1 s, 0.82 |
| `daguerreotype` | The daguerreotype (1839): silvered copper fumed with iodine, ISO about 0.002 (minutes in sunlight), a direct positive; tone `daguerreotype` | silver iodide: violet and blue, gone by about 480 nm | 60 s, 0.90 |
| `ambrotype` | Ambrotype (1854): wet collodion on glass backed in black, ISO about 1; tone `ambrotype` | wet collodion: blue, to about 510 nm | 10 s, 0.85 |
| `tintype` | Tintype (1856): wet collodion on black-japanned iron, ISO about 1; tone `tintype` | wet collodion | 10 s, 0.85 |
| `collodion` | A wet collodion glass negative (1851), ISO about 1, printed on albumen paper; tone `albumen` | wet collodion | 10 s, 0.85 |
| `dry-plate` | A gelatin dry plate (1880), ISO about 10, "ordinary" (blue-sensitive), on warm-tone paper; tone `warm` | silver bromide: blue, to about 520 nm | 1 s, 0.80 |
| `verichrome` | Kodak Verichrome (1931), ISO 50 roll film | orthochromatic: blue and green, blind past about 590 nm | 1 s, 0.80 |
| `technicolor` | Technicolor three-strip (Process 4, 1932 to 1955; 2026-alpha-0.38.4.20), ISO 8, as a dye-transfer print: three black-and-white separations taken at once behind a beam-splitting prism, printed in cyan, magenta and yellow dyes over a faint silver key image (from the green record) that deepens the shadows; deep, pure reds and greens, almost grainless | its own red, green, blue mix (nearly pure separations) | 1 s, 0.90 |
| `super-xx` | Kodak Super-XX (1940), ISO 100, the stock of *Citizen Kane*'s deep focus | panchromatic: to about 660 nm, with a dip near 500 | 1 s, 0.80 |
| `tri-x` | Kodak Tri-X (1954), ISO 400, coarse-grained | panchromatic | 1 s, 0.80 |
| `kodachrome-25` | Kodak Kodachrome 25 (1974), ISO 25 color reversal | three layers peaking at 445, 545 and 645 nm | 1 s, 0.88 |
| `velvia-50` | Fujichrome Velvia 50 (1990), ISO 50 color reversal: steeper and more saturated than Kodachrome, the large-format landscape slide film (2026-alpha-0.29.9) | color layers, as Kodachrome's | 1 s, 0.85 |
| `polacolor` | Polaroid Polacolor (Type 108, 1963), ISO 75 peel-apart color print, 95 × 73 mm on a 108 × 83 mm print: muted, leaning to cyan, warm highlights, soft blacks (2026-alpha-0.29.10) | color layers | 0.5 s, 0.80 |
| `type-107` | Polaroid Type 107 (1959; the 107C pack, 1964), ISO 3000 peel-apart black and white, the same print size | panchromatic | 0.5 s, 0.80 |
| `type-87` | Polaroid Type 87 (1971), ISO 3000 square peel-apart black and white, 73 × 73 mm on 83 × 86 mm | panchromatic | 0.5 s, 0.80 |
| `type-20` | Polaroid Type 20 (1965), the Swinger's black and white roll film, 73 × 55 mm on a wallet-sized 83 × 64 mm print (ISO 3000, approximate) | panchromatic | 0.5 s, 0.80 |
| `sx-70` | Polaroid SX-70 (1972), ISO 150 integral color film, 79 × 79 mm in an 88 × 107 mm white frame with the pod's wide edge below: soft and warm | color layers | 0.5 s, 0.80 |

A stock's spectral sensitivity is turned into its weights on red, green and blue from the spectrum
each color stands for (see **Light spectra**): a sensitivity S takes in color c as the sum over the
range of S × D65 × the color's band, scaled so the three add up to 1 (white daylight exposes every
stock fully). So a daguerreotype takes in 92% of its exposure through blue, 6% through green and 2%
through red: red things come out nearly black and a blue sky white, as they did. Under a tungsten
light (a `spectrum`), which has little blue, a blue-sensitive plate needs far longer. The shapes
are smoothed from published curves (Mees's *Theory of the Photographic Process*); the stocks' curves,
grain and spread are representative values, not measured data.

**Instant prints** (2026-alpha-0.29.10). The Polaroid stocks are positives on paper (or, for SX-70,
seen through the integral film's window), developed by a reagent the camera's rollers spread from
a pod at one edge. Their curves are steep over a short range, about two stops of latitude either
way, with soft blacks (a maximum density of 1.45 to 1.7) and a white that is a little warm; the
dyes' diffusion softens the picture, and Polacolor's cyan is a little strong. The camera's image
covers the whole print, frame and all (so a Polaroid body's format is the print's width, and the
image should have the print's shape), and once the image is finished the frame is drawn round
the picture, its edge ragged where the reagent stopped on peel-apart prints; development wanders
a few percent over the picture, the rollers leave faint streaks along the spread, and toward the
edge opposite the pod (the far end of the pull for pack and roll film, the top for SX-70) the
thinning reagent leaves blotches it never reached. The marks come from the film's `seed`, so a
scene comes out the same every time; `processing` scales them. With `age`, Polacolor loses its
magenta and yellow faster than its cyan (going green and blue), SX-70 its cyan (going warm), and
every print's white yellows. The print sizes and speeds are Polaroid's; the cast, marks and fading
are representative values, not measurements.

**Camera tubes.** `{ "type": "tube", "tube": "image-orthicon", "lines": 405, "fStop": 22 }` shows the
image as a 1950s or 60s television camera did on a monochrome picture tube. The tube takes in light
through its photosurface's spectral sensitivity, exposed like a film (a value v gives a signal v ×
256 × `shutter` × ISO / `fStop`², peak white at 1), and turns it into a signal by its own curve.
The picture is then scanned in the standard's active lines, each the average of the image across
it, each line passed through the video bandwidth (a low pass, down 3 dB at the bandwidth times the
line's active time in cycles across the picture), sharpened by aperture correction (a line less a
wider blur of itself and less its neighbors), and drawn by a Gaussian spot: lines two pixels or
more apart show, closer ones only join. The screen is a P4 phosphor's faintly blue white, with the
overall gamma of about 1.3 a studio chain left. Like film, this needs the whole image. The two
interlaced fields of a frame differ only for things that move between them, and the vidicon's lag
and the Plumbicon's comet tails only for things that move, so none of these is drawn.

| Field | Default | |
|-------|---------|-|
| `tube` | `"image-orthicon"` | `"image-orthicon"` (RCA 5820, 1946, the 3-inch studio tube: equivalent to about ISO 200, straight to a knee at 0.65 past which highlights are squeezed toward white, a dark halo round them where electrons knocked off the target fall back, noise greatest in the blacks; blue-rich, to about 650 nm), `"vidicon"` (RCA 6198, 1950: ISO 40, gamma 0.65, broad and rich in red) or `"plumbicon"` (Philips, 1963: ISO 100, gamma 0.95, low noise, strongest near 500 nm and weak past 620) |
| `lines` | `525` | The standard: `405` (the BBC's from 1936: 377 active lines, 3 MHz), `525` (the United States' from 1941: 483 lines, 4.2 MHz), `625` (Europe's from 1952: 575 lines, 5 MHz) or `819` (France's from 1949: 737 lines, 10.4 MHz) |
| `bandwidth` | the standard's | The video bandwidth in MHz |
| `apertureCorrection` | `0.5` | How strongly edges are sharpened, from 0 to 2 |
| `iso`, `shutter`, `fStop` | the tube's, a field's time (1/50 or 1/60 s), `16` | The exposure, as a film's (`fStop` can be `"lens"`) |
| `noise`, `halo` | `1`, `1` | Scales on the tube's noise and on the image orthicon's halo |
| `seed` | `0` | Picks the noise |

**Sensors.** `{ "type": "sensor", "sensor": "ccd", "iso": 400, "shutter": 0.008, "fStop": 8 }` shows
the image as a digital camera's sensor makes it. Each pixel is one photosite behind a Bayer filter,
seeing only red, green or blue (the dyes overlap, so each takes in some of the others); it collects
electrons (a value of 1 fills the full well at the sensor's base speed, and above it the same
picture is made from fewer electrons, so it is noisier) with photon noise and read noise, and holds
no more than its full well. On a CCD the charge that overflows runs up and down its column
(blooming, the vertical streaks from bright lights), and light falling while the charge is shifted
out smears faintly along the whole column; a CMOS sensor drains its overflow and reads each site in
place. The mosaic is demosaiced (each missing color the average of the neighboring sites that see
it, so fine detail picks up false color), the dyes' overlap undone by a color matrix, and the result
sRGB encoded.

| Field | Default | |
|-------|---------|-|
| `sensor` | `"ccd"` | `"ccd"` (an interline-transfer CCD as in a compact camera of the early 2000s: base ISO 100, 20,000 electrons, 12 of read noise, blooming and smear) or `"cmos"` (a back-side illuminated CMOS sensor of the 2010s: base ISO 100, 30,000 electrons, 3 of read noise, no blooming or smear) |
| `pattern` | `"rggb"` | The Bayer filter's top-left 2 × 2: `"rggb"`, `"bggr"`, `"grbg"` or `"gbrg"` |
| `iso`, `shutter`, `fStop` | the base, `0.008`, `11` | The exposure, as a film's (`fStop` can be `"lens"`) |
| `fullWell`, `readNoise` | the sensor's | Electrons |
| `blooming` | the sensor's | Whether overflow runs along the columns |
| `seed` | `0` | Picks the noise |

**`lens`.** With a lens the camera is a real camera: rays start on the sensor and are traced back
through each glass surface out into the scene, and rays that hit the barrel or the aperture stop go
dark. Depth of field, vignetting, and the lens's aberrations and distortion all come from that. The
field of view comes from the focal length and `sensorWidth` (`verticalAngle` is not used), the
sensor is placed to focus at `focusDistance`, and exposure is set so the center of the image is as
bright as through a pinhole. Use a sampler with many evenly weighted rays (`stratified`), since
each ray takes a different path through the lens. Rays are aimed only at the exit pupil: for each
ring of the sensor out from the center, the lens works out (the first time a ray needs it) an
ellipse on its rear element around everywhere light gets through, and each ray counts for that
ellipse's share of the element, so brightness is the same as aiming at all of it but far fewer rays
are blocked. A ray the lens does block is cast again at another point (up to 64 times) until one gets
through, and it counts for the share of rays that get through from that point of the sensor, which
the lens measures once: brightness and vignetting stay as they are, without grain from blocked
rays. With `raythrower`, the lens is described before
tracing.

| Field | Default | |
|-------|---------|-|
| `prescription` | | A built-in lens: `"double-gauss-50mm"` (50 mm f/2, US patent 2,673,491, as tabulated by Kolb et al., 1995), `"zoom-35-70mm"` (2026-alpha-0.38.4.20: Ray's own 35 to 70 mm f/3.5 to 5.4 zoom, a negative front group and a positive rear group of six elements; set its `focalLength`), one of the Apollo Zeiss lenses or one of the historic lenses below |
| `focalLength` | as prescribed (50) | A zoom lens's focal length in mm, within its range (`zoom-35-70mm`: 35 to 70; 2026-alpha-0.38.4.20). The front group moves to give it, and the film moves to focus, so the lens opens a little less wide toward the long end (f/3.5 at 35 mm, f/4.3 at 50 mm, f/5.4 at 70 mm)
| `surfaces` | | Or the lens's own surfaces, front (scene side) to back; give one or the other |
| `fNumber` | wide open | The aperture; can't be wider than the lens opens |
| `focusDistance` | the look-at point | Where it focuses, in scene units from the front of the lens |
| `sensorWidth` | `36` | In mm (36 is full frame); the height follows from the image's shape |
| `millimetersPerUnit` | `1000` | How big a scene unit is (1000: scene units are meters) |
| `seed` | `0` | Picks the points rays cross the lens at |
| `blades` | `0` | The iris: how many straight blades close the stop (3 to 64; `0` a round opening). They shape the opening only when the lens is stopped down below its widest f-number (wide open it is round, as a real iris retracts): a regular polygon with the round opening's area, so the exposure and depth of field stay as they were and only the blur's shape changes, out-of-focus highlights turning into polygons |
| `bladeRounding` | `0` | How far the blades' edges bow out toward a circle, from `0` (straight) to `1` (round) |
| `bladeRotation` | `0` | How far the polygon is turned, in degrees |
| `coating` | `"none"` | What the glass surfaces reflect: `"none"` (an ideal lens, nothing reflects: as before), `"uncoated"` (each surface between glass and air reflects by Fresnel's law at the normal, 4 to 6%), `"single"` (a quarter-wave of magnesium fluoride, n 1.38, tuned to 550 nm: about 1.4% at 550 nm and more toward violet and red, the purple and amber ghosts of 1950s lenses) or `"multi"` (a modern multicoat, 0.3%). Cemented surfaces reflect by their own small step in index. With a coating, `raythrower` gives the lens's T-stop: the f-number over the root of the light all the surfaces pass. The exposure is still set as before (a pinhole's brightness), so the coating changes the picture only through its ghosts |
| `ghosts` | `0` | The share of camera rays (0 to 0.5) traced as ghosts: each one reflects off a surface back toward the scene and off an earlier one toward the film again (a pair picked at random and weighed by what the two reflect), so bright lights throw flare and ghost images across the frame. Needs a `coating`. Ghosts are faint and found by chance, so they need many rays a pixel (or a bright, large light) to come out smooth |
| `flare` | none | Lens flare traced from the lights (2026-alpha-0.33.4), an object (`{}` for the defaults). Once the image is traced, every light (each of `samples` points of an area light or a `directional` light's disc) and every glowing object (at `samples` points it is seen at) in front of the camera sends light into the front element, followed through the real lens toward the film: reflected where glass meets air (or another glass) by Fresnel's equations at the angle it meets the surface, through the `coating` worked out as thin films (bare glass, a quarter wave of MgF2, or a three-layer quarter-half-quarter multicoat whose inner layer suits each glass), at `wavelengths` wavelengths across the visible, each with every glass's own index. **Ghosts**: for every pair of surfaces that reflect (light off the later one back toward the scene and off the earlier one to the film again), a grid of rays over the part of the front element that pair's light gets through (about a ray to every two pixels of the frame it lands on, at most `grid` a side; none if it misses the frame), each cell laid on the image as two triangles carrying the light into it: smooth ghosts in the iris's shape, bright where they fold into caustics. **Veil** (veiling glare): `veil` photons from each light point followed through the lens, splitting into what passes and what reflects at every surface, and scattering off the barrel between the elements, the blackened rings round them and the iris's blades: `barrel` is the black's diffuse reflectance, `gloss` the share of its paint's own Fresnel reflection kept (0: a flocked or finely ribbed barrel; a shiny one mirrors a light just outside the frame into a sharp, colored arc, strong at grazing angles, which needs many `veil` photons to come out smooth). What only reflected (off glass, or the paint's gloss) is gathered on a finer grid than what scattered off the black, and each run of photons follows one path's chances at every wavelength, so what the glass spreads comes out as a spectrum. What reaches the film other than straight through or as a two-bounce ghost is gathered on a coarse grid (it is smooth) and spread over the image. Each light is shadowed through the scene at points over the front element, so a sun half behind a branch throws half its flare. The flare's brightness is set against the light the lens brings to the film directly, so it sits in the image at its true strength: a light that lights a white matte card to `c` adds what it physically would. It is added before the camera's filters, bloom and color model. Needs a `coating` for ghosts (with `"none"` nothing reflects, and only the barrel's scatter is left); not with `ghosts`. Fields: `ghosts` (true; false for the veil alone), `grid` (0: 512 at most, fewer as the image needs), `wavelengths` (12), `veil` (200000; 0 for none), `barrel` (0.04), `gloss` (0), `samples` (4) |
| `attachment` | | An afocal attachment in front of the lens, by name: `"kowa-anamorphic-2x"` (a 2× anamorphic in the manner of Kowa's 1960s attachments for Bell & Howell: a negative and a positive cylindrical doublet, curved across x only, so the lens takes in twice as wide a field across; its focus ring moves the front doublet, which Ray sets so both planes are sharp at the focus distance) or `"kollmorgen-0.73x"` (a spherical wide-angle adapter after the Kollmorgen attachment fitted to the Planar 50 mm f/0.7 for *Barry Lyndon*, making it about 36.5 mm). Both are reconstructions (achromatic BK7 and SF2 doublets, made afocal and bent to cut their spherical aberration) |
| `attachmentGap` | `10` | With an `attachment`: mm from its last surface to the lens's first |
| `movements` | none | A view camera's movements: `rise` and `shift` (mm: the lens moved up and to the right over the film), `tilt` (forward: the top of the lens toward the scene) and `swing` (the lens turned to the right), turning the lens round its stop, and `backTilt` (the film's top away from the lens) and `backSwing` (its right side away), turning the film round its center; angles in degrees, from -45 to 45. A forward tilt lays the plane of focus down toward the ground (the Scheimpflug rule); a rise takes in more above without tilting the camera, so verticals stay upright. The film stays where the focus put it |
| `extension` | none | The bellows drawn out this many mm past infinity focus, instead of a `focusDistance` (not with an attachment's focus). `raythrower` reports the bellows factor, the film's distance from the rear principal plane over the focal length, and the stops it costs |
| `filmRadius` | `0` | Curved film: its radius in mm, bowed toward the lens when positive (`0` flat); it must be wider than the film |
| `chromatic` | `true` | Trace red, green and blue apart where the glasses have Abbe numbers; `false` traces every channel at the d line, a third of the work |
| `exitPupil` | | Written by Ray: the lens's exit pupil tables (base64) and a `key`, a fingerprint of the setup they are for. Tasks and later loads use them instead of working them out; if the lens, focus, aperture or sensor changes, the key no longer matches and they are worked out again, so it can be left alone or deleted |

Each surface: `radius` of curvature in mm (positive when its center of curvature is toward the
sensor; `0` for flat), `thickness` to the next surface in mm (the last one's is ignored: focusing
places the sensor), `ior` of what follows it (default `1`, air), `aperture`, its semi-aperture
(radius) in mm, `stop: true` for the aperture stop, which must be flat, and `abbe`, the Abbe number
of the glass that follows (leave it out for no dispersion), and for an aspheric surface `conic`
(its conic constant k; 0 a sphere, -1 a paraboloid) and `aspheric`: one to five numbers, A4, A6,
A8, A10 and A12, so its sag (depth behind the vertex plane) at r from the axis is
c r² / (1 + √(1 − (1 + k) c² r²)) + A4 r⁴ + A6 r⁶ + … with c = 1 / `radius`; Ray meets it by
Newton's method from the vertex plane. A `lensElements` cross-section draws an aspheric surface as
its vertex sphere. `cylinder: "x"` makes a surface a cylinder curved across x (in the x-z plane)
and straight along y, `"y"` the other way: it can't be flat, the stop or aspheric. A lens with a
cylinder is anamorphic: it squeezes the picture across by the ratio of its two planes' focal
lengths, which `raythrower` reports, and the image is unsqueezed on output (each pixel covers a
patch of the sensor that much taller than wide, so the frame's height is the sensor width × the
squeeze ÷ the image's aspect). A front anamorphic squeezes less up close (the anamorphic's
"mumps"), and the squeeze at the focus distance is the one used. Its exit pupil is found for a grid
over a quarter of the sensor rather than for rings, since it isn't round. Instead of `ior` and `abbe`, `glass`
names a glass traced with its own Sellmeier formula: the crystals `"fused-silica"` and
`"calcium-fluoride"` (Malitson, 1965 and 1963), which disperse too little, and too unevenly, for a
Cauchy fit, or a Schott glass, which keeps its real partial dispersion (what an apochromat is
corrected with): `"n-bk7"`, `"k5"`, `"n-bak4"`, `"n-sk4"`, `"n-sk16"`, `"n-ssk8"`, `"n-fk51a"`
(a fluor crown of anomalous dispersion), `"n-lak9"`, `"n-laf2"`, `"llf1"`, `"n-kzfs4"` (a short
flint of anomalous dispersion), `"f2"`, `"sf2"`, `"sf5"`, `"n-sf6"` and `"n-sf10"`, from Schott's
data sheets (each one's nd and vd checked against the catalogue).

**The Apollo lenses.** The Carl Zeiss lenses of the Apollo Hasselblads, at their nominal focal
lengths, written by `tools/apollo_lenses.py`, which says where each comes from and measures them:

| `prescription` | Lens | Source |
|----------------|------|--------|
| `biogon-38mm` | Biogon 38 mm f/4.5 (the SWC's) | US patent 2,721,499 (L. Bertele), Example 2: 8 elements in 5 groups, f/4.5, over 90° |
| `biogon-60mm` | Biogon 60 mm f/5.6 (the Data Camera's) | A reconstruction: no prescription was published, so the same Biogon at the 61.1 mm focal length Zeiss gave for the flight lens |
| `biogon-60mm-reseau` | the same with the Data Camera's Réseau plate | The plate is 3 mm of BK7-like glass (an assumption) whose back face lies 0.02 mm in front of the film at infinity |
| `planar-80mm` | Planar 80 mm f/2.8 | US patent 2,724,994 (G. Lange, Zeiss), Example I: the 5-element, 4-group Planar formula; the Hasselblad lens was a later 7-element version |
| `planar-100mm` | Planar 100 mm f/3.5 | A family member: Example II of the same patent at 100 mm, opening to f/3.5 |
| `uv-sonnar-105mm` | UV-Sonnar 105 mm f/4.3 | A reconstruction: seven air-spaced singlets of fused silica and calcium fluoride, four before the stop and three after, optimized for the visible band |
| `sonnar-250mm` | Sonnar 250 mm f/5.6 | A reconstruction: 4 elements in 3 groups (a collective lens, a cemented doublet, the stop, a dispersive meniscus), about 0.91 as long as its focal length |
| `tele-tessar-500mm` | Tele-Tessar 500 mm f/8 | A reconstruction: 5 elements in 3 groups (a cemented doublet, a meniscus, the stop and a cemented telephoto doublet), about 0.71 as long as its focal length |

Ray traces visible light only (380–720 nm), so the UV-Sonnar is modeled in the visible band.

**The historic lenses** (2026-alpha-0.29.1), written by `tools/historic_lenses.py`. Three are
their patents' own worked examples, read from the patent scans; the rest are reconstructions:
layouts that follow each lens's published construction (its elements and groups, which surfaces
are cemented, where the stop is, the kinds of glass), optimized by the script for a small spot in
C, d and F light under a designer's constraints (edge thicknesses, back focus), at the focal length
and speed the lens was sold at. A reconstruction renders as a lens of its kind and speed, its
aberrations of the right sort and size; it is not the maker's own prescription.

| `prescription` | Lens | Source |
|----------------|------|--------|
| `petzval-portrait` | Petzval portrait lens, 150 mm f/3.6 (1840) | A reconstruction: a cemented achromat in front, the stop midway, an air-spaced flint meniscus and biconvex crown behind, period crown and flint. Sharp in the middle and falling off toward a quarter plate's corners, where the barrel cuts the blur into the ellipses of its swirl |
| `chevalier-landscape` | Chevalier landscape lens, 380 mm f/15 (1839) | A reconstruction: the stop in front of a cemented achromatic meniscus, flint first: the lens of the Giroux daguerreotype camera |
| `speed-panchro-50mm` | Cooke Speed Panchro 50 mm f/2 | US patent 1,955,591 (H. W. Lee, Taylor, Taylor & Hobson, 1931): its example, an asymmetric double Gauss of 6 elements in 4 groups in Chance glasses, scaled from 1 in to 50 mm |
| `sonnar-50mm-f1.5` | Zeiss Sonnar 50 mm f/1.5 (1932) | US patent 1,975,678 (L. Bertele): its example, 7 elements in 3 groups, f/1.5 over 42° |
| `helios-40-85mm` | Helios 40 85 mm f/1.5 | US patent 1,786,916 (W. Merté, Zeiss), Example 2: the Biotar f/1.4, of which the 75 mm f/1.5 the Helios 40 copies is a member, at 85 mm and f/1.5. Soft and swirling toward the corners of a 35 mm frame, as the Helios 40 is |
| `helios-44-2-58mm` | Helios 44-2 58 mm f/2 (the Biotar 58/2) | A reconstruction: Merté's Biotar reoptimized for f/2 over a 35 mm frame, 6 elements in 4 groups |
| `super-baltar-50mm` | Bausch & Lomb Super Baltar 50 mm f/2.3 | A reconstruction: a double Gauss, 6 elements in 4 groups |
| `nikkor-p-105mm` | Nikkor-P 105 mm f/2.5 (1954) | A reconstruction: a Sonnar of 5 elements in 3 groups (a front singlet, a cemented triplet, the stop, a rear singlet), after Wakimoto's 1949 design |
| `nikkor-105mm` | Nikkor 105 mm f/2.5 (1971) | A reconstruction: Shimizu's Xenotar type, 5 elements in 4 groups |
| `summicron-35mm` | Leica Summicron 35 mm f/2 (1958, eight elements) | A reconstruction: 8 elements in 6 groups, a double Gauss with each outer lens split in two; it vignettes heavily in the far corners |
| `planar-50mm-f0.7` | Zeiss Planar 50 mm f/0.7 (1966) | A reconstruction: Merté's Biotar layout with a rear condenser pair of high-index glass whose last surface lies under 3 mm from the film, 8 elements in 6 groups: the lens Kubrick shot *Barry Lyndon*'s candlelit scenes with, on a Mitchell BNC cut down to take it |
| `cooke-xv-312mm` | Cooke Series XV triple convertible, both cells: 312 mm f/6.8 | A reconstruction: two cemented triplets either side of the stop, optimized so each cell also works alone |
| `cooke-xv-front` | its front cell alone, about 680 mm, f/12.5 | The same cell with the stop behind it |
| `cooke-xv-rear` | its rear cell alone, about 435 mm, f/12.5 | The same cell with the stop in front of it |
| `goerz-artar-300mm` | Goerz Artar 300 mm f/9 | A reconstruction: an apochromatic dialyte of four air-spaced elements, in the modern anomalous-dispersion glasses N-FK51A and N-KZFS4 |
| `noctilux-50mm-f1.2` | Leica Noctilux 50 mm f/1.2 (1966) | US patent 3,459,468 (H. Marx and P. Sindel, Leitz): its example, a Gauss of 6 elements in 4 groups whose first and last surfaces are aspheric (Leitz's power series, fitted to Ray's form), indices taken from the e line to the d line (2026-alpha-0.29.2) |
| `noctilux-50mm-f0.95` | Leica Noctilux 50 mm f/0.95 (2008) | A reconstruction: 8 elements in 5 groups with two aspheric surfaces and lanthanum and anomalous-dispersion glasses, from the f/1.2's layout (2026-alpha-0.29.2) |
| `k35-55mm` | Canon K35 55 mm T1.3 | A reconstruction: a Gauss of 7 elements in 5 groups with one aspheric surface, after Canon's aspheric FD 55 mm f/1.2 line (2026-alpha-0.29.2) |
| `k35-85mm` | Canon K35 85 mm T1.3 | A reconstruction: a long Gauss of 6 elements in 5 groups with one aspheric surface (2026-alpha-0.29.2) |
| `cooke-ortal-50mm`, `cooke-ortal-75mm`, `cooke-ortal-127mm`, `cooke-ortal-203mm` | Taylor Hobson Cooke Ortals 50 mm f/2, 75 mm f/2, 127 mm f/2.8 and 203 mm f/4 (television, 1950s) | A stand-in: no Ortal prescription is published, so the Speed Panchro's patent example, Taylor Hobson's own double Gauss, scaled to each focal length and stopped to each Ortal's speed, its apertures worked out for the 3-inch image orthicon's 32 × 24 mm raster: the turret of the BBC's Pye Mk III cameras (2026-alpha-0.29.7) |
| `zeiss-protar-200mm` | Zeiss Protar 200 mm f/7.2 (1890) | A reconstruction: Rudolph's first anastigmat, an "old" achromat before the stop and a "new" (barium crown) one behind |
| `plasmat-150mm` | Plasmat 150 mm f/5.6, the type of the Schneider Symmar-S, Rodenstock Sironar-N and Nikkor-W | A reconstruction: Rudolph's Plasmat, 6 elements in 4 groups symmetric about the stop (an air-spaced positive meniscus outside a cemented barium crown and flint in each half), covering a 4 × 5 sheet: the normal lens of a 4 × 5 landscape kit (2026-alpha-0.29.9) |
| `swinger-100mm` | Polaroid Swinger 100 mm f/12 (1965) | A reconstruction: "a single element lens", an acrylic meniscus concave toward the stop in front of it, as a box camera's: the Big Shot's design at 100 mm, soft over the Swinger's wider field (2026-alpha-0.29.10) |
| `colorpack-114mm` | Polaroid Colorpack 114 mm f/8.8 (1969) | A reconstruction: a glass Cooke triplet, as the 114 mm f/8.8 three-element lens of the Automatic 100 that the first Colorpacks shared, covering the 100-series pack's 108 mm print (2026-alpha-0.29.10) |
| `big-shot-220mm` | Polaroid Big Shot 220 mm f/29 (1971) | A reconstruction: a single acrylic meniscus behind its stop, the portrait camera's lens fixed at about 1 m (2026-alpha-0.29.10) |
| `sx-70-116mm` | Polaroid SX-70 116 mm f/8 (1972) | A reconstruction: "4-element 116 mm f/8 fixed glass" focused by its front element, as a Tessar (a triplet whose rear lens is a cemented pair), covering the 88 mm print (2026-alpha-0.29.10) |

**Chromatic aberration.** Glass bends short wavelengths more than long ones. Each glass's index is
fitted to a Cauchy curve, n = A + B/λ², through its `ior` (at the d line, 587.6 nm) and its Abbe
number, and each sample is traced three times: red at the C line (656.3 nm), green at the d line
and blue at the F line (486.1 nm), each keeping only its own channel. Where the paths part, colors
fringe; green uses `ior` as given, so focus and exposure are worked out for it. The built-in double
Gauss is corrected for color, so its fringes are faint; a single lens shows them plainly
(`chromatic_test.ray`). A prescription that
doesn't converge light, or can't focus at the distance asked, is reported when the scene loads.

**Objects.** Each has a `type`, a `color` (default `[0.5, 0.5, 0.5]`; the 1997 editor's base
color, not used in shading), `materials` (default: one diffuse material), and optionally a `bump`
(a bump or normal map; see **Bump and normal maps** below) and a `name` (any text, kept when the
scene is saved: `raythrower --save-object` finds an object by it).

| `type` | Fields |
|--------|--------|
| `sphere` | `center` (required), `radius` (required) |
| `plane` | `position` (required): a point on the plane; `normal` (required) |
| `cylinder` | `base` and `top` (required): the centers of its ends; `radius` (required, more than 0); `capped` (default `true`) |
| `cone` | `base` and `top` (required): the centers of its ends; `baseRadius` (required); `topRadius` (default `0`, a point; more makes a truncated cone); `capped` (default `true`) |
| `box` | `center` (required); `size` (required): one number for a cube, or `[x, y, z]`, each more than 0; `rotation` (default `[0, 0, 0]`): degrees about x, then y, then z |
| `triangle` | `corners` (required): three points; `doubleSided` (default `false`); `smooth` (default `false`, or `true` with `normals`); `normals`: one for each corner; `uvs`: a `[u, v]` for each corner |
| `mesh` | `vertices` (required): points; `faces` (required): three vertex indices each, from 0 (three or more with a `subdivision`); `doubleSided` (default `false`); `smooth` (default `false`, or `true` with `normals`); `normals`: one for each vertex; `uvs`: one for each vertex, or `uvMap` (below); `cutout`: an alpha cut-out (below); `subdivision`: a smooth surface cut from the faces (*Subdivision surfaces* below); `displacement`: pushed out by a texture (*Displacement* below). Or, instead of `vertices`, `faces`, `normals` and `uvs`, a model `file` (an STL, OBJ or PLY file) and its placement: see *Model files* below |
| `csg` | `operation` (required): `"union"`, `"intersection"` or `"difference"`; `objects` (required): two or more closed shapes; `childMaterials` (default `false`) |
| `torus` | `center` (required); `majorRadius` (required): from the center to the middle of the tube; `minorRadius` (required): the tube's radius; `rotation` |
| `disc` | `center` (required); `radius` (required); `innerRadius` (default `0`, less than `radius`): a hole in the middle; `rotation` |
| `annulus` | a `disc` whose `innerRadius` (required) is more than 0 |
| `paraboloid` | `center` (required): the bowl's lowest point; `radius` (required): its rim's; `height` (required); `capped` (default `false`); `rotation` |
| `hyperboloid` | `center` (required); `radius` (required): at its waist; `topRadius` (required, at least `radius`): at both ends; `height` (required); `capped` (default `false`); `rotation` |
| `superquadric` | `center` (required); `radius` (required): one number, or `[x, y, z]`; `e1` and `e2` (default `1`, from 0.05 to 10): its shape from pole to pole and around; `rotation` |
| `roundedBox` | `center` (required); `size` (required): one number for a cube, or `[x, y, z]`; `radius` (required): the edges' and corners', more than 0 and at most half the smallest size; `rotation` |
| `text` | `string` (required, UTF-8; `\n` starts a new line); `font` (required): a TrueType font file; `size` (default `1`): the em in scene units; `depth` (default `0.2`); `bevel` (default `0`, less than `depth`); `align` (default `"left"`, or `"center"` or `"right"`); `lineSpacing` (default `1`); `kerning` (default `true`); `position` (default `[0, 0, 0]`); `rotation` |
| `lathe` | `profile` (required): a path in r and y (see below), r at least 0; `smooth` (default `false`): a smooth curve through the profile's points; `capped` (default `false`): closes open ends with flat discs in to the axis; `sweep` (default `360`, more than 0): degrees around, from +x toward +z; `center` (required); `rotation` |
| `extrusion` | `outline` (one) or `outlines` (several; holes worked out from how they nest): closed paths (see below); `smooth` (default `false`); `depth` (default `1`); `bevel`, `backBevel` (default `0`; together less than `depth`); `taper` (default `1`, more than 0): the scale at the back; `twist` (default `0`): degrees; `position` (default `[0, 0, 0]`); `rotation` |
| `sweep` | `path` (required): two or more points `[x, y, z]` in the scene; `smooth` (default `true`): a curve through them (else straight from point to point); `closed` (default `false`); `radius` (default `0.1`) or `outline`: a closed path (see below) as the cross-section; `segments` (default `24`, 3 to 256) around a round tube; `steps` (default `12`, 1 to 256) along each span of a smooth path; `capped` (default `true`) |
| `neon` | A glowing tube (added in 2026-alpha-0.22): a round `sweep` that wears its own `glow` material and lights the scene as a line of light, its shadow rays spread along the tube by the angle it fills. `path`, `smooth`, `closed`, `segments`, `steps` and `capped` as a `sweep`; `radius` (default `0.03`); `color` (default `[1, 0.25, 0.1]`, neon's red-orange), `intensity` (default `1`), `samples` (default `8`), `edge` (default `0.5`) and `spectrum` (and `kelvin`) as the `glow` material. It takes no `materials` |
| `cloth` | A sheet of cloth worked out as the scene loads (added in 2026-alpha-0.29.8; see below). `size` (required): `[width, depth]` in meters; `grid` (default `[32, 32]`, 2 to 1000 each way, 250,000 in all): masses across x and along z; `position` and `rotation` (degrees, as a box's) place the flat sheet, which starts in its own x–z plane; `pins`: `[i, j]` places on the grid held still; `pinEdge` (`"back"`, `"front"`, `"left"` or `"right"`): every mass along that edge held still; `density` (default `0.15`, kg a square meter); `stretch` (default `1`), `shear` (default `0.01`) and `bend` (default `0.001`): the springs' stiffness, 0 to 1; `strainLimit` (default `0.1`): the most a thread stretches, a share of its length; `compress` (default `0.1`, 0 to 1): the share of a structural or shear spring's pull left when it is squeezed shorter than its length, so cloth buckles into folds; `gravity` (default `[0, -9.81, 0]`); `wind` (default none, m/s), `gust` (default `0`, a share of the wind's speed) and `gustScale` (default `1`, m); `drag` (default `1`); `damping` (default `0.1`, a share of the speed lost a second); `time` (default `2`, s) and `step` (default `1/300`, s); `iterations` (default `8`, 1 to 200); `thickness` (default `0.005`, m) and `friction` (default `0.5`, 0 to 1); `selfCollision` (default `true`); `smooth` (default `true`); `solver` (default `"pbd"`; added in 2026-alpha-0.34.1): `"xpbd"` solves the cloth by extended position-based dynamics instead, with these (which `"pbd"` ignores, as `"xpbd"` ignores `stretch`, `shear` and `bend`): `stretchCompliance` (default `0.001`, m/N) and `shearCompliance` (default `1000`, m/N), the threads' and the squares' diagonals' give, each divided by `compress` when squeezed; `bending` (`"dihedral"`, the default, or `"isometric"`); `bendCompliance` (default `10000`, 1/(N·m)), one over the cloth's bending rigidity; `rumple` (default `0.001`, m), how far each mass starts off flat; `edgeContacts` (default `true`; added in 2026-alpha-0.34.2): the spans between masses (threads and the triangles' diagonals) are kept thickness clear of the scene's objects too, not only the masses, so a sharp edge such as a table's rim doesn't cut through the cloth; `baked`: one point a mass, written for tasks and engines and by `raythrower --bake` |
| `lensElements` | A lens diagram in 3D: `prescription` (required): a built-in lens (see the camera's `lens`), built as glass, each element a csg of its two surfaces and its clear aperture with the element's index and Abbe number, the stop a thin dark ring at the f-number; `fNumber` (default wide open); `scale` (default `0.1`): scene units per mm; `position` (default `[0, 0, 0]`); `rotation` (degrees about x, then y, then z): the lens is built along +z (light toward +z, the front vertex at the origin, +y up); `cutaway` (default `true`): cuts off the lens's -x half to show the elements' cross-sections; `barrel` (default `false`); `fans` (default `true`): rays traced through the prescription to the film plane (focused at infinity), drawn as glowing tubes just off the cut face; `rays` (default `7`, 1 to 64) a fan; `fields` (default `[0, 0.7]`, one to six numbers from 0 to 1): fractions of the half-diagonal of a 36×24 mm frame (or of `sensorWidth`), one fan each, the on-axis fan in red, green and blue; `tubeRadius` (default `0.25`, mm); `fanOpacity` (default `0.5`, more than 0 and at most 1): how much of its color a ray tube glows with, the rest of the light passing through it (a transparent material of index 1), so the glass shows through the fans; `lead` (mm of ray in front of the lens; default half the lens's length); `sensorWidth` (mm); `blades`, `bladeRounding` and `bladeRotation` (as the camera's lens takes them): the stop's opening drawn as the iris's polygon when stopped down; `film` (default `false`): the film drawn where the lens focuses at infinity, a thin cream plate `sensorWidth` wide and as tall as the diagonal of a 3:2 frame that wide, so a cross-section shows lens and film together; `attachment` and `attachmentGap` (as the camera's lens takes them): an afocal attachment drawn in front of the lens; `section` (default `"y"`): `"x"` shows the x-z section on the cut face instead, the fans traced across x to fractions of half the sensor width (an anamorphic's cylinders curve across x, so its y-z section shows them flat); `tilt` (degrees, -45 to 45, y section only): the lens tilted forward round its stop, as a view camera's front standard, with the film left square to the camera; `focusDistance` (mm in front of the lens; default infinity): where the lens focuses, and so where the film is; `objectPoints` (one to six `[y, z]` points in mm in the camera's frame, z negative): fans traced from those points instead of the `fields`, each ray carried on from the last surface to the film; `rearFilter` (`{ "thickness": 3, "gap": 2, "glass": "n-bk7" }`): a filter behind the lens drawn and traced as a plate, as the camera's rear filter is (gelatin of index 1.53 without a `glass`). A scene file keeps only these settings; the parts are made again when it is read |
| `include` | Another scene file's objects, brought into this one: `file` (required): a scene (JSON or archive) whose `objects` come in after the include, in order (its camera, lights and settings are left out); `scale` (default `1`), `rotation` (default `[0, 0, 0]`, degrees about x, then y, then z) and `position` (default `[0, 0, 0]`) place them, in that order, about the file's origin (only meshes can be placed this way; anything else is refused unless the placement is left at its defaults). The included file's own files are read beside it. A saved scene keeps the include, not what it brought in; an archive also holds the included file and its files. A file made with `raythrower --save-object` (or the editor's Export Object) is meant for this |
| `instance` | Another copy of a mesh, sharing its faces and tree rather than copying them: `of` (required): the `name` of a mesh in the scene's `prototypes` or `objects` (not another instance); `scale` (default `1`, above 0: a number, the same along every axis, or since 2026-alpha-0.29.9.1 `[x, y, z]` along the mesh's own axes, applied before the rotation, so a tree can be made wider or slimmer as well as taller; its normals follow by the inverse transpose), `rotation` (default `[0, 0, 0]`, degrees about x, then y, then z) and `position` (default `[0, 0, 0]`) place the mesh's geometry again, in that order, about the scene's origin (so keep a mesh meant for copying at the origin, in `prototypes`); `materials` (and a `bump` with them): what every face of the copy wears; without them each face wears what it wears on the mesh, its `materialMap` included. The mesh's textures stay where they were on it, so they move, turn and grow with the copy. An instance goes in the scene's `objects` (not inside a csg or a `moving` object); one whose mesh is removed in the editor draws nothing |
| `bezier` | `patches` (required, unless `file`): each `{ "points": [...] }` (u varies fastest) or `{ "indices": [...] }` into the shape's own `points`, with `degree` (`[u, v]`, from 1 to 15; needed unless the points are a square number: 16 is bicubic) and `uv` (default `[0, 0, 1, 1]`); or `file`: a `.bpt` file of patches; `points`: the shared points for `indices`; a point is `[x, y, z]` or `[x, y, z, weight]`; `scale` (default `1`): a number or `[x, y, z]`; `closed` (default `false`); `center` (default `[0, 0, 0]`); `rotation` |
| `bspline` | `points` (required): rows of points along v, each an array along u, `[x, y, z]` or `[x, y, z, weight]`; `degree` (default `[3, 3]`, or one number for both); `knotsU`, `knotsV` (default clamped and evenly spaced): points in a row (or rows) + degree + 1 numbers, never decreasing; `scale`; `closed`; `center` (default `[0, 0, 0]`); `rotation` |
| `curves` | `strands` (required, or `file`): each a list of points, `[x, y, z]` or `[x, y, z, width]`, or `{ "points": [...], "width": ... }` for a width of its own; `file`: a strand file to read them from instead (1.8.2, see below); `basis` (default `"catmull-rom"`): `"catmull-rom"`, `"bspline"`, `"bezier"` or `"linear"`; `width` (default `0.01`): a number, or `[root, tip]`; `flat` (default `false`): ribbons that face each ray; `center` (default `[0, 0, 0]`); `rotation` |
| `fur` | Hairs grown on a mesh when the scene loads (1.8.3, see below). `mesh` (required): a `mesh` object to grow on, written as any other; `count` (default `10000`, up to 20 million): hairs over the whole mesh; `detail` (default `1`): for fur far away, the share of them grown, each as much wider (1.8.5), or `"auto"` to have it chosen from the camera (2.3.1; see below); `density` (default `1`; a number or a map, 0 to 1): the share of them kept; `length` (default `0.1`; a number or a map); `lengthVariation` (default `0.2`): up to this share shorter, at random; `width` (default `0.01`): a number, or `[root, tip]`; `flat` (default `false`): ribbons, as for `curves`; `points` (default `6`, 2 to 64): control points a hair; `comb` (default `[0, 0, 0]`): the way hairs lie; `lay` (default `0.6`; a number or a map): how flat, 0 standing to 1 lying; `guides`: hairs to follow instead of `comb` and `lay`, each a list of points; `droop` (default `0`): how much their weight bends them down; `stray` (default `0.1`): how far each leans its own way; `clump` (default `0`; a number or a map, 0 to 1), `clumps` (default one for every 50 hairs) and `clumpShape` (default `1.5`); `curl` (default `0`): a curl's radius, and `curls` (default `2`): its turns; `frizz` (default `0`); `coords` (default `"strand"`, or `"skin"`); `seed` (default `0`); `motion`: how it moves (1.8.4, see below); `center`; `rotation` |
| `implicit` | `formula` (required): see below; `parameters`: an object of names and numbers; `bounds` (required): half-sizes, a number or `[x, y, z]`; `steps` (default `256`, 4 to 1000000); `lipschitz` (default none); `scale` (default `1`); `center` (required); `rotation` |
| `blob` | `balls` (required): `{ "center", "radius", "strength" }` each (`strength` default `1`); `threshold` (default `0.5`); `scale`; `center` (required); `rotation` |
| `fractal` | `kind` (required): `"mandelbulb"`, `"menger"` or `"sierpinski"`; `iterations`; `power`, `bailout` (mandelbulb only); `epsilon` (default `0.0001`); `maxSteps` (default `256`); `stepFactor` (default `1`); `scale`; `center` (required); `rotation` |

A cylinder or cone points from `base` to `top`, any way. Capped, its ends are closed with flat discs
and it is a solid; with `"capped": false` it is an open shell, seen into from its ends, and it
shadows and reflects itself inside. A cone's radii can't be negative or both 0, and `base` and
`top` can't be the same point. A box is centered on `center`, `size` long along its own axes, which
`rotation` turns from the scene's x, y and z.

**Tori, discs, quadrics, superquadrics and rounded boxes.** These stand on their own +y before
their `rotation` (default `[0, 0, 0]`: degrees about x, then y, then z, as a box's) turns them, and
are centered on `center`:

- A **torus** lies around +y: the circle of `minorRadius` swept around at `majorRadius`. A ray meets
  it where a quartic is zero; the quartic is set up from where the ray enters the torus's bounding
  sphere, so it keeps its precision far from the origin and far from the camera, and each root is
  found by bisection between its turning points. Surface coordinates: u around +y, v around the tube.
- A **disc** (or an **annulus**, with a hole of `innerRadius`) faces +y and is shaded on whichever
  side a ray sees. Surface coordinates: u around, v from the inner edge to the rim.
- A **paraboloid** is a bowl, x² + z² = (radius² / height) y, from its lowest point at the center up
  to its rim. A **hyperboloid** (of one sheet, like a cooling tower) runs `height` along +y, half
  above the center and half below, `radius` wide at its waist and `topRadius` at both ends (equal,
  it is a cylinder). Open (the default), either is a shell seen from both sides; `"capped": true`
  closes its ends with flat discs. Surface coordinates: u around, v from bottom to top; a cap holds
  the unit square.
- A **superquadric** (a superellipsoid) is ( |x/a|^(2/e2) + |z/c|^(2/e2) )^(e2/e1) + |y/b|^(2/e1)
  ≤ 1, with `radius` a, b, c. `e1` shapes it from pole to pole and `e2` around: both 1 is an
  ellipsoid (a sphere for equal radii), near 0 a box with sharp edges, 2 a double cone or an
  octahedron, above 2 a pinched star. With both at most 2 it is convex and a ray finds it exactly,
  grazing rays too; above 2 the ray steps 256 times through its box, which can miss parts thinner
  than a step.
- A **rounded box** is a box of `size` whose edges and corners are rounded to `radius` (half every
  size is a sphere). It is exactly a smaller box grown by the radius, found with no stepping.

The torus, the superquadric, the rounded box, and a capped paraboloid or hyperboloid are solids, so a
csg can use them; discs and open quadrics can't. Bump maps, textures and maps work on all of them.

**Text.** A `text` object sets its `string` in a TrueType `font` (a `.ttf`, or an `.otf` with
TrueType outlines; fonts with CFF outlines and font collections are refused, saying why) and
extrudes it into a closed mesh, so it takes any material, works in a csg (letters carved out of a
slab) and casts and catches shadows. The text lies in its own x–y plane with y up: the first
line's baseline starts at `position` (`"left"`), is centered on it (`"center"`) or ends at it
(`"right"`), and each line below the last by the font's line height times `lineSpacing`. The face is
at z = 0 facing −z, and the letters run `depth` back along +z; then `rotation` turns them about
`position`. `size` is the font's em (a capital letter is about 0.7 of it). Curves are flattened to
within 0.15% of the em, holes found from how a glyph's outlines nest (so either winding works),
and the face cut into triangles; the sides are smooth around curves and sharp at corners of more
than 35°. `bevel` cuts the front edges at 45°, `bevel` deep (a stroke too thin for it is left
square). Kerning comes from the font, its `kern` table or its OpenType GPOS pair kerning, unless
`"kerning": false`. Hinting is ignored. The font file goes into a saved scene's archive, and to
networked engines inside the scene (as `data`), like a model file. Surface coordinates: x and y in
the text's plane, one unit per em. `text_test.ray` uses Lato Bold (`scenes/fonts/`, SIL Open Font
License 1.1).

**Paths.** A lathe's profile, an extrusion's outlines and a sweep's cross-section are paths: arrays
whose entries are points `[x, y]` (a straight line to there), `{ "quadratic": [ [cx, cy], [x, y] ] }`
(a curve to x, y pulled toward the control point) or `{ "cubic": [ [c1x, c1y], [c2x, c2y], [x, y] ] }`
(a curve with two control points). The first entry is where the path starts, so it must be a point.
An outline (an extrusion's, a sweep's) is closed: it runs back to its start. With `"smooth": true`
every entry must be a point, and the path is a smooth curve through them all (uniform Catmull-Rom;
an outline wraps around, a lathe's profile starts and ends at its first and last points). A path is
saved as it was given.

**Lathes.** A `lathe` spins its profile (r the distance from the axis, y the height) around its own
+y, centered on `center` and turned by `rotation` as a box is. It is traced as it is: each piece of
the profile, spun around, meets a ray where a polynomial in the piece's own parameter is zero (of
degree 2 for a line, which makes a cone or a flat ring, up to 6 for a cubic), found between its
turning points by Newton's method kept inside its bracket (to about 1e-10, since 2026-alpha-0.24;
bisection to rounding before) and polished by Newton's method on the ray and the profile together, so curved profiles stay smooth at any
size and nothing slips through where pieces join or at the axis. A profile that starts and ends on
the axis (r = 0) encloses a solid, and so does any profile with `"capped": true`, whose open ends
are closed by flat discs in to the axis; its normals point out of the solid whichever way the
profile runs. An open profile is a shell, shaded on whichever side a ray sees. `sweep` turns the
profile only part way round, from +x toward +z; a solid is then closed by flat faces at both ends of
the cut. A solid lathe works in a csg. Surface coordinates: u around (0 to 1 over the sweep), v
along the profile by length (0 to 1, the caps included).

**Extrusions and sweeps.** An `extrusion` is built like text's letters: its outlines' curves are
flattened to within 0.1% of their size, holes found from how they nest, the face (at z = 0, facing
−z) cut into triangles, and the shape pushed `depth` back along +z into a closed mesh, the sides
smooth around curves and sharp at corners of more than 35°; then `rotation` turns it and `position`
moves it. `bevel` and `backBevel` cut the front and back edges at 45°. `taper` scales the shape
toward the back and `twist` turns it (counterclockwise seen from the front), both about the
outline's origin; the sides of a twisted extrusion are cut into slices along the depth, one each 2°
of twist. Bevels can't be used with a taper or a twist. Surface coordinates: x and y of the
outline. A `sweep` carries a circle of `radius`, or any `outline`, along its `path`, turning it as
little as it can (a rotation-minimizing frame, by double reflection) so the tube doesn't twist; a
closed path's frame is evened out so the tube meets itself. It is built into a smooth mesh: `steps`
pieces along each span of a smooth path (or one a segment of a straight one) and `segments` around
a round tube, and an open path's ends are closed with flat caps unless `capped` is false. Surface
coordinates: u around the cross-section, v along the path by length. Both work in a csg and take
any material. `tools/make_shape_scenes.py` writes `lathe_test.ray` and `extrusion_test.ray`.

**Cloth.** A `cloth` is a grid of masses (`grid`, across x then along z) spread flat over `size`,
centered in its own x–z plane, then turned by `rotation` and moved to `position`. Neighbors are
joined by springs: structural ones along the grid, shear ones across each square and bend ones to
the mass beyond the next. Each spring's stiffness (`stretch`, `shear`, `bend`, from 0 to 1) is the
share of its stretch it takes back each 1/300 s, so a cloth looks the same whatever `step` or
`iterations`, and no structural spring stretches more than `strainLimit`. Cloth hardly resists a squeeze, so a
structural or shear spring shorter than its length pulls with only `compress` of its stiffness:
the spare cloth at a hanging edge buckles into folds and falls straight down rather than flaring
out in a stiff cone. The cloth moves for
`time` seconds in steps of `step` (Verlet steps, the springs solved `iterations` times each as
distances, as position-based dynamics does): by `gravity`, by the air (each triangle feels drag
against the `wind`, which gusts by `gust` times its speed in noise `gustScale` across that blows
along with it), and by its springs. Masses in `pins` or along `pinEdge` stay put. A mass whose
move crosses one of the scene's other objects stops `thickness` short of it and keeps its speed
along it less `friction`; masses closer together than 0.6 of the grid's spacing are pushed apart
(`selfCollision`). The masses' last places become a smooth, double-sided mesh; surface coordinates
run from 0 to 1, u across the grid and v along it. Everything runs in a fixed order with no
randomness, so one build of Ray bakes the same cloth every time. The simulation is chaotic, though:
a build from another compiler can round one step a hair differently (Apple Clang fuses multiplies
and adds), and the drape comes out a little different. Engines are sent the master's baked points,
so a render always agrees with itself; a scene that must look the same from every build, as
`cloth_test.ray` does, carries its points (`raythrower --bake --save-json`).

A cloth is worked out once, when the scene loads, after its other objects and in the scene's order
(a cloth collides with those before it), so it must be one of the scene's own objects, not in a
csg, an include, a moving object or the prototypes. Its points go with the scene to tasks and
engines (`baked`), which never move it again; `raythrower --bake` with `--save` or `--save-json`
writes them into the saved scene too, and a scene that gives `baked` skips the work.
`tools/make_cloth_scene.py` writes `cloth_test.ray`.

**The XPBD solver** (`"solver": "xpbd"`, added in 2026-alpha-0.34.1). The springs above hang a
tablecloth's skirt in smooth arches between its corners: the bend springs, which reach two masses
along, also hold the sheet's length in its plane, so the spare cloth at a hanging edge has nowhere
to go. The XPBD solver (extended position-based dynamics, Macklin, Müller and Chentanez 2016) gives
each constraint a compliance, its give in physical units, and a Lagrange multiplier, so a cloth is
as stiff whatever its `step` and `iterations`. Each step is cut into `iterations` substeps, each
solving every constraint once, forward and backward on alternate substeps so the solve doesn't
drift the cloth one way. The threads are distance constraints along the grid
(`stretchCompliance`) and across each square (`shearCompliance`; real cloth shears far more easily
than it stretches, and stiff diagonals stop a skirt gathering), and the sheet bends across each
edge of its mesh by the angle between the two triangles (`"dihedral"`, Bridson, Marino and Fedkiw
2003, as an `atan2` so a flat sheet has no zero over zero), or by Bergou et al.'s isometric bending
(`"isometric"`, 2006), a linear constraint per edge from cotangent weights; `bendCompliance` is one
over the bending rigidity (a cotton tablecloth's is about 10⁻⁴ N·m), scaled by each hinge's shape so
the cloth bends the same at any `grid`. Neither bend resists a squeeze in the plane, so the skirt
buckles into vertical folds. A mass that comes to rest on one of the scene's objects is held to its
surface in every substep, with Coulomb friction (Macklin et al. 2014: it doesn't slide while the
slide is shorter than `friction` times how far it was pushed in), so a skirt's weight pulling over a
table's edge doesn't drag the cloth off. A sheet squeezed at its edge stays flat unless something
tips it, so each mass starts up to `rumple` off the plane, from a hash of its place on the grid. The
solver works on one thread and costs about three times the springs: `cloth_test.ray`'s tablecloth
at 72 masses across takes about 30 s to work out, at 36 about 8 s.

**Bezier patches and B-spline surfaces.** A `bezier` is a surface of Bezier patches, each with a
degree in u and v (bicubic, 3 by 3, is the usual) and (u degree + 1) × (v degree + 1) control
points, row by row with u varying fastest. A point with a weight (`[x, y, z, w]`, more than 0)
makes its patch rational. Patches can be listed with their own `points`, or as `indices` into the
shape's own `points`, as the Utah teapot is usually written; or read from a `file` in the `.bpt`
format: the number of patches, then for each its two degrees and its points, `x y z` a line.
`models/teapot.bpt` holds Martin Newell's 1975 teapot (32 bicubic patches, z up, the spout along
+x), so `"rotation": [-90, 0, 0]` stands it on y like the mesh teapot. A patch file goes into a
saved scene's archive and to networked engines inside the scene (as `data`), like a model file.
The points are in the shape's own frame: scaled by `scale`, turned by `rotation` and moved to
`center`.

The patches are traced exactly, not cut into triangles: each is split by de Casteljau's algorithm
until every piece is within 0.02% of the shape's size of flat; a tree of the pieces' boxes finds
the ones a ray passes near; a start from the triangles of each piece's corners and Newton's method
find where the ray meets the surface itself. A hit anywhere on a patch counts, not only inside the
piece that found it, so nothing slips through the seams between pieces or patches. The normal is
the cross product of the surface's slopes; where it vanishes (an edge that shrinks to a point, as
at the teapot's knob and base) it is taken a hair inside the patch. Patches are open and shaded on
the side a ray sees, unless `"closed": true` says they enclose a volume with their normals outward,
so a csg can use them. Surface coordinates are each patch's own (u, v), from 0 to 1, or across its
`uv` rectangle (`[u0, v0, u1, v1]`), so a texture can run across several patches.

A `bspline` is a B-spline surface, or with weights a NURBS surface (circles, spheres and tori come
out exact): `points` is its control net, rows along v, each row along u, with a `degree` each way
and a knot vector each way (`knotsU`, `knotsV`; left out, they are clamped, so the surface reaches
its corner points, and evenly spaced). It is traced as Bezier patches: knots are inserted (Boehm's
algorithm, with weights carried along) until every knot in its range repeats as often as the
degree, which cuts it into patches that are the same surface exactly. Its surface coordinates run
from 0 to 1 across the whole surface. Bump maps, textures and maps work on both.

**Curves.** A `curves` object is a set of strands: hairs, blades of grass, wires. Each strand is a
list of control points. With `"basis": "catmull-rom"` (the default) the curve passes through every
point; with `"bspline"` it is a cubic B-spline that runs near them and is smoother; both run from
the first point to the last, and need at least two points. With `"bezier"` the points are cubic
Bezier pieces end to end (4 points, then 3 more for each further piece), and with `"linear"`
straight pieces join them. A strand's width comes from the first of these that is given: the width
its points carry (`[x, y, z, width]`), the strand's own `width`, or the object's. A `width` is a
number, or `[root, tip]`, which tapers evenly from the first point to the last; a tip of 0 comes
to a point. Strands are round tubes, open at both ends. With `"flat": true` each is a ribbon as
wide as the tube, which turns to face every ray that looks at it: cheaper, and right for hair too
thin to show its roundness. Surface coordinates: u runs around a round strand (across a ribbon),
and v from 0 at the root to 1 at the tip, so a texture can color a hair along its length. On the
GPU round strands are OptiX's curves; ribbons, curves in a csg and glowing curves render on the
CPU.

With `file` (1.8.2) the strands come from pbrt's curve lists, `Shape "curve"` after `Shape "curve"`
with their points, widths and basis, as pbrt's own hair scenes keep them, gzipped or not. The file
goes into a saved scene's archive, and to networked engines inside the scene.

**Fur.** A `fur` object grows hairs on a mesh. The scene file holds the mesh and the groom, never
the hairs: every engine of a farm grows the same ones from the same `seed`. The mesh is only what
the fur grows on, so give the scene the same mesh as an object of its own for the skin to show
between the hairs. Roots are spread evenly over the mesh's area, and a hair leaves its root along
the skin's normal, on the side the faces' fronts are.

- **Combing.** `comb` is a direction in the scene; each hair bends over toward it along the skin,
  as flat as `lay` says. Where the comb points straight into or out of the skin, hairs stand.
- **Guides.** For a groom a single direction can't give, `guides` are hairs drawn by hand, each a
  list of points from its root to its tip. A hair takes the shapes of the guides around it, the
  nearest counting most, each turned from the skin where the guide grows to the skin where the hair
  does. Without a `length` it takes their lengths too. Fur takes guides, or `comb` and `lay`, not both.
- **Clumps.** Each hair goes `clump` of the way to its clump's middle hair at its tip, and less
  toward its root: `clumpShape` is the power the pull grows by, so more than 1 keeps hairs apart
  until near their tips, and less draws them together at once, as wet fur or locks.
- **Curl and frizz.** A curl winds round the hair's own line `curls` times with radius `curl`; give
  it at least 6 `points` a turn. `frizz` moves each point at random, by up to that share of the
  hair's length.
- **Maps.** `density`, `length`, `lay` and `clump` can be textures, read at the hair's root with the
  mesh's surface coordinates. With `"coords": "skin"` the material's textures are read at the root
  as well, so a picture made for the skin colors the fur; with `"strand"`, they run round and
  along each hair, as on `curves`.

```json
{ "type": "fur", "mesh": { "type": "mesh", "file": "bunny.obj", "smooth": true },
  "count": 1500000, "length": 0.095, "width": [0.0006, 0.00005], "comb": [1, -0.6, 0], "lay": 0.7,
  "clump": 0.4, "seed": 3, "materials": [ { "type": "hair", "melanin": 0.3 } ] }
```

**Fur far away.** `detail` (1.8.5) grows only that share of the hairs, picked at random, each wider by
as much, so the fur covers the skin as well and looks alike from a distance: with `0.25`, a quarter of
the hairs, four times as wide. Use it where hairs are much thinner than a pixel, down to about where
the wider hairs are a third of a pixel across; closer than that the fur looks coarse. The clumps, combing and `motion`
are those of the whole fur.

With `"detail": "auto"` (2.3.1) Ray picks it: the least that keeps the hairs, where the fur can be nearest
the camera, within a third of a pixel at their roots, and at least a thousand of them. It depends on the
camera, the image's size and where the fur is, so it is chosen again at each frame, in steps of about a
fifth so that it seldom changes. Close by, all hairs are grown. Mirrors and shadows aren't looked at: fur that is far from the
camera but close to a mirror is as coarse in it. Such fur must be one of the scene's `objects`, or in a
`moving` or `animated` one of them.

**Fur that moves.** With a `motion` (1.8.4), fur hangs, blows in the wind, meets the scene's
objects, and swings on an `animated` object that carries it. `"motion": {}` gives it weight and no
more. A few hundred plain hairs of the groom, the `movers`, are worked out as thin elastic rods
when the scene loads or goes to another frame, and every hair bends as those around it do.

| Field | Default | Meaning |
|-------|---------|---------|
| `gravity` | `[0, -9.81, 0]` | In the scene's units a second squared |
| `wind` | `[0, 0, 0]` | The air's velocity |
| `gust` | `0` | How strong the wind's eddies are, as a share of its speed; they drift along with it |
| `gustScale` | `1` | The eddies' size |
| `stiffness` | `40` | How well hairs keep their groomed shape, in the units of `gravity`: a level hair sags by gravity / (8 × `stiffness`) of its length, so 3% by default. Around 1, hair is limp and hangs; 0 leaves only its length |
| `drag` | `2` | How fast a hair takes up the air's velocity, by the second |
| `damping` | `4` | How fast it takes up its skin's, which quiets its swinging |
| `friction` | `0.5` | Against what it lies on |
| `thickness` | `0` | How far hairs keep off the skin and the scene's objects (never less than 1% of their length) |
| `push` | `0` | Hairs push each other apart (2.3.1): the room each mover takes, as a share of how far apart their roots are, up to 4. `1` keeps limp hair full where it would fall into itself. Neighbors groomed closer than that may stay as close. 0: they pass through each other |
| `movers` | `500` | The hairs worked out. More follow smaller eddies and finer shapes |
| `settle` | `1` | Seconds it hangs before the animation starts (or, with none, before the picture) |
| `step` | `0.005` | Seconds a step |

- The groom is the shape at rest: combed hair springs back to where it is combed, so a hair that
  should hang needs a small `stiffness`, not much `droop`.
- Fur with a `motion` must be one of the scene's `objects`, or in the `objects` of an `animated` one,
  which then needs a `pivot` (but not for a skin whose pose plays). Put the skin in with it.
- Fur meets its own skin and the scene's objects: those that stand still and, since 2.3.1, `animated`
  ones, characters whose pose plays, and the other parts of what carries it. A `moving` object is met where
  it is when the shutter opens. Not met: other fur and curves, and instances of a mesh whose pose plays.
- Only the movers meet things and push each other, and the hairs between them follow, so a hair can show a
  little way inside a small object. More `movers` help. With `push`, twice as many take about twice as long.
- A frame comes out the same whichever frames were made before it. On a farm the frames of such a
  scene are worked out once, by the master, and sent whole.
- `raythrower --bake` saves where the movers are at the scene's frame as `baked`, so the saved scene
  loads at that frame without working them out.
- With the shutter open, carried fur streaks as its carrier does; its own swinging within the
  frame is not blurred.

**Fur on a character** (2.2.0). Give a `fur` the character's own `mesh`, with the same `pose` and its
`play`, and put both among the scene's objects, or together in an `animated` or `moving` one:

- The hairs are planted and groomed once, on the skin at rest. Each then stays on its own spot of its own
  face, and turns as the skin round it does, so fur doesn't slide or flicker from frame to frame. `comb`
  is a direction at rest: hair combed down an arm points along it when it is raised.
- With a `motion`, the movers' roots are pulled along by the skin, so fur lags and swings with a stride,
  and they are kept out of the body as it bends. An `animated` carrier needs no `pivot` then: it turns
  about the middle of the character at rest. Since 2.3.1 fur also meets the other characters, and the rest of
  its own (the arm's fur meets the body), which takes longer: each is bent for every step.
- With the shutter open there is a shape of the fur for each of the pose's `steps`, each as large as
  the fur at rest, so give the poses of furry characters few steps (4 to 6). Within the frame the
  hairs keep the shape they have swung to and go with the skin.
- Give the skin and the fur the same pose, `next` and all, or they part.

```json
{ "type": "animated", "pivot": [0, 1, 0], "keys": [
    { "frame": 0, "turn": [0, 0, 0] }, { "frame": 24, "turn": [0, 360, 0] } ], "objects": [
    { "type": "mesh", "file": "bunny.obj", "smooth": true },
    { "type": "fur", "mesh": { "type": "mesh", "file": "bunny.obj", "smooth": true },
      "count": 200000, "length": 0.3, "comb": [0, -1, 0], "lay": 0.7,
      "motion": { "wind": [2, 0, 0], "gust": 0.5, "stiffness": 10 },
      "materials": [ { "type": "hair", "melanin": 0.3 } ] } ] }
```

A hair takes about 850 bytes on the CPU (1.8.5). Fur and the `hair` material render on the GPU too (1.8.7). It
keeps only the hairs' points, 12 bytes each (2.3.1), beside OptiX's own tree, which takes most of the
room: a 4 GB card holds about four million hairs of 7 points, some 24 million pieces of curve. Fur far from
the camera needs far fewer with `"detail": "auto"`.

**Implicit surfaces, blobs and fractals.** These three are defined by a number at every point:
negative inside, zero on the surface. Each is worked out at size 1 in its own frame, scaled by
`scale` (default `1`, a number), turned by `rotation` and moved to `center`. Surface coordinates
are projected onto a sphere around the center: u around +y, v from the bottom (0) to the top (1).
Bump maps, textures and maps work on all three.

- An **implicit** surface is where its `formula` is zero, inside where it is negative, within a box
  of half-sizes `bounds` (a number, or `[x, y, z]`) around the center. The formula is in x, y and z:
  numbers (`2`, `0.5`, `1e-3`); the constants `pi` and `e`; `parameters`, an object of names and
  numbers (`{ "k": 5 }`) the formula can use; `+ - * /`; `^` for a power, grouped from the right
  (`2^3^2` is 2⁹), with unary minus below it (`-x^2` is −(x²)) and a negative exponent allowed
  (`2^-1`); parentheses; and the functions `sin`, `cos`, `tan`, `asin`, `acos`, `atan`,
  `atan2(y, x)`, `sqrt`, `abs`, `exp`, `log`, `pow(a, b)`, `min(a, b)`, `max(a, b)`, `floor`,
  `clamp(x, low, high)`, `mix(a, b, t)` and `smoothstep(edge0, edge1, x)`. A mistake is reported
  with its column (`formula: column 5: the formula ends too soon`). A ray is followed through the
  box in steps of the box's diagonal over `steps` (default `256`), and the surface is found where
  the formula changes sign between two steps, then pinned down by bisection to rounding. With
  `lipschitz`, the most the formula can change per unit of distance (1 for a true distance), a step
  is |f| / lipschitz where that is longer, which is faster and as safe. A feature thinner than a
  step can be stepped over, and a place where the formula touches zero without changing sign is
  missed: raise `steps` for fine detail. The cost is up to `steps` evaluations a ray through the
  box. The normal is the formula's gradient, worked out exactly (the derivatives are carried through
  every operation). It is a solid, so a csg can use it (`implicit_test.ray` cuts a gyroid's
  labyrinth down to a ball).
- A **blob** is metaballs: `balls`, each `{ "center": [x, y, z], "radius": r, "strength": s }`
  (`strength` default `1`; negative dents the others), adds s (1 − d²/r²)³ within its radius (d the
  distance from its center) and nothing beyond, and the surface is where the sum is `threshold`
  (default `0.5`, more than 0). A lone ball is a sphere of radius r √(1 − (threshold / s)^(1/3)).
  Ball centers are in the blob's own frame. Along a ray each ball's field is a polynomial of degree
  6, so between the places the ray enters and leaves balls the sum is one polynomial and its roots
  are found exactly. At least one ball must have positive strength. It is a solid.
- A **fractal** is traced by sphere tracing a distance estimate: the ray steps as far as the
  estimate says is safe (times `stepFactor`, default `1`, at most 1) until it is within `epsilon`
  (default `0.0001`, at size 1) of the surface, for at most `maxSteps` (default `256`) steps. A
  smaller epsilon shows finer detail and takes more steps. `kind` is `"mandelbulb"` (White and
  Nylander's 3D Mandelbrot set, +y the pole: `power` default `8`, from 2 to 32; `iterations`
  default `10`; `bailout` default `2`; within a box of half-size 1.25 for power 6 and up),
  `"menger"` (the Menger sponge, a cube of half-size 1 with its middle thirds drilled out
  `iterations` times, default `3`; with 0 it is the cube) or `"sierpinski"` (the Sierpinski
  tetrahedron, corners at (1, 1, 1), (−1, −1, 1), (−1, 1, −1) and (1, −1, −1), folded
  `iterations` times, default `6`; `"rotation": [-45, 0, 35.264]` stands it on a face).
  `iterations` is from 0 to 64. Only a mandelbulb has a `power` and a `bailout`. The normal is the
  estimate's gradient, by differences. Sphere tracing can't start inside, so a fractal isn't a
  solid a csg can use.

**Constructive solid geometry.** A `csg` is a solid made from others: a `"union"` is inside any of
them, an `"intersection"` inside all of them, and a `"difference"` inside the first and none of the
rest. Its `objects` are written as in the scene's own list, and can be any closed shapes: spheres, tori, superquadrics, rounded boxes, implicit surfaces, blobs,
boxes, capped cylinders, cones, paraboloids and hyperboloids, text, closed patches, meshes (which must be closed; a mesh with holes gives wrong
results) and other csgs. Planes, triangles and open cylinders and cones are refused. A csg has
its own `materials` and `bump`, and shades as one object, so glass made of parts is entered and
left as one piece; its parts' materials and bump maps are ignored. With `"childMaterials": true`
each surface is shaded with the materials of the shape it comes from instead (a nested csg's
surfaces with those of its own shapes), so a die's drilled pips can be black on a white body. A
csg shadows and reflects itself: a bowl's inside is shaded and reflects its own rim. Its surface
coordinates are those of the shape each surface comes from. Each ray asks every shape for all its
crossings, so a csg costs a few times what its shapes do. A shape's normal at the solid's surface
is turned inside out where it is subtracted.

```json
{ "type": "csg", "operation": "difference", "childMaterials": true, "objects": [
    { "type": "box", "center": [0, 0.5, 0], "size": 1, "materials": [ { "type": "diffuse", "color": [1, 1, 1] } ] },
    { "type": "sphere", "center": [0, 1.03, 0], "radius": 0.09, "materials": [ { "type": "diffuse", "color": [0, 0, 0] } ] } ] }
```

**Motion blur.** Each camera sample is traced at one time in the shutter, from 0 when it opens
to 1 when it closes (since 2026-alpha-0.26). A pixel's samples spread over the shutter in equal
shares, one each, in an order shuffled for the pixel, so the time has nothing to do with where in
the pixel a sample falls (a sampler that doesn't number its samples, such as `"none"`, takes a
time hashed from the sample instead). Every ray made from a camera ray (reflections, refractions,
shadows, bounced light) is traced at the same time, so shadows and reflections streak along. A
camera `move`s (above); objects move inside a `moving` object:

| Field | Default | Meaning |
|-------|---------|---------|
| `objects` | (required) | The objects that move, written as in the scene's own list: any but lights and `neon` (spheres, boxes, planes, cylinders, cones, triangles, csgs, every shape with a `center` and `rotation` such as tori, discs, lathes, patches, blobs and fractals, other `moving` objects, and since 2026-alpha-0.30 meshes, `text`, `extrusion`, `sweep`, `cloth` and instances, each copy of which is an instance sharing the mesh's faces and tree) |
| `move` | `[0, 0, 0]` | How far they move while the shutter is open. Where the scene gives them is where they are when it opens |
| `turn` | `[0, 0, 0]` | How far they turn while it is open: degrees about x, then y, then z, as a box's `rotation`, about `pivot`, before they move. The angles grow evenly with time, so a turn about one axis spins at a steady rate (a ball of radius r rolling a distance d along x turns `-d / r` radians about z) |
| `pivot` | the middle of their bounds | The point they turn about |
| `steps` | `32` | How many places they are put in over the shutter, from 1 to 1024 |

The objects are copied `steps` times, each copy placed where they are at the middle of its share
of the shutter, and a ray meets the copies for its time. Each copy is a real object where it is,
so it shades, casts shadows and reflects exactly as one standing still would, and its textures
move and turn with it (a sphere's surface coordinates don't turn, so an image on a turning sphere
stays put while its solid textures turn). More steps make a long streak smoother and take more
memory. A glowing object inside a `moving` one shows its glow but doesn't light the scene. Motion
blur needs several samples a pixel to look smooth; with one, a moving object is a scatter of
specks. Scenes where nothing moves render exactly as before.

```json
{ "type": "moving", "move": [1.2, 0, 0], "turn": [0, 0, -115], "objects": [
    { "type": "sphere", "center": [-0.6, 0.6, 3], "radius": 0.6,
      "materials": [ { "type": "diffuse", "color": [1, 1, 1],
                       "texture": { "type": "checker", "colors": [ [0.1, 0.2, 0.8], [0.95, 0.95, 0.9] ], "size": 0.3, "solid": true } } ] } ] }
```

**Animation.** An `animated` object (2026-alpha-0.30) moves its objects from frame to frame by
keyframes, as the camera's `keys` move the camera. Each key gives where the objects are at a
frame, as a `move` and a `turn` from where the scene puts them:

| Field | Default | Meaning |
|-------|---------|---------|
| `objects` | (required) | The objects that move, as in a `moving` object (not a `moving` or `animated` object) |
| `keys` | (required) | `{ "frame": 0, "move": [x, y, z], "turn": [x, y, z], "ease": true }`, in order of their frames: at that frame the objects are turned by `turn` (degrees about x, then y, then z, about `pivot`) and then moved by `move`. A key may leave out either; `"ease": true` slows them to a stop at that key. Before the first key and after the last they hold still |
| `interpolation` | `"smooth"` | `"smooth"` (a Catmull-Rom curve through the keys), `"linear"` or `"step"` |
| `pivot` | the middle of their bounds | The point they turn about |
| `steps` | `16` | With the animation's `shutter` above 0, how many places they are put in while the shutter is open (1 to 1024), so they streak as a `moving` object does; with no shutter they stand still at the frame |

Each frame the objects are placed again, so a ray meets real objects where they are at that frame;
a turn of 360 degrees is a whole turn, not none. Scenes without an animation render exactly as
before.

```json
{ "type": "animated", "interpolation": "linear", "keys": [
    { "frame": 0, "turn": [0, 0, 0] },
    { "frame": 24, "turn": [0, 360, 0] } ], "objects": [
    { "type": "box", "center": [0, 0.5, 3], "size": 1 } ] }
```

**Model files.** A mesh can take its triangles from a `file`, relative to the scene file as
texture images are, and goes into a saved scene's archive (and, as `data`, into the copy of the
scene each networked engine gets) the same way:

- **STL**, binary or ASCII. A binary file is told by its size (80 bytes of header, a count, and 50
  bytes a triangle), since many begin `solid` as ASCII ones do. Corners at exactly the same place
  are joined, so `"smooth": true` can blend across faces; the facet normals in the file are ignored,
  and each face's corners run counterclockwise seen from outside, as the standard says.
- **Colored STL**, in either informal convention: Materialise Magics (`COLOR=` and the model's
  red, green, blue and alpha bytes in the header; a face whose attribute has bit 15 clear has its
  own color, red in bits 0–4, green 5–9, blue 10–14; with it set the model's) or VisCAM and
  SolidView (no `COLOR=`; a face whose attribute has bit 15 set has a color, blue in bits 0–4, green
  5–9, red 10–14). The colors show through the `faceColors` texture (below), on whichever materials
  should show them.
- **PLY** (added in 2026-alpha-0.33.1), Stanford's polygon format: ASCII, or binary in either byte
  order (`format`), told by a `.ply` name or its `ply` first line. The `vertex` element's `x`, `y`
  and `z` (required), `nx`, `ny` and `nz` (kept, and the mesh smooth, when given) and `u` and `v`
  (or `s` and `t`, `texture_u` and `texture_v`) become the mesh's points, normals and surface
  coordinates; the `face` element's `vertex_indices` (or `vertex_index`) lists, of any length, are
  fanned into triangles. Every other element and property (a scan's `confidence`, `intensity`,
  colors) is read past and left out.
- **OBJ**: `v`, `vt`, `vn` and `f` lines. A face can have any number of corners (it is split into
  a fan of triangles), each `v`, `v/vt`, `v//vn` or `v/vt/vn`, counted from 1 or, negative, back
  from the last one read. Texture coordinates are kept only if every corner has them, normals
  likewise, and an OBJ's normals make the mesh smooth. Objects, groups, smoothing groups and
  materials (`o`, `g`, `s`, `usemtl`, `mtllib`) are ignored: the mesh's own `materials` cover all of
  it.
- **glTF 2.0** (added in 2026-alpha-0.20.1): `.gltf` (JSON, its buffers in `data:` URIs or in
  files beside it) or `.glb` (the binary container, told by its `glTF` magic whatever its name).
  Every mesh of the default scene is read, each node's `matrix` or `translation`, `rotation` and
  `scale` flattened in; triangles, strips and fans (points and lines are skipped); accessors of
  every component type, with `byteStride`, normalized integers and sparse substitution; `POSITION`,
  `NORMAL` (kept if every primitive has them, and then the mesh is smooth) and `TEXCOORD_0` (likewise).
  Each primitive's material's `pbrMetallicRoughness` `baseColorFactor` becomes its faces' color,
  times its `baseColorTexture` at the middle of each face when that image is a PNG, JPEG or WebP
  (in the file, beside it, or in a `data:` URI; a texture's plain `source`, often a lossless PNG
  beside a WebP, is used when there is one, and `EXT_texture_webp`'s source otherwise; KTX2 images
  are skipped and the factor alone used). `TEXCOORD_0` becomes the mesh's surface coordinates, so an
  `image` texture can also lay a model's own picture over it through its UVs (glTF's v runs down
  from the image's top, so it is turned over for Ray's, which runs up). The
  colors show through the `faceColors` texture, as a colored STL's do; with `modelMaterials` the
  rest of each material comes through too (below). Cameras, lights, skins, morph targets and
  animation are ignored. glTF is right-handed
  and Ray's scenes are left-handed, so z is negated and each face turned back round: the model isn't
  mirrored. Draco-compressed primitives (`KHR_draco_mesh_compression`, added in
  2026-alpha-0.20.2) are decoded by Ray: Draco bitstream 2.2, sequential or EdgeBreaker connectivity
  (standard or valence traversal), and every prediction scheme Draco writes (difference,
  parallelogram, multi-parallelogram, portable texture coordinates, geometric normals); each corner
  of the decoded mesh becomes a vertex, joined where all its values match. meshopt-compressed files
  are refused with the extension's name. A `.gltf`'s buffers and PNG, JPEG and WebP images
  go into a saved scene's archive beside it, under the names it gives them, and into a networked
  engine's copy of the scene (as `files`, an object of base64 data by URI); a URI that leaves the
  model's folder is refused.

- **Blender** (added in 2026-alpha-0.20.2): `.blend` files saved by Blender 2.80 to 4.x (Blender
  5 changed how meshes are stored and is refused with a reason), plain, gzip-compressed (Blender 2.x)
  or Zstandard-compressed (3.0 and later). Every mesh object in the file is read (or only the one a
  mesh's `node` names, without Blender's `OB` prefix), each at its world placement: the matrix the
  file stores, or, for files from 4.2 on, which store none, the one built from its location,
  rotation (any Euler order, quaternion or axis-angle), scale, delta location and scale, and parent
  (an object parent, with its parent inverse). Both of Blender's mesh layouts are read: up to 3.x,
  MVert, MPoly and MLoop arrays and MLoopUV layers; from 3.5 on, the `position` attribute, face
  offsets, `.corner_vert`, float2 UV maps and the `material_index` face attribute. Faces of any size
  are cut into fans of triangles. The active UV map gives surface coordinates, and each material
  slot's viewport color (`Material` `r`, `g`, `b`; not its node tree) colors its faces through
  `faceColors`, an object's own material taking a slot where the object says so. Modifiers,
  constraints, drivers, animation, bone parents, curves, text, metaballs, instancing and linked
  library data are not evaluated or followed; Blender is z up and right-handed, so (x, y, z) becomes
  (x, z, y) and each face is turned back round.

A file is named `.stl`, `.obj`, `.gltf`, `.glb` or `.blend`; another name is told apart by its
contents. The model is placed
by these fields, in this order:

| Field | Default | |
|-------|---------|---|
| `scale` | `1` | A number, or `[x, y, z]`; none can be 0. A negative one mirrors the model (its faces still face out) |
| `fitSize` | | Instead of `scale`: scales the model evenly so that, turned, it is this wide at its widest |
| `rotation` | `[0, 0, 0]` | Degrees about x, then y, then z, as a box turns. Most printable models stand on z: `[-90, 0, 0]` stands them on y |
| `align` | `"none"` | `"center"` centers the turned model's box on the origin; `"bottom"` centers it in x and z with its lowest point at y = 0 |
| `translation` | `[0, 0, 0]` | Moves it, last |
| `node` | | glTF: read just the node with this `name` and its children, in that node's own frame (its own and its parents' placement left out, unless `nodeFrame` says otherwise), as for one piece of a chess set. Blender: read just the mesh object with this name, at its world placement |
| `nodeFrame` | `"local"` | glTF, with `node`: `"world"` places the node by its own and its parents' transforms, where it stands in the file's scene, before the placement above |
| `pose` | | glTF only (2.0.0): bends a model with a skeleton into a pose from its own animations, and sets its morph targets, such as a face's smile (2.0.1): `{ "animation": "Walk", "time": 0.5, "morphs": { "smile": 1 } }` (see below) |
| `creaseAngle` | `0` | From 0 to 180 degrees: more than 0 leaves out the file's normals and works them out from the faces, a corner taking the area-weighted normals of the faces around it that are within this angle of its own face, so edges sharper than it stay sharp. Needs `smooth` to show |
| `materialMap` | | Materials for the model's parts, by name: `{ "part": { "materials": [...], "bump": {...} } }`, each with its own `materials` (required) and optional `bump`; faces of parts not named wear the mesh's own. A glTF file's parts are its materials (by `name`, or `"material N"`), a Blender file's its material slots. A name the model doesn't have is refused, and the error lists the model's parts |
| `gltfMaterial` | | glTF only: read just the primitives whose material has this `name`, so one part of a model (a visor) can wear different materials from the rest |
| `modelMaterials` | `false` | glTF only (added in 2026-alpha-0.28): dress each part the `materialMap` doesn't name in the model's own material, so a model arrives looking as its author made it (see below) |

**Subdivision surfaces** (a mesh's `subdivision`, added in 3.0.0). The mesh's faces become a cage: a
coarse shape that a smooth surface is cut from, by Catmull and Clark's rule, when the scene loads. The
rest of Ray sees the triangles it is cut into. It works for a mesh with its own `vertices`, whose `faces`
can then have any number of corners, and for a model file. A number is short for `{ "levels": number }`:

| Field | Default | |
|-------|---------|---|
| `levels` | `2` | How many times each face is cut in four, 1 to 10. A four-sided face becomes 2 × 4^levels triangles; a mesh can have 100 million in all. The points are on the surface itself however few times it is cut, so more levels only make its outline finer |
| `size` | | Cut by how it looks (3.2.0): no edge of a triangle longer than this many pixels, 0.1 to 1000. 1.5 to 4 looks smooth. `levels` is then the most times a face is cut, 1 to 20 (20 if left out). See below |
| `scheme` | `"catmull-clark"` | Or `"linear"`: the faces are cut, but the shape and its normals stay as they are |
| `creases` | | For a mesh with its own `vertices`: edges that stay sharp, each `[a, b]` or `[a, b, sharpness]`, by the numbers of the vertices at its ends. From 10 (the default) an edge is sharp for good; less is sharp for that many cuts and smooth after, which rounds it off, tighter the sharper it is |
| `corners` | | For a mesh with its own `vertices`: points that stay where they are, each a vertex or `[vertex, sharpness]` |
| `creaseAngle` | `0` | More than 0: every edge whose two faces turn from each other by more than this many degrees is sharp. A bent character's are judged at rest |
| `borderCorners` | `"round"` | An open sheet's border is smoothed along itself. `"keep"` keeps the corners that only one face has |
| `joinTriangles` | `true` | For a file of triangles only (glTF, STL): puts pairs that look like one four-sided face together again. A cage of triangles gives a lumpier surface |

```json
{ "type": "mesh", "file": "models/mug.obj", "subdivision": 3,
  "materials": [ { "type": "pbr", "color": "#D8D2C4", "roughness": 0.3 } ] }
```

The surface is smooth unless the mesh says `"smooth": false`, and has its own normals: the file's and the
mesh's are left out, except with `"linear"`. Vertices at exactly the same place are one point of the cage, so a file
that parts its vertices at a texture's seam has no crack there; those a skeleton moves apart, such as
closed lips, stay two. Surface coordinates are smoothed as the surface is, and stay straight along a seam. A character's
cage is posed first and then smoothed, and `fur` grows on the smooth skin. `scale`, `fitSize` and
`align` measure the cage, which the surface lies inside of.

OBJ files can say what is sharp in the lines Pixar's OpenSubdiv uses, `t crease 2/1/0 a b sharpness` and
`t corner 1/1/0 a sharpness`, counting vertices from 0. A `.blend` file's edge and vertex creases are read;
Blender's 0 to 1 becomes a sharpness of ten times its square, as in Blender. Its Subdivision Surface
modifier isn't: give the mesh a `subdivision`.

**Detail where it shows** (`size`, added in 3.2.0). A long wall seen from one end needs tiny triangles near the
camera and only large ones far away. With a `size` in pixels each part of the surface is cut as finely as that asks
for, and no finer:

```json
{ "type": "mesh", "vertices": [[0,0,0],[4,0,0],[8,0,0],[0,3,0],[4,3,0],[8,3,0]], "faces": [[0,3,4,1],[1,4,5,2]],
  "subdivision": { "size": 2, "scheme": "linear" },
  "displacement": { "texture": { "type": "cells", "mode": "edges", "scale": 0.3 }, "depth": 0.08 } }
```

The scene's own image size and camera say how large a pixel is, so a larger picture is cut finer. In an
animation the camera's whole path is looked at when the scene loads, with the object's motion and every
`instance` of it, and each part is cut once, for the nearest it is ever seen from. The surface is then the same in every frame. A
playing character is cut all over as finely as its nearest part ever needs.

About twice as many triangles are made as the size asks for, since a face is always cut in four, and
faces much longer than they are wide cost more again: make a long wall of several squarish faces. What is
well outside the picture is cut up to eight times more coarsely; a mirror that shows it shows it
so. A mesh that would need more than 100 million triangles is refused: give a larger `size`. `fur`'s skin and a `csg`'s parts can't have
a `size`, only `levels`.

**Displacement** (a mesh's `displacement`, added in 3.1.0). Each point of the mesh is moved along its
normal by a texture's value there, when the scene loads. Unlike a bump map, which only changes how a surface is
lit, this changes its outline and casts shadows. It works for a mesh with its own `vertices` and for a model file:

| Field | Default | |
|-------|---------|---|
| `preset` | | A preset with a relief, in place of the rest: *Presets with a relief* below |
| `texture` | (required) | Any texture but `cavity` and `faceColors`, which are read from the finished surface. Its brightness is the height, from 0 to 1 |
| `depth` | `0.05` | How far a height of 1 moves the surface, in scene units: not scaled by the mesh's own `scale`, but scaled by an include's. Less than 0 pushes in. It can be a texture itself, to have more in one place than another |
| `middle` | `0` | The height that stays where it is; lower ones go in |

```json
{ "type": "mesh", "file": "models/mug.obj", "subdivision": 5,
  "displacement": { "texture": { "type": "noise", "scale": 0.1 }, "depth": 0.02, "middle": 0.5 },
  "materials": [ { "type": "pbr", "color": "#D8D2C4", "roughness": 0.6 } ] }
```

Only points move, so a mesh is as rough as it has points: give it a `subdivision` whose triangles are
smaller than what the texture shows. `"scheme": "linear"` cuts a mesh without rounding it, for walls and blocks. The
texture is averaged over about the distance between points, as far as it can be, so a coarse cut is a smoother
one and not a ragged one.

The mesh is smooth unless it says `"smooth": false`. One that comes with no normals keeps the edges its faces meet at by more than
30° (or by the `subdivision`'s `creaseAngle`, or a model file's), before it is pushed out; both sides of such an edge move out by the full depth, as a
box grows. `"smooth": true` blends across every edge.

All of the mesh's textures are read where the surface was before it was pushed, so a color or roughness with the
same pattern lines up with the heights. A `uvMap` is laid on it then too. An image of heights is best a gray PNG of
16 bits; one of 8 bits can show its steps on a wide gentle slope. Vertices at exactly the same place are one
point, moved by the average of what each reads, so a seam in the surface coordinates can't open. A character is
bent, then smoothed, then pushed out, and `fur` grows on the result.

**Poses** (a model mesh's `pose`, added in 2.0.0). A glTF character is a skin over a skeleton, with
animations that move the skeleton's joints. Without a `pose` Ray leaves the skeleton out, as it always
has, and draws the skin as it lies in the file. With one, it bends the skin:

| Field | Default | |
|-------|---------|---|
| `animation` | | One of the file's animations, by its name (`"Walk"`) or its number, counted from 0. Left out, the model stands as the file's own joints do. A name the file doesn't have is refused, and the error lists the ones it has |
| `time` | `0` | Seconds into the animation, 0 or more. Past its last key, it stays there |
| `play` | | Plays the animation as the scene's own goes on (2.1.0): `"loop"` starts it again each time it ends, and `"once"` stops at its end. Left out, the model stays as it is at `time` |
| `speed` | `1` | With `play`: the animation's seconds for each second of the scene's (`settings.animation`'s `fps` frames). 2 is twice as fast, and less than 0 plays it backwards |
| `start` | `0` | With `play`: the frame at which it is at `time`, and starts. Before it, the model stands there |
| `steps` | `16` | With `play`, and the animation's `shutter` above 0: how many times the model is bent while the shutter is open (1 to 1024), so it streaks as it moves (2.1.1). Each is a whole copy of its points in memory; a pose that isn't changing is kept once |
| `next` | | With `play`: the animations it goes on to, each from a frame of its own, blended from the one before (2.1.2, below) |
| `morphs` | | Weights for the model's morph targets (2.0.1), used instead of the file's and the animation's: by name, `{ "smile": 0.7, "blink": 1 }`, or a list in the file's order, `[0, 0.7]`. 0 is off and 1 all the way on; less than 0 and more than 1 go further. A target the file doesn't have is refused, and the error lists the ones it has |

```json
{ "type": "mesh", "file": "models/mannequin.glb", "smooth": true, "modelMaterials": true, "align": "bottom",
  "pose": { "animation": "Walk", "time": 0.25 } }
```

- `"pose": {}` puts the skin on its skeleton at rest. Many files are only their right size, or the right
  way up, once their skeleton holds them.
- `fitSize` and `align` measure the model at rest, so a character keeps its size, and its place over the
  floor, whatever it is doing.
- Textures read in space (`wood`, `marble`, `layers`) stay with the skin, as if it had been painted
  before it was bent. Images and face colors go by the model's own coordinates, and always did.
- Parts of the model that hang from a joint without being skin, such as a sword from a hand, go with it.
- Joints move, turn and scale, with step, linear and cubic spline keys, and any number of them hold a
  vertex.
- Morph targets move the points before the skeleton does, places and normals, with the weights the
  animation gives them, or else the file's own. Their names are the ones Blender and most other programs
  write (the mesh's `extras.targetNames`). They can't be used on a mesh with Draco compression, which
  puts its points in another order; a pose that needs one there is refused.
- Fur on a mesh whose pose has a `play` goes with its skin (2.2.0; see **Fur on a character**). On a pose
  that stands still it grows on the bent skin, so its hairs aren't planted where another pose has them.
- A scene with a pose that has a `play` is an animation (`settings.animation`). The mesh must be one of
  the scene's `objects` or `prototypes`, or since 2.1.2 one of the `objects` of an `animated` or `moving`
  one of them, but not part of a `csg`. Its instances move as it does.

**Going from one animation to another** (a pose's `next`, added in 2.1.2) is a list, in the order of their
frames:

| Field | Default | |
|-------|---------|---|
| `animation` | required | The animation to go on to, by its name or its number |
| `frame` | required | The frame at which it starts to take over. No earlier than the one before it in the list |
| `blend` | `8` | How many frames it takes to: it starts and ends gently, and each joint turns the short way from where one animation has it to where the other does. 0 changes at once |
| `time` | `0` | Seconds into the animation at `frame` |
| `play` | `"loop"` | `"loop"` or `"once"`, as in the pose |
| `speed` | `1` | As in the pose |

Both animations go on while they are blended. To walk somewhere, put the mesh in an `animated` object whose
keys carry it along, `"interpolation": "linear"` for an even pace. The walk itself stays on the spot, so match
the two: a figure whose stride covers 1.35 in a second of its walk is moved 1.35 a second, or its feet slide.

```json
{ "type": "animated", "keys": [
    { "frame": 0, "move": [0, 0, 0], "turn": [0, 0, 0] },
    { "frame": 28, "move": [1.575, 0, 0], "turn": [0, 0, 0] },
    { "frame": 38, "move": [1.856, 0, 0], "turn": [0, 80, 0], "ease": true } ],
  "objects": [ { "type": "mesh", "file": "models/mannequin.glb", "align": "bottom", "rotation": [0, -90, 0],
    "pose": { "animation": "Walk", "play": "loop", "next": [
      { "animation": "Wave", "frame": 31, "blend": 10, "play": "once" } ] } } ] }
```

Without a `pivot`, such an object turns about the middle of the model at rest, so its turning point doesn't
wander as the model moves.

**Alpha cut-outs** (a mesh's `cutout`, added in 2026-alpha-0.33.5). Leaves, fronds, grilles and
lace are often modelled as flat cards with a picture of the leaf on them and a mask saying where the
leaf is. A mesh's `cutout` names that mask, and where the mask is below its cutoff the mesh isn't
there: every ray (the camera's, shadow rays, bounced light, photons, the path integrator's) passes
through to what is behind it, so a leaf renders, and casts its shadow, as a leaf and not as a square.
The mask is read through the mesh's surface coordinates (its `uvs`, a model file's, or a `uvMap`;
a cut-out without them is refused), blended bilinearly from its full-size image, never a mipmap, so
whether a ray hits doesn't depend on how far away the face is.

| Field | Default | |
|-------|---------|---|
| `image` | (required) | The mask, written as an `image` texture is (`file`, and `scale`, `offset` and `repeat`, which place it as they place a texture; `srgb` is ignored) |
| `channel` | `"alpha"` | What to read: `"alpha"` (a PNG's alpha channel or its tRNS transparency; an image without either is refused), `"luminance"` (a black and white mask: Rec. 709 luminance of its pixels as stored), or `"red"`, `"green"` or `"blue"` |
| `cutoff` | `0.5` | 0 to 1: where the channel is below it, the face is cut away (0 cuts nothing) |

```json
{ "type": "mesh", "file": "models/fern.obj",
  "cutout": { "image": { "file": "textures/fern.png" }, "channel": "alpha", "cutoff": 0.5 },
  "materials": [ { "type": "diffuse", "texture": { "type": "image", "file": "textures/fern.png", "srgb": true } } ] }
```

The cut-out is part of the mesh's shape, so instances of the mesh are cut the same way, and a mask
reaches networked engines with the scene. Only faces with a mask pay for looking it up. Partial
transparency (a mask between 0 and 1 seen as see-through, or a material's `d` below 1) isn't done:
a texel is either there or not.

**A glTF model's own materials** (`modelMaterials`, added in 2026-alpha-0.28). Each part the
`materialMap` doesn't name wears what its glTF material says, built as Ray materials when the model
is loaded (and not saved: the scene keeps only `"modelMaterials": true`):

- `pbrMetallicRoughness` becomes a `pbr` material: its color is `faceColors` with `"sample": "uv"`
  (the `baseColorFactor` times the `baseColorTexture`), its `metallic` and `roughness` the
  `metallicFactor` and `roughnessFactor`, times the blue and green of the `metallicRoughnessTexture`
  where there is one (`faceColors` with `"map": "metallicRoughness"`), and its `ior`
  `KHR_materials_ior`'s (default 1.5).
- `normalTexture` becomes the part's bump map, `"mode": "normal"` through `faceColors` with
  `"map": "normal"`, its `scale` the bump's `strength`. Its tangents come from the model's
  `TEXCOORD_0` (glTF's MikkTSpace tangents aren't read), so a model needs texture coordinates.
- `emissiveFactor`, times the `emissiveTexture` (`faceColors` with `"map": "emissive"`, through a
  `combine` tinted by the factor), becomes a `glow` beside it, its `intensity`
  `KHR_materials_emissive_strength`'s (default 1). It lights the scene only through bounced light,
  as a glTF viewer's emission does; give the part a `materialMap` entry with a `glow`'s `samples` to
  make it a lamp.
- `KHR_materials_clearcoat`, `KHR_materials_sheen` and `KHR_materials_iridescence` wrap the `pbr`
  material in a `layered` one: a `coat` of index 1.5 (`clearcoatFactor` its `weight`,
  `clearcoatRoughnessFactor` its `roughness`), a `sheen` (`sheenColorFactor`,
  `sheenRoughnessFactor`), and a `film` (`iridescenceFactor` its `weight`, `iridescenceIor`, and
  `iridescenceThicknessMaximum` its `thickness`, over the material's own index).

The images are read through the base color texture's coordinates (usually `TEXCOORD_0`), and with
glTF's default sampler (bilinear, repeating); `KHR_texture_transform`, the extensions' own images,
`occlusionTexture` and transmission are not read. Since 2026-alpha-0.33.5, `"alphaMode": "MASK"`
cuts a part's faces away where its base color's alpha (the `baseColorTexture`'s alpha, a PNG's,
times the `baseColorFactor`'s fourth number) is below its `alphaCutoff` (default 0.5), with or
without `modelMaterials`, as a mesh's `cutout` does; `"BLEND"` (partial transparency, which Ray
doesn't do yet) is cut the same way at 0.5. A part named in
the `materialMap` wears the entry's materials instead, so one part can be dressed by hand.

`smooth`, `doubleSided`, `uvMap`, `materials` and `bump` work as for any mesh. Textures and bump
maps on a model are looked up in the file's own coordinates, before its placement, so they move,
turn and grow with it: a solid texture's `scale` is in the file's units (millimeters, for a
printable model). The `layers` texture and the `printed` material measure their layers in the scene
by default, up its y whichever way the file stood; give them `"space": "model"` to have the layers
follow the file's own print axis (`"axis": [0, 0, 1]` for most) and turn with the model. A
large file is read once however many copies of the scene a render makes, but each copy (one a
thread) builds its own faces, about 460 bytes a triangle: 3DBenchy takes about 250 MB a thread.

```json
{ "type": "mesh", "file": "models/3DBenchy.stl", "fitSize": 2, "rotation": [-90, 0, 0], "align": "bottom",
  "translation": [-4, 0, -7], "materials": [ { "type": "printed", "color": [0.2705, 0.2789, 0.2502] } ] }
```

A triangle's normal is worked out from its corners by the edge traversal (V2 − V1) × (V3 − V2), so
the order of the corners decides which side is the front. It is the rule OBJ and most other model
formats are made for. A single-sided triangle can only be hit
from the front; a double-sided one can be hit from either side and is shaded from the side it is
seen from. A flat triangle is shaded with that normal everywhere. In a smooth mesh each vertex's
normal is the sum of the normals of the faces around it, and each face blends its corners' normals
by barycentric weights, so neighboring faces meet without a seam. (A lone smooth triangle has no
neighbors, so it shades flat.) A mesh's faces whose corners are in a line are left out.

`normals` overrides the corner (or vertex) normals that smooth shading blends, for a surface that
should curve differently than its faces suggest. They are made unit vectors and can't be
`[0, 0, 0]`. They don't change which side is the front or where rays hit, only shading, and they
make the shape smooth (`"smooth": false` with them is an error).

**Materials.** An object's look is the sum of its materials, each scaled by its `influence`
(default `1`). Each has a `type` and a `color`.

| `type` | Other fields |
|--------|--------------|
| `ambient` | none |
| `glow` | A surface that gives off light (added in 2026-alpha-0.22): the camera sees `color` (default white) times `intensity` (default `1`, 0 to 1,000,000; both can be maps) whatever lights it. `samples` (default `0`, up to 256) makes the object a light: every surface is shaded from it directly with that many shadow rays aimed at it, a sphere's or a tube's shape or a mesh's faces where it can (else its bounding ball), so it lights the scene as its own shape and casts soft shadows. Its light is what its surface sends out (a glowing wall filling the sky above a point lights it as a lamp of color `color` × `intensity`), weakening with distance as a real lamp's does. Without `samples` it lights the scene only through bounced light, as `ambient` does. `edge` (default `0`, up to 1) dims it where the surface turns away from the viewer, to 1 - `edge` at the outline, as glowing gas in a tube is brightest down the middle. `spectrum` (and `kelvin`; 2026-alpha-0.29.5, see **Light spectra**) multiplies its color by a lamp's, so a white glow of `"neon"` glows neon's red-orange. A light needs an object with bounds (not a plane) |
| `diffuse` | `diffuseCast` (default `false`) |
| `layered` | A surface built up in layers (added in 2026-alpha-0.28): `base` (an array of materials, presets included; default none) and, over it from the bottom up, an optional `sheen`, `coat` and `film`, each an object. **`coat`**: a clear dielectric layer, the lacquer on car paint or varnish: `ior` (default `1.5`, 1 to 5) reflects by the exact Fresnel equations, sharply or with `roughness` (default `0`, up to 1, GGX) blurred; the light it reflects never reaches the base, which is dimmed by one minus the coat's reflectance on the way in and out and multiplied by `tint` (default white: no tint; colored lacquer); `weight` (default `1`, 0 to 1) fades the coat in; `highlight` (default `true`) gives each light a GGX highlight in the coat, as if it were at least slightly rough (0.05), since a point light has no size to see in a mirror (a glowing object seen in the coat also lights it, so set it `false` where that counts twice). **`film`**: a thin layer `thickness` nanometers thick (default `400`, 0 to 5000) of index `ior` (default `1.33`, soapy water), whose reflectance comes from the light reflected at its top and bottom interfering: worked out at 32 wavelengths by the Airy formula for both polarizations, each seen through the CIE 1931 color matching functions, so its colors change with thickness and angle as a soap bubble's, an oil slick's or a coated lens's do. It lies on the coat (the coat's `ior` beneath it, its `weight` the film's share of the coat's reflection) or, without a coat, is the top layer itself, over a substrate of index `over` (default `1`: air on both sides, a soap bubble; give the base material's index for a coated object), traced and dimming the base as a coat does; `weight` (default `1`) fades it in, and without a coat it takes `highlight` too. **`sheen`**: the soft brightening of cloth toward its outline (velvet, satin, peach fuzz), Estevez and Kulla's "Charlie" sheen as glTF's `KHR_materials_sheen` has it: `color` (default white) times a lobe of `roughness` (default `0.3`, 0 to 1) lit by each light, with the base under it dimmed by the light it takes. Every number and color of the layers can be a map, so a texture can swirl a film's thickness (an oil slick) or vary a coat's weight. A layered material without layers shades as its base |
| `pbr` | glTF 2.0's metallic-roughness material (added in 2026-alpha-0.28), as its specification's appendix B gives it: `color` (default `[0.8, 0.8, 0.8]`), `metallic` (default `0`: a dielectric such as plastic or paint; `1` a metal) and `roughness` (default `0.5`: `0` a mirror, `1` matte), and `ior` (default `1.5`, 4% reflection face on). A dielectric is a diffuse surface under a clear Fresnel-weighted reflection; a metal has no diffuse part and reflects in its base color, whitening toward grazing (Schlick's approximation, as glTF uses); metallic mixes the two. The reflection is traced, blurred about GGX microfacet normals of alpha = roughness² (glTF's mapping), and each light gives a GGX highlight with height-correlated Smith visibility (alpha at least 0.05). A mesh's `modelMaterials` builds these from a glTF model's own materials |
| `subsurface` | Light that goes into the surface, wanders under it and comes out nearby (added in 2026-alpha-0.33): wax, skin, marble, jade, milk. `color` (default `[0.8, 0.8, 0.8]`; a color or a map) is the color it comes out, so a flat lit slab is exactly as bright as a `diffuse` one of that color. `radius` (default `[0.2, 0.1, 0.05]`; a color or a map, each more than 0) is how far light spreads under the surface in red, green and blue, in scene units: Burley's normalized diffusion profile, (e^(-r/d) + e^(-r/3d)) / (8πdr) with d the radius, whose light is nearly all within ten times it. Keep it well under the object's size: light the profile would carry further than the object reaches is lost, so the object darkens in that color. Each shaded point sends `samples` probes (default `8`, 3 to 256): each draws a distance from the profile of one color in turn and a direction about the normal (or, one time in eight each, about the two directions across it, so curved and thin parts are found), and casts a probe ray through the object; every point the probe meets is lit as a white matte surface from outside (every light with its shadows, the sky, bounced light and caustics) and weighed by the profile over the chance of finding it. So light reaching one side shows through a thin part, and shadow edges soften. No light shades the point directly. Probe rays are counted as `subsurface`. More samples cost more and make less grain, more so the more the colors' radii differ |
| `hair` | Hair and fur, for the strands of a `curves` object (added in 1.8.2). `model` (default `"chiang"`) is the scattering of Chiang, Bitterli, Tappan and Burley (2016): light glints off the hair's scales, passes through its colored inside and bounces within it, and only the pigment takes any. Its pigment is `melanin` (default `1.3`: eumelanin, black and brown; about 0.25 is blond, 1.3 brown, 8 black) and `pheomelanin` (default `0`: red and yellow), 0 to 100, or in their place a `color`, the color a thick head of such hair has. `roughness` (default `0.3`, 0.01 to 1) is how far a highlight spreads along the hair and `roughnessAround` (default `0.3`, 0.01 to 1) around it; `tilt` (default `2`, −30 to 30) the angle of the scales in degrees, which sets the white highlight apart from the colored one; `indexOfRefraction` (default `1.55`, 1.01 to 3). `"model": "kajiya-kay"` is the cheap look of 1989: a matte strand in the hair's color with a highlight of `highlight` (default `[0.3, 0.3, 0.3]`) and `shininess` (default `40`, 1 to 10,000). `color`, the melanins, the roughnesses and `highlight` can be maps. Light goes from hair to hair, and pale hair gets its color from many such bounces: use the `"path"` integrator with 16 or more `bounces` (a few leave it dark). On another shape, a `hair` surface looks like hair combed along it. Hair renders on the CPU for now |
| `metal` | A conductor (added in 2026-alpha-0.20.1): a mirror whose reflectance in red, green and blue comes from the metal's complex index of refraction n + ik by the exact Fresnel equations for a conductor, so gold is yellow face on and whitens toward grazing. `metal` names a preset (`gold`, `silver`, `copper`, `aluminum`, `iron`, `chromium`, `titanium`, `platinum`: representative optical constants near 650, 550 and 450 nm), or `n` and `k` (`[red, green, blue]`) give the index (and override a preset's); `roughness` (default `0`, up to `1`) blurs the reflection as a rough mirror's does; `tint` (default white; a color or a map) multiplies it. A gold visor is `metal` at most of the influence beside a `transparent` material for what gets through |
| `printed` | A 3D-printed (FDM) plastic part, on any object (added in 2026-alpha-0.37.0): a matte plastic of `color` (default `[0.8, 0.8, 0.8]`) laid down in layers `layerHeight` thick (default `0.2`, the height most printers use; in scene units, millimeters for a model read at its own size) stacked along `axis` (default `[0, 1, 0]`, up). Each layer is a rounded bead: its seams darken to `seam` (default `0.85`) times the color, and its rounded edges tilt the normal every part of the material shades with, `bead` (default `0.3`, 0 to 2: the bead's depth as a share of the layer height; `0` for flat layers) setting how steeply, so the lines catch the light as a real print's do. No texture or bump map is needed. `space` (default `"scene"`) measures the axis and height in the scene, so the layers stack up its y whichever way a model file stood; `"model"` measures them in the object's texture space (a model file's own coordinates), so they turn and grow with the model and its copies (most files stand on z: give `"axis": [0, 0, 1]`). The finish: `gloss` (default `0.3`, 0 to 1) and `power` (default `0.25`) are a specular highlight's share and spread, and `ambient` (default `0.1`) the share of the color it shows unlit. Fine layers seen from afar alias into rings: give the camera a sampler, or render large enough that a layer is a few pixels tall |
| `regolith` | Lunar soil after Hapke: the Lommel-Seeliger law (light scattered back toward where it came from, with no limb darkening) times an opposition surge that brightens it where the viewer looks along the light. `surge` (default `1`, Hapke's B0) is the surge's strength and `width` (default `0.06`, his h) its angular width; seen along the light at normal incidence it is exactly `color` (default `[0.12, 0.12, 0.12]`, about the Moon's albedo). `orenNayar` (default `0`: off) blends in Oren and Nayar's rough diffuse term with that roughness in radians (0 to 1.5; 0.9 is very rough soil), which darkens the soil seen and lit from the side and brightens it toward the light; it is scaled to 1 at normal incidence like the Lommel-Seeliger term, and `orenNayarWeight` (default `0.65`, 0 to 1) is its share. Both are written only when `orenNayar` is on |
| `specular` | A Cook–Torrance highlight. `power` (default `1`) is the surface's Beckmann roughness: smaller is a smaller, sharper highlight (0.1–0.3 is glossy; 1 is very rough). `indexOfRefraction` (default `1.5`) sets the Fresnel reflection, stronger at grazing angles; `materialHighlight` (default `false`) |
| `reflective` | A mirror reflection, tinted by `color` with `filterReflection` (default `false`); `diffuseReflectivity` (default `0`). `roughness` (default `0`, a perfect mirror; up to `1`) blurs the reflection, as of brushed or satin metal: each ray reflects about a microfacet normal drawn from a GGX distribution of that roughness (0.05 is satin, 0.3 very rough) |
| `transparent` | Light passing through, bent by Snell's law at `indexOfRefraction` (default `1`, which doesn't bend; glass is about 1.5), and reflected inside past the critical angle; tinted by `color` at each surface it crosses. `attenuationColor` (default `[1, 1, 1]`, each 0 to 1) and `attenuationDistance` (default `0`, off) absorb light by how far it goes inside: after `attenuationDistance` it is `attenuationColor`, after twice that the color squared (Beer–Lambert). `roughness` (default `0`, clear; up to `1`) frosts the glass: each ray bends through a microfacet normal drawn from a GGX distribution of that roughness, so what is behind is blurred (0.05 lightly frosted, 0.3 heavily). `abbe` (default `0`, no dispersion; otherwise at least 5) is the glass's Abbe number: a ray splits into red, green and blue at the glass, each bent by its own index from a Cauchy curve through `indexOfRefraction` (green, the d line) and the Abbe number, as a real lens's glass is (crown glass is about 60, flint 30 to 40, very dense flint 20) |

Absorption is measured from where a ray goes into an object through its transparent material to
where it next meets that object, so the object should be closed (a sphere, a capped cylinder or
cone, a box, or a closed mesh). A ray turned back inside past the critical angle keeps absorbing.

**Textures inside glass.** When `attenuationColor` or `attenuationDistance` is a texture (see
**Texture maps** below), the absorption varies inside the object: it is added up along the ray's
path, `attenuationStep` (default `0.05` scene units) at a time, each step taking away −ln(color) ×
step / distance with the texture read at a point within the step (shifted by the ray's sample, so a
pixel's rays read between each other's). A solid texture then colors the glass from within:
swirls of art glass (`marble`), smoky quartz (`noise`), dark flecks in amber (`cells`), or veins
floating in a clear block. A texture that is the same everywhere absorbs exactly as the constant
does. Each step costs a texture lookup, so smaller steps are finer and slower; a step about a
tenth of the texture's features is plenty. Spectral dispersion uses the same absorption for
every wavelength. `volume_test.ray` shows all four.

**Texture maps.** Every number and color of a material can be a texture instead of a constant,
so how see-through, rough, refractive or reflective a surface is can change from place to place:
`color` (of any material), `influence`, a specular's `power` and `indexOfRefraction`, a
reflective's `roughness` and `diffuseReflectivity`, and a transparent's `indexOfRefraction`,
`roughness`, `attenuationColor` and `attenuationDistance`; and a bump map's `depth` and
`strength`. A setting is written as before (a number, or a `[red, green, blue]` array), or as a
texture:

```json
"roughness": { "type": "cells", "mode": "flecks", "colors": [[0, 0, 0], [1, 1, 1]] }
"roughness": { "texture": { "preset": "travertine" }, "scale": 0.4, "offset": 0.05, "channel": "red" }
```

The first is any texture or texture preset, read as it is. The second wraps one: a number is
`offset` (default `0`) + `scale` (default `1`) × the texture's `channel`, `"average"` of red, green
and blue (the default), `"luminance"`, `"red"`, `"green"` or `"blue"`; a color is the texture's
color × `scale` + `offset`. A texture is read at the point being shaded, as a material's texture
is (solid textures need nothing; images need the object's surface coordinates). Values it gives
are kept within the setting's range (roughness 0 to 1, an index from 0.001 to 50); a constant is
checked when it is read, as before. A material's `texture` still takes the place of its `color`.
Constants are saved exactly as before, so files without maps don't change. `maps_test.ray` shows
frosted and polished patches, a varying index, a lace of glass and paint by `influence`, bumps of
varying depth and a light colored by a 3D texture.
Glass inside other glass is not tracked: a ray coming out of the inner piece is taken to be
outside both. Shadows are not tinted; glass shadows like any other object. For glass whose color
deepens with thickness, set `color` to white and give the color with `attenuationColor`.

**Dispersion.** Glass with an `abbe` number splits light into colors. A ray traced in every color
splits into three where it first meets such glass, red at the C line (656 nm), green at the d line
(588 nm) and blue at the F line (486 nm), each keeping only its own color of what it then sees;
after that each stays in its color, and any further dispersive glass bends it by that color's
index. Rays from a chromatic lens are already in one color and don't split again. Each split
traces three times as many rays from there on. Ray traces from the eye, so a prism splits what is
seen through it (edges fringe with color) but casts no rainbow on the floor: light reaching a
surface through glass is not traced.

With the camera's `"dispersion": "spectral"` a split makes four single wavelengths instead, one
from each quarter of 380 to 720 nm, all at the same place in their quarters. Where that place is
comes from which of its pixel's samples the ray is: the samples take one each of as many equal
strata, in an order shuffled by a hash of the pixel, so a pixel's wavelengths spread evenly over
the range and have nothing to do with where in the pixel each sample falls. (Samplers that make a
fixed number of rays a pixel say which each is; with `corners` and `none`, the place is a hash of
the sample point.) Each is bent by the Cauchy index at its own
wavelength, and what it sees is weighed by how that wavelength looks (the CIE 1931 color matching
functions, as linear sRGB, scaled so an even spread of wavelengths adds up to white). Over a
pixel the colors smear into a continuous rainbow, with the yellows and cyans three bars can't
show. A chromatic lens is traced the same way (four wavelengths a sample). It costs a third more
rays than red, green and blue, and the smear is a little grainier, so it wants a sampler with many rays a
pixel; the purest spectral colors are outside sRGB, so they come out a little dimmer. Scenes
without dispersive glass or a chromatic lens render exactly the same either way.

**Textures.** Any material can have a `texture` that gives its color at each point instead of its
`color`. A texture is an object with a `type`:

| `type` | Fields |
|--------|--------|
| `checker` | `colors` (two colors, default black and white), `size` (default `1`), `solid` (default `false`: squares in surface coordinates; `true`: cubes in the scene, which needs no surface coordinates) |
| `marble` | Bands across `axis` (default `[1, 0, 0]`), one each `scale`, bent by turbulence into veins: the ramp's first color is the veins, its last the stone. Default `turbulence` `2.5`; default colors white marble with gray veins |
| `wood` | Rings about the line through `origin` along `axis` (default `[0, 1, 0]`), one each `scale`, wobbled by noise; each ring runs through the ramp, its last color the dark edge. Default `turbulence` `0.3`; default colors pine |
| `noise` | The noise itself, for stone, granite or clouds: with `turbulence` `0` (the default), smooth layered noise through the ramp; with more, `turbulence` times the turbulence function, which has sharp creases. Default colors black to white |
| `layers` | The layer lines of a 3D print: rounded ridges, one each `layerHeight` (default `0.2`; `scale` is the same setting under its general name) along `axis` (default `[0, 1, 0]`), 0 at the seams and rising along a parabola to 1 in the middle of each layer, through the ramp. `space` (default `"scene"`) measures the axis and height in the scene, so the layers stack up its y however a model was turned; `"model"` measures them in the object's texture space (a model file's own coordinates), so they turn and grow with it and every copy of it (2026-alpha-0.37.0; before, layers were always in that space, along z by default). As a color it darkens the seams (default colors light gray to white); as a bump map's texture, with colors black to white, it gives each layer its rounded edge. `turbulence` (default `0`) wobbles the layers slowly, its noise about twenty layers across. The `printed` material does all of this in one |
| `cells` | Worley's cellular noise: space split into cells around points scattered one a unit cube (one each `scale`). `mode`: `"flecks"` (the default: one value all over each cell, so each cell is a chip of a ramp color: granite, terrazzo), `"distance"` (the distance to the nearest point, about 0 to 1: spots) or `"edges"` (the gap to the second nearest, 0 on the cells' boundaries: cracks, scales). `turbulence` (default `0`) moves the point by noise first, so the cells' sides wander. Default colors black to white |
| `caustics` | The web of bright lines light makes under water: the edges of Worley cells, bent by `turbulence` (default `0.6`), 1 on a line and falling to 0 a `width` (default `0.12`, a fraction of a cell) away, in `layers` (1 to 3, default 2) turned and scaled against each other. Meant for a light's `filter` (below), where it adds light along the lines: the default ramp runs from a dim blue-gray to a white brighter than 1 |
| `bricks` | Courses of brick (3.3.0). `mode`: `"height"` (the default: 0 in the mortar, rising over a rounded edge to the brick) or `"bricks"` (each brick's own number from 0.25 to 1, and 0 for the mortar: of five colors, the first is the mortar's). `brick` (`[length, height]`, default `[0.215, 0.065]`, a real one in meters), `mortar` (the joint's width, default `0.01`), `bevel` (the edge's, default `0.006`), `bond` (how much of a brick each course is moved on, default `0.5`), `uneven` (how much lower a brick may be, 0 to 1, default `0.25`), all times `scale`; `turbulence` (default `0`) makes the edges wander. The courses go up `axis` (`"x"`, `"y"`, the default, or `"z"`, for a floor) and run on around the corners of a wall square to the axes. `"solid": false` lays them on the surface instead, along u and up v, for a round chimney with a `uvMap` |
| `strata` | Layered rock (3.3.0): beds of uneven thickness, about one each `scale` along `axis` (default `[0, 1, 0]`), folded by `turbulence` (default `0.6`). `mode`: `"height"` (the default: how far each bed stands out, with a crack along the joints) or `"beds"` (the same without the cracks, for a color). `edge` (default `0.12`) is how much of a bed the step to the next takes |
| `bark` | A tree's bark (3.3.0): plates about `scale` wide and `length` (default `5`) times as long along `axis` (default `[0, 1, 0]`), cracked across, with furrows `furrow` wide (default `0.35`, of a plate) between them. The first color is the bottom of a furrow, so a ramp and a displacement line up. Default `turbulence` `0.35`; default colors gray-brown |
| `faceColors` | The colors a colored model file gives its faces; `default` (default `[0.8, 0.8, 0.8]`) where a face has none or the surface isn't from such a file; `sample` (default `"face"`): `"uv"` reads a glTF model's own base color image smoothly through each face's texture coordinates (times its color factor) where the face has one, one color a face elsewhere. `map` (default `"baseColor"`; added in 2026-alpha-0.28) reads another of a glTF material's images through the same coordinates, where the face's material has one (else `default`): `"metallicRoughness"` (its plain values: green is roughness, blue metallic), `"normal"` (its plain values, a tangent-space normal map) or `"emissive"` (sRGB, as linear color). These images are decoded only for a mesh with `modelMaterials` |
| `combine` | One or more `textures` (an array of textures, any kind, combines included; one alone is just tinted by `color`) made one: `mode` `"multiply"` (the default) multiplies their colors, channel by channel, so a texture can mottle or tint another; `"add"` adds them, each times its entry in `weights` (an array with one number a texture, default all `1`), as when layering bump heights. The result is multiplied by `color` (default `[1, 1, 1]`), which can scale a texture's 0 to 1 up or down to the albedo wanted |
| `cavity` | A surface whose hollows are another color, as dried slip settles in a clay figure's grooves or grime in a statue's (2026-alpha-0.33.3): `texture` (any texture) or `surface` (a color, default `[0.8, 0.8, 0.8]`) everywhere, blending to `color` (default `[0.9, 0.88, 0.84]`) where a mesh is hollow. How hollow comes from the mesh's own shape: its curvature at each vertex, smoothed over its faces, in units where 1 is a groove whose radius is a hundredth of the model's size, so a coarse and a fine scan of one shape read alike. The blend starts at `low` (default `0.2`) and is whole at `high` (default `1`), in a smooth step, times `amount` (0 to 1, default `1`). `"mode": "facing"` finds the hollows as wear would instead: a point is worn (shows `texture` or `surface`) where its normal faces the way the mesh's broad shape does (its normals smoothed over `distance`), and keeps `color` where its normal turns more than `angle` degrees (default `20`) from that, blending over `softness` degrees (default `10`); it takes `angle` and `softness` in place of `low` and `high`. `noise` (any texture) with `jitter` (both or neither) raggeds the edge: the threshold (`low` and `high`, or `angle`) moves by `jitter` times (2v − 1), v the noise's value there, so the color fades in unevenly. `"mode": "height"` compares each point with the surface's local average (its vertices smoothed over the faces): `low` and `high` are how far below that average, in hundredths of the model's size, the blend to `color` starts and is whole, so the deepest points are `color` and a crease's floor is its deepest. `worn` (a color, multiplied in) darkens or tints the most exposed surface, as the oil of many hands darkens a handled figure: wholly where the value (bend or hollowness) is 0, fading out by `wornTo` (default the threshold's low edge); in `height` mode it darkens what stands above the average instead, wholly at `wornTo` (default `high`) above it. Both `facing` and `height` average over `distance` hundredths of the model's size (default `2`; each pass of the average spreads it about an edge, so a mesh takes as many passes as the square of that reach in edges, up to 400), and a face whose normal turns more than `corner` degrees (default `180`: none) from a vertex's own is left out of that vertex's average, so a sharp corner stops it rather than letting it go around. A mesh works these out once, before tracing, for each `distance` and `corner` its materials ask for, only when its materials use a cavity texture. Surfaces other than meshes show `texture` or `surface` alone |
| `image` | `file` (required: a PNG, a JPEG, a WebP, a PPM, P6 or P3, or a Ray raw image, relative to the scene file), `scale` (`[u, v]` repeats, default `[1, 1]`), `offset` (`[u, v]`, default `[0, 0]`), `repeat` (default `true`; `false` stretches the edge pixels), `srgb` (default `false`: a byte is the color /255, matching the default color model; `true` decodes the sRGB curve) |

`marble`, `wood`, `noise`, `layers`, `cells`, `caustics`, `bricks`, `strata` and `bark` are solid: they fill space, so an object looks carved from a block and
needs no surface coordinates. They share these fields: `colors` (a ramp of two or more colors,
evenly spaced and blended between), `scale` (default `1`: the size of the pattern in scene units),
`origin` (default `[0, 0, 0]`: where the pattern is centered), `stretch` (default `[1, 1, 1]`:
the scale along x, y and z on top of `scale`, so `[40, 1, 1]` draws features forty times longer
along x, as brushed metal has; written only when it isn't the default), `turbulence`, `octaves` (default
`6`, from 1 to 12: layers of noise, each twice as fine and half as strong), and `seed` (default
`0`: each seed is a different block, and the same seed always the same one). The noise is Perlin's
gradient noise. The pattern stays put in the scene, so moving an object moves it through the block,
except on a mesh loaded from a file, whose textures are looked up in the file's own coordinates.

Surface coordinates: on a sphere, u is longitude (once around, left to right as seen from −z) and v
latitude (0 at the bottom, 1 at the top). On the side of a cylinder or cone, u is the angle about
its axis (running as on a sphere when it stands on +y) and v goes from 0 at the base to 1 at the
top; each cap holds the unit square, as seen from outside it. Each face of a box holds the unit
square, upright as seen from outside: the sides with v up, the top seen from above with +z up and
the bottom seen from below with −z up (all before `rotation`). On a plane, u and v are distances in scene units along
two axes across it (on a floor, +x and +z; on a wall facing −z, +x and up). Triangles take `uvs`
(a `[u, v]` for each corner) and meshes `uvs` (one for each vertex); without them only solid
textures apply, unless a mesh has a `uvMap`, which works out each face's coordinates by projecting
it about an axis:

| `uvMap` field | Default | |
|---------------|---------|-|
| `type` | required | `planar` (along the axis, 0 to 1 across the bounding box), `cylindrical` (u the angle about the axis, v the height along it), `spherical` (u longitude, v latitude about the center), or `box` (each face planar along the axis it faces most) |
| `axis` | `"y"` | `"x"`, `"y"` or `"z"`. Along y, u follows x and v follows z; along z, x and y; along x, z and y. Angles run as on a sphere |
| `center` | the bounding box's center | For cylindrical and spherical maps |
| `scale` | `[1, 1]` | Repeats in u and v |

Faces across a cylindrical or spherical map's seam are unwrapped rather than smeared across the
whole texture, and a corner on the axis (a pole) takes its face's other corners' angle. An image's (0, 0) is its bottom left corner and (1, 1) its top right; pixels are
blended bilinearly. When a scene is copied to a task its images travel inside it (as base64
`pixels`), so networked engines need no files; a saved scene carries its images in its archive.

PNG images can be any kind the standard allows: grayscale, RGB, palette, grayscale with alpha or
RGBA, at 1, 2, 4, 8 or 16 bits a channel, interlaced or not. Low bit depths are scaled up to the
full range, 16-bit channels are rounded to 8 bits, and alpha is ignored (the color is used as it
is). Ray reads them with its own decoder, so nothing else is needed; a damaged file is reported
when the scene loads. `tools/make_textures.py` makes the brick images and the sky in `textures/`.

JPEG and WebP images (since 2026-alpha-0.21.1) are read the same way, by Ray's own decoders, and
told by their contents, not their names:

| Format | Read | Not read (reported, with the reason) |
|--------|------|--------------------------------------|
| JPEG | baseline and progressive Huffman coding, 8-bit samples, grayscale or color (YCbCr, or RGB when the file says so with an Adobe marker or R, G, B component ids), every chroma subsampling, restart markers, Exif orientation (the picture comes out upright) | arithmetic coding, lossless and hierarchical JPEG, 12-bit samples, four-component (CMYK and YCCK) files, a height given after the data (DNL), and a file without its end marker |
| WebP | the simple and extended (`VP8X`) containers; lossless (`VP8L`: every transform, the color cache and meta prefix codes); lossy (`VP8` key frames: segments, every intra prediction mode, the normal and simple loop filters, several token partitions) with or without an alpha (`ALPH`) chunk, raw or losslessly compressed and filtered | animated WebPs |

They are integer arithmetic throughout, so every platform and every networked engine decodes the
same pixels. A JPEG decodes as libjpeg-turbo decodes it by default (the IJG's accurate integer
inverse DCT, the "fancy" triangle upsampling for 2:1 chroma, libjpeg's fixed-point color
conversion), and a lossy WebP as libwebp does (its fancy upsampling and conversion); a lossless
WebP is exact. On the test images in `textures/formats/`, made by `tools/make_image_fixtures.py`
with Pillow and libwebp, every pixel matches. Alpha is dropped, as for PNG.

**Bump and normal maps.** An object's `bump` tilts the normal it is shaded with, so light and
highlights fall as if the surface were dented, grooved or rough, while rays still hit the smooth
shape and its outline stays smooth. It belongs to the object, so every material on it (diffuse,
specular, reflection and refraction) sees the same bumps, and a mesh's faces share the mesh's.

| `bump` field | Default | |
|--------------|---------|-|
| `texture` | required | Any texture (as for a material): what the bumps are read from |
| `mode` | `"height"` | `"height"`: the texture is a height field, each point's height the average of its red, green and blue; `"normal"`: the texture is a tangent-space normal map |
| `depth` | `0.05` | Height maps only: how high, in scene units, a texture value of 1 stands. Negative turns the bumps into dents |
| `strength` | `1` | Normal maps only, 0 to 100: how far the map's tilt is followed (0 is flat) |
| `step` | `0.001` | How far either side of a point, in scene units, the texture is looked up to find the slope (height maps) or the surface's u and v directions (normal maps) |

A height map tilts the normal down the slope of its heights. Solid textures (`marble`, `wood`,
`noise`) need no surface coordinates, so they bump any object: a little `noise` makes hammered
metal or orange peel, and an object's own wood or marble texture as its bump makes the grain
stand out. A normal map's red, green and blue, each 0 to 1, are the normal's parts (2c − 1) along
the surface's u direction, its v direction and straight out: the common OpenGL convention, flat at
(0.5, 0.5, 1), with green toward increasing v (up the image). The u and v directions come from the
object's surface coordinates (above), so it needs them. A tilted normal that would face away from
the ray, as at the rim of a sphere, is passed over for the smooth one, so a surface is never lit
from behind.

**Presets: a library of natural materials.** Instead of building a stone or a wood from a ramp of
colors and the right noise, a scene can name one from Ray's library and change what it likes.
The library is part of Ray, so a scene that names a preset needs no other file and networked
engines have it too. A preset can be named in two places:

- **As a texture**, anywhere a texture goes (a material's, a bump map's, a light's `filter`):
  `{ "preset": "carrara-marble" }` is the preset's texture, and any other field beside it
  replaces the preset's own: `{ "preset": "oak", "scale": 0.03, "axis": [1, 0, 0] }` is oak with
  finer rings, its grain along x.
- **As a whole finish**, as an entry of an object's `materials`: `{ "preset": "carrara-marble" }`
  stands for the preset's materials, its texture with a finish that suits it (polished stones and
  gems: ambient, diffuse, a sharp highlight and a hint of blurred reflection; honed stone a broad
  sheen; rough stone, sand, clay and rust matte; woods a soft highlight; metals a blurred
  reflection tinted by the texture). Beside `"preset"`, `"texture"` is laid over the texture of
  every material that has one, and a material type (`"ambient"`, `"diffuse"`, `"specular"`,
  `"reflective"`, `"transparent"`) is laid over the preset's material of that type, added if it has
  none, or taken out if it is `null`:
  `{ "preset": "black-marquina", "texture": { "seed": 5 }, "specular": { "power": 0.3 }, "reflective": null }`.
  A preset entry can sit among other materials.

Laying over merges objects field by field and replaces anything else. A scene saved again keeps
the preset's name and only the fields given beside it, as long as they still give exactly the
texture or materials they gave when the scene was read; changed some other way since (in an
editor), the full texture or materials are saved instead, so nothing is lost.

| Group | Presets |
|-------|---------|
| Stone | `carrara-marble` (white, soft gray veins), `black-marquina` (black, sharp white veins), `verde-marble` (dark green serpentine), `rosso-marble` (red, cream veins), `travertine` (beige bands), `granite` (gray and pink flecks), `black-granite`, `slate` (blue-gray, in fine layers), `sandstone` (wavy red-gold strata), `basalt`, `sand`, `concrete`, `terrazzo` (cream with colored chips) |
| Wood (rings about +y; give `axis` to turn the grain) | `oak`, `pine`, `walnut`, `cherry`, `mahogany`, `ebony`, `birch` |
| Gem | `jade`, `amber`, `obsidian`, `malachite` (concentric green bands), `lapis-lazuli` (deep blue, gold flecks) |
| Metal (grain along x) | `brushed-steel`, `brushed-gold`, `brushed-copper`, `rust` |
| Relief (with a `displacement` too, below) | `red-brick`, `old-brick` (worn and sooty), `cobblestone`, `fieldstone` (a wall of rough stones), `oak-bark`, `pine-bark`, `layered-rock` (sandstone in beds), `rough-rock`, `cracked-earth` |
| Other | `terracotta`; `caustics` (a texture only, for a light's `filter`) |

**Presets with a relief** (3.3.0). The brick, bark and rock presets give a mesh its heights as well as its
materials. Name the same one in both places, on a mesh cut finely enough to show it:

```json
{ "type": "mesh", "vertices": [[-1,0,0],[1,0,0],[1,2,0],[-1,2,0]], "faces": [[0,3,2,1]],
  "subdivision": { "size": 2, "scheme": "linear" },
  "displacement": { "preset": "old-brick" }, "materials": [ { "preset": "old-brick" } ] }
```

They are in meters. `"size": 2` beside any preset makes all its patterns twice as large, and a displacement twice as
deep. Beside these, `seed`, `origin`, `axis` (of bricks, beds and bark) and `solid` (of bricks) apply to every pattern of the
preset at once, so give the same ones in both places and they still line up. A displacement's `depth` and
`middle` can be given too. Their materials are one `pbr`, which `"pbr": { ... }` is laid over.

The textures follow the classic procedural recipes: marble as bands bent by turbulence and wood as
rings wobbled by noise (Perlin, "An Image Synthesizer", SIGGRAPH 1985; "Improving Noise", 2002),
stones and gems as noise or turbulence through a ramp of colors, and granite and terrazzo as
cellular flecks (Worley, "A Cellular Texture Basis Function", SIGGRAPH 1996), as gathered in
Ebert, Musgrave, Peachey, Perlin and Worley, *Texturing and Modeling: A Procedural Approach*.
The colors are Ray's own, matched by eye. Presets are kept in `core/src/Presets.cpp`.

**Lights.**

| `type` | Fields |
|--------|--------|
| `point` | `position` (required), `color` (required). A point: sharp shadows |
| `sphereLight` | `position` (required): its center; `color` (required); `radius` (default `1`); `samples` (default `1`, up to 256). A glowing ball: soft shadows |
| `rectangleLight` | `position` (required): its center; `color` (required); `edge1` and `edge2` (required): its sides, as vectors; `samples` (default `1`, up to 256); `angle` (default `0`: no limit) and `falloff` (default `0`): with an angle, it shines in a beam that many degrees from its facing, its edge fading over the last `falloff` degrees, like a softbox with a grid, and takes a `profile` (below). A glowing panel, shining only to the side `edge1` × `edge2` points to: soft shadows |
| `spot` | `position` (required); `direction` (required): which way it points; `color` (required); `angle` (default `30`): degrees from its axis to the edge of its cone, more than 0 and less than 90; `falloff` (default `5`): degrees inside the edge over which it fades (a smoothstep, or as its `profile` says), from 0 (a hard edge) to the angle; `radius` (default `0`) and `samples` (default `1`, up to 256). A light in a cone; with a radius it is a disc (seen from each point as a sphere light is), with soft shadows |
| `directional` | `direction` (required): the way the light travels; `color` (required); `angle` (default `0`): its angular diameter in degrees, less than 90 (the sun is about 0.53); `samples` (default `1`, up to 256). Sunlight: the same light from the same direction everywhere, its shadows the size of what casts them; with an angle, soft shadows that blur the farther they fall. It has no position |

An area light (`sphereLight`, `rectangleLight`, and a `spot` with a radius or a `directional` with
an angle) shades each point from `samples` of its points, each with its own shadow ray and an even
share of its `color`; a sphere light's and a spot's points are on the disc it shows the point, and
a sun's on its disc in the sky. Like a point light, every light gives the same light at every
distance (unless it has an `attenuation`) and the camera doesn't see it. A shadow ray toward the
sun (or the sky) goes 10⁶ scene units. Glass casts shadows as if it were opaque, as before.

Every light can also take these, all off unless given, so a light without them shines exactly as
before:

| Field | Default | Meaning |
|-------|---------|---------|
| `attenuation` | `"none"` | How the light weakens with distance `d`: `"none"` (the same everywhere), `"inverse"` (by `distance` / d) or `"inverseSquare"` (by (`distance` / d)², as real light does). Not for `directional` |
| `distance` | `1` | Where an attenuated light is its full `color` |
| `tint` | `[1, 1, 1]` | A color the light is multiplied by at the point it lights: a color, or a texture map (see **Texture maps**) read at that point in the scene, so what light arrives depends on where it lands. Use a solid texture (`marble`, `noise`, `cells`, `caustics`): the lit point has no surface coordinates here |
| `intensity` | `1` | A number the light is multiplied by there (0 or more), or a texture map read the same way: a `noise` intensity on sunlight gives drifting cloud shadows |
| `spectrum` | none | The light's spectrum (2026-alpha-0.29.5; see **Light spectra**): its color, white-balanced to D65 daylight and scaled to the same luminance, multiplies the light's own `color`, so a white `"tungsten"` lamp shines warm and a `"sodium-low"` one orange-yellow. `kelvin` gives a `"blackbody"`'s temperature (500 to 40000) |
| `filter` | none | An image or pattern the light shines through, like a slide in a projector or a gobo in a stage light: `{ "texture": ..., "size": 1 }`, any texture or texture preset, which colors the light it sends each way. A `spot` projects it across its cone: an image's (u, v) run from 0 to 1 over the square around the cone, and a solid texture reads the same place with the cone's edge `size` from its middle. A `directional` light projects it straight along its direction: a point is moved onto the plane across the light, an image spans `size` scene units, and a solid texture reads the point in units of `size`, so the pattern is the same all along the light. A `rectangleLight` projects it along its facing, the image over the rectangle. A `point` or `sphereLight` wraps it all around: an image by longitude and latitude, a solid texture on a sphere of radius `size`. With the `caustics` preset under haze, sunlight gives the rippling light seen under water (`underwater_test.ray`) |

**Light spectra** (a light's, a `glow`'s or a `neon`'s `spectrum`, and the camera's
`whiteBalance`): `"d65"` (average daylight, the white point), `"e"` (equal energy), `"a"` (CIE
illuminant A, a household lamp, 2856 K), `"blackbody"` (with `kelvin`), `"candle"` (1850 K),
`"tungsten"` (a studio lamp, 3200 K), `"photoflood"` (3400 K), `"flash"` (5600 K),
`"sodium-low"` (the D lines at 589 nm), `"sodium-high"` (a broad, self-reversed band round
590 nm), `"mercury"` (lines at 405, 436, 546 and 577-579 nm), `"fluorescent"` (a cool-white
halophosphate tube with mercury's lines), `"led"` (a blue die under a yellow phosphor), `"neon"`
(neon's red-orange lines) and `"argon-mercury"` (a "blue neon" tube). The line and phosphor
spectra are modeled (the lines from NIST, with rough strengths), not measured. A spectrum gives a
light its color (each of red, green and blue as the spectrum's share over D65's, so purer than
sRGB shows comes out as the nearest it can), and the camera sees that color; a light's spectrum
itself is not traced, so a filter acts on the color a lamp gives, not on its lines.

A `spot`, and a `rectangleLight` with an `angle`, shape their beam with a `profile`. Each is the
fading edge (over the last `falloff` degrees) times a shape across the cone, by the angle θ from
the axis:

| `profile` | Shape |
|-----------|-------|
| `"smoothstep"` | The default: even all across, the edge fading along a smoothstep (as before) |
| `"linear"` | Even all across, the edge fading in a straight line |
| `"cosine"` | cos^`exponent`(θ) (`exponent` default `8`): a soft hot center, like a bare bulb in a reflector |
| `"gaussian"` | exp(−½ (θ / `spread`)²) (`spread` default a third of the angle): a smooth beam with no visible edge |
| `"fresnel"` | Full out to `hotspot` degrees (default a third of the angle), falling smoothly over as wide again to `rim` (default `0.35`), which holds out to the edge: the bright center and wide, even spill of a stage Fresnel |
| `"table"` | `table`: brightnesses at even steps from the axis (first) to the edge (last), blended between, like a photometric (IES) table: a real fixture's measured beam |

**`environment`.** What a ray that leaves the scene sees, instead of the flat `background`: camera
rays that miss everything, and reflected and refracted rays that escape, so it shows behind the
scene, in mirrors and through glass. Up is +y.

| Field | Default | |
|-------|---------|-|
| `type` | required | `"sky"` or `"image"` |
| `zenith`, `horizon`, `ground` | `[0.25, 0.45, 0.85]`, `[0.85, 0.9, 1]`, `[0.3, 0.28, 0.25]` | Sky only: the colors overhead, at the horizon and below it |
| `exponent` | `0.5` | Sky only: the colors blend by the height of the direction (its y, from −1 to 1) to this power; smaller keeps the horizon's color in a thinner band |
| `file` | required | Image only: an equirectangular (latitude-longitude) picture of the whole surroundings, twice as wide as it is tall: a Radiance HDR (`.hdr`, RGBE, flat or run-length encoded, stored `-Y height +X width`), PNG, JPEG, WebP, PPM or Ray raw image. Its top row is straight up, its bottom straight down, its middle lies along +z, and +x is a quarter of the way to its right |
| `rotation` | `0` | Image only: degrees to turn it about +y (toward +x) |
| `srgb` | `false` | Image only: decode an 8-bit image's bytes from the sRGB curve (HDR colors are always linear, and may be brighter than 1) |
| `intensity` | `1` | Scales its colors |
| `samples` | `0` | How many shadow rays a point sends toward the sky; 0 (the default): the environment is only seen, and lights nothing (but `hair`, whose own rays always find it) |
| `sun` | none | For a camera's `polarizer` (2026-alpha-0.29.7): the direction toward the sun, from which the sky's light is polarized. Without it, the direction the scene's first `directional` light comes from; with neither, the sky isn't polarized |
| `polarization` | `0.75` | For a camera's `polarizer`: the most the sky's light is polarized, 90° from the sun (0 to 1; 0.75 is a clear sky, less for haze) |

With `samples`, the environment also lights diffuse surfaces (image-based lighting). The light a
surface would get from the whole sky in front of it, for every way it could face, is worked out
once when the scene loads (into a 32 × 16 map), so it is smooth, without grain, even from a sky
whose sun is far brighter than white. Then each point a ray hits sends `samples` shadow rays toward
the sky, spread by the cosine, and the share that get out scales that light, so corners, crevices
and the ground under things are darker. Shiny materials (specular, reflective, transparent) see the
sky in their reflections instead. It costs `samples` shadow rays at every point a ray hits, and like
area lights it needs many rays a pixel (a stratified sampler) to come out smooth. A sun in the image
is light too, but a small one adds little: give the scene a `directional` light along it for its
sunlight and sharp shadows (the sun in `textures/sky.hdr`, made by `tools/make_textures.py`, is 38°
up, turned 50° from +z toward −x, before any rotation). The image travels inside a scene copy sent to a task
(as base64 `data`, the file's bytes), so networked engines need no files; a saved scene carries it
in its archive.

**Rough surfaces, area lights and the sky's light need many rays a pixel.** Each ray picks one
direction through a rough surface, and one point on each area light (or `samples` points), from where it falls in its
pixel, so a sampler that spreads many rays evenly over each pixel (`"stratified"` or `"adaptive"`)
spreads them evenly over the blur and the light too; with one ray a pixel they come out grainy. A
ray made at a rough surface picks again from a point hashed from its parent's, so the bounces
after the first are independent of it. None of this is random: the same scene always gives the
same image, and networked engines give exactly the same as threads.

## Format history

- **Version 1** (before April 1997) was binary. It stored every floating-point value as two 4-byte
  integers, a whole part and a fraction of 2³¹, and read objects until the end of the file.
- **Version 2** (1997–1999) was binary too, but stored floating-point values as `%.18e` text and
  wrote an object count. For a few weeks files had the version-2 header but still used the old
  numbers; `CScene::Load` tries both.
- **Version 3** (2026) is JSON, with the same file extension. It adds the background color, the
  camera's sampler and color model, triangle sidedness and smoothing, meshes, and cylinders, cones
  and boxes; triangles no
  longer store normals. The binary versions are no longer read. Later additions are optional
  fields that older readers would refuse but that change nothing when left out, such as an
  object's `bump` (2026-alpha-0.8), and the `environment` and the `spot` and `directional` lights
  (2026-alpha-0.9), and `csg` objects, a transparent material's `abbe` and the camera's `clamp`
  (2026-alpha-0.10), and the camera's `dispersion` (2026-alpha-0.11.1), and the settings' `indirect` and the scene's `haze` (2026-alpha-0.13), and presets
  (`"preset"` in a texture or a materials entry), the `cells` and `caustics` textures, a solid
  texture's `stretch`, and lights' `attenuation`, `filter` and beam `profile` (2026-alpha-0.14),
  and texture maps for material, bump and light settings, and a transparent material's
  `attenuationStep` (2026-alpha-0.15), and the `torus`, `disc`, `annulus`, `paraboloid`, `hyperboloid`,
  `superquadric`, `roundedBox` and `text` objects (2026-alpha-0.16), and the `bezier` and `bspline`
  objects (2026-alpha-0.17), and glTF model files with a mesh's `node`, `gltfMaterial` and `files`,
  the `metal` material, and the adaptive sampler's `confidence` and `channels` (2026-alpha-0.20.1),
  and an object's `name`, the `include` object, a model mesh's `creaseAngle`, `nodeFrame` and
  `materialMap`, the `faceColors` texture's `sample` and `lensElements`' `fanOpacity`
  (2026-alpha-0.21.3), and the `glow` material, the `neon` object, the haze's `scatter`,
  `anisotropy`, `steps` and `depth` and the camera's `bloom` (2026-alpha-0.22), and the settings'
  `lightSampling` (2026-alpha-0.23), and the settings' `textureFiltering` (2026-alpha-0.25), and
  the `moving` object, the camera's `move` and the settings' `passes` (2026-alpha-0.26), and the
  camera's `denoise` (2026-alpha-0.27), and the `layered` and `pbr` materials, a model mesh's
  `modelMaterials` and the `faceColors` texture's `map` (2026-alpha-0.28), and the scene's
  `prototypes` and the `instance` object (2026-alpha-0.29), and a lens's `blades`, `bladeRounding`
  and `bladeRotation`, the Schott `glass` names and `lensElements`' iris and `film`
  (2026-alpha-0.29.1), and a surface's `conic` and `aspheric` and a lens's `coating` and `ghosts`
  (2026-alpha-0.29.2), and a surface's `cylinder`, a lens's `attachment` and `attachmentGap`, and
  `lensElements`' `attachment`, `attachmentGap` and `section` (2026-alpha-0.29.3), and the `cloth`
  object (2026-alpha-0.29.8), and the settings' `animation`, the camera's `keys` and `interpolation` and the
  `animated` object (2026-alpha-0.30), and the scene's `volumes` and the haze's textured `density`,
  `boundsMin`, `boundsMax`, `shape`, `fade` and `step` (2026-alpha-0.32), and the settings'
  `caustics` and the `subsurface` material (2026-alpha-0.33), and the settings' `noiseFrame` and
  `noiseSample` (2026-alpha-0.36.1), and the camera's `denoise` `method` (2026-alpha-0.36.5),
  and a model mesh's `pose` (2.0.0; its `morphs`, 2.0.1).

`renders/` holds output files from 1997. `scan_test.raw` there is a partial trace from that time
(a few scan lines over black), not a reference image.
