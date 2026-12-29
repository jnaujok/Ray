# Ray release gallery

Every release, rendered: what each one changed in the pictures Ray makes, from the 1997
code to today. This page and the version pages are written by `tools/make_gallery_md.py`
from [`index.html`](index.html) and `versions/`, the same gallery as an interactive page with
a slider that compares any two versions of the torture test and a menu of versions (open it
in a browser, or through GitHub Pages).

## The torture test, version by version

| Version | Image | What changed |
|---|---|---|
| alpha 0.4 | <img src="images/a0.4-torture.jpg" width="320" alt="Torture test at 0.4"> | First torture test: every shape, mirrors, glass and textures through a real lens. |
| alpha 0.4.1 | <img src="images/a0.4.1-torture.jpg" width="320" alt="Torture test at 0.4.1"> | Blocked lens rays are cast again: the lens grain is gone. (0.5 renders it byte for byte the same, only faster.) |
| alpha 0.6 | <img src="images/a0.6-torture.jpg" width="320" alt="Torture test at 0.6"> | A marble teapot, a wooden mirror frame, and a glass cube that absorbs by thickness. |
| alpha 0.7 | <img src="images/a0.7-torture.jpg" width="320" alt="Torture test at 0.7"> | Frosted glass ball, brushed gold tube, and soft shadows from sphere and rectangle lights. |
| alpha 0.8 | <img src="images/a0.8-torture.jpg" width="320" alt="Torture test at 0.8"> | Bricks from a PNG texture and normal map, a hammered gold tube and cone, and a frame bumped by its own grain. |
| alpha 0.9 | <img src="images/a0.9-torture.jpg" width="320" alt="Torture test at 0.9"> | Under an HDR sky: clouds in the mirror ball, sky light on the floor, a soft spot on the teapot and a low sun. |
| alpha 0.10 | <img src="images/a0.10-torture.jpg" width="320" alt="Torture test at 0.10"> | A flint glass prism splitting colors, a die drilled with CSG, and the sample clamp clearing the frosted ball's specks. |
| alpha 0.11 | <img src="images/a0.11-torture.jpg" width="320" alt="Torture test at 0.11"> | A layer-lined orange 3DBenchy from STL, a colored-STL puzzle cube and an OBJ ring on the floor. |
| alpha 0.11.1 | <img src="images/a0.11.1-torture.jpg" width="320" alt="Torture test at 0.11.1"> | Spectral dispersion: the prism and the lens split light wavelength by wavelength. Same picture otherwise, at a fifth of the memory. |
| alpha 0.12.1 | <img src="images/a0.12.1-torture.jpg" width="320" alt="Torture test at 0.12.1"> | Stratified wavelengths: the prism's rainbow is smoother, with less grain for the same rays. |
| alpha 0.13 | <img src="images/a0.13-torture.jpg" width="320" alt="Torture test at 0.13"> | Light bounced between nearby objects, and a low haze that fades the horizon band. |
| alpha 0.14 | <img src="images/a0.14-torture.jpg" width="320" alt="Torture test at 0.14"> | A walnut frame and a malachite cone from the material library, and dappled caustic light from the teapot's spot. |
| alpha 0.15 | <img src="images/a0.15-torture.jpg" width="320" alt="Torture test at 0.15"> | A mirror frosted in patches by a cells map, marble swirls inside the glass cube, and cloud shadows from a noise-driven sun. |
| alpha 0.16 | <img src="images/a0.16-torture.jpg" width="320" alt="Torture test at 0.16"> | A gold torus and beveled Lato “RAY” letters, and the first full-size render with the adaptive sampler (25 to 256 rays a pixel). |
| alpha 0.17 | <img src="images/a0.17-torture.jpg" width="320" alt="Torture test at 0.17"> | The teapot is now Martin Newell's 32 Bézier patches, traced exactly, with the same marble, spot and caustics. |
| alpha 0.18 | <img src="images/a0.18-torture.jpg" width="320" alt="Torture test at 0.18"> | A glass goblet and a black queen turned on the lathe, a tapered twisted star, and a steel spring swept along a path. |
| alpha 0.19 | <img src="images/a0.19-torture.jpg" width="320" alt="Torture test at 0.19"> | A glossy purple cluster of four metaballs behind the mirror sphere. |
| alpha 0.20 | <img src="images/a0.20-torture.jpg" width="320" alt="Torture test at 0.20"> | A dark lump of lunar regolith at the front right. |
| alpha 0.20.1 | <img src="images/a0.20.1-torture.jpg" width="320" alt="Torture test at 0.20.1"> | Stopped down to f/8 and refocused, so everything from the front row to the mirror is sharp; a true gold torus from the new metal material; rendered with the tuned adaptive sampler at under a third of the cost. |
| alpha 0.21 | <img src="images/a0.21-torture.jpg" width="320" alt="Torture test at 0.21"> | Smoother bounce light in shadow, from four times the rays where a point sits inside an object's bounds; frames finish 30% sooner on 16 threads. |
| alpha 0.21.6 | <img src="images/a0.21.6-torture.jpg" width="320" alt="Torture test at 0.21.6"> | The lump of regolith at the front right is mottled by a combine of two noise layers, studded with pebbles and rough (Oren-Nayar). |
| alpha 0.22 | <img src="images/a0.22-torture.jpg" width="320" alt="Torture test at 0.22"> | A cyan neon wave over the mirror frame and a glowing lantern on the checker column light the scene; the haze catches the lights as faint halos, and the brightest highlights bloom. |
| alpha 0.22.1 | <img src="images/a0.22.1-torture.jpg" width="320" alt="Torture test at 0.22.1"> | No halos: the haze no longer scatters light. The mirror frame is pale pine, washed by the brighter neon wave, whose core now stays cyan. |
| alpha 0.23 | <img src="images/a0.23-torture.jpg" width="320" alt="Torture test at 0.23"> | The same picture at half the cost: no shadow rays at lights that can't add anything, and two of the seven lights picked at each point by how much each adds. |
| alpha 0.24 | <img src="images/a0.24-torture.jpg" width="320" alt="Torture test at 0.24"> | The same picture again for less: bounce light sizes up the mirror wall by its box, not the sphere round it, and the lathes' hits are found sooner. |
| alpha 0.25 | <img src="images/a0.25-torture.jpg" width="320" alt="Torture test at 0.25"> | Filtered textures: the checkered floor fades evenly into the distance instead of breaking into speckle, for a little less CPU than 0.24. |
| alpha 0.26 | <img src="images/a0.26-torture.jpg" width="320" alt="Torture test at 0.26"> | Motion blur: a red-and-white ball rolls in front of the gold torus while the shutter is open, streaking as it turns. The render also wrote an OpenEXR file with albedo, normal and depth layers. |
| alpha 0.27 | <img src="images/a0.27-torture.jpg" width="320" alt="Torture test at 0.27"> | Denoised at half strength: the speckle in the haze over the mirror wall and on the glossy surfaces is smoothed, while edges, letters and checks stay sharp. The same rays as 0.26. |
| alpha 0.28 | <img src="images/a0.28-torture.jpg" width="320" alt="Torture test at 0.28"> | Layered materials: the UV-grid ball under a clear coat, a velvet roll with a sheen, a soap bubble left of the teapot, and seven glTF spheres in their own materials on the mirror frame. |
| alpha 0.29 | <img src="images/a0.29-torture.jpg" width="320" alt="Torture test at 0.29"> | Instancing: three small rings at the front left, silver, rainbow and copper, all copies of one ring mesh sharing its faces. |
| alpha 0.30 | <img src="images/a0.30-torture.jpg" width="320" alt="Torture test at 0.30"> | Animation: the scene shows frame 12 of 24 with a half-frame shutter, and the soap bubble behind the mirror sphere, an animated object, rises and turns while it is open, smeared into a faint streak. |
| alpha 0.32 | <img src="images/a0.32-torture.jpg" width="320" alt="Torture test at 0.32"> | Smoke rises from the glowing lantern on the checkered column: a volume of turbulent noise in an ellipsoid with soft edges, thinning as it climbs, lit orange by the lantern. |
| alpha 0.33 | <img src="images/a0.33-torture.jpg" width="320" alt="Torture test at 0.33"> | The purple metaballs turn translucent (the subsurface material: light spreads under their surface), and a million photons carry caustics from the mirrors, metals and glass onto the floor and the teapot. |
| alpha 0.33.1 | <img src="images/a0.33.1-torture.jpg" width="320" alt="Torture test at 0.33.1"> | Spot the cow stands on the green glass cube, read from her PLY file in her own texture. |
| alpha 0.33.3 | <img src="images/a0.33.3-torture.jpg" width="320" alt="Torture test at 0.33.3"> | A faint dust settles in Spot's creases: a cavity texture, worked out from her mesh's own curvature. |
| alpha 0.33.4 | <img src="images/a0.33.4-torture.jpg" width="320" alt="Torture test at 0.33.4"> | The double Gauss is single-coated, and its lights' flare, traced through its glass, veils the picture faintly purple. |
| alpha 0.34.1 | <img src="images/a0.34.1-torture.jpg" width="320" alt="Torture test at 0.34.1"> | A blue-checked napkin hangs across the bumpy yellow tube at the front left, worked out as cloth by the new XPBD solver. |
| alpha 0.37.0 | <img src="images/a0.37.0-torture.jpg" width="320" alt="Torture test at 0.37.0"> | The orange Benchy by the mirror wears the new printed material: 0.2 mm layers of plastic, their rounded beads catching the light. |
| alpha 0.39.5 | <img src="images/a0.39.5-torture.jpg" width="320" alt="Torture test at 0.39.5"> | The first torture test rendered on the GPU with Ray's own integrator: the laptop RTX 3050 in 32 minutes, matching the CPU's image at 56.6 dB. |
| 1.8.6 | <img src="images/a1.8.6-torture.jpg" width="320" alt="Torture test at 1.8.6"> | Mosswick, a small furry monster, sits on the mirror frame: a painted groom, wind and both hair models. |
| 1.8.7 | <img src="images/a1.8.7-torture.jpg" width="320" alt="Torture test at 1.8.7"> | The furry monster rendered on the GPU: hair and fur on the laptop RTX 3050, matching the CPU's image at 53.0 dB. |
| after 1.8.7 | <img src="images/a1.8.7-glass-box-torture.jpg" width="320" alt="Torture test at after 1.8.7"> | The green glass box under Spot sits 0.01 above the floor, not exactly on it, so the pale patches in its glass are gone. On the CPU. |
| 2.0.1 | <img src="images/a2.0.1-torture.jpg" width="320" alt="Torture test at 2.0.1"> | Two characters: a wooden figure waving from the mirror's frame, and a puppet's head, part way through talking, on the floor at the right. |
| 2.1.2 | <img src="images/a2.1.2-torture.jpg" width="320" alt="Torture test at 2.1.2"> | The waving figure on the mirror's frame is on its way: carried along and turning, blending from its walk to its wave, and blurred by the open shutter. |
| 2.2.0 | <img src="images/a2.2.0-torture.jpg" width="320" alt="Torture test at 2.2.0"> | The waving figure on the mirror's frame has a head of ginger hair: fur that goes with a moving skin and swings, blurred with it. |
| 3.3.1 | <img src="images/a3.3.1-torture.jpg" width="320" alt="Torture test at 3.3.1"> | The surfaces of 3.x: a pillar of real brick with a smooth copper knob, an oak stump with bark under a mop of hair that a ball has swung into, and a boulder of layered rock. |

## Releases, version by version

| Version | Releases | Dates |
|---|---:|---|
| [3.3](versions/3.3.md) | 2 | 2026-12-29 |
| [3.2](versions/3.2.md) | 1 | 2026-12-29 |
| [3.1](versions/3.1.md) | 1 | 2026-12-29 |
| [3.0](versions/3.0.md) | 1 | 2026-12-29 |
| [2.3](versions/2.3.md) | 2 | 2026-12-28 to 2026-12-29 |
| [2.2](versions/2.2.md) | 1 | 2026-12-28 |
| [2.1](versions/2.1.md) | 3 | 2026-12-27 |
| [2.0](versions/2.0.md) | 2 | 2026-12-27 |
| [1.8](versions/1.8.md) | 8 | 2026-12-25 to 2026-12-27 |
| [1.7](versions/1.7.md) | 3 | 2026-12-24 |
| [1.6](versions/1.6.md) | 3 | 2026-12-24 |
| [1.5](versions/1.5.md) | 3 | 2026-12-23 |
| [1.3](versions/1.3.md) | 1 | 2026-12-23 |
| [1.2](versions/1.2.md) | 1 | 2026-12-23 |
| [1.1](versions/1.1.md) | 16 | 2026-12-22 to 2026-12-23 |
| [1.0](versions/1.0.md) | 5 | 2026-12-20 to 2026-12-22 |
| [alpha 0.39](versions/0.39.md) | 5 | 2026-12-19 to 2026-12-20 |
| [alpha 0.38](versions/0.38.md) | 36 | 2026-12-15 to 2026-12-19 |
| [alpha 0.37](versions/0.37.md) | 4 | 2026-12-14 |
| [alpha 0.36](versions/0.36.md) | 6 | 2026-12-14 |
| [alpha 0.35](versions/0.35.md) | 4 | 2026-12-13 to 2026-12-14 |
| [alpha 0.34](versions/0.34.md) | 3 | 2026-12-12 to 2026-12-14 |
| [alpha 0.33](versions/0.33.md) | 8 | 2026-12-11 to 2026-12-13 |
| [alpha 0.32](versions/0.32.md) | 1 | 2026-12-11 |
| [alpha 0.31](versions/0.31.md) | 1 | 2026-12-11 |
| [alpha 0.30](versions/0.30.md) | 1 | 2026-12-10 |
| [alpha 0.29](versions/0.29.md) | 17 | 2026-12-06 to 2026-12-10 |
| [alpha 0.28](versions/0.28.md) | 2 | 2026-12-06 |
| [alpha 0.27](versions/0.27.md) | 2 | 2026-12-06 |
| [alpha 0.26](versions/0.26.md) | 1 | 2026-12-05 |
| [alpha 0.25](versions/0.25.md) | 1 | 2026-12-02 |
| [alpha 0.24](versions/0.24.md) | 1 | 2026-12-01 |
| [alpha 0.23](versions/0.23.md) | 1 | 2026-12-01 |
| [alpha 0.22](versions/0.22.md) | 2 | 2026-11-30 |
| [alpha 0.21](versions/0.21.md) | 9 | 2026-11-21 to 2026-11-22 |
| [alpha 0.20](versions/0.20.md) | 3 | 2026-11-21 |
| [alpha 0.19](versions/0.19.md) | 1 | 2026-11-21 |
| [alpha 0.18](versions/0.18.md) | 1 | 2026-11-21 |
| [alpha 0.17](versions/0.17.md) | 1 | 2026-11-21 |
| [alpha 0.16](versions/0.16.md) | 1 | 2026-11-21 |
| [alpha 0.15](versions/0.15.md) | 1 | 2026-11-21 |
| [alpha 0.14](versions/0.14.md) | 2 | 2026-11-20 |
| [alpha 0.13](versions/0.13.md) | 1 | 2026-11-20 |
| [alpha 0.12](versions/0.12.md) | 2 | 2026-11-20 |
| [alpha 0.11](versions/0.11.md) | 2 | 2026-11-20 |
| [alpha 0.10](versions/0.10.md) | 1 | 2026-11-20 |
| [alpha 0.9](versions/0.9.md) | 1 | 2026-11-20 |
| [alpha 0.8](versions/0.8.md) | 1 | 2026-11-20 |
| [alpha 0.7](versions/0.7.md) | 1 | 2026-11-20 |
| [alpha 0.6](versions/0.6.md) | 1 | 2026-11-20 |
| [alpha 0.5](versions/0.5.md) | 1 | 2026-11-20 |
| [alpha 0.4](versions/0.4.md) | 2 | 2026-11-19 to 2026-11-20 |
| [alpha 0.3](versions/0.3.md) | 1 | 2026-11-19 |
| [alpha 0.2](versions/0.2.md) | 1 | 2026-11-19 |

## Coming releases

| Version | Plan | State |
|---|---|---|
| 3.4 and 3.5 | Snow that lies and falls: sparkle, drifts, snow on things, footprints, flakes and a winter sky | Planned |
| 4.x | Oceans and moving water: waves, foam, wakes and spray | Planned |
| 5.x | Explosions, flame and fluid flow: fire that lights the scene, smoke, blasts and pouring liquids | Planned |
| 5.5 | Snow that flies: kicked-up powder and spindrift, and Mosswick walking through deep snow | Planned |
