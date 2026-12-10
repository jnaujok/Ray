# Ray release gallery

Every release, rendered: what each one changed in the pictures Ray makes, from the 1997
code to today. This page is written by `tools/make_gallery_md.py` from
[`index.html`](index.html), the same gallery as an interactive page with a slider that
compares any two versions of the torture test (open it in a browser, or through GitHub
Pages).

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

## Releases, newest first

### alpha 0.29.12 (2026-12-10)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.12) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.12/CHANGELOG.md)

A parallel scene build. Reading a big scene ran on one thread while every other core waited. Now its meshes are read and built at once, a big mesh's tree is built a subtree to a core, raythrower's threads get their shared copy straight from the scene rather than through its JSON text, and IASLib writes numbers and codes SJSON faster. The Maroon Bells reaches its first pixel in 22.8 seconds with threads, from 45.1, and in 55.6 with one engine, from 80.6. Images are byte for byte what they were.

<img src="../images/engine/scene_build.png" width="720" alt="Half the time to load">

**Half the time to load.** Seconds before the first pixel of the Maroon Bells on pico-dev. The two terrain meshes, once read one after the other, are now read side by side, and the threads' copy no longer goes through some hundreds of megabytes of JSON text.

### alpha 0.29.11.2 (2026-12-09)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.11.2) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.11.2/CHANGELOG.md)

The ray's hit records in a pooled linked stack. 0.29.11.1's fixed table of 8 records cost about 540 bytes on every ray, though most rays carry none; now a ray holds one pointer to the top of a singly linked stack (NULL for most rays), each record a block of the thread's own fixed-size heap, taken and given back inline with no lock. A winning part's records are relinked onto the ray, not copied. A ray drops from about 790 bytes to 208. Images are byte for byte what they were.

<img src="../images/engine/hit_list.png" width="720" alt="A head pointer and a block heap">

**A head pointer and a block heap.** The ray keeps only a pointer to its newest record, and each record points at the one before. Every record is a block of this thread's CMemoryFixedHeap: taking one off the free list or putting it back is a few instructions, and handing a part's records to the ray relinks them.

### alpha 0.29.11.1 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.11.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.11.1/CHANGELOG.md)

What an object found kept on the ray itself. Between hitting and shading, objects remembered what they hit (a mesh's face, a csg's part and whether it is turned inside out, a moving object's copy, a Bezier patch's u and v) once for each thread; now each ray carries a small table of hit records, written only when an object finds a nearer hit, so the nearest hit's records are always the newest. Nothing a ray does writes to the scene. Images are byte for byte what they were.

<img src="../images/engine/hit_records.png" width="720" alt="The hit records on a ray">

**The hit records on a ray.** A ray meets face 214 of a mesh inside a csg inside a moving object. The mesh records its face, the csg the part it crossed, then the moving object the copy it hit; shading reads each record back from the ray.

### alpha 0.29.11 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.11) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.11/CHANGELOG.md)

A multithreaded rayengine, and one copy of the scene for every task. An engine now traces on a thread for each CPU, its threads asking for tiles over its one connection and all tracing one copy of the scene, so one engine a machine uses every core even for a scene of gigabytes; raythrower's own threads share their scene the same way. Tracing runs at a lowered priority (nice 10 by default), so the machine's other work comes first. Images are byte for byte what they were. No torture render: the Maroon Bells, rendered by two machines at once, and what the shared scene saves.

<img src="../images/maroon/maroon_bells.jpg" width="720" alt="Two machines, one picture">

**Two machines, one picture.** The full 1800 x 1200 Maroon Bells traced by a 32-thread engine on Eratosthenes and a 16-thread engine on pico-dev together: 361 seconds of tracing, 739 million rays. The JPEG is bit for bit the one 0.29.9.1 made with threads on one machine.

<img src="../images/engine/maroon_memory.png" width="720" alt="One copy of the scene">

**One copy of the scene.** Peak memory for the Maroon Bells: four threads took 9.5 GB in 0.29.10 and take 3.9 GB now; one 32-thread engine takes 4.8 GB, where 32 engines would have needed some 155 GB (worked out from a copy's 1.9 GB, hatched).

### alpha 0.29.10 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.10) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.10/CHANGELOG.md)

Polaroid instant pictures: the instant films and cameras of the 1960s and 70s, faults and all. Five stocks (Polacolor, Type 107, Type 87, the Swinger's Type 20 and SX-70) print in their white frames with narrow latitude, soft blacks and warm whites, and with the marks of the reagent that developed them: uneven development, the rollers' streaks, blotches where it ran thin at the far edge and a ragged picture edge; an age setting fades each dye at its own rate and yellows the white. The Swinger, Colorpack, Big Shot and SX-70 bodies carry reconstructions of their lenses (none is published). No torture render: a sample scene and the lenses in cross-section.

<img src="../images/historic/polaroids.jpg" width="720" alt="Four Polaroid cameras">

**Four Polaroid cameras.** A birthday table on a summer lawn through each camera on its own film, fresh from the camera: the Swinger on Type 20, the Colorpack on Polacolor (its cyan lean), the Big Shot a metre from the cake for its fixed focus, and the SX-70 in its frame with the pod's wide edge below.

<img src="../images/historic/polaroids-aged.jpg" width="720" alt="Age, processing and black and white">

**Age, processing and black and white.** The SX-70 print forty years on (cyan faded, the white gone yellow), Polacolor fifty years on (magenta and yellow faded, going green), a Polacolor print with no development marks, and the black and white pack films Type 107 and Type 87.

<img src="../images/historic/cutaways-polaroid.jpg" width="720" alt="The lenses in cross-section">

**The lenses in cross-section.** The Swinger's and the Big Shot's single acrylic meniscus behind its stop, the Colorpack's glass triplet and the SX-70's four-element Tessar type, each with its film plane the print's width (the SX-70's folding mirrors are not drawn).

### alpha 0.29.9.1 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.9.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.9.1/CHANGELOG.md)

The Maroon Bells in golden sunrise light, centered on the peaks. The camera points between Maroon Peak and North Maroon Peak; the sun stands 13 degrees up just over the east ridge, its light gold and rose and the sky warmed, a photographer's golden hour more than the physics; one bounce of light fills the shade; and the forest varies: every tree its own height and width through the instance's new per-axis scale, tilted up to 3 degrees, one in seven young, planted out to 4.5 km.

<img src="../images/maroon/maroon_bells.jpg" width="720" alt="Golden sunrise">

**Golden sunrise.** Through the pinhole, aimed at azimuth 235 degrees: the Bells lit gold and rose, some 125,000 varied trees, grass and shrubs, one bounce of light. 1800 x 1200 at 16 rays a pixel, about 18,600 CPU-seconds.

<img src="../images/maroon/cameras.jpg" width="720" alt="Fielder's and Adams's cameras at sunrise">

**Fielder's and Adams's cameras at sunrise.** Left, the 4x5 kit like Fielder's from a tripod 2.25 m up (Plasmat 150 mm at f/32, Velvia 50, 1/15 s, 41,705 CPU-seconds); right, Adams's 8x10 from 3.5 m up, as from his car-roof platform (Cooke Series XV at f/64, Wratten 15, Super-XX, selenium-toned, 14,629 CPU-seconds on a 32-core machine). The higher cameras take in more of the Bells' reflection.

### alpha 0.29.9 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.9) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.9/CHANGELOG.md)

The Maroon Bells from Maroon Lake, built from real data in John Fielder's large-format manner (Fielder himself passed this classic view over for harder-to-reach places), and seen through two photographers' cameras: a 4x5 kit like Fielder's on a new Fujichrome Velvia 50, and Ansel Adams's 8x10 with his Cooke Series XV on Super-XX. New tools read USGS 3DEP elevation models and NAIP aerial imagery tile by tile, mesh the ground (1 m lidar near, 10 m far, curving with the Earth), texture it with the photograph's shadows lifted, grow trees, shrubs and grass by recursive branching for some 77,000 instances, and write a physically based HDR sky. No torture render: a sample scene.

<img src="images/a0.29.9-maroon.jpg" width="720" alt="The Maroon Bells">

**The Maroon Bells.** An early-October morning, the sun just clear of the east ridge: the snow-dusted Bells and the valley floor in sunlight, the aspens turned bright yellow and gold, a golden meadow in front, all mirrored in the lake. 1800 x 1200 at 16 rays a pixel, about 3,600 CPU-seconds.

<img src="images/a0.29.9-cameras.jpg" width="720" alt="Through Fielder's and Adams's cameras">

**Through Fielder's and Adams's cameras.** Left, a 4x5 landscape kit like John Fielder's (his Linhof Technika's lenses are not recorded): the new Plasmat 150 mm at f/32 on Fujichrome Velvia 50. Right, Ansel Adams's 8x10 with his Cooke Series XV 312 mm at f/64 and the Wratten 15 (G) of Moonrise, Hernandez, on Kodak Super-XX at ASA 64, printed selenium-toned. Everything from the nearest grass to the peaks is sharp at those stops.

<img src="../images/maroon/trees.jpg" width="720" alt="Grown trees">

**Grown trees.** tools/make_tree.py's species, one seed each: oak, birch, aspen (a straight central leader, bare below, leaves at the tips), weeping willow, pine, Engelmann spruce, Colorado blue spruce (strict whorls, silvery-blue tips) and a shrub.

### alpha 0.29.8 (2026-12-08)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.8) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.8/CHANGELOG.md)

Cloth. A cloth object is a sheet of masses joined by structural, shear and bend springs, worked out as the scene loads: it falls under gravity, blows in a gusting wind, hangs from pins, drapes over the scene's other objects and folds onto itself, and its last shape becomes a smooth mesh any material dresses. It bakes the same on every machine and goes to engines already baked. No torture render: a sample scene.

<img src="../images/cloth/cloth.jpg" width="720" alt="Cloth">

**Cloth.** A checked tablecloth dropped over a round table, gold silk settled over a ball and a flag flying in a gusting wind, each 72 masses across.

<img src="../images/cloth/flag.jpg" width="720" alt="The flag over three seconds">

**The flag over three seconds.** The flag worked out for 0.25 to 3 seconds: gusts carried along by a 6 m/s wind ripple it and lift its fly end.

<img src="../images/cloth/satin.jpg" width="360" alt="Satin">

**Satin.** Dark blue satin dropped through turbulent air over a ball: a navy pbr base under a blue sheen, matched to a photograph of satin.

### alpha 0.29.7 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.7) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.7/CHANGELOG.md)

A polarizer, historic showcases, the BBC's 1963 studio camera, and the end of the rings stopped-down lenses drew. The polarizer filter is worked out where light is polarized: in reflections off water, glass and lacquer (Fresnel's s and p) and in the clear sky (Rayleigh, strongest 90° from the sun), so turned the right way it takes the glare off water and darkens the sky. Eleven showcases use the 0.29 cameras, lenses, filters and emulsions in the manner of famous pictures, two of them sets on the floor of Lime Grove's Studio D in 1963, through the new Pye Mk III body (an image orthicon on 405 lines) and its turret of Cooke Ortals. Traced lenses stopped down no longer lay faint rings over smooth surfaces. No torture render: sample scenes.

<img src="../images/historic/polarizer.jpg" width="720" alt="The polarizer">

**The polarizer.** A mountain lake under a high sun through no filter, a polarizer across the picture and one upright: upright, the sky ahead darkens and the glare goes off the water.

<img src="../images/historic/showcase-colorado.jpg" width="720" alt="Colorado on Kodachrome">

**Colorado on Kodachrome.** The lake on a 4 x 5 view camera at f/22 on Kodachrome 25, without and with the polarizer.

<img src="../images/historic/showcase-studio-d.jpg" width="360" alt="Studio D, 1963: a junkyard">

**Studio D, 1963: a junkyard.** A police box among the junk on a studio floor at night, through the Pye Mk III's Cooke Ortal 50 mm and image orthicon on 405 lines.

<img src="images/a0.29.7-control-room-vargr.jpg" width="360" alt="Studio D, 1963: a control room">

**Studio D, 1963: a control room.** Brachacki's 1963 control room laid out from Tony Farrell's measurements of the set (125 in walls with 25 in backlit roundels, the fault locator, perspex screens, the lighting column, the 140 in floor plates), around Vargr's model of the console, dimensioned from the original drawings (its six 1963 panels, top, base and time rotor at full size), shot from beyond the missing fourth wall by the Pye Mk III. The console model is “Sixties Tardis Console” by Vargr, licensed CC BY-NC; it is not part of Ray, and this picture is shared under the same non-commercial terms. [Vargr's console on Thingiverse](https://www.thingiverse.com/thing:3025272)

<img src="../images/historic/showcase-deep-focus.jpg" width="360" alt="Deep focus">

**Deep focus.** Near and far all sharp: a Mitchell BNC with the Summicron 35 mm at f/16 on Super-XX.

<img src="../images/historic/showcase-candlelight.jpg" width="360" alt="Candlelight">

**Candlelight.** Lit by candles through the Barry Lyndon Planar 50 mm f/0.7 wide open: focus a few centimeters deep.

<img src="../images/historic/showcase-moonrise.jpg" width="360" alt="Moonrise">

**Moonrise.** A village and graveyard under the mountains on an 8 x 10 at f/32 through a G filter on Super-XX.

<img src="../images/historic/showcase-boulevard.jpg" width="360" alt="An 1840s boulevard">

**An 1840s boulevard.** Fifteen minutes on the Giroux camera's daguerreotype plate, mirrored.

<img src="../images/historic/showcase-tintype.jpg" width="360" alt="A tintype">

**A tintype.** A seated sitter through the Petzval portrait lens on a tintype.

<img src="../images/historic/showcase-helios.jpg" width="360" alt="The Helios swirl">

**The Helios swirl.** Glints behind a figure blurred into swirling discs by the Helios 44-2 at f/2.

<img src="../images/historic/showcase-night-street.jpg" width="720" alt="An anamorphic night street">

**An anamorphic night street.** Sodium lamps and neon on a wet street through the Speed Panchro behind the 2x anamorphic.

<img src="../images/historic/showcase-studio.jpg" width="360" alt="A 1950s news set">

**A 1950s news set.** An anchor at a desk through the image-orthicon studio camera on 525 lines.

<img src="../images/changelog/lens-pass-reseau_test.png" width="720" alt="No more rings">

**No more rings.** render_reseau before and after the fix, and their difference times 20: the rings stopped-down lenses drew.

### alpha 0.29.6 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.6) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.6/CHANGELOG.md)

Emulsions, camera tubes and digital sensors. Film stocks are exposed through their emulsions' spectral sensitivities, from the daguerreotype's iodized silver (violet and blue only) through wet collodion, the dry plate, orthochromatic and panchromatic film to Kodachrome; prints can be toned, development pushes or pulls the contrast, and long exposures lose speed. New color models show the picture as a 1950s television camera tube did, scanned in lines, and as a CCD or CMOS sensor behind a Bayer filter. The Giroux camera now takes a daguerreotype plate, so its picture is monochrome. No torture render: sample scenes and the sensitivity curves.

<img src="../images/historic/emulsions.jpg" width="720" alt="Six emulsions">

**Six emulsions.** A still life in sunlight in color, on a daguerreotype (red black, blue white, in silver on a dark mirror), a tintype, orthochromatic Verichrome, panchromatic Super-XX and Kodachrome 25.

<img src="../images/historic/daguerreotype-plate.jpg" width="720" alt="The daguerreotype, at last">

**The daguerreotype, at last.** The Giroux camera's still life as 0.29.4 showed it, in full color, and on the plate: the red checks go dark, the blue checks of the box all but vanish.

<img src="../images/historic/emulsions-toning.jpg" width="720" alt="Toned prints">

**Toned prints.** Super-XX printed neutral and toned in sepia, selenium and cyanotype.

<img src="../images/historic/tubes.jpg" width="720" alt="Three camera tubes">

**Three camera tubes.** A 1950s studio on 525 lines: the image orthicon's knee and dark halo round the lamp, the vidicon's flat gamma, the Plumbicon's clean, red-shy picture.

<img src="../images/historic/tube-405.jpg" width="720" alt="405 lines">

**405 lines.** The image orthicon on the BBC's 405-line standard, its 377 active lines showing, softened by the 3 MHz bandwidth and edged by aperture correction.

<img src="../images/historic/sensors.jpg" width="720" alt="CCD and CMOS">

**CCD and CMOS.** A night street at ISO 800: the CCD blooms its lamps into vertical streaks and smears its columns; both sensors give the fine grille false color from demosaicing.

<img src="../images/historic/sensitivity.jpg" width="720" alt="Spectral sensitivities">

**Spectral sensitivities.** The emulsions' and tubes' sensitivity curves as Ray models them.

### alpha 0.29.5 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.5) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.5/CHANGELOG.md)

The spectral path and filters. Lights, glowing surfaces and neon tubes take a spectrum (daylight, tungsten, sodium, mercury, fluorescent, LED, neon and more), and the camera a white balance. Every color stands for a spectrum, so the camera's filters act as real ones: 63 Wratten and Schott filters modeled from their published edges, neutral density, color conversion and curves of your own, each with its filter factor, which the camera opens up for. A filter can go behind the lens, traced as a plate that moves the focus; star and diffusion filters spread the light. In the spectral mode every camera ray goes as four single wavelengths. No existing image changed. No torture render: sample scenes and a cross-section.

<img src="../images/historic/filters-bw.jpg" width="720" alt="Filters on black-and-white film">

**Filters on black-and-white film.** A farm on Panatomic-X through no filter, a yellow 8, a red 25 and a blue 47, each opened up by its filter factor: the red darkens the sky and lightens the red barn, the blue lightens the sky and blackens the barn.

<img src="../images/historic/filters-tungsten.jpg" width="720" alt="Tungsten light">

**Tungsten light.** A still life under studio tungsten lamps: orange on daylight film, about daylight through an 80A blue conversion filter, and neutral balanced for tungsten.

<img src="../images/historic/filters-lamps.jpg" width="720" alt="Lamps, a star and a mist">

**Lamps, a star and a mist.** Sodium, mercury, fluorescent, LED and tungsten lamps under neon and argon-mercury tubes: through no filter, a six-point star filter whose streaks fan into color, and a diffusion filter.

<img src="../images/historic/filters-spectral.jpg" width="720" alt="Chemical focus">

**Chemical focus.** A single uncorrected lens focused in yellow light, traced wavelength by wavelength: in white light the colors fringe, through a green gelatin behind the lens the chart is sharpest, through a blue one it goes soft.

<img src="../images/historic/cutaways-rear-filter.jpg" width="720" alt="A filter behind the lens">

**A filter behind the lens.** The Speed Panchro with a 3 mm glass filter behind its rear element, traced as part of the lens: the focus, and the film, move back about a millimeter.

### alpha 0.29.4 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.4) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.4/CHANGELOG.md)

Camera bodies and movements. A lens can move as on a view camera: its front raised, shifted, tilted and swung, its back tilted and swung, its bellows drawn out past infinity focus, onto film that can be curved. Seven historic bodies join the Hasselblads, among them the Mitchell BNC cut back for Barry Lyndon's Planar f/0.7 and the Giroux daguerreotype camera, whose pictures are mirror images. Film can be exposed at the lens's working stop, its T-stop times the bellows factor. No existing image changed. No torture render: sample scenes and a cross-section of the view camera.

<img src="../images/historic/movements-tilt.jpg" width="720" alt="Scheimpflug">

**Scheimpflug.** A 4 x 5 view camera over a tabletop of balls, the Protar 200 mm at f/7.5: square to the film only the middle balls are sharp; with the front tilted 18.5 degrees forward the plane of focus lies along the table and every ball is sharp.

<img src="../images/historic/movements-rise.jpg" width="720" alt="Rising front">

**Rising front.** An 8 m tower 13 m off: aimed up at it, its sides lean in; held level with the front raised 38 mm, the whole tower is in frame and upright.

<img src="../images/historic/daguerreotype.jpg" width="360" alt="A mirror image (camera and lens only)">

**A mirror image (camera and lens only).** The Giroux daguerreotype camera of 1839, the Chevalier lens on a whole plate: a daguerreotype is seen from the side the light fell on, so the sign reads backward. Camera and lens only: the monochrome, blue-sensitive plate comes with the emulsions in 0.29.6.

<img src="../images/historic/cutaways-view-camera.jpg" width="720" alt="The tilt in cross-section">

**The tilt in cross-section.** The Protar focused at 1.9 m with fans from the table 1.1, 1.85 and 4 m off: square to the film only the middle fan meets the film in a point; tilted forward, all three do.

### alpha 0.29.3 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.3) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.3/CHANGELOG.md)

Anamorphic. Lens surfaces can be cylinders, and an afocal attachment can go in front of any lens: a 2x anamorphic in the manner of Kowa's 1960s attachments, whose picture comes out unsqueezed, its out-of-focus lights tall ovals, and the Kollmorgen 0.73x adapter that made the Planar 50 mm f/0.7 a 36.5 mm for Barry Lyndon. The anamorphic focuses both its planes, and squeezes less up close, as front anamorphics do. No existing image changed. No torture render: sample scenes and cross-sections of the new optics.

<img src="../images/historic/anamorphic.jpg" width="720" alt="Tall ovals">

**Tall ovals.** The Speed Panchro at f/2 behind the 2x anamorphic on 35 mm film, unsqueezed to 2.39:1 and focused on the ball at 1 m: the lamps 12 m behind blur into tall ovals.

<img src="../images/historic/kollmorgen.jpg" width="720" alt="Barry Lyndon's lens">

**Barry Lyndon's lens.** The Planar 50 mm f/0.7 behind the Kollmorgen adapter, wide open: 36.7 mm at f/0.72, the ball at 1.5 m sharp only across its middle, the lamps behind cut into cat's eyes toward the corners.

<img src="../images/historic/cutaways-attachments.jpg" width="720" alt="Attachments in cross-section">

**Attachments in cross-section.** The Speed Panchro behind the anamorphic, cut through the plane where its cylinders curve (the beam is half as wide at the front), and the Planar f/0.7 behind the Kollmorgen adapter.

### alpha 0.29.2 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.2) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.2/CHANGELOG.md)

Aspherics, and coatings and flare. Lens surfaces can be aspheric, which brings the Leica Noctilux 50 mm f/1.2 straight from its 1965 patent, and reconstructions of the Noctilux f/0.95 and Canon's K35 55 and 85 mm. A lens can be uncoated, single-coated with magnesium fluoride or multicoated, and a share of its rays can be traced as ghosts off two of its surfaces, so a bright light throws flare across the frame. No existing image changed. No torture render: sample scenes and cross-sections of the new lenses.

<img src="../images/historic/flare.jpg" width="720" alt="Uncoated against coated">

**Uncoated against coated.** A bright lamp through the Speed Panchro at f/2.8, uncoated as it was made in the 1930s and with a single MgF2 layer, a third of the rays traced as ghosts: uncoated, bounced light veils the frame and gathers into a ghost opposite the lamp.

<img src="../images/historic/noctilux.jpg" width="720" alt="Noctilux f/0.95">

**Noctilux f/0.95.** Wide open, focused on the ball at 0.6 m: its edges already soften, and the lamps 10 m behind blur into discs so large they overlap into a soft glow.

<img src="../images/historic/cutaways-aspheric.jpg" width="720" alt="The aspheric lenses">

**The aspheric lenses.** The Noctilux f/1.2 (from its patent) and f/0.95, and the K35 55 and 85 mm, in cross-section with their film.

### alpha 0.29.1 (2026-12-07)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29.1/CHANGELOG.md)

Historic lenses I, and the iris. Sixteen lenses from 1839 to 1971 join the built-in prescriptions: the Chevalier landscape lens and the Petzval portrait lens, the Zeiss Protar, Cooke Speed Panchro, Zeiss Sonnar 50 mm f/1.5, Helios 40 and 44-2, Super Baltar, both Nikkor 105 mm f/2.5 designs, the 1958 Summicron 35 mm, the Planar 50 mm f/0.7 of Barry Lyndon, the Goerz Artar and the Cooke Series XV triple convertible. Three are their patents' own worked examples, read from the patent scans; the rest are reconstructions of each lens's published construction. A lens's iris can close to a polygon, so out-of-focus highlights take its shape, and lenses can name Schott glasses traced by their Sellmeier formulas. No existing image changed. No torture render this time: a sample scene through two of the new lenses, and every new lens in cross-section.

<img src="../images/historic/bokeh.jpg" width="720" alt="Six blades">

**Six blades.** The Helios 44-2 at f/2.8 with a six-bladed iris, focused on the ball at 0.6 m: every lamp 10 m behind it blurs into a hexagon.

<img src="../images/historic/swirl.jpg" width="720" alt="The Petzval's swirl">

**The Petzval's swirl.** The Petzval portrait lens wide open on a quarter plate: the blurred lamps stretch into ellipses that turn round the middle as the barrel cuts off the light toward the corners.

<img src="../images/historic/cutaways.jpg" width="720" alt="Sixteen lenses in cross-section">

**Sixteen lenses in cross-section.** Each new lens cut away in glass with its ray fans and its film, as wide as its format: quarter plate for the Petzval, whole plate for the Chevalier, 8 x 10 for the Cooke XV and the Artar.

### alpha 0.29 (2026-12-06)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.29) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.29/CHANGELOG.md)

Instancing, and lighter scenes for engines. An instance draws a mesh again with its own position, turn, scale and (if it gives them) materials, sharing the mesh's faces and tree, so a field of rocks costs one rock; meshes kept only to be copied go in the scene's new prototypes. A task's copy of the scene no longer carries its large files inside its JSON: they travel beside it, raw, once per engine, so Benchy over three engines traces in 2.1 s instead of 5.0 s. Scenes without instances render byte for byte as before. The full-size torture test took 14,986 CPU seconds and 1.82 billion rays, against 15,357 and 1.85 billion at 0.28.

<img src="../images/changelog/instances-test.png" width="720" alt="The instances test">

**The instances test.** Thirty boulders, every one an instance of one rock mesh with its own position, turn and scale (the granite's texture moves with each), a few in moss or sandstone of their own, and three gold rings from one ring mesh.

<img src="images/a0.29-torture-instances-full.png" width="720" alt="The full-size torture test, 0.28.1 and 0.29">

**The full-size torture test, 0.28.1 and 0.29.** Part of the full-size image at full size: three small rings below the goblet, instances of one ring mesh in silver, its own rainbow and copper. 14,986 CPU seconds.

<img src="images/a0.29-torture-instances.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** The reference render (160×120, 25 rays a pixel) at 0.28.1 and 0.29.

### alpha 0.28.1 (2026-12-06)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.28.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.28.1/CHANGELOG.md)

Four showcase scenes built round public-domain (CC0) models from the Khronos Group's glTF Sample Assets, each arriving in its own glTF materials, rendered at 3840×2160: Microsoft's Lantern at night, the Toy Car in a studio through a wide-open lens, Wayfair's Sheen Chair in a sunbeam with Microsoft's BoomBox, and the SciFi Helmet under neon. Nothing in the renderer changed; every reference render and the torture test are byte for byte as in 0.28.

<img src="../images/showcase/lantern.jpg" width="720" alt="Lantern at night">

**Lantern at night.** Microsoft's Lantern by a brick wall, its glass glowing in a black haze that scatters the light, a neon sign mirrored in the puddles on wet cobbles. At 3840×2160: 29,325 CPU-seconds (34 minutes on 16 tasks), 10.1 billion rays.

<img src="../images/showcase/toycar.jpg" width="720" alt="Toy car in the studio">

**Toy car in the studio.** The Toy Car's clear-coated paint mirroring the softbox, its red cloth and green glass, through the double Gauss at f/2.8 with a macro lens's depth of field. At 3840×2160: 80,700 CPU-seconds (1 hour 49 minutes on 16 tasks), 23.7 billion rays.

<img src="../images/showcase/chair.jpg" width="720" alt="Velvet chair by a window">

**Velvet chair by a window.** Wayfair's Sheen Chair in orange velvet in a low sunbeam through faint haze, one bounce of indirect light, and Microsoft's BoomBox glowing on the oak floor. At 3840×2160: 58,463 CPU-seconds (1 hour 10 minutes on 16 tasks), 24.2 billion rays.

<img src="../images/showcase/helmet.jpg" width="720" alt="SciFi helmet under neon">

**SciFi helmet under neon.** The SciFi Helmet's normal-mapped metal on a black marble plinth, lit by a softbox and two neon rings, on a dark mirror floor. At 3840×2160: 25,776 CPU-seconds (31 minutes on 16 tasks), 2.33 billion rays.

### alpha 0.28 (2026-12-06)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.28) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.28/CHANGELOG.md)

Layered materials, and glTF models in their own materials. A new layered material puts a clear coat, a sheen and a thin film over any materials: car paint and varnish, velvet, soap bubbles, oil slicks and coated lenses, the film's colors coming from real interference worked out at 32 wavelengths. A new pbr material is glTF's metallic-roughness model, and a mesh's modelMaterials dresses a glTF model in its own materials: metallic and roughness with their image, normal maps, emission, and the clearcoat, sheen and iridescence extensions. Scenes that use none of them render byte for byte as before. The full-size torture test took 15,357 CPU-seconds and 1.85 billion rays, against 14,803 and 1.86 billion for 0.27.1.

<img src="../images/changelog/layers-test.png" width="720" alt="The layers test">

**The layers test.** Red paint under a clear coat, metallic blue paint under a coat, velvet with a sheen, a soap bubble and an interference coating whose thickness swirls.

<img src="../images/changelog/gltf-materials.png" width="720" alt="The glTF materials test">

**The glTF materials test.** Seven spheres from one glTF file with only their base colors, as 0.27.1 showed them, and in their own materials: plastic, gold, metal bands and dimples from images, glowing bands, a clear coat, a sheen and iridescence.

<img src="../images/changelog/torture-layers-full.png" width="720" alt="The full-size torture test">

**The full-size torture test.** Part of the full-size image at 0.27.1 and 0.28: the coated UV-grid ball, the velvet roll, the soap bubble and the glTF spheres on the frame. 15,357 CPU-seconds.

<img src="../images/changelog/torture-layers.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** The reference render (160×120, 25 rays a pixel) at 0.27.1 and 0.28.

### alpha 0.27.1 (2026-12-06)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.27.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.27.1/CHANGELOG.md)

Engines that hang no longer stall a render. Heartbeats go both ways when the line is quiet, and the master drops an engine it hears nothing from for 30 seconds (raythrower --heartbeat), handing its tiles to the others; an engine sends its own heartbeats even while tracing, so a busy one is never taken for a lost one. Each tile also has a time limit, at least 60 seconds or 10 times what the slowest tile so far took (--tile-limit), after which another engine traces it, for an engine that still answers but never sends its tile back. Every image is byte for byte as before. The full-size torture test came out byte for byte as 0.27's, in 14,803 CPU-seconds and 1.86 billion rays.

*No picture changed: this release makes networked renders survive engines that hang. The full-size torture test is byte for byte 0.27's.*

### alpha 0.27 (2026-12-06)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.27) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.27/CHANGELOG.md)

A denoiser, and renders that survive a crash. The camera's new denoise setting smooths the grain a few rays a pixel leave once the image is traced, with Ray's own edge-avoiding wavelet filter guided by the albedo, normal and depth passes, so edges, outlines and textures stay sharp while a render needs fewer rays. raythrower --checkpoint keeps every finished tile in a file as it comes in; a render that is stopped or crashes picks up from it and comes out byte for byte as one traced in one go, on threads or networked engines. Scenes without denoise render as before. The torture test denoises at half strength; its full-size image took 15,273 CPU-seconds and 1.86 billion rays, against 14,876 and 1.86 billion for 0.26.

<img src="../images/changelog/denoise-test.png" width="720" alt="The denoise test">

**The denoise test.** Four random rays a pixel, without and with the denoiser: the soft shadows, frosted glass and glossy spheres lose their grain; the checks and outlines stay sharp.

<img src="../images/changelog/torture-denoise-full.png" width="720" alt="The full-size torture test">

**The full-size torture test.** Part of the full-size image at 0.26 and 0.27: the speckle in the haze over the mirror wall is gone. 15,273 CPU-seconds.

<img src="../images/changelog/torture-denoise.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** The reference render (160×120, 25 rays a pixel) at 0.26 and 0.27: softer speckle in the haze and on the glossy surfaces.

### alpha 0.26 (2026-12-05)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.26) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.26/CHANGELOG.md)

Things move while the shutter is open, and images come out with the passes a denoiser reads. Each camera sample is traced at its own time in the shutter, a pixel's samples spread over it evenly; the camera can move, and a new moving object holds objects that move and turn, copied at evenly spaced times so shading, shadows and textures stay exact. raythrower --exr writes an OpenEXR file of the linear colors with albedo, normal and depth layers, which networked engines send back exactly as threads make them. Scenes where nothing moves render byte for byte as before. The torture test gains a rolling ball; its full-size image took 14,876 CPU-seconds and 1.86 billion rays, against 15,023 and 1.84 billion for 0.25.

<img src="../images/changelog/motion-test.png" width="720" alt="The motion test">

**The motion test.** Standing still and moving over the shutter: a sliding ball, a rolling checkered ball and a spinning bar, each streaked with its shadow.

<img src="../images/changelog/torture-motion-blur-full.png" width="720" alt="The full-size torture test">

**The full-size torture test.** Part of the full-size image at 0.25 and 0.26: the new ball rolls in front of the gold torus. 14,876 CPU-seconds.

<img src="../images/changelog/torture-passes.png" width="720" alt="The OpenEXR passes">

**The OpenEXR passes.** The full-size torture test's OpenEXR layers at half size: colors, albedo, normal and depth.

<img src="../images/changelog/torture-motion-blur.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** The reference render (160×120, 25 rays a pixel) at 0.25 and 0.26: a pink streak in front of the gold torus.

### alpha 0.25 (2026-12-02)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.25) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.25/CHANGELOG.md)

Textures stop aliasing in the distance, and a change's cost in rays shows before it merges. A new setting, textureFiltering, gives each ray a footprint, a cone that widens with distance and through reflections, and checker and image textures average over the patch it covers: checkers by an exact box filter, images through mipmaps. Only the torture test and a new filtering test turn it on, so every other scene renders byte for byte as before. A ray-cost check compares the small torture render's ray counts with the last release's and fails on more than 1% growth; it runs on pico-dev, never on the CI runners. The full-size torture test took 15,023 CPU-seconds and 1.84 billion rays, against 15,301 and 1.86 billion for 0.24.

<img src="../images/changelog/filtering-test.png" width="720" alt="The filtering test">

**The filtering test.** One ray a pixel, without and with texture filtering: the moiré in the far floor and the scattered grid lines on the far wall are gone.

<img src="../images/changelog/torture-texture-filtering.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** The reference render (160×120, 25 rays a pixel) at 0.24 and 0.25: the floor's checks toward the horizon fade to an even gray.

<img src="../images/changelog/torture-texture-filtering-full.png" width="720" alt="The full-size torture test">

**The full-size torture test.** Part of the full-size image at full size: at up to 100 rays a pixel the change is slight, the far checks at the left blending a little sooner. 15,023 CPU-seconds.

### alpha 0.24 (2026-12-01)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.24) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.24/CHANGELOG.md)

Bounce light and lathes get cheaper. Bounce light's objects method sizes up each nearby object by its bounding box instead of the sphere round it, so the space beside a long object like the mirror wall no longer counts as inside it: the torture test casts 31% fewer bounce rays, the light the same on average. A lathe's hits are found by a Newton search that stops once it is close, leaving the last digits to the polishing it already had, which changes no image and makes the lathe test 41% faster. Together the torture test takes 11% less CPU; its full-size image took 15,301 CPU-seconds and 1.86 billion rays, against 16,420 and 2.06 billion for 0.23.

<img src="../images/changelog/torture-bounce-boxes.png" width="720" alt="Bounce light by bounding boxes">

**Bounce light by bounding boxes.** The torture test's reference render (160×120) at 0.23 and 0.24: the same picture, the speckle round the mirror wall moved around.

<img src="../images/changelog/bounce-boxes.png" width="720" alt="The bounce test">

**The bounce test.** The bounce test at 0.23 and 0.24: the same light, a different speckle.

### alpha 0.23 (2026-12-01)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.23) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.23/CHANGELOG.md)

Lights get cheaper. A shaded point no longer casts shadow rays at lights that can't add anything to it (outside a spot's cone, behind the surface, or on a mirror or glass), which leaves every image byte for byte the same and cuts the torture test's rays by a third. Weighted light sampling, a new setting, picks a few of a scene's lights and glowing objects at each point by how much each is likely to add, so the light is the same on average for a fraction of the shadow rays. The torture test picks two of its seven; every other scene still traces them all. Its full-size image took 16,420 CPU-seconds and 2.06 billion rays, against 31,127 and 4.66 billion for 0.22.1.

<img src="../images/changelog/torture-light-sampling-full.png" width="720" alt="The full-size torture test, 0.22.1 and 0.23">

**The full-size torture test, 0.22.1 and 0.23.** Part of the full-size image at full size: the same light, and the soft shadows under the torus and spring as smooth with two lights picked a point.

<img src="../images/changelog/torture-light-sampling.png" width="720" alt="Two lights a point">

**Two lights a point.** The reference render (160×120, 25 samples a pixel) with every light and with two picked a point: the same picture, the speckle moved around.

### alpha 0.22.1 (2026-11-30)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.22.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.22.1/CHANGELOG.md)

The torture test tuned after 0.22: its haze no longer scatters light, which took a fifth of its rays; its mirror frame is pale pine, so the neon wave's light shows on it; and the wave is twice as bright, with no red in its color, so its core stays cyan instead of clipping to white. Every other render is byte for byte the same.

<img src="../images/changelog/torture-0.22.1-full.png" width="720" alt="The full-size torture test, 0.22 and 0.22.1">

**The full-size torture test, 0.22 and 0.22.1.** The top of the full-size image: the halos round the lights are gone, the frame is pine, and the cyan wave lights it. 31,127 CPU seconds on a busy 16-core machine.

<img src="../images/changelog/torture-no-scatter.png" width="720" alt="No scattering in the haze">

**No scattering in the haze.** The reference render at 0.22 and without the haze's scattering: the speckle round the lights and over the mirror is gone, 14% faster.

<img src="../images/changelog/torture-neon-pine.png" width="720" alt="Pine frame, brighter neon">

**Pine frame, brighter neon.** The walnut frame and the wave at intensity 4, against pine and intensity 8: the wave's light washes the pale wood.

<img src="../images/changelog/torture-neon-cyan.png" width="720" alt="A cyan core">

**A cyan core.** The neon's red at 0.2 and at 0: its core goes from white to cyan.

### alpha 0.22 (2026-11-30)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.22) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.22/CHANGELOG.md)

Things glow. A glow material lets any object give off light of its own and, with samples, light the scene as a light of its own shape, its shadow rays aimed at the shape itself (a ball's cone, a tube's length, a mesh's faces by multiple importance sampling), with soft shadows and the falloff of a real lamp. Neon tubes are a new object, a glowing sweep that lights the scene as a line of light. Haze scatters the light of lamps and glowing things into halos and beams (single scattering, Henyey-Greenstein, equiangular sampling), and the camera can bloom, spreading the brightest light into a soft glow on the film.

<img src="../images/changelog/glow-halos-bloom.png" width="720" alt="A neon street at night">

**A neon street at night.** The new glow test: neon, glowing letters and a lamp's ball light a wet street. Left the glow alone, right with the mist's halos and bloom.

<img src="../images/changelog/glow-torture-test.png" width="720" alt="The torture test's reference render">

**The torture test's reference render.** Before and after at twice its size: the neon wave above the RAY letters and the lantern on the checker column.

<img src="../images/changelog/glow-torture-full.png" width="720" alt="The full-size torture test">

**The full-size torture test.** The top of the full-size image before and after: the neon wave over the mirror frame and the glowing lantern on the column.

### alpha 0.21.6 (2026-11-22)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21.6) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21.6/CHANGELOG.md)

Color for the Moon: the ground of Tranquility Base takes its albedo from the LROC NAC orthoimage of the site, the sunlight's shading divided out with the DTM (the orthoimage's sun fitted at 23° in the west), the LM and its shadow painted over, mottled by noise at 2 m, 20 cm and 1.5 cm and roughened by pebbles, in Mare Tranquillitatis' warm gray. Ray gains a combine texture (multiply or add textures) and an optional Oren-Nayar term for regolith. AS11-40-5927 and its baked surroundings are rendered again on it, the sunlit ground still on the frame's brightness at f/11 and 1/250 s.

<img src="../images/changelog/as11-40-5927-albedo.png" width="720" alt="AS11-40-5927 on the albedo">

**AS11-40-5927 on the albedo.** NASA's frame beside Ray's. Sunlit ground within 1% of the frame's, the shadow down from 1.43 to 1.18 of it, Kapton within 3%; the ground now a little warmer than the scan.

<img src="../images/changelog/as11-40-5927-albedo-before-after.png" width="720" alt="Before and after">

**Before and after.** Ray's AS11-40-5927 in 0.21.5 and 0.21.6: the even gray ground becomes mottled, pebbled near the camera and brighter in the blast zone round the LM.

<img src="../images/changelog/lroc-albedo.png" width="720" alt="From orthoimage to albedo">

**From orthoimage to albedo.** The LROC orthoimage around the LM, with the shading divided out, and as the tinted texture.

<img src="../images/changelog/panorama-albedo.png" width="720" alt="The surroundings baked again">

**The surroundings baked again.** The terrain to 2.4 km from the camera station before and after, tone mapped for show.

<img src="../images/changelog/torture-regolith-mottled.png" width="720" alt="The torture test's regolith">

**The torture test's regolith.** The lump at the front right, three times full size: mottled by a combine of noise, pebbled and rough.

### alpha 0.21.4 (2026-11-22)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21.4) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21.4/CHANGELOG.md)

Two add-ons: an equirectangular 360°×180° panorama camera that renders straight to HDR, and a Python tool that turns the LROC NAC elevation model of the Apollo 11 site into terrain meshes. With them, an LM-free environment of Tranquility Base baked from the AS11-40-5927 camera station; and the AS11-40-5927 recreation on the real ground: the view solved from all four footpads and the LM's shadow, the Eagle model scaled to the real LM's proportions (height ×0.948), the true f/11 at 1/250 s exposure, gold-wrapped secondary struts, crinkled silver foil and a lighter engine bell.

<img src="../images/changelog/as11-40-5927-terrain.png" width="720" alt="AS11-40-5927 on the LROC terrain">

**AS11-40-5927 on the LROC terrain.** NASA's frame beside Ray's. The pads fit to 17.7 px on the 1950 px scan; ground within 1%, Kapton within 10% (still too orange), the box face deliberately 9% under because NASA's print looks dodged on the ascent stage.

<img src="../images/changelog/panorama.png" width="720" alt="Panoramas">

**Panoramas.** A test panorama, and Tranquility Base out to 2.4 km baked from the camera station with no LM in it.

<img src="../images/changelog/terrain.png" width="720" alt="LROC terrain">

**LROC terrain.** The meshes made from the LROC NAC elevation model.

<img src="../images/changelog/lm5-eagle-proportions.png" width="720" alt="Real LM proportions">

**Real LM proportions.** The Eagle model before and after scaling its height to the real LM's 22 ft 11 in over a 31 ft footpad span.

### alpha 0.21.3 (2026-11-22)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21.3) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21.3/CHANGELOG.md)

Eagle as our own model: NASA's LM rebuilt into lm5_eagle.glb with 16 named parts, its ascent skin split into 8,922 bellied-out, riveted, individually tinted panels; saved objects, an include object, materialMap, creaseAngle and model textures sampled through their UVs; and a recreation of AS11-40-5927, tuned by measurement against NASA's frame (ground, box face and Kapton within a few percent).

<img src="../images/changelog/as11-40-5927.png" width="720" alt="AS11-40-5927">

**AS11-40-5927.** NASA's frame beside Ray's. Aldrin, the PSEP and the flag are left out. Still to fix in 0.21.4: the yaw (the far legs and the tank side), gold-wrapped struts, the silver foil, the engine bell's gray, the exposure calibration and the near-black shadows.

<img src="../images/changelog/lm5-eagle.png" width="720" alt="The LM-5 Eagle model">

**The LM-5 Eagle model.** Far and near views of the rebuilt model.

<img src="../images/changelog/facecolors-uv.png" width="720" alt="Model textures through UVs">

**Model textures through UVs.** Per-face color against the model's own image sampled through its UVs: UNITED STATES becomes readable.

<img src="../images/changelog/lens-fans.png" width="720" alt="Softer ray fans">

**Softer ray fans.** The lens cutaway fans at half brightness.

### alpha 0.21.2 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21.2) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21.2/CHANGELOG.md)

Every lens as glass: each built-in prescription built in 3D and cut away, with ray fans traced through its real surfaces. Plus .deb, .rpm and Flatpak packages, a Linux editor launcher that names missing GTK libraries, and the MFC editor archived at the tag mfc-editor-final.

<img src="../images/changelog/lens-cutaways.png" width="720" alt="Lens cutaways with ray fans">

**Lens cutaways with ray fans.** The double Gauss and the seven Apollo lenses (the 60 mm also with its Réseau plate), cut in half, with an on-axis fan in red, green and blue light and a 0.7-field fan in orange, traced through each prescription to the film.

### Experiment (2026-11-21, Eagle materials)

NASA's LM with materials mapped part by part: amber Kapton foil with a crinkle bump and sun highlights, the MESA bay, a dark niobium-titanium engine bell, white-painted dishes, Pyromark black tank fairings, and the ascent skin as gray brushed anodized aluminum (mostly diffuse, reflection under 10%, grain from noise stretched along one axis). 512×512, 16 hemisphere rays a point.

<img src="images/exp-eagle-near.png" width="360" alt="Near side">

**Near side.** From the AS11-40-5903 side.

<img src="images/exp-eagle-far.png" width="360" alt="Far side">

**Far side.** The model turned 180° so the sun lights its far side.

### Experiment (2026-11-21, foil lunar module)

NASA's public-domain Lunar Module (Draco glTF, decoded by Ray) with its gold Kapton turned into true gold metal under a crinkled-foil bump map (turbulent Worley cell edges), coated-quartz windows over a dark cabin, a smooth dark-metal descent engine bell and normals recomputed with an experimental creaseAngle field, on regolith under a 15° sun, shot with AS11-40-5903's Data Camera, 60 mm Biogon, Réseau plate and Ektachrome MS. 1024×1024, adaptive sampling, 88 seconds on 16 threads.

<img src="images/exp-lm-foil.png" width="720" alt="The foil Lunar Module">

**The foil Lunar Module.** Full frame. The Réseau crosses print over the scene as on the Apollo frames.

<img src="images/exp-lm-crops.png" width="720" alt="Foil and engine bell, full resolution">

**Foil and engine bell, full resolution.** Left, the crinkled gold foil catching the sun on the descent stage. Right, the engine bell: smooth dark metal under the struts' shadows.

### Experiment (2026-11-21, 2026-alpha-0.21.1 build)

The torture test at 320×200 with the full-size adaptive settings (16 to 100 rays a pixel, 68.5 on average): 360 million rays, about 5,600 a pixel. On one 16-thread machine (an i7-11800H) 157 s; with 32 rayengines on a second machine (a 32-thread Ryzen 9 5950X) joining 16 on the first, 66 s, 2.4 times faster, with a byte-identical image and identical ray counts.

<img src="images/exp-heatmap.png" width="720" alt="Render and rays-per-pixel heat map">

**Render and rays-per-pixel heat map.** Left, the render; right, camera rays per pixel from dark blue (16, the minimum) to white (100, the maximum). The bright floor squares and the sky take the most rays because the stopping threshold is absolute; the dark squares stop early.

### alpha 0.21.1 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21.1/CHANGELOG.md)

JPEG and WebP decoders written from scratch (matching libjpeg-turbo and libwebp pixel for pixel on the test files), rays counted by kind and reported by raythrower, the chess set's own lacquer and marble textures, and the first downloadable builds for Linux, macOS and Windows.

<img src="images/a0.21.1-chess_dof.jpg" width="720" alt="The chessboard with its own textures">

**The chessboard with its own textures.** Poly Haven's chess set with its lacquered pieces and marble board, now decoded from its JPEG textures.

<img src="../images/changelog/chess-textures.png" width="720" alt="Before and after textures">

**Before and after textures.** The chessboard with flat colors and with the set's own textures.

<img src="../images/changelog/jpeg-webp.png" width="720" alt="PNG, JPEG and WebP">

**PNG, JPEG and WebP.** The same brick texture decoded from PNG, JPEG and WebP.

### alpha 0.21 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.21) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.21/CHANGELOG.md)

Optimization: frames finish sooner by splitting the last tiles (torture test 153 s to 108 s wall on 16 threads), decoded model files are shared between threads (chessboard CPU down 21%), the scene is encoded once for every networked engine (33% faster over three engines), and lathe shadows and the root finder do less work. Every image is byte for byte the same, except that bounce light from inside an object's bounds now uses four times the rays.

<img src="../images/changelog/bounce-fallback.png" width="720" alt="Bounce light from inside an object's bounds">

**Bounce light from inside an object's bounds.** Before, one ray over the half-sphere; after, four. The speckles in the suit's shadows smooth out.

<img src="../images/changelog/torture-fallback.png" width="720" alt="Torture test, 0.20.2 and 0.21">

**Torture test, 0.20.2 and 0.21.** The same change on the torture test, whose long boxes contain much of the scene.

### alpha 0.20.2 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.20.2) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.20.2/CHANGELOG.md)

Blender files and Draco: meshes read straight from .blend files saved by Blender 2.8 to 4.x, plain, gzip or Zstandard compressed, with Ray's own Zstandard decoder; Draco-compressed glTF decoded inside Ray, so NASA's original Lunar Module loads unchanged; and the speckles on the AS11-40-5903 suit traced to the object bounce method and fixed.

<img src="../images/changelog/blend-draco.png" width="720" alt=".blend and Draco">

**.blend and Draco.** The .blend test fixtures, Suzanne read from a Blender 2.93 file, and NASA's Lunar Module decoded from its original Draco-compressed glTF (97,588 triangles).

<img src="../images/changelog/as11-speckles.png" width="720" alt="The suit speckles">

**The suit speckles.** One bounce ray per object, from inside the suit's own bounds, against four rays over the half-sphere.

### alpha 0.20.1 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.20.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.20.1/CHANGELOG.md)

Studies and showcases: the torture test sharpened and taken out of CI; a confidence-aware, per-channel adaptive sampler with a rays-per-pixel heat map, cutting the full-size torture render from 67,301 to 19,329 CPU-seconds; studies of the two bounce-light methods; a glTF reader and a metal material; a Najdorf chessboard showing off depth of field; and a first recreation of AS11-40-5903.

<img src="images/a0.20.1-chess_dof.jpg" width="720" alt="Depth of field: the Najdorf English Attack">

**Depth of field: the Najdorf English Attack.** Poly Haven's CC0 chess set in the position after 11...b5, through the double Gauss wide open at f/2.02, focused on Black's e5 pawn, with bokeh from lights behind the board.

<img src="../images/changelog/torture-sharp.png" width="720" alt="The sharper torture test">

**The sharper torture test.** 0.20 against 0.20.1: stopped down to f/8 and focused at 18 units, with the torus in true gold.

<img src="../images/changelog/adaptive-rays.png" width="720" alt="Where the adaptive sampler spends its rays">

**Where the adaptive sampler spends its rays.** Heat maps of rays per pixel: edges, glass, rough surfaces and the frosted mirror take the most; flat floor and sky the fewest.

<img src="../images/changelog/bounce-studies.png" width="720" alt="Objects against hemisphere">

**Objects against hemisphere.** Six scenes at matched rays per point. The hemisphere is smoother in five; the object method wins with a small bright source.

<img src="images/a0.20.1-as11-40-5903.png" width="720" alt="AS11-40-5903, first attempt">

**AS11-40-5903, first attempt.** Ray's recreation beside NASA's frame: NASA's generic astronaut and Lunar Module, a gold metal visor, the Data Camera with its Réseau and Ektachrome. A first pass: the pose, framing, visor reflection and ground detail still differ from the original.

### alpha 0.20 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.20) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.20/CHANGELOG.md)

The Apollo cameras: the Hasselblads flown to the Moon as camera bodies, seven of their Carl Zeiss lenses, Kodak film with its curve, grain and spread of light, the Data Camera's Réseau plate whose crosses bloom away behind bright subjects, and lunar regolith, shown together at Tranquility Base.

<img src="../images/changelog/apollo-tranquility.png" width="720" alt="Tranquility Base">

**Tranquility Base.** Left, plain diffuse soil, a pinhole camera and sRGB. Right, the regolith material with its opposition surge glowing opposite the sun, shot on the Data Camera with the 60 mm Biogon, its Réseau plate and Ektachrome MS. The lunar module is built from primitives.

<img src="../images/changelog/apollo-reseau.png" width="720" alt="The Réseau plate">

**The Réseau plate.** The crosses print black on the soil and the gray ball, and fade on the bright white ball, where the film's spread of light fills them in, as on the Apollo frames.

<img src="../images/changelog/apollo-lenses.png" width="720" alt="Seven Apollo lenses">

**Seven Apollo lenses.** One subject through a pinhole and through the Biogon 38 and 60, Planar 80 and 100, UV-Sonnar 105, Sonnar 250 and Tele-Tessar 500: the 38's wide field and corner vignetting through to the 500's few degrees.

<img src="../images/changelog/apollo-film.png" width="720" alt="Kodak film stocks">

**Kodak film stocks.** Gray steps a stop apart, colored balls and an overexposed lamp in sRGB and on Ektachrome MS and EF, Panatomic-X and High Speed 2485: each stock's curve, color, grain and glow around the lamp.

<img src="../images/changelog/torture-regolith.png" width="720" alt="Torture test, 0.19 and 0.20">

**Torture test, 0.19 and 0.20.** The regolith lump at the front right, beside the cone.

### alpha 0.19 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.19) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.19/CHANGELOG.md)

Shapes from mathematics: implicit surfaces from a formula in x, y and z with exact gradients, metaballs solved exactly as polynomials, and Mandelbulb, Menger sponge and Sierpinski fractals traced by their distance estimates.

<img src="../images/changelog/math-solids.png" width="720" alt="Implicit surfaces, metaballs and fractals">

**Implicit surfaces, metaballs and fractals.** Left, an implicit sphere beside the real one, a gyroid ball and a heart. Middle, merging metaballs and a dented ball. Right, a Mandelbulb, a Menger sponge and a Sierpinski tetrahedron.

<img src="../images/changelog/torture-blob.png" width="720" alt="Torture test, 0.18 and 0.19">

**Torture test, 0.18 and 0.19.** Whole frame and an enlarged crop of the new metaball cluster.

### alpha 0.18 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.18) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.18/CHANGELOG.md)

Turned and pushed solids: lathes that spin a profile of lines and curves around an axis, traced exactly, and extrusions and sweeps that push outlines back into solids or carry them along a path.

<img src="../images/changelog/lathe-extrusion.png" width="720" alt="Lathes, extrusions and sweeps">

**Lathes, extrusions and sweeps.** Left, chess pieces, a glass goblet, a vase and a partial lathe. Right, a tapered star, a twisted column, a beveled frame with a hole, a spring, a zigzag rail and a closed figure-eight tube.

<img src="../images/changelog/torture-lathe.png" width="720" alt="Torture test, 0.17 and 0.18">

**Torture test, 0.17 and 0.18.** Whole frame and a full-size crop of the new front row.

### alpha 0.17 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.17) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.17/CHANGELOG.md)

Curved surfaces: Bézier patches and B-spline and NURBS surfaces, traced exactly rather than cut into triangles, and the Utah teapot as Martin Newell's own 32 patches, now the teapot in the torture test.

<img src="../images/changelog/bezier-teapot.png" width="720" alt="Mesh against patches">

**Mesh against patches.** The teapot's lid rim and spout as 6,320 triangles and as 32 Bézier patches, then the spout's lip enlarged: the facets and jagged silhouette are gone.

<img src="../images/changelog/torture-patches.png" width="720" alt="Torture test, 0.16 and 0.17">

**Torture test, 0.16 and 0.17.** Whole frame and a full-size crop with the patch teapot.

<img src="images/a0.17-patches_test.png" width="360" alt="patches_test">

**patches_test.** The patch teapot beside the mesh teapot in the same pose and material.

<img src="images/a0.17-nurbs_test.png" width="360" alt="nurbs_test">

**nurbs_test.** A NURBS torus beside the exact torus, and a waved bicubic sheet with an image texture and a noise bump.

### alpha 0.16 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.16) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.16/CHANGELOG.md)

More shapes, and letters: tori, discs and annuli, paraboloids, hyperboloids, superquadrics and rounded boxes, and a text object that sets a string in a TrueType font and extrudes it into a closed, beveled solid. Plus a lint test for the Windows min/max mistake, and the full-size torture image rendered with the adaptive sampler.

<img src="../images/changelog/shapes-text.png" width="720" alt="New shapes and text">

**New shapes and text.** Left, a torus, rounded boxes, a paraboloid bowl, a hyperboloid, a superquadric star and an annulus. Right, text in Lato Bold, extruded and beveled, and CSG carved into a slab.

<img src="../images/changelog/torture-shapes-text.png" width="720" alt="Torture test, 0.15 and 0.16">

**Torture test, 0.15 and 0.16.** The 5×5 stratified render against the adaptive one, whole frame and a full-size crop: the gold torus and RAY letters, and far less grain.

### alpha 0.15 (2026-11-21)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.15) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.15/CHANGELOG.md)

Textures everywhere: every number and color of a material, a bump map's depth and strength, and a light's tint and intensity can be a texture read where it shades, so glass can be frosted in places, a mirror polished in patches and sunlight broken by cloud shadows; and glass whose absorption is a texture adds it up along the path inside, coloring it from within.

<img src="../images/changelog/maps-volumes.png" width="720" alt="Maps and volumes">

**Maps and volumes.** Top, the maps test with constants and with texture-driven roughness, transparency, index and a light tinted by a 3D texture at the lit point. Middle, the volume test: glass absorbing evenly, then by a solid texture marched along the path inside. Bottom, the torture test at 0.14 and 0.15.

<img src="images/a0.15-maps_test.png" width="360" alt="maps_test">

**maps_test.** Roughness, transparency and index of refraction driven by textures, and a light colored by a 3D texture.

<img src="images/a0.15-volume_test.png" width="360" alt="volume_test">

**volume_test.** Art glass, smoky quartz, amber and veins floating in a clear block.

### alpha 0.14.1 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.14.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.14.1/CHANGELOG.md)

Faster tests and measured bounce light: the full suite drops from 89 s to 42 s (Release) and 263 s to 139 s (Debug); a sweep of bounce light from 1 to 64 rays per object sets the bounce test at 9; and a hemisphere test at the same rays per point for contrast.

<img src="../images/changelog/bounce-sweep.png" width="720" alt="Bounce light from 1 to 64 rays per object">

**Bounce light from 1 to 64 rays per object.** The bounce test at 1, 4, 9, 16, 25, 36, 49 and 64 rays per object, each labelled with its noise against a 256-ray reference. Noise halves with every fourfold increase in rays; 9 is where the grain stops showing at test size.

<img src="../images/changelog/bounce-rays.png" width="720" alt="Old, new and hemisphere">

**Old, new and hemisphere.** The old 2 rays per object, the new 9, and the hemisphere method at the same 54 rays a point, which is about 3.4 times smoother in this closed room for twice the CPU.

<img src="images/a0.14.1-bounce_hemisphere_test.png" width="360" alt="bounce_hemisphere_test">

**bounce_hemisphere_test.** The bounce room with the hemisphere method, kept as a reference render for contrast.

### alpha 0.14 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.14) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.14/CHANGELOG.md)

Natural materials and shaped light: a library of thirty-one stones, woods, gems and metals that a scene pulls in by name and then changes, cellular and caustics textures, beam profiles that shape a spot light like real fixtures with lenses, distance attenuation, and filters a light shines through, projecting slides, gobos and caustics.

<img src="../images/changelog/presets-lights.png" width="720" alt="Beam profiles, filters and caustics">

**Beam profiles, filters and caustics.** Top, six spots with the old smoothstep edge, then smoothstep, linear, cosine, gaussian, fresnel and a table profile, a projected slide and an attenuated light. Middle, the underwater scene without and with caustics projected from the sun through the haze. Bottom, the torture test at 0.13 and 0.14: malachite cone and dappled light on the teapot.

<img src="images/a0.14-underwater_test.png" width="360" alt="underwater_test">

**underwater_test.** Blue-green haze, a sandy floor and caustic light rippling over everything.

<img src="images/a0.14-materials_test.png" width="360" alt="materials_test">

**materials_test.** All thirty-one presets: marbles, granites, slate, sandstone, woods, jade, amber, obsidian, malachite, lapis, brushed metals, rust and terracotta.

<img src="images/a0.14-projector_test.png" width="360" alt="projector_test">

**projector_test.** Beam profiles side by side, a slide projected by a spot, and distance attenuation.

### alpha 0.13 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.13) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.13/CHANGELOG.md)

Light between surfaces, and air: matte surfaces gather light bounced off the objects near them (rays aimed at each nearby object, no cache), so colors bleed and shadows get fill light; and a haze that far things fade into dims light on its way to a surface, the same everywhere or lying low as ground mist.

<img src="../images/changelog/bounce-haze.png" width="720" alt="Bounce light and haze">

**Bounce light and haze.** Top, a red and green room without and with one bounce: the box and ball pick up red and green, the ceiling and shadows fill in. Middle, the haze test clear and with ground mist. Bottom, the torture test at 0.12.1 and 0.13.

<img src="../images/changelog/bounce-methods.png" width="720" alt="Two ways to gather">

**Two ways to gather.** No indirect light, rays aimed at nearby objects (the default), and rays spread over the half above each point.

<img src="images/a0.13-bounce_test.png" width="360" alt="bounce_test">

**bounce_test.** A red and green room lit by one light, one bounce.

<img src="images/a0.13-haze_test.png" width="360" alt="haze_test">

**haze_test.** Columns fading into haze, with a mist lying low over the floor.

### alpha 0.12.1 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.12.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.12.1/CHANGELOG.md)

Smoother spectral dispersion: a pixel's samples now take one each of as many wavelength strata, shuffled per pixel, instead of wavelengths tied to where each sample falls in the pixel. 21% less error at 4 rays a pixel and 27% less at 64. Plus the first screenshot of ray-editor.

<img src="../images/changelog/spectral-strata.png" width="720" alt="Stratified wavelengths">

**Stratified wavelengths.** The prism test at 4 and 64 rays a pixel and the torture test's prism, 0.11.1 against 0.12.1. At 64 rays the bars spread into smooth overlapping spectra; at 4 rays they are still grainy, but less so.

### alpha 0.12 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.12) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.12/CHANGELOG.md)

A cross-platform scene editor, ray-editor, built on wxWidgets for Windows, Linux and macOS: a scene tree, typed property grids and JSON editing checked by the scene's own reader, a shaded OpenGL view with a wireframe overlay and click-to-pick, and a Render button that ray-traces the current view progressively in place.

<img src="images/a0.12-editor.png" width="720" alt="ray-editor on Linux">

**ray-editor on Linux.** The textured Utah teapot after pressing Render: the ray-traced view drawn over the OpenGL preview, with the scene tree on the left and the settings' property grid on the right.

### alpha 0.11.1 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.11.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.11.1/CHANGELOG.md)

Rainbows and lean meshes: dispersion can be traced wavelength by wavelength, so glass and a chromatic lens smear colors into a continuous rainbow instead of three bars, and meshes keep their faces as indices in one geometry every thread shares, so a large model costs its memory once (Benchy at 16 threads: 4.3 GB down to 0.8 GB).

<img src="../images/changelog/spectral.png" width="720" alt="RGB against spectral dispersion">

**RGB against spectral dispersion.** Top, the prism test at 64 rays a pixel; middle, an enlarged crop of the chromatic lens test; bottom, the torture test's prism at full size. Left, three color bars; right, four wavelengths a split weighted by the CIE curves.

### alpha 0.11 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.11) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.11/CHANGELOG.md)

Models and prints: meshes load STL (binary, ASCII and colored) and OBJ files into the scene and its archive, with 3DBenchy as the sample; a layer-lines texture makes them look 3D-printed; the mesh tree is built by the surface area heuristic and walked nearest first; and the scene editor can edit, add, delete and import anything as JSON.

<img src="../images/changelog/models-layers.png" width="720" alt="Models and layer lines">

**Models and layer lines.** Top, Benchy's bow plain and with 0.1 mm layer lines as both color and bump map. Bottom, the torture test before and after: a printed Benchy and an OBJ ring colored per face.

<img src="images/a0.11-benchy_test.png" width="360" alt="benchy_test">

**benchy_test.** 3DBenchy (225,706 corners) in orange PLA with layer lines.

<img src="images/a0.11-models_test.png" width="360" alt="models_test">

**models_test.** Colored STL in both informal conventions, and an OBJ model.

### alpha 0.10 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.10) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.10/CHANGELOG.md)

Solids and spectra: constructive solid geometry, which makes lens blanks, bowls and drilled dice from spheres, boxes, cylinders, cones and meshes, and glass that splits light into colors by its Abbe number. Plus a sample clamp that takes the bright specks out of rough glass and area lights.

<img src="../images/changelog/csg-dispersion.png" width="720" alt="CSG, dispersion and the clamp">

**CSG, dispersion and the clamp.** Top, the prism test without and with its Abbe number: color fringes on everything seen through the flint glass. Middle, the torture test at 0.9 and 0.10, with the new prism. Bottom, the frosted ball without and with the clamp: the white specks are gone.

<img src="images/a0.10-csg_test.png" width="360" alt="csg_test">

**csg_test.** A glass lens blank, a bowl blue outside and white inside, a die with drilled pips, and a hammered capsule.

<img src="images/a0.10-prism_test.png" width="360" alt="prism_test">

**prism_test.** A flint prism and ball (index 1.62, Abbe number 20) before white bars.

### alpha 0.9 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.9) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.9/CHANGELOG.md)

Light and sky: spot lights with soft edges, directional sunlight whose shadows blur with distance, and environment maps, a sky gradient or an HDR picture of the surroundings that shows behind the scene, in mirrors and through glass, and can light it too.

<img src="../images/changelog/lights-environment.png" width="720" alt="Spot lights, sunlight and the sky">

**Spot lights, sunlight and the sky.** Top, point lights against spot lights and a soft sun: pools of light with hard and soft edges and long shadows blurring away from the posts. Middle, a flat background against the HDR sky: clouds in the mirror ball, the sky bent through the glass, the floor lit by the sky and darker under each ball. Bottom, the torture test at 0.8 and 0.9.

<img src="../images/lights.png" width="360" alt="lights_test">

**lights_test.** Spot lights with hard and soft edges and a sun with an angular size.

<img src="../images/environment.png" width="360" alt="environment_test">

**environment_test.** A generated HDR sky in reflections, through glass, and lighting the floor.

### alpha 0.8 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.8) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.8/CHANGELOG.md)

Surface detail: bump and normal maps that tilt the shading normal so surfaces look dented, grooved or rough while their shapes stay smooth, and PNG image textures of every kind, read by Ray's own decoder.

<img src="../images/changelog/bump-maps.png" width="720" alt="Bump and normal maps">

**Bump and normal maps.** Above, the new bump test without and with its bump maps: a hammered copper ball, an orange with its peel, a box embossed with bricks, and the floor's grain. Below, the torture test: the gold tube is hammered and the box behind the teapot is bricks, a PNG texture with a PNG normal map.

<img src="images/a0.8-bump_test.png" width="360" alt="bump_test">

**bump_test.** Height maps from solid noise and from a 16-bit PNG, and a tangent-space normal map.

### alpha 0.7 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.7) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.7/CHANGELOG.md)

Softness: frosted glass and brushed mirrors, and area lights that cast soft shadows, all picking their directions and points from where each ray falls in its pixel, so a stratified sampler smooths them and every render is the same each time.

<img src="../images/changelog/soft-lights.png" width="720" alt="Rough glass, brushed mirrors, area lights">

**Rough glass, brushed mirrors, area lights.** Above, the soft test with smooth surfaces and point lights, then as it is now: frosted panes blur the stripes behind them, the gold ball's reflection is brushed, and the shadows soften at their edges. Below, the torture test: a frosted glass ball, a brushed gold tube, and softer shadows.

<img src="../images/soft.png" width="360" alt="soft_test">

**soft_test.** Glass panes at three roughnesses, a brushed gold ball, and shadows from sphere and rectangle lights.

### alpha 0.6 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.6) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.6/CHANGELOG.md)

Solid noise textures (marble, wood, and noise for granite and stone) and glass that absorbs light by how far it travels inside, shown in a new test scene and worked into the torture test.

<img src="../images/changelog/torture-materials.png" width="720" alt="Torture test materials">

**Torture test materials.** Before: a copper teapot, a thin black frame, a flat green cube. After: polished white marble with gray veins, a wooden frame, and a cube that is deeper green where light crosses more glass.

<img src="../images/changelog/absorption.png" width="720" alt="Absorbing glass">

**Absorbing glass.** Left, the old flat tint: three slabs 0.15, 0.5 and 1.2 thick, all the same green. Right, Beer–Lambert absorption: the thin slab is pale, the thick one dark, and the amber ball deepest through its middle.

<img src="../images/solid_textures.png" width="360" alt="solid_textures_test">

**solid_textures_test.** White and green marble, a wooden log and floor, a granite wall, the glass slabs and the amber ball.

### alpha 0.5 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.5) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.5/CHANGELOG.md)

Faster: plain value types for vectors and colors, a bounding volume hierarchy over the scene, shadow rays that stop at the first hit, and lens tables worked out once and saved with the scene. Every render is byte for byte what it was. Plus the adaptive sampler.

*No picture changed: this release made the same images faster. The full-size torture test takes about a minute on a Release build.*

### alpha 0.4.1 (2026-11-20)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.4.1) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.4.1/CHANGELOG.md)

Real lenses cast blocked rays again, so lens renders have almost no grain from the lens.

<img src="../images/changelog/recast.png" width="720" alt="Casting blocked rays again">

**Casting blocked rays again.** lens_test, the torture test, and a full-size crop of it. On a plain gray background the difference between neighboring pixels falls from 0.022 to 0.002.

### alpha 0.4 (2026-11-19)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.4) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.4/CHANGELOG.md)

New shapes and a new way to share out the work: cylinders, cones and boxes; meshes with a bounding volume hierarchy; a torture test of everything through a real lens; PNG and high dynamic range output; and tasks that pull tiles of the image.

<img src="../images/changelog/exit-pupil.png" width="720" alt="Exit-pupil lens sampling">

**Exit-pupil lens sampling.** lens_test, chromatic_test, the torture test and a full-size crop: rays aimed only where the lens lets light through. lens_test is about 37% smoother and the torture test about 27%, with the same brightness.

<img src="images/a0.4-primitives.png" width="360" alt="primitives_test">

**primitives_test.** A capped cylinder, an open tube, a cone, a textured truncated cone, a textured cube and a glass box.

### alpha 0.3 (2026-11-19)

[Code at this tag](https://github.com/jnaujok/Ray/tree/2026-alpha-0.3) · [Changelog](https://github.com/jnaujok/Ray/blob/2026-alpha-0.3/CHANGELOG.md)

The ray tracing resumed: a corrected camera, anti-aliasing, color models, real lenses with chromatic aberration, meshes and the Utah teapot, textures, corrected materials, and scenes saved as JSON inside resource archives.

<img src="../images/changelog/camera-fix.png" width="360" alt="The camera fix">

**The camera fix.** Before: axis_test's spheres sheared into ellipses, xxx mirrored, reflect_me smeared. After: round spheres, the right way round.

<img src="../images/changelog/material-fixes.png" width="360" alt="Material fixes">

**Material fixes.** Before: the 1997 refraction and no specular highlight on the teapot. After: Snell's law, glass at index 1.5, and the highlight.

<img src="../images/lens.png" width="360" alt="Real lenses">

**Real lenses.** scan_test through a pinhole, and through a double Gauss 50 mm at f/2 focused on the glass sphere.

<img src="../images/textures.png" width="360" alt="Textures">

**Textures.** A checkered floor, an image on a wall and a sphere, and a solid checker sphere.

<img src="../images/teapot_textured.png" width="360" alt="The Utah teapot">

**The Utah teapot.** Spherically UV-mapped with an image texture.

<img src="../images/gallery.png" width="720" alt="The sample scenes">

**The sample scenes.** Anti-aliased renders of six sample scenes, the Utah teapot among them, after the camera and material fixes.

### 0.2.0 (2026-11-19)

[Code at this tag](https://github.com/jnaujok/Ray/tree/v0.2.0) · [Changelog](https://github.com/jnaujok/Ray/blob/v0.2.0/CHANGELOG.md)

Where it started: the 1997 code building again on Windows, Linux and macOS on top of IASLib, with the ray tracing logic unchanged. These are the pictures it made.

<img src="images/v0.2-gallery.png" width="720" alt="The 1997 renders">

**The 1997 renders.** Six sample scenes as the original code drew them, with its sheared camera and 1997 refraction.

<img src="images/v0.2-scan_test.png" width="360" alt="scan_test, 1997">

**scan_test, 1997.** Reflective and transparent spheres over a plane. Its glass sphere had an index of 1.0, which looked like glass only because of a refraction bug fixed in alpha 0.3.

## Coming releases

| Version | Plan | State |
|---|---|---|
| alpha 0.29.13 | A gallery page for each version, chosen from a menu, so the gallery loads quickly | Planned |
| alpha 0.30 | Animation, and engine status in the master | Planned |
| alpha 0.31 | The editor: dragging objects in the view, and adding csgs, meshes and text from the menus | Planned |
| alpha 0.32 | Uneven volumes (smoke and clouds), and a Tranquility Base showcase scene | Planned |
| alpha 0.33 | Real caustics by photon mapping, and subsurface scattering | Planned |
| alpha 0.33.1 | The classic test models (Stanford bunny, dragon, Buddha, Lucy, teapot, Nefertiti and more) matched to their scanned originals, the Cornell box tests with the caustic, and the Naujok box | Planned |
| alpha 0.33.2 | Scenes from McGuire's Computer Graphics Archive (Sponza, San Miguel, Bistro, the breakfast room and more) rendered at 2K for the gallery | Planned |
| alpha 0.34 | An optional path-tracing integrator and SIMD traversal of the scene's hierarchy | Planned |
| alpha 0.34.1 | An XPBD cloth solver: compliant constraints and dihedral bending, so cloth bunches into folds | Planned |
| alpha 0.35 | The 1963 console's panels and the control room revamp, from Tony Farrell's research | Planned |
| alpha 0.36.1–0.36.5 | Ray-UE: Ray as an offline render pass in Unreal Engine 5's Movie Render Queue, in five steps | Planned |
