#!/bin/sh
# Builds the app with a LÖVE game in it: sh android/build.sh [GAME_DIR] -> build/android/sprint-player.apk (arm64 only).
# Needs `make` done once on this machine (the generated sources and the bytecode of lua and lovelua), and
#   ANDROID_NDK        an NDK (r28c was used)
#   ANDROID_BUILD_TOOLS  build-tools 36 (aapt2, d8, zipalign, apksigner; d8, apksigner and javac need a JDK)
#   ANDROID_JAR        platforms/android-36/android.jar
# The APK is signed with a debug key made on the first build: it installs by hand, it is not for a store.
set -eu
cd "$(dirname "$0")/.."
GAME=${1:-examples/love/breakout}
: "${ANDROID_NDK:?}" "${ANDROID_BUILD_TOOLS:?}" "${ANDROID_JAR:?}"
[ -f build/gen/bundled.c ] && [ -d build/boot ] || { echo "run make first" >&2; exit 1; }
OUT=build/android
rm -rf "$OUT/pkg" "$OUT/obj"
mkdir -p "$OUT/pkg/lib/arm64-v8a" "$OUT/pkg/assets" "$OUT/res/mipmap-xxhdpi" "$OUT/obj"
TC=$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
CC="$TC/aarch64-linux-android28-clang"
GLUE=$ANDROID_NDK/sources/android/native_app_glue
SRCS=$(make -s --no-print-directory -f Makefile -f android/list.mk android-srcs)
objs=""
for s in $SRCS android/main.c "$GLUE/android_native_app_glue.c"; do
    o="$OUT/obj/$(echo "$s" | tr '/.' '__').o"
    extra=""
    [ "$s" = cli/main.c ] && extra="-Dmain=sprint_main"
    [ "$s" = cli/boot_img.c ] && extra='-DSP_BOOT_DIR="build/boot"'
    "$CC" -O2 -g -std=gnu11 -ffp-contract=off -fPIC -Isrc -I"$GLUE" -DNDEBUG_SP -DSP_A64_REGION -DSP_A64_TRACE $extra -c -o "$o" "$s" &
    objs="$objs $o"
    while [ "$(jobs -r 2>/dev/null | wc -l)" -ge 8 ]; do sleep 0.2; done
done
wait
# 16 KB pages (Android 15 and later); the activity's entry point is kept in although nothing here calls it
"$CC" -shared -o "$OUT/pkg/lib/arm64-v8a/libsprint.so" $objs -u ANativeActivity_onCreate \
    -Wl,-z,max-page-size=16384 -Wl,--no-undefined -landroid -laaudio -llog -lm -ldl
"$TC/llvm-strip" "$OUT/pkg/lib/arm64-v8a/libsprint.so"
(cd "$GAME" && zip -qr - .) > "$OUT/pkg/assets/game.love"
cp icon.png "$OUT/res/mipmap-xxhdpi/icon.png"
"$ANDROID_BUILD_TOOLS/aapt2" compile --dir "$OUT/res" -o "$OUT/res.zip"
"$ANDROID_BUILD_TOOLS/aapt2" link -o "$OUT/base.apk" -I "$ANDROID_JAR" --manifest android/AndroidManifest.xml "$OUT/res.zip"
mkdir -p "$OUT/obj/classes"
javac -source 11 -target 11 -Xlint:-options -encoding UTF-8 -classpath "$ANDROID_JAR" -d "$OUT/obj/classes" android/java/dev/sprint/player/*.java
"$ANDROID_BUILD_TOOLS/d8" --release --min-api 28 --lib "$ANDROID_JAR" --output "$OUT/pkg" "$OUT"/obj/classes/dev/sprint/player/*.class
(cd "$OUT/pkg" && zip -q -0 -r ../base.apk lib && zip -q -r ../base.apk assets classes.dex)
rm -f "$OUT/sprint-player.apk"
"$ANDROID_BUILD_TOOLS/zipalign" -P 16 4 "$OUT/base.apk" "$OUT/sprint-player.apk"
[ -f "$OUT/debug.keystore" ] || keytool -genkeypair -keystore "$OUT/debug.keystore" -storepass android -keypass android \
    -alias debug -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Sprint debug" 2>/dev/null
"$ANDROID_BUILD_TOOLS/apksigner" sign --ks "$OUT/debug.keystore" --ks-pass pass:android "$OUT/sprint-player.apk"
"$ANDROID_BUILD_TOOLS/apksigner" verify "$OUT/sprint-player.apk"
ls -l "$OUT/sprint-player.apk"
