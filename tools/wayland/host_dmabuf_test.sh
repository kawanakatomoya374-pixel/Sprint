#!/bin/sh
# host test of sp-wlcomp + sp-wldmabuf (memfd as dmabuf): the client's window (left red, right green, blue square) must appear in the compositor's framebuffer. Prints PASS or FAIL.
set -e
here=$(cd "$(dirname "$0")" && pwd); b=${1:-/tmp/wlb}; "$here/build.sh" "$b" >/dev/null
export XDG_RUNTIME_DIR=$(mktemp -d); chmod 700 "$XDG_RUNTIME_DIR"
WL_SCREEN=$XDG_RUNTIME_DIR/screen WL_DUMP=$XDG_RUNTIME_DIR/out.ppm "$b/sp-wlcomp" 2>/dev/null & C=$!
sleep 1
WLDMA_HOLD=3 timeout 10 "$b/sp-wldmabuf" >$XDG_RUNTIME_DIR/client.log & K=$!
sleep 1.5
python3 - "$XDG_RUNTIME_DIR/out.ppm" <<'P'
import sys
d=open(sys.argv[1],'rb').read(); hdr,rest=d.split(b'255\n',1); w,h=map(int,hdr.split()[1:3])
px=lambda x,y: tuple(rest[(y*w+x)*3:(y*w+x)*3+3])
ok = px(60,60)==(255,0,0) and px(50,50)==(0,0,255) and px(200,100)==(0,255,0) and px(5,5)==(32,58,92)
print("PASS" if ok else "FAIL", px(60,60), px(50,50), px(200,100), px(5,5)); sys.exit(0 if ok else 1)
P
R=$?; wait $K 2>/dev/null; kill $C 2>/dev/null; exit $R
