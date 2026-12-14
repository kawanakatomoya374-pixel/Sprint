#!/bin/sh
# builds sp-wlcomp and the test client sp-wlclient (host libwayland; needs libwayland-dev, wayland-protocols)
set -e
here=$(cd "$(dirname "$0")" && pwd); out=${1:-$here/build}; mkdir -p "$out"
X=/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml
wayland-scanner server-header $X $out/xdg-shell-server-protocol.h
wayland-scanner client-header $X $out/xdg-shell-client-protocol.h
wayland-scanner private-code $X $out/xdg-shell-protocol.c
gcc -O2 -Wall -I$out -o $out/sp-wlcomp $here/sp-wlcomp.c $out/xdg-shell-protocol.c $(pkg-config --cflags --libs wayland-server xkbcommon)
[ -f $here/sp-wlclient.c ] && gcc -O2 -Wall -I$out -o $out/sp-wlclient $here/sp-wlclient.c $out/xdg-shell-protocol.c $(pkg-config --cflags --libs wayland-client)
[ -f $here/sp-wlegl.c ] && gcc -O2 -Wall -I$out -o $out/sp-wlegl $here/sp-wlegl.c $out/xdg-shell-protocol.c $(pkg-config --cflags --libs wayland-client wayland-egl egl glesv2)
echo built in $out
