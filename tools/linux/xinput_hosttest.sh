#!/bin/sh
# Host-side check of the input path without SprintOS or Firefox: Xvfb + sp-xprobe + sp-xinput.
# Expects KeyPress (event 2) for keycode 38 ('a') and for keycode 255 (the Unicode keycode used by `t CODEPOINT`).
set -e
D=$(mktemp -d); trap 'kill $XP $XV 2>/dev/null; rm -rf "$D"' EXIT
gcc -O1 -o "$D/probe" tools/linux/sp-xprobe.c; gcc -O1 -o "$D/input" tools/linux/sp-xinput.c
Xvfb :1 -screen 0 1024x768x24 >/dev/null 2>&1 & XV=$!; sleep 2
export DISPLAY=:1
"$D/probe" ${1:-} >"$D/p.log" & XP=$!; sleep 1
printf "m 100 100\nk 97 1\nk 97 0\nt 26085\nt 26412\nt 35486\n" | timeout 5 "$D/input" >/dev/null || true
sleep 1; cat "$D/p.log"
grep -q 'event 2 detail 38' "$D/p.log" && grep -q "event 2 detail 255" "$D/p.log" && grep -q "event 2 detail 254" "$D/p.log" && grep -q "event 2 detail 253" "$D/p.log" && echo PASS
