#!/bin/sh
# Copies the release gallery (docs/gallery/index.html, gallery.css, gallery.js,
# the version pages in versions/ and every image they use, and anything in the
# untracked docs/gallery/large/) to Naujok.com's web
# volume, at https://naujok.com/jeff/ray/, and the brag gallery
# (docs/gallery/brag.html) at https://naujok.com/jeff/ray/brag/.
#
#     tools/publish_gallery_web.sh [ssh host]
#
# The site is the naujok-web deployment on the k3s cluster (Eratosthenes,
# cluster01, cluster02); its content volume is /var/www/html in the pod. The
# pages' ../images/... links (relative to the gallery folder, also in the
# version pages' data) are rewritten to docs-images/..., which holds
# the docs/images files it uses. Needs SSH to a cluster node with kubectl.
set -eu
HOST=${1:-eratosthenes.naujok.com}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/ray/brag" "$STAGE/ray/versions"
cp "$ROOT/docs/gallery/gallery.css" "$ROOT/docs/gallery/gallery.js" "$STAGE/ray/"
for page in "$ROOT"/docs/gallery/versions/*.html; do
    sed -e 's#\.\./images/#docs-images/#g' "$page" > "$STAGE/ray/versions/$(basename "$page")"
done
sed -e 's#\.\./images/#docs-images/#g' -e 's#href="brag\.html"#href="brag/"#g' \
    "$ROOT/docs/gallery/index.html" > "$STAGE/ray/index.html"
sed -e 's#\.\./images/#../docs-images/#g' -e 's#"images/#"../images/#g' -e 's#href="index\.html"#href="../"#g' \
    "$ROOT/docs/gallery/brag.html" > "$STAGE/ray/brag/index.html"
cat "$ROOT/docs/gallery/index.html" "$ROOT/docs/gallery/brag.html" "$ROOT"/docs/gallery/versions/*.html |
grep -oE "['\"](\.\./)?images/[^'\"]+['\"]" | tr -d "'\"" | sort -u |
while read -r path; do
    case "$path" in
        ../images/*) src="$ROOT/docs/${path#../}"; dst="$STAGE/ray/docs-images/${path#../images/}" ;;
        *)           src="$ROOT/docs/gallery/$path"; dst="$STAGE/ray/$path" ;;
    esac
    mkdir -p "$(dirname "$dst")"
    cp "$src" "$dst"
done
# Files too large for git (a lossless film), kept only on the machine that
# publishes, in docs/gallery/large/; the pages link them at images/large/.
if [ -d "$ROOT/docs/gallery/large" ]; then
    mkdir -p "$STAGE/ray/images/large"
    cp "$ROOT"/docs/gallery/large/* "$STAGE/ray/images/large/"
fi
tar -C "$STAGE" -czf - ray | ssh "$HOST" \
    'kubectl -n naujok-web exec -i deploy/naujok-web -c apache -- sh -c "rm -rf /var/www/html/jeff/ray.new && mkdir -p /var/www/html/jeff/ray.new && tar -xzf - -C /var/www/html/jeff/ray.new --no-same-owner && chown -R www-data:www-data /var/www/html/jeff/ray.new && rm -rf /var/www/html/jeff/ray.old && { [ ! -d /var/www/html/jeff/ray ] || mv /var/www/html/jeff/ray /var/www/html/jeff/ray.old; } && mv /var/www/html/jeff/ray.new/ray /var/www/html/jeff/ray && rm -rf /var/www/html/jeff/ray.new /var/www/html/jeff/ray.old"' 2>&1 | grep -v 'level=warning' || true
echo "published https://naujok.com/jeff/ray/ and https://naujok.com/jeff/ray/brag/"
