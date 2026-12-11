#!/bin/sh
# Downloads the classic test models the classic_*.ray scenes read into
# models/classic/ (not in git: their licenses don't fit the repository's).
#
#   Stanford bunny, dragon, Happy Buddha, armadillo and Lucy
#     The Stanford 3D Scanning Repository, https://graphics.stanford.edu/data/3Dscanrep/
#     Stanford University Computer Graphics Laboratory; free for research and
#     other non-commercial uses, with credit.
#   Spot the cow
#     Keenan Crane, https://www.cs.cmu.edu/~kmcrane/Projects/ModelRepository/ (CC0)
#   The bust of Nefertiti
#     The Neues Museum's 2008 scan (TrigonArt, for the Gipsformerei's replica),
#     https://www.smb.museum/ (the bust of Nefertiti, the replica), as an OBJ:
#     Staatliche Museen zu Berlin, CC BY-NC-SA 3.0 DE. A 234 MB download.
#   The Revit sample house
#     Autodesk's Revit sample project (rac_basic_sample_project), which ships
#     inside Revit; as glTF from e-verse's collection of famous sample models,
#     https://github.com/EverseDevelopment/3DModelsFamousSamples
#
# Run from the repository root: sh tools/fetch_classic_models.sh [--lucy]
# Lucy (a 325 MB download, 28 million triangles) only with --lucy.
set -eu

dest=models/classic
mkdir -p "$dest"
cd "$dest"

fetch() {
    # fetch URL FILE: download URL to FILE unless it is there already.
    if [ ! -s "$2" ]; then
        echo "fetching $2"
        curl -fL --retry 8 --retry-all-errors --retry-delay 5 -C - -o "$2.part" "$1"
        mv "$2.part" "$2"
    fi
}

stanford=https://graphics.stanford.edu/pub/3Dscanrep

fetch "$stanford/bunny.tar.gz" bunny.tar.gz
[ -s bunny.ply ] || { tar xzf bunny.tar.gz bunny/reconstruction/bun_zipper.ply && mv bunny/reconstruction/bun_zipper.ply bunny.ply && rm -rf bunny; }

fetch "$stanford/dragon/dragon_recon.tar.gz" dragon_recon.tar.gz
[ -s dragon.ply ] || { tar xzf dragon_recon.tar.gz dragon_recon/dragon_vrip.ply && mv dragon_recon/dragon_vrip.ply dragon.ply && rm -rf dragon_recon; }

fetch "$stanford/happy/happy_recon.tar.gz" happy_recon.tar.gz
[ -s happy.ply ] || { tar xzf happy_recon.tar.gz happy_recon/happy_vrip.ply && mv happy_recon/happy_vrip.ply happy.ply && rm -rf happy_recon; }

fetch "$stanford/armadillo/Armadillo.ply.gz" Armadillo.ply.gz
[ -s armadillo.ply ] || gunzip -c Armadillo.ply.gz > armadillo.ply

fetch https://www.cs.cmu.edu/~kmcrane/Projects/ModelRepository/spot.zip spot.zip
[ -s spot.obj ] || { unzip -o -j -q spot.zip 'spot/spot_triangulated.obj' && mv spot_triangulated.obj spot.obj; }

fetch https://www.smb.museum/fileadmin/website/Museen_und_Sammlungen/Aegyptisches_Museum_Papyrussammlung/02_Sammeln_Forschen/Sammlung/Nofretete/Scan/Nofretete_3D_Modell.zip nefertiti.zip
if [ ! -s nefertiti.obj ]; then
    obj=$(unzip -Z1 nefertiti.zip | grep -i '\.obj$' | head -1)
    unzip -o -j -q nefertiti.zip "$obj" && mv "$(basename "$obj")" nefertiti.obj
fi

fetch https://s3.amazonaws.com/everse.assets/common3dmodels/GLTF/RevitHouse.gltf revit_house.gltf

if [ "${1:-}" = "--lucy" ]; then
    fetch https://graphics.stanford.edu/data/3Dscanrep/lucy.tar.gz lucy.tar.gz
    [ -s lucy.ply ] || { tar xzf lucy.tar.gz && [ -s lucy.ply ]; }
fi
ls -l
