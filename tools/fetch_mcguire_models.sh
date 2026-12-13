#!/bin/sh
# Downloads the scenes the mcguire_*.ray showcases read, from Morgan McGuire's
# Computer Graphics Archive, into models/mcguire/<name>/ (not in git: only Ray's
# renders of them go in the gallery).
#
#   Morgan McGuire, Computer Graphics Archive, July 2017
#   (https://casual-effects.com/data)
#
# Each scene keeps its own license and credit; tools/make_mcguire_scenes.py
# lists them, and the gallery shows them beside each render.
#
# Run from the repository root:
#   sh tools/fetch_mcguire_models.sh            every scene the showcases use
#   sh tools/fetch_mcguire_models.sh bmw sponza only the scenes named
# Then: python3 tools/make_mcguire_scenes.py   (converts them for Ray)
set -eu

base=https://casual-effects.com/g3d/data10
dest=models/mcguire
mkdir -p "$dest"

# name  archive path  zip file  [file on the server, when it differs]
scenes='
bmw            research/model/bmw             bmw.zip
breakfast_room research/model/breakfast_room  breakfast_room.zip
salle_de_bain  research/model/salle_de_bain   salle_de_bain.zip
living_room    research/model/living_room     living_room.zip
fireplace_room research/model/fireplace_room  fireplace_room.zip
sponza         common/model/crytek_sponza     sponza.zip
sports_car     research/model/sportsCar       sportsCar.zip
lpshead        research/model/lpshead         lpshead.zip
serapis        research/model/serapis         serapis.zip
erato          research/model/erato           erato.zip
mori_knob      common/model/mori_knob         mori_knob.zip
conference     research/model/conference      conference.zip
bedroom        research/model/bedroom         bedroom.zip
lost_empire    research/model/lost_empire     lost-empire.zip
sibenik        research/model/sibenik         sibenik.zip
hairball       research/model/hairball        hairball.zip
road_bike      research/model/roadBike        roadBike.zip
san_miguel     research/model/San_Miguel      San_Miguel.zip
bistro         research/model/bistro          Exterior.zip
bistro         research/model/bistro          Interior.zip
bistro         research/model/bistro          BuildingTextures.zip BuildingTextures
bistro         research/model/bistro          OtherTextures.zip OtherTextures
bistro         research/model/bistro          PropTextures.zip PropTextures
'

echo "$scenes" | while read -r name path zip remote; do
    [ -n "$name" ] || continue
    if [ $# -gt 0 ]; then
        case " $* " in *" $name "*) ;; *) continue ;; esac
    fi
    if [ ! -s "$dest/$zip.done" ]; then
        echo "fetching $name ($zip)"
        curl -fL --retry 8 --retry-all-errors --retry-delay 5 -C - -o "$dest/$zip.part" "$base/$path/${remote:-$zip}"
        mv "$dest/$zip.part" "$dest/$zip"
        echo ok > "$dest/$zip.done"
    fi
    # A scene in several zips (the Bistro) unzips each into a folder of the
    # zip's own name inside the scene's folder, as the archive asks.
    out="$dest/$name"
    if [ "$(echo "$scenes" | grep -c "^$name ")" -gt 1 ]; then
        out="$dest/$name/${zip%.zip}"
    fi
    if [ ! -s "$out/.unzipped" ]; then
        mkdir -p "$out"
        unzip -o -q "$dest/$zip" -d "$out"
        echo ok > "$out/.unzipped"
    fi
done
