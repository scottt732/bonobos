#!/bin/sh
# Copies the component kit from its own repository into sdk/arxenal, and writes there which commit it is. It is never edited here:
# what is wrong with it is put right there, and taken again. Only what is committed there is taken.
#   take_arxenal.sh <the kit's repository> [commit]
set -e
kit=${1:?"Where is the repository of the kit? take_arxenal.sh <path> [commit]"}
commit=$(git -C "$kit" rev-parse --verify "${2:-HEAD}^{commit}")
cd "$(dirname "$0")"
new=$(mktemp -d)
trap 'rm -rf "$new"' EXIT
git -C "$kit" archive --output "$new/kit.tar" "$commit" lvgl LICENSE
tar -xf "$new/kit.tar" -C "$new"
[ -f "$new/lvgl/arxenal.hpp" ] || { echo "There is no lvgl/arxenal.hpp in $commit" >&2; exit 1; }
# For the kit's own tests and its program for a computer. The pictures are larger than all the rest
rm -r "$new/lvgl/test" "$new/lvgl/desktop" "$new/lvgl/pictures" "$new/lvgl/cmake"
sed '/^!\[[^]]*\](pictures\/[^)]*)$/d' "$new/lvgl/README.md" | cat -s > "$new/README.md"
mv "$new/README.md" "$new/lvgl/README.md"
mv "$new/LICENSE" "$new/lvgl/LICENSE"
cat > "$new/lvgl/VERSION" <<END
Copied from lvgl/ of the kit's repository at $commit by sdk/take_arxenal.sh. Do not edit here.
Without test, desktop, cmake and pictures, so links to those and to ../catalogue lead nowhere here.
END
rm -rf arxenal
mv "$new/lvgl" arxenal
echo "sdk/arxenal is the kit at $commit"
