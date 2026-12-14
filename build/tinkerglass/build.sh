#!/bin/sh
# Builds the tinkerglass platform (tgd, loader, core parts, Analog FPV and the other mods we ship) from upstream at the
# commit in UPSTREAM, with our patches (every path under /data/local/tmp/odji/tg; nothing on /vendor or /cache), and
# makes the version folder our installer pushes: build/tinkerglass/out/stage/<dir>, with the files "dir" and "files".
# Needs: git, Node >= 22, pnpm, the Android NDK (ANDROID_NDK_HOME, default r28.1 under ~/Library/Android/sdk/ndk).
# License: tinkerglass is AGPL-3.0-or-later; its source is upstream + patches/ (THIRD-PARTY.md).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
SRC=${TG_SRC:-$ROOT/references/tinkerglass}
COMMIT=$(cat "$HERE/UPSTREAM")
MODS=$(cat "$HERE/MODS")
FIRMWARE=01.00.1600
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$HOME/Library/Android/sdk/ndk/28.1.13356709}

[ -d "$SRC/.git" ] || git clone https://github.com/tinkerglass-org/tinkerglass.git "$SRC"
if [ "$(git -C "$SRC" rev-parse HEAD)" != "$COMMIT" ]; then
  git -C "$SRC" fetch --depth 1 origin "$COMMIT"
  git -C "$SRC" checkout -q --detach "$COMMIT"
fi
# our patches, on a clean tree (the build writes device/sdk/tg_contract.h)
git -C "$SRC" checkout -q -- .
git -C "$SRC" clean -fdq   # files an earlier run's patches added (ignored files, like node_modules, stay)
for p in "$HERE"/patches/*.patch; do git -C "$SRC" apply "$p"; done
# the Portuguese console (patches/0002): the text table, and the font atlases with the accented letters (needs Pillow)
PY=${TG_PYTHON:-$ROOT/tools/.venv/bin/python}
python3 "$HERE/lang/gen_tr.py" "$HERE/lang/pt.tsv" "$SRC/device/lib/ui/tr_pt.inc"
(cd "$SRC/device/lib/ui/font" && "$PY" gen_font.py >/dev/null)
(cd "$SRC" && pnpm install --frozen-lockfile --silent && ./tg dev build) | tail -2
ZIP=$(ls -t "$SRC"/out/tinkerglass-*.zip | head -1)
"$SRC/node_modules/.bin/tsx" "$HERE/stage.mts" "$ZIP" "$HERE/out/stage" "$FIRMWARE" "$MODS"
