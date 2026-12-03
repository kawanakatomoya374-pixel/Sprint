#!/bin/sh
# build.sh MCSRC_DIR OUT [survival]: mc-classic-c (a version folder's src/) for SprintOS: GLFW/GLEW/GLU replaced by the headers in inc/ and glfw_egl.c + glgen.c, no sound
set -e
here=$(cd "$(dirname "$0")" && pwd); src=$1; out=$2
cd "$src"
srcs=$(sed -n '/^SRC = /,/audio\/sound.c/p' Makefile | sed 's/SRC = //; s/\\//g' | tr -s ' \n' ' ')
[ "$3" = survival ] && srcs=$(echo $srcs | sed 's/minecraft\.c/minecraft-survival.c/')
gcc -std=gnu99 -O2 -fwrapv -DNDEBUG -w -I. -I"$here/inc" -o "$out" $srcs "$here/glfw_egl.c" "$here/glgen.c" "$here/audio_sprint.c" -lz -lm -lpthread -ldl
