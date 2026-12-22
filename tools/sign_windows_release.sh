#!/bin/sh
# Signs a release's Windows files on pico-dev (1.0.0), as HarvestWave, LLC, with Microsoft's
# Trusted Signing service through Jeffrey's signing script and Azure sign-in, which stay on
# pico-dev: nothing secret goes to GitHub.
#
#   tools/sign_windows_release.sh <tag> [--publish]   # a draft release made by release.yml
#   tools/sign_windows_release.sh --run <run id> <dir>  # a dry run's files, into <dir>; uploads nothing
#
# For each Windows build (windows-x86_64, windows-x86_64-cuda) it signs Ray's own programs in the
# zip (raythrower.exe, rayengine.exe, ray-editor.exe), zips it again, and builds the installer
# again from the signed folder with NSIS (packaging/windows/ray.nsi, which signs the installer and
# the uninstaller it writes as they are made). In the Unreal plugin zips it signs RayCore.dll (the
# other DLLs are Intel's). Then it makes each changed file's .sha256 again and, for a release,
# SHA256SUMS.txt, uploads them over the unsigned ones, and with --publish takes the release out of
# draft. Every signature is checked with jsign before anything is uploaded.
#
# Needs: ~/secrets/microsoft-sign.sh (and `az login --use-device-code` if its sign-in has
# expired), java, and NSIS; makensis from Ubuntu's package unpacked into ~/.local/opt/nsis works
# without root:  apt-get download nsis nsis-common && for f in nsis*.deb; do dpkg -x $f ~/.local/opt/nsis; done
set -eu

SIGNER=${RAY_SIGNER:-$HOME/secrets/microsoft-sign.sh}
APP_NAME="Ray"
APP_URL="https://github.com/jnaujok/Ray"
REPO=jnaujok/Ray
ROOT=$(cd "$(dirname "$0")/.." && pwd)
JSIGN=$(ls "$HOME"/.local/share/jsign/jsign-*.jar 2> /dev/null | tail -1)

if command -v makensis > /dev/null; then
    MAKENSIS=makensis
elif [ -x "$HOME/.local/opt/nsis/usr/bin/makensis" ]; then
    MAKENSIS="$HOME/.local/opt/nsis/usr/bin/makensis"
    export NSISDIR="$HOME/.local/opt/nsis/usr/share/nsis"
else
    echo "sign: no makensis (see the top of $0)" >&2; exit 1
fi
[ -x "$SIGNER" ] || { echo "sign: no signing script at $SIGNER" >&2; exit 1; }

MODE=release PUBLISH=0
if [ "${1:-}" = "--run" ]; then
    MODE=run RUN=$2 WORK=$3
    mkdir -p "$WORK"
else
    TAG=${1:?usage: $0 <tag> [--publish] | --run <run id> <dir>}
    [ "${2:-}" = "--publish" ] && PUBLISH=1
    WORK=$(mktemp -d "${TMPDIR:-/tmp}/ray-sign-XXXXXX")
fi
WORK=$(cd "$WORK" && pwd)
DIST=$WORK/dist
mkdir -p "$DIST"

# One file in place, as the installer's hooks call it. The signing script's own output (which
# names the signing account) stays out of the release log.
SIGN_ONE=$WORK/sign-one.sh
cat > "$SIGN_ONE" << EOF
#!/bin/sh
"$SIGNER" "$APP_NAME" "$APP_URL" "\$@" > "$WORK/sign.log" 2>&1 || { tail -1 "$WORK/sign.log" >&2; exit 1; }
EOF
chmod +x "$SIGN_ONE"

signed() {  # jsign extracts a signed file's signature (to FILE.sig.pem); its signer must be HarvestWave
    [ -z "$JSIGN" ] && return 0
    java -jar "$JSIGN" extract --format PEM "$1" > /dev/null 2>&1 \
        && openssl pkcs7 -in "$1.sig.pem" -print_certs -noout 2> /dev/null | grep -q '^subject=.*HarvestWave' \
        || { rm -f "$1.sig.pem"; echo "sign: $1 is not signed by HarvestWave" >&2; exit 1; }
    rm -f "$1.sig.pem"
}

echo "fetching the Windows files"
if [ "$MODE" = run ]; then
    for A in release-windows-x86_64 release-windows-x86_64-cuda release-unreal-plugin; do
        gh run download "$RUN" -R "$REPO" -n "$A" -D "$DIST"
    done
else
    gh release download "$TAG" -R "$REPO" -D "$DIST" --clobber \
        -p '*-windows-x86_64*.zip' -p '*-windows-x86_64*-setup.exe' -p '*-unreal-*.zip' -p 'SHA256SUMS.txt'
fi

CHANGED=""
for ZIP in "$DIST"/*-windows-x86_64.zip "$DIST"/*-windows-x86_64-cuda.zip; do
    [ -f "$ZIP" ] || continue
    NAME=$(basename "$ZIP" .zip)
    VERSION=$(echo "$NAME" | sed 's/^ray-//; s/-windows-x86_64.*//')
    echo "$NAME: signing its programs"
    rm -rf "$WORK/$NAME"
    (cd "$WORK" && unzip -q "$ZIP")
    for EXE in raythrower.exe rayengine.exe ray-editor.exe; do
        "$SIGN_ONE" "$WORK/$NAME/$EXE"
        signed "$WORK/$NAME/$EXE"
    done
    rm -f "$ZIP"
    (cd "$WORK" && zip -qr "$ZIP" "$NAME")
    echo "$NAME: the installer"
    "$MAKENSIS" -V2 -DVERSION="$VERSION" -DSRC="$WORK/$NAME" -DOUT="$DIST/$NAME-setup.exe" \
        -DSIGN="$SIGN_ONE" "$ROOT/packaging/windows/ray.nsi"
    signed "$DIST/$NAME-setup.exe"
    rm -rf "$WORK/$NAME"
    CHANGED="$CHANGED $ZIP $DIST/$NAME-setup.exe"
done

for ZIP in "$DIST"/*-unreal-plugin.zip "$DIST"/*-unreal-fab-*.zip; do
    [ -f "$ZIP" ] || continue
    ENTRY=$(unzip -Z1 "$ZIP" | grep 'RayCore/lib/Win64/RayCore\.dll$' || true)
    [ -n "$ENTRY" ] || continue
    echo "$(basename "$ZIP"): signing RayCore.dll"
    rm -rf "$WORK/plugin" && mkdir "$WORK/plugin"
    (cd "$WORK/plugin" && unzip -q "$ZIP" "$ENTRY" && "$SIGN_ONE" "$ENTRY" && zip -q "$ZIP" "$ENTRY")
    signed "$WORK/plugin/$ENTRY"
    rm -rf "$WORK/plugin"
    CHANGED="$CHANGED $ZIP"
done
[ -n "$CHANGED" ] || { echo "sign: no Windows files found" >&2; exit 1; }

for F in $CHANGED; do
    (cd "$DIST" && sha256sum "$(basename "$F")" > "$(basename "$F").sha256")
done

if [ "$MODE" = run ]; then
    echo "signed into $DIST:"; (cd "$DIST" && cat ./*.sha256)
    exit 0
fi

# SHA256SUMS.txt: the release's lines, with the signed files' new sums.
for F in $CHANGED; do
    B=$(basename "$F")
    # sha256sum on Windows writes "hash *name" (binary mode), elsewhere "hash  name".
    grep -v "^[0-9a-f]* [ *]$B\$" "$DIST/SHA256SUMS.txt" > "$WORK/sums" || true
    cat "$DIST/$B.sha256" >> "$WORK/sums"
    mv "$WORK/sums" "$DIST/SHA256SUMS.txt"
done
UPLOAD="$DIST/SHA256SUMS.txt"
for F in $CHANGED; do UPLOAD="$UPLOAD $F $F.sha256"; done
echo "uploading the signed files"
# shellcheck disable=SC2086
gh release upload "$TAG" -R "$REPO" --clobber $UPLOAD
if [ "$PUBLISH" = 1 ]; then
    gh release edit "$TAG" -R "$REPO" --draft=false
    echo "published $TAG"
fi
rm -rf "$WORK"
