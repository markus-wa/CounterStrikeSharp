#!/usr/bin/env bash
# Downloads the Metamod plugin releases pinned in mm-addons.txt, checks each against its sha256 and extracts it into its
# own empty dir DEST/<name>. Prints the dirs space-separated: the value CSS_E2E_MM_ADDONS takes. Never runs them. Exits
# non-zero, printing nothing on stdout, when a download, a checksum or an archive is wrong.
#
#   CSS_E2E_MM_ADDONS=$(eng/e2e/fetch-mm-addons.sh DEST) eng/e2e/cases/coexistence.sh --no-build
set -euo pipefail

dest=${1:?usage: fetch-mm-addons.sh DEST}
pins=$(dirname "${BASH_SOURCE[0]}")/mm-addons.txt
mkdir -p "$dest/dl"
dirs=()
while read -r name url sha; do
    case $name in '' | '#'*) continue ;; esac
    file=$dest/dl/${url##*/}
    if ! echo "$sha  $file" | sha256sum -c --status 2>/dev/null; then
        curl -fsSL --proto '=https' -o "$file.part" "$url"
        echo "$sha  $file.part" | sha256sum -c --status ||
            { echo "fetch-mm-addons: $url does not match its pinned sha256" >&2; exit 1; }
        mv "$file.part" "$file"
    fi
    rm -rf "${dest:?}/$name"
    mkdir "$dest/$name"
    tar -xzf "$file" -C "$dest/$name"
    [ -d "$dest/$name/addons" ] || { echo "fetch-mm-addons: $file holds no addons/ dir" >&2; exit 1; }
    dirs+=("$dest/$name")
done <"$pins"
echo "${dirs[*]}"
