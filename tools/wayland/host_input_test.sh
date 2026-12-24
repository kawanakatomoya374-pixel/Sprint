#!/bin/sh
# host test of the input path: events written into the game-window ring (as guid does) must reach sp-wlclient as wl_pointer / wl_keyboard events. Prints PASS or FAIL.
here=$(cd "$(dirname "$0")" && pwd); b=${1:-/tmp/wlb}; "$here/build.sh" "$b" >/dev/null || exit 1
export XDG_RUNTIME_DIR=$(mktemp -d); chmod 700 "$XDG_RUNTIME_DIR"
WL_GLWIN=$XDG_RUNTIME_DIR/glwin1 WL_W=640 WL_H=400 "$b/sp-wlcomp" 2>/dev/null & C=$!
sleep 1
WLCLIENT_INPUT=1 WLCLIENT_HOLD=5 "$b/sp-wlclient" >$XDG_RUNTIME_DIR/client.log & K=$!
sleep 1.5
python3 - "$XDG_RUNTIME_DIR/glwin1" <<'P'
import mmap, struct, sys, time
f=open(sys.argv[1],'r+b'); m=mmap.mmap(f.fileno(),0)
assert struct.unpack_from('<Q',m,0)[0]==0x57474C53
def put(t,a,b=0):
    n=struct.unpack_from('<Q',m,40)[0]; o=64+(n%256)*32
    struct.pack_into('<qqqq',m,o,t,a,b,0); struct.pack_into('<Q',m,40,n+1); time.sleep(0.15)
put(6,60,70)          # pointer over the window (it is at 40,40)
put(3,0,1); put(3,0,0)   # left click
put(1,30,1); put(1,30,0) # key a (scan code 30 = KEY_A)
put(1,0x14b,1); put(1,0x14b,0)   # extended 0x4b: left arrow (105)
put(4,-1)             # wheel
put(6,700,300)        # pointer leaves
time.sleep(0.5)
P
wait $K; kill $C 2>/dev/null
L=$XDG_RUNTIME_DIR/client.log; cat $L
ok=1
for w in "enter 20 30" "button 272 1" "button 272 0" "key 30 1" "key 30 0" "key 105 1" "kbenter" "axis" "leave"; do grep -q "WLCLIENT $w" $L || { echo "missing: $w"; ok=0; }; done
[ $ok = 1 ] && echo PASS || echo FAIL; [ $ok = 1 ]
