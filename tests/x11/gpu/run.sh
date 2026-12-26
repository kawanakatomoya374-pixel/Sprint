#!/bin/sh
# OpenGL backend of sprint love: the same games drawn by OpenGL (Mesa's llvmpipe will do) and by the software renderer.
# usage: tests/x11/gpu/run.sh path/to/sprint      (skipped when Xvfb or OpenGL is not available)
d=$(cd "$(dirname "$0")" && pwd)
sprint=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
if ! command -v xvfb-run >/dev/null 2>&1; then echo "test-gpu: skipped (needs xvfb-run)"; exit 0; fi
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
cp -r "$d/../../../examples/love/shadows" "$tmp/shadows"
sed -i 's/t.identity = "shadows"/t.identity = "test"/; s/t.window.msaa = 4/t.window.msaa = 0/' "$tmp/shadows/conf.lua"
cat >> "$tmp/shadows/main.lua" <<'L'
local update, n = love.update, 0
function love.update() n = n + 1 update(0.1)
    if n == 3 then print((g.getRendererInfo())) g.captureScreenshot(function(i) love.filesystem.write("shadows.raw", i:getString()) end) end
    if n == 5 then love.event.quit() end
end
L
play() { for g in "$d/all" "$d/changes" "$tmp/shadows"; do HOME="$tmp/$1" XDG_DATA_HOME="$tmp/$1" SPRINT_GPU=$2 SPRINT_GPU_CHECK=1 timeout 100 xvfb-run -a "$sprint" love "$g" || echo "exit $?"; done > "$tmp/$1.txt" 2>&1; }
mkdir "$tmp/gl" "$tmp/soft"
play gl 1 & play soft 0
wait
if ! grep -q '^OpenGL$' "$tmp/gl.txt"; then echo "test-gpu: skipped (no OpenGL 3.3)"; exit 0; fi
if ! grep -v '^OpenGL$' "$tmp/gl.txt" | diff - "$d/expected.txt" || ! grep -v '^Sprint$' "$tmp/soft.txt" | diff - "$d/expected.txt"; then echo "test-gpu: FAILED"; exit 1; fi
if ! python3 "$d/near.py" "$tmp/gl/sprint-love/test" "$tmp/soft/sprint-love/test"; then echo "test-gpu: FAILED"; exit 1; fi
echo "test-gpu: OpenGL and the software renderer draw the same (2D, shaders, canvases, depth, shadows)"
