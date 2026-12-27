#!/bin/sh
# Wuehlgaenge bauen -> WUEHL.GEO
#
#   sh build.sh          Programm, Hilfe, Menues
#   sh build.sh alles    dazu alle Bilder und das Symbol neu zeichnen (numpy, pillow,
#                        cairocffi)
#
# Gebraucht werden nasm, python3 und Open Watcom (wcc, wlink). Der Ordner von
# Watcom steht in WATCOM; ohne Angabe wird im SDK pcgeos-1-sdk-v2 (SDK, sonst
# ~/pcgeos-1-sdk-v2) und im Suchpfad nachgesehen.
set -eu
cd "$(dirname "$0")"; mkdir -p out
if [ -z "${WATCOM:-}" ]; then
    w=$(command -v wcc || true)
    [ -n "$w" ] || w=$(find "${SDK:-$HOME/pcgeos-1-sdk-v2}" -path '*/binl64/wcc' 2>/dev/null | head -n 1)
    [ -n "$w" ] || { echo 'Open Watcom fehlt: WATCOM=/pfad sh build.sh'; exit 1; }
    WATCOM=$(dirname "$(dirname "$w")")
fi
export WATCOM; PATH="$WATCOM/binl64:$PATH"; export PATH
if [ "${1:-}" = alles ]; then python3 tools/make_sprites.py; python3 tools/make_icon.py; fi
nasm -f obj -I app/ app/geruest.nasm -o out/geruest.obj
# -ms -zu: ein Datensegment, der Stapel liegt woanders; -s: keine Stapelpruefung
wcc -zq -ms -0 -s -os -zl -zu -wx -zls ${CDEFS:-} app/wuehl.c -fo=out/wuehl.obj
wlink @app/wuehl.lnk
python3 tools/build_icon.py icon/icon_wuehl.pcx out/icon >/dev/null
python3 tools/gen_helptext.py 8a 8e out
python3 tools/pack_geo.py out/wuehl.com out/wuehl.map out out/icon app/bilder.bin WUEHL.GEO
