#!/usr/bin/env bash
# Packs the GT4 Spec II PC release files the launcher's updater expects:
#   GT4-SpecII-PC-windows-x64-<ver>.zip, GT4-SpecII-PC-linux-x64-<ver>.tar.gz, SHA256SUMS.txt
# into build/dist/<ver>/. Nothing is uploaded: publishing is a separate, manual step
# (gh release create pc-specii-v<ver> build/dist/<ver>/* ...) and only after the owner tested it.
#
# usage: launcher/package.sh <version> [windows|linux|all]
# The builds must exist (see launcher/CMakeLists.txt and the gt4-quest-vr skill's windows-build.md):
#   build/launcher-windows/GT4Launcher.exe  build/windows-gt4s/ps2run.exe
#   build/launcher-linux/GT4Launcher        build/native-gt4s/ps2run
# ps2run holds the game's code, statically recompiled (say so plainly). No disc files go in:
# core.elf is made by the launcher from the player's own disc image.
set -euo pipefail

ver="${1:?usage: package.sh <version> [windows|linux|all]}"
which="${2:-all}"
root="$(cd "$(dirname "$0")/.." && pwd)"
out="$root/build/dist/$ver"
sdl_license="${SDL2_LICENSE:-$HOME/.hermes/cache/scratch/SDL2-2.32.10/LICENSE.txt}"
mkdir -p "$out"

stage_common() {  # $1 = staging dir
    local d="$1"
    mkdir -p "$d/licenses"
    cp "$root/LICENSE" "$d/licenses/ps2-web-recomp-MIT.txt"
    cp "$root/third_party/imgui/LICENSE.txt" "$d/licenses/dear-imgui-MIT.txt"
    cp "$root/third_party/fonts/dejavu/LICENSE" "$d/licenses/dejavu-fonts.txt"
    if [ -f "$sdl_license" ]; then cp "$sdl_license" "$d/licenses/SDL2-zlib.txt"; else echo "warning: SDL2 licence not found ($sdl_license)" >&2; fi
}

check_no_game_files() {  # refuse to pack anything from the disc
    local d="$1"
    if find "$d" -iname '*.iso' -o -iname 'core.elf' -o -iname '*.ps2' -o -iname 'SCUS_*' -o -iname '*.VOL' | grep -q .; then
        echo "error: game files in $d - refusing to pack" >&2
        exit 1
    fi
}

readme() {  # $1 = windows|linux
    local exe="" run="GT4Launcher.exe"
    [ "$1" = linux ] && run="./GT4Launcher"
    cat <<EOF
Gran Turismo 4 Spec II - PC version $ver ($1)
by Sgt.Bilko - https://portroyale.online

You need your own Gran Turismo 4 (US) disc image with the Spec II 1.10 mod applied
(the official patch from the Spec II team). ps2run contains the game's program code,
statically recompiled for PC; all game data (and core.elf) comes from your own disc image.

Start:  $run
  1. Play page: "Browse..." and pick your Spec II 1.10 .iso
  2. Press PLAY. At the first start the launcher reads the game program from your
     disc image (core.elf); your saves go to the memcards folder.
Settings: Display, VR, Controls (steering wheels), Vibration (HF8 haptic pad), Online.
Updates: the launcher checks GitHub for new versions; "Update now" installs them and
keeps your settings, memory cards and disc image.
EOF
    if [ "$1" = linux ]; then
        cat <<EOF

Linux: needs SDL2 (Ubuntu/Debian: sudo apt install libsdl2-2.0-0) and a Vulkan driver.
For the HF8 pad your user must be in the 'dialout' group.
EOF
    else
        cat <<EOF

Windows 10 (1803 or newer) or Windows 11, 64-bit. No installation, no extra DLLs:
keep the folder somewhere you can write to (not "Program Files").
EOF
    fi
}

pack_windows() {
    local stage="$out/stage-windows/GT4-SpecII-PC"
    rm -rf "$out/stage-windows"
    mkdir -p "$stage"
    cp "$root/build/launcher-windows/GT4Launcher.exe" "$stage/"
    cp "$root/build/windows-gt4s/ps2run.exe" "$stage/"
    stage_common "$stage"
    readme windows | sed 's/$/\r/' > "$stage/README.txt"
    check_no_game_files "$stage"
    local zip="$out/GT4-SpecII-PC-windows-x64-$ver.zip"
    rm -f "$zip"
    (cd "$out/stage-windows" && python3 - "$zip" <<'PY'
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for base, _, files in os.walk("GT4-SpecII-PC"):
        for f in sorted(files):
            z.write(os.path.join(base, f))
PY
    )
    rm -rf "$out/stage-windows"
    echo "packed $zip"
}

pack_linux() {
    local stage="$out/stage-linux/GT4-SpecII-PC"
    rm -rf "$out/stage-linux"
    mkdir -p "$stage"
    cp "$root/build/launcher-linux/GT4Launcher" "$stage/"
    cp "$root/build/native-gt4s/ps2run" "$stage/"
    strip "$stage/GT4Launcher" "$stage/ps2run" 2>/dev/null || true
    chmod +x "$stage/GT4Launcher" "$stage/ps2run"
    stage_common "$stage"
    readme linux > "$stage/README.txt"
    check_no_game_files "$stage"
    local tgz="$out/GT4-SpecII-PC-linux-x64-$ver.tar.gz"
    tar -C "$out/stage-linux" -czf "$tgz" GT4-SpecII-PC
    rm -rf "$out/stage-linux"
    echo "packed $tgz"
}

case "$which" in
    windows) pack_windows ;;
    linux) pack_linux ;;
    all) pack_windows; pack_linux ;;
    *) echo "unknown target $which" >&2; exit 2 ;;
esac

(cd "$out" && sha256sum GT4-SpecII-PC-*"$ver".* > SHA256SUMS.txt)
echo "== $out"
ls -la "$out"
