#!/bin/bash
# build_libuam.sh (0.5.0, from the Spider-Man 2 port: SantiBros/SpiderMan2-2004-NX, MIT): libuam (github.com/averne/libuam, deko3d's shader compiler UAM as a library) for the Switch, into
# $DEVKITPRO/portlibs/switch. The deko3d GL layer (src/gfx/dk_gles.cpp) compiles the game's shaders with it on the console.
# devkitPro has no package of it. Needs meson, ninja, bison, flex and Python's mako; and devkitA64 with libnx and
# deko3d (switch-dev), and devkitPro's meson scripts (dkp-meson-scripts).
#   env: DEVKITPRO (/opt/devkitpro), WORK (a folder to build in: build-libuam beside this repo's root)
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
DKP=${DEVKITPRO:-/opt/devkitpro}
export DEVKITPRO=$DKP PATH=$DKP/devkitA64/bin:$DKP/tools/bin:$DKP/portlibs/switch/bin:$PATH
WORK=${WORK:-$R/build-libuam}
COMMIT=f8c9eef01ffe06334d530393d636d69e2b52744b
[ -f "$DKP/portlibs/switch/lib/libuam.a" ] && [ -z "$FORCE" ] && { echo "libuam is already in $DKP/portlibs/switch"; exit 0; }
mkdir -p "$WORK"
cd "$WORK"
if [ ! -d libuam/.git ]; then
    git clone -q https://github.com/averne/libuam libuam
fi
cd libuam
git checkout -q "$COMMIT"
# Python 3.12 has no distutils: mako is enough
python3 - <<'PY'
p = 'meson.build'
s = open(p).read()
s = s.replace('from distutils.version import StrictVersion\nimport mako\nassert StrictVersion(mako.__version__) > StrictVersion("0.8.0")', 'import mako')
open(p, 'w').write(s)
PY
rm -rf build-switch
# meson-cross.sh sets --buildtype=plain itself: the optimisation is asked on its own
"$DKP/meson-cross.sh" switch ../crossfile.txt build-switch -Doptimization=2 -Db_ndebug=true >meson-setup.log || { cat meson-setup.log; exit 1; }
ninja -C build-switch
ninja -C build-switch install >/dev/null
ls -l "$DKP/portlibs/switch/lib/libuam.a"
