# Cameras, lenses and film

Ray's camera starts as a perfect pinhole: everything sharp, colors as they are. From there it can
be a real camera: light traced through the glass of a real lens, onto a film stock, a camera tube
or a digital sensor. This guide goes from framing a shot to developing it. Every field is in the
camera section of the scene reference, [`scenes/README.md`](../../scenes/README.md#the-json-format-version-3).

## Framing the shot

```json
"camera": {
    "position": [0, 2.2, -8.5],
    "lookAt": [0, 0.8, 0],
    "up": [0, 1, 0],
    "verticalAngle": 32
}
```

The camera stands at `position` and looks at `lookAt`, the middle of the picture. `up` is the way
the picture's top edge faces, and `verticalAngle` is the field of view from top to bottom in
degrees. The width follows from the image's shape, so pixels stay square. A smaller angle zooms
in.

The quickest way to frame a shot is in `ray-editor`: orbit the view until it looks right, then
choose *View > Set Scene Camera to This View* (see [The editor](editor.md)).

A `"projection": "equirectangular"` camera renders the whole surroundings as a panorama, twice as
wide as it is tall. That's useful for making an environment map from a scene.

## A real lens

Give the camera a `lens`, and rays start on the film and are traced back through each glass
surface into the scene. Depth of field, vignetting, distortion and the lens's own aberrations all
come from the glass, not from a blur filter:

```json
"lens": { "prescription": "double-gauss-50mm", "fNumber": 2.1, "focusDistance": 6.1, "blades": 6 }
```

<img src="images/lens.png" alt="The tour scene through a 50 mm lens at f/2.1 on Kodachrome 25: the red block sharp, the cube, cylinder and glass ball behind it softly out of focus" width="720">

*[`scenes/lens.ray`](scenes/lens.ray): the tour scene through the 50 mm double Gauss at f/2.1,
focused on the red block, on Kodachrome 25. About 3 minutes on 16 threads.*

- **`prescription`** picks a built-in lens. `focalLength` sets a zoom lens's focal length
  (`zoom-35-70mm`).
- **`fNumber`** is the aperture. Ray refuses one wider than the lens opens, and says how wide it
  goes.
- **`focusDistance`** is where it focuses, in scene units from the front of the lens. Without it,
  the lens focuses on `lookAt`.
- **`sensorWidth`** is the film's width in mm (36, full frame, by default). With the focal length
  it sets the field of view, so `verticalAngle` isn't used.
- **`millimetersPerUnit`** says how big a scene unit is (1000: scene units are meters).
- **`blades`** gives the iris straight blades, so out-of-focus highlights become polygons when the
  lens is stopped down.

A lens needs many evenly spread rays a pixel, since each ray takes its own path through the glass:
use a stratified sampler (`"sampler": { "type": "stratified", "grid": 8 }`). When `raythrower`
starts it describes the lens: its focal length, f-number, how far the film sits behind it, and
how far the focus spreads by color.

**The lenses.** Besides the double Gauss and the zoom, Ray has the Zeiss lenses the Apollo
astronauts carried (`biogon-38mm`, `biogon-60mm`, `planar-80mm`, `sonnar-250mm`, …) and historic
lenses from 1840 on: the Petzval portrait lens (`petzval-portrait`), cinema lenses
(`speed-panchro-50mm`, `super-baltar-50mm`, `k35-55mm`, the `planar-50mm-f0.7` of *Barry Lyndon*),
the Leica `summicron-35mm` and `noctilux-50mm-f0.95`, the Soviet `helios-44-2-58mm` with its
swirling bokeh, view camera lenses, and the plastic lenses of Polaroid cameras. A lens can also be
your own, given surface by surface (`surfaces`).

**More from the glass:**

- `coating` (`"uncoated"`, `"single"`, `"multi"`) and `ghosts` make the glass reflect, so bright
  lights throw ghost images across the frame; `flare` traces lens flare from the lights.
- `attachment` puts an anamorphic adapter in front (`"kowa-anamorphic-2x"`), for widescreen
  squeeze, oval bokeh and the anamorphic's streaks.
- `movements` (rise, shift, tilt, swing) are a view camera's: tilt the lens forward to lay the
  plane of focus along the ground.

`lensElements` objects draw a lens's glass as a cut-away diagram in a scene. Ray's own lens
diagrams are made that way.

## Camera bodies

A `body` loads a whole camera: its lens, its film format and its medium. One line gives you an
Apollo Hasselblad or a 1950s television camera:

```json
"camera": { "position": [0, 1.6, -5], "lookAt": [0, 1, 0], "body": "leica-m3" }
```

There are the Apollo Hasselblads (`hasselblad-hec`, `hasselblad-hdc` with its Réseau crosses,
`hasselblad-lswc`), the Mitchell BNC cine camera (and the *Barry Lyndon* one), the Leica M3, the
Nikon F2, 4×5 and 8×10 view cameras, a Giroux daguerreotype camera of 1839, a studio image
orthicon and the BBC's Pye Mk III, and four Polaroid cameras. Anything you give the camera
yourself (a different lens, a film stock) replaces the body's.

## Color: from light to pixels

A camera's `colorModel` turns the light that was traced into the image's colors. The simple ones:

| Model | What it does |
|-------|--------------|
| `clip` | Clips each channel at 1, unencoded (the 1997 look, and the default) |
| `srgb` | Clips, then encodes for the screen. A good plain choice |
| `gamma` | Clips, then encodes with a gamma (2.2 by default) |
| `reinhard` | Rolls highlights off instead of clipping them: `{ "type": "reinhard", "exposure": 1 }` |
| `hdr` | Keeps every brightness for a `--hdr` or `--exr` file, to grade elsewhere |

`raythrower --color reinhard:exposure=1.5` tries one without changing the scene.

## Film

The `film` model develops the picture as a real film stock would: each layer exposed by the colors
it's sensitive to, its characteristic curve, grain, and the glow of light spreading in the
emulsion:

```json
"colorModel": { "type": "film", "stock": "kodachrome-25", "shutter": 0.04, "fStop": 16 }
```

The exposure follows the "sunny 16" rule: at f/16 and a shutter of 1/ISO seconds, a mid gray
(0.18) comes out the stock's mid gray. Here that's 1/25 s for Kodachrome 25. The film's `fStop`
sets the exposure even with a real lens, whose own f-number only changes the depth of field.

The stocks include slide films (`ektachrome-ms`, the Apollo film, `kodachrome-25`, `velvia-50`),
black and white (`tri-x`, `panatomic-x`, `super-xx`), three-strip `technicolor`, 19th-century plates
(`daguerreotype`, `collodion`, `tintype`, `ambrotype`) and Polaroid films (`polacolor`, `sx-70`).
Film settings cover the print's dye layers, push and pull development, pre-flashing, printer
lights, bleach bypass and cross-processing. `raythrower --film` changes them for one render, and
the editor's *Render > Film and Lab* sets them in a dialog.

## Camera tubes and sensors

- **`tube`** is a 1950s or 60s television camera: an `image-orthicon` with dark halos round bright
  areas, a `vidicon` with its lag, or a `plumbicon` with comet tails, on a monochrome screen of so
  many `lines`.
- **`sensor`** is a digital camera's `ccd` or `cmos` sensor behind a Bayer filter, with its noise,
  full well, blooming and demosaicing, exposed by `iso`, `shutter` and `fStop` like a film.

## Filters

`filters` go over or behind the lens: Kodak Wratten gelatins (`wratten-25`, a red for dramatic
black-and-white skies), Schott glasses, neutral density, conversion filters, a star cross-screen,
a diffusion filter and a polarizer that takes the glare off water and darkens a blue sky:

```json
"filters": [ { "filter": "wratten-25" }, { "filter": "polarizer", "angle": 90 } ]
```

Ray opens up for a filter's factor as a photographer would (`filterCompensation`), and
`whiteBalance` balances the picture for a light (`"tungsten"`, or a temperature in kelvin).

## Effects on the finished image

Three camera settings work on the whole image once it is traced:

- **`denoise`** smooths the grain of too few rays a pixel, keeping edges sharp:
  `{ "strength": 1 }` (Ray's own), or `"method": "oidn"` or `"optix"` where the build has them.
- **`bloom`** spreads the brightest light into a soft glow: `{ "strength": 0.1 }`.
- **`clamp`** limits how bright any one ray can be, which removes lone bright specks ("fireflies")
  at the cost of a little of the brightest highlights. 1.5 to 2 is usual.

## Motion

The camera's `move` blurs the whole picture while the shutter is open. Its `keys` animate it from
frame to frame, smoothly by default, with `ease` to slow to a stop at a key. See
[Writing scenes](scenes.md#motion-and-animation).
