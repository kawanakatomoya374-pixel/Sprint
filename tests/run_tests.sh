#!/bin/sh
# Compares stdout and exit code only (diagnostic text is not part of conformance).
SPRINT=${SPRINT:-build/sprint}
pass=0; fail=0
# sprintelf's fixtures (*.so are not committed): build them when gcc is there and they are missing
[ -f tests/data/elf/liba.so ] || ! command -v gcc >/dev/null 2>&1 || sh tools/elf/mkfixtures.sh >/dev/null 2>&1
for f in tests/cases/*/*.sp; do
    b=${f%.sp}
    exp_rc=0; [ -f "$b.rc" ] && exp_rc=$(cat "$b.rc")
    # A failed compile releases everything through the front-end cleanup stack,
    # so LeakSanitizer stays on for the diagnostic cases too.
    leaks=1
    args=""; [ -f "$b.args" ] && args=$(cat "$b.args")
    out=$(ASAN_OPTIONS=detect_leaks=$leaks "$SPRINT" run --deterministic $args "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$b.out")" ] && [ "$rc" = "$exp_rc" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $f (rc=$rc, expected $exp_rc)"; fi
done
for f in examples/basics/*.sp examples/gfx/*.sp examples/gui/*.sp examples/os/*.sp; do
    b=${f%.sp}; exp="tests/examples/$(basename "$b").out"
    out=$("$SPRINT" run --deterministic --allow-write=build "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$exp")" ] && [ "$rc" = 0 ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $f (rc=$rc)"; fi
done
# templates/: every template runs as-is and matches tests/templates/NAME.out
for f in templates/*.sp; do
    b=$(basename "${f%.sp}")
    out=$("$SPRINT" run --deterministic "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "tests/templates/$b.out")" ] && [ "$rc" = 0 ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $f (rc=$rc)"; fi
done
# SprintSSL: known-answer, X.509 and TLS loopback tests print "true" as their last line when every check passed
for f in sprintssl/tests/*.sp; do
    out=$("$SPRINT" run --deterministic --allow-read=sprintssl/tests "$f" 2>/dev/null | tail -n 1); rc=$?
    if [ "$out" = "true" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $f"; fi
done
for d in tests/mods/*/; do
    d=${d%/}
    f=$d/main.sp; [ -f "$f" ] || f=$d/src/main.sp
    exp_rc=0; [ -f "$d/main.rc" ] && exp_rc=$(cat "$d/main.rc")
    leaks=1
    out=$(ASAN_OPTIONS=detect_leaks=$leaks "$SPRINT" run --deterministic "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$d/main.out")" ] && [ "$rc" = "$exp_rc" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $d (rc=$rc, expected $exp_rc)"; fi
done
# source tools: fmt output (and idempotence), lint output and exit status
for f in tests/fmt/*.sp; do
    b=${f%.sp}
    out=$("$SPRINT" fmt "$f" 2>/dev/null); rc=$?
    printf '%s\n' "$out" > build/fmt-pass1.sp
    out2=$("$SPRINT" fmt build/fmt-pass1.sp 2>/dev/null)
    if [ "$out" = "$(cat "$b.out")" ] && [ "$rc" = 0 ] && [ "$out" = "$out2" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL fmt $f (rc=$rc)"; fi
done
for f in tests/lint/*.sp; do
    b=${f%.sp}
    exp_rc=1; [ -s "$b.out" ] || exp_rc=0
    out=$("$SPRINT" lint "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$b.out")" ] && [ "$rc" = "$exp_rc" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL lint $f (rc=$rc)"; fi
done
# fmt / lint / check on files with a lexical error: a diagnostic and exit status 12 (a leak would make LeakSanitizer change it), and no leak (the token list and the
# indentation stack of the failed lex are released)
for f in tests/fmt_err/*.sp; do
    ok=1
    for c in "fmt" "fmt --check" "lint" "check"; do
        out=$(ASAN_OPTIONS=detect_leaks=1 "$SPRINT" $c "$f" 2>/dev/null); rc=$?
        { [ "$rc" = 12 ] && [ -z "$out" ]; } || ok=0
    done
    if [ $ok = 1 ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL fmt_err $f"; fi
done
# REPL: scripted sessions on stdin (stdout and exit code compared)
for f in tests/repl/*.in; do
    b=${f%.in}
    exp_rc=0; [ -f "$b.rc" ] && exp_rc=$(cat "$b.rc")
    out=$(ASAN_OPTIONS=detect_leaks=1 "$SPRINT" repl --deterministic < "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$b.out")" ] && [ "$rc" = "$exp_rc" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL repl $f (rc=$rc, expected $exp_rc)"; fi
done
# sprint lua FILE: the command (it runs the image built into the binary, if there is one) gives what the module gives
for f in tests/cases/lua/*.sp; do
    b=${f%.sp}
    if [ "$("$SPRINT" lua "$b.lua" 2>/dev/null)" = "$(cat "$b.out")" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL sprint lua $b.lua"; fi
done
# programs for the command alone (it has more room for calls than a Sprint program that imports the module); the collector checks its write barriers
for f in tests/cases/lua/cli/*.lua; do
    if [ "$(SPRINT_GC_VERIFY=1 "$SPRINT" lua "$f" 2>/dev/null)" = "$(cat "${f%.lua}.out")" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL sprint lua $f"; fi
done
# program images: compile, run the image, compare with the source run; corrupted images are rejected
img=build/test-image.spc
check_img() { # name, source, expected-out-file, expected-rc
    "$SPRINT" compile -o "$img" "$2" 2>/dev/null || { fail=$((fail+1)); echo "FAIL compile $2"; return; }
    out=$("$SPRINT" exec --deterministic "$img" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$3")" ] && [ "$rc" = "$4" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL image $1 (rc=$rc, expected $4)"; fi
}
for f in tests/cases/*/*.sp; do
    b=${f%.sp}
    [ -f "$b.args" ] && continue
    exp_rc=0; [ -f "$b.rc" ] && exp_rc=$(cat "$b.rc")
    [ "$exp_rc" = 12 ] || [ "$exp_rc" = 4 ] && continue
    check_img "$f" "$f" "$b.out" "$exp_rc"
done
check_img tests/mods/basic tests/mods/basic/main.sp tests/mods/basic/main.out 0
"$SPRINT" compile -o "$img" tests/cases/class/class.sp
size=$(wc -c < "$img")
for variant in flip trunc extra; do
    case $variant in
        flip)  { head -c 100 "$img"; printf 'X'; tail -c +102 "$img"; } > build/test-bad.spc ;;
        trunc) head -c $((size - 7)) "$img" > build/test-bad.spc ;;
        extra) { cat "$img"; printf 'Z'; } > build/test-bad.spc ;;
    esac
    out=$("$SPRINT" run build/test-bad.spc 2>/dev/null); rc=$?
    if [ "$rc" = 13 ] && [ -z "$out" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL bad image ($variant) rc=$rc"; fi
done
# ffi: real shared libraries (build/libctest.so, and build/libcxxtest.so when a C++ compiler exists)
for f in tests/ffi/*.sp; do
    b=${f%.sp}
    case "$f" in *ffi_cxx.sp) [ -f build/libcxxtest.so ] || continue ;; esac
    [ -f build/libctest.so ] || { fail=$((fail+1)); echo "FAIL $f (build/libctest.so missing)"; continue; }
    out=$(ASAN_OPTIONS=detect_leaks=0 "$SPRINT" run --allow-ffi --allow-asm "$f" 2>/dev/null); rc=$?
    if [ "$out" = "$(cat "$b.out")" ] && [ "$rc" = 0 ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL $f (rc=$rc)"; fi
    q=$(ASAN_OPTIONS=detect_leaks=0 "$SPRINT" run --allow-ffi --allow-asm --no-quicken "$f" 2>/dev/null)
    if [ "$q" = "$out" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL quicken-diff $f"; fi
done
# tools/cxxgen.sp: bind a C++ API (classes, overloads, std::string, exceptions) and run Sprint against the generated module
if command -v c++ >/dev/null 2>&1; then
    cg=build/cxxgen; mkdir -p "$cg"
    if "$SPRINT" run --allow-read=. --allow-write=. tools/cxxgen.sp --module geo --inst "geo::Stack<int, 4>" --inst "Stack<std::string, 2>=Stack_string" --inst "twice<int>" --inst "twice<double>" --lib $cg/libgeo.so --out $cg tests/ffi/cxxgen/shapes.hpp >/dev/null 2>&1 &&
       c++ -std=c++17 -O2 -Wall -Wextra -Werror -shared -fPIC -Itests/ffi/cxxgen -o $cg/libgeo.so $cg/geo_wrap.cpp tests/ffi/cxxgen/shapes.cpp 2>/dev/null; then
        cp tests/ffi/cxxgen/use.sp $cg/use.sp
        out=$(ASAN_OPTIONS=detect_leaks=0 "$SPRINT" run --allow-ffi --allow-read=. $cg/use.sp 2>/dev/null)
        if [ "$out" = "$(cat tests/ffi/cxxgen/use.out)" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL tests/ffi/cxxgen"; fi
    else fail=$((fail+1)); echo "FAIL tests/ffi/cxxgen (generate / build)"; fi
fi
# without --allow-ffi (or with --deterministic) every ffi call is refused
out=$("$SPRINT" run --deterministic --allow-ffi tests/cases/stdlib/ffi_denied.sp 2>/dev/null)
if [ "$out" = "$(cat tests/cases/stdlib/ffi_denied.out)" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL ffi deterministic denial"; fi
# machine code needs --allow-asm on top of --allow-ffi, and is refused in deterministic mode even with both
for fl in "--allow-ffi" "--deterministic --allow-ffi --allow-asm"; do
    out=$("$SPRINT" run $fl tests/cases/stdlib/asm_denied.sp 2>/dev/null)
    if [ "$out" = "$(cat tests/cases/stdlib/asm_denied.out)" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL asm denial ($fl)"; fi
done
# differential: fused opcodes must not change any observable behaviour
for f in tests/cases/*/*.sp examples/basics/*.sp examples/gfx/*.sp examples/gui/*.sp examples/os/*.sp; do
    b=${f%.sp}; args=""; [ -f "$b.args" ] && args=$(cat "$b.args")
    a=$(ASAN_OPTIONS=detect_leaks=0 "$SPRINT" run --deterministic $args "$f" 2>&1); ra=$?
    n=$(ASAN_OPTIONS=detect_leaks=0 "$SPRINT" run --deterministic --no-quicken $args "$f" 2>&1); rn=$?
    if [ "$a" = "$n" ] && [ "$ra" = "$rn" ]; then pass=$((pass+1))
    else fail=$((fail+1)); echo "FAIL quicken-diff $f"; fi
done
echo "passed $pass, failed $fail"
[ "$fail" = 0 ]
