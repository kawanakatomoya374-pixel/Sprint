# Sprint 2.0 reference implementation
#
#   make            strict release build (-Werror, hardened)
#   make debug      strict build with ASan + UBSan, no optimisation
#   make analyze    GCC static analyzer (-fanalyzer), also -Werror
#   make test       run regression tests against the release binary
#   make check-deps stand-alone parts (os/drivers/, when the Sprint-OS checkout is in os/) import nothing but uio, typed, str
#   make test-san   run regression tests against the sanitizer binary
#   make clean
#
# Every warning is an error. Flags that are deliberately NOT enabled are listed
# at the bottom with the reason.

CC       ?= gcc
BUILD    ?= build
HOSTCC   ?= $(CC)          # builds the code generator: a cross build (CC=aarch64-linux-gnu-gcc) sets HOSTCC=cc
.DEFAULT_GOAL := all
GEN      := $(BUILD)/gen
STDSRC   := $(wildcard stdlib/*.sp) $(wildcard sprintssl/sp/*.sp)
# gui is kept as ordered parts (stdlib/gui/NN_*.sp) and embedded as one module
GUIPARTS := $(sort $(wildcard stdlib/gui/*.sp))
# so is love (the LÖVE programming interface)
LOVEPARTS := $(sort $(wildcard stdlib/love/*.sp))

# ---- compiler probing ---------------------------------------------------------
# Flags that only newer GCCs know are added when the compiler in use accepts them, so an older GCC (9 and later) still builds.
# `make WERROR=` turns the warnings into plain warnings (another compiler may have different false positives).
cc-opt   = $(shell $(CC) $(1) -x c -c /dev/null -o /dev/null >/dev/null 2>&1 && echo $(1))
WERROR   ?= -Werror
OPT_WARN := $(foreach f,-Wstrict-flex-arrays -Warray-compare -Warith-conversion -Wc11-c2x-compat -Wattribute-alias=2 \
                        -Wmultistatement-macros -Wfree-nonheap-object -Wcast-align=strict -Wimplicit-fallthrough=5 \
                        -Wcast-function-type -Walloc-zero -Walloc-size -Wvla-larger-than=0 -Wmissing-noreturn -Wstringop-overread \
                        -Wenum-conversion -Wabsolute-value -Wmissing-format-attribute -Wdeprecated-non-prototype \
                        -Wstack-usage=20480 -Wshadow=local -Wtrivial-auto-var-init \
                        -Warray-parameter=2 -Wvla-parameter -Wbidi-chars=any -Wnormalized=nfc -Wuse-after-free=3 \
                        -Wdangling-pointer=2 -Wzero-length-bounds -Wsizeof-array-div -Wxor-used-as-pow \
                        -Wsuggest-attribute=cold -Wsuggest-attribute=malloc,$(call cc-opt,$(f)))
OPT_HARD := $(foreach f,-fstrict-flex-arrays=3 -ftrivial-auto-var-init=zero -fcf-protection=full -fwrapv-pointer -fstack-clash-protection -fno-plt,$(call cc-opt,$(f)))
# without -ftrivial-auto-var-init (GCC 12+) older compilers report possible uninitialised reads in a few output-parameter
# idioms (lib_gfx.c); the locals are initialised on every path that uses them, so that one warning stays a warning there
ifeq ($(findstring -ftrivial-auto-var-init=zero,$(OPT_HARD)),)
WERROR += -Wno-error=maybe-uninitialized
endif

# ---- language / diagnostics -------------------------------------------------
STD      := -std=c11 -pedantic-errors
WARN     := $(WERROR) $(OPT_WARN) -Wall -Wextra \
            -Wconversion -Wsign-conversion -Wdouble-promotion \
            -Wshadow -Wundef -Wpointer-arith -Wcast-qual \
            -Wwrite-strings -Wvla -Walloca -Wredundant-decls -Wnested-externs \
            -Wstrict-prototypes -Wold-style-definition \
            -Wmissing-prototypes -Wmissing-declarations \
            -Wformat=2 -Wformat-signedness -Wformat-overflow=2 -Wformat-truncation=2 \
            -Wnull-dereference -Wduplicated-cond -Wduplicated-branches -Wlogical-op \
            -Wswitch-default -Wjump-misses-init \
            -Wbad-function-cast -Wstrict-aliasing=2 -Warray-bounds=2 \
            -Wstringop-overflow=4 -Wshift-overflow=2 -Wunused-macros \
            -Wmissing-include-dirs -Wtrampolines -Wunsafe-loop-optimizations \
            -Wstack-protector -Winvalid-pch \
            -Wfloat-equal -Wswitch-enum -Wpacked -Wdate-time -Wdisabled-optimization \
            -Wunused-const-variable=2 -Wuninitialized \
            -Wmaybe-uninitialized -Wcomment \
            -Wtrigraphs -Wdangling-else \
            -Wsizeof-array-argument -Wsizeof-pointer-memaccess -Wpointer-compare \
            -Wint-in-bool-context -Wmisleading-indentation -Wparentheses \
            -Wframe-larger-than=20480 -Wlarger-than=8388608 \
            -Wsuggest-attribute=format -Wsuggest-attribute=noreturn \
            -Wno-error=unsafe-loop-optimizations \
            -Wno-unknown-warning-option

# ---- hardening ---------------------------------------------------------------
HARDEN   := -fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -fno-common -fno-strict-overflow \
            -fno-delete-null-pointer-checks $(OPT_HARD) -fPIE
# Fail closed on unresolved symbols or linker diagnostics, and keep executable
# code in a separate segment in addition to PIE/RELRO/NX hardening.
LDHARDEN := -pie -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack \
            -Wl,-z,separate-code -Wl,-z,defs -Wl,--fatal-warnings -Wl,--as-needed -Wl,-z,nodump \
            -Wl,--no-copy-dt-needed-entries -Wl,-O1 -Wl,--sort-common -Wl,--hash-style=gnu

INC      := -Isrc
comma    := ,
TUNE_FLAG := -mtune-ctrl=^sse_unaligned_load_optimal$(comma)^sse_unaligned_store_optimal
TUNE     := $(if $(filter x86_64,$(shell uname -m)),$(shell $(CC) $(TUNE_FLAG) -x c -c /dev/null -o /dev/null >/dev/null 2>&1 && echo $(TUNE_FLAG)),)
PGO      ?=
CFLAGS_REL := $(STD) $(WARN) $(HARDEN) -O2 -falign-functions=64 $(TUNE) -g $(INC) -DNDEBUG_SP $(PGO)
CFLAGS_DBG := $(STD) $(WARN) $(HARDEN) -O0 -g3 $(INC) \
              -fsanitize=address,undefined -fno-sanitize-recover=undefined \
              -fsanitize=bounds-strict,float-cast-overflow -fstack-protector-all -fno-omit-frame-pointer
LDFLAGS_DBG := -fsanitize=address,undefined

FRONT_SRC   := src/front/lexer.c src/front/parser.c src/front/parse_expr.c src/front/compiler.c src/front/cmp_util.c src/front/cmp_expr.c src/front/cmp_stmt.c src/front/cmp_class.c src/front/cmp_import.c src/front/disasm.c src/front/loader.c
RUNTIME_SRC := src/runtime/value.c src/runtime/table.c src/runtime/format.c \
               src/runtime/gc.c src/runtime/vm_core.c src/runtime/vm.c \
               src/runtime/vm/quickening.c src/runtime/vm/class.c \
               src/runtime/vm/trace_record.c src/runtime/image.c \
               src/runtime/sha256.c src/runtime/verify.c src/runtime/embed.c \
               src/runtime/trace_ir.c src/runtime/jit/regalloc.c src/runtime/jit/snapshot.c \
               src/runtime/jit.c src/runtime/jit_trace.c src/runtime/jit_pure.c src/runtime/jit_pure_a64.c
LIB_SRC     := src/lib/lib.c src/lib/lib_math.c src/lib/lib_str.c src/lib/lib_array.c src/lib/lib_table.c src/lib/lib_sys.c src/lib/lib_co.c src/lib/lib_ext.c src/lib/lib_gfx.c src/lib/lib_love.c src/lib/lib_phys.c src/lib/lib_ldata.c src/lib/lib_gl.c src/lib/lib_ttf.c src/lib/lib_snd.c src/lib/lib_joy.c src/lib/lib_lua.c src/lib/font_ja.c src/lib/lib_ffi.c src/lib/lib_x11.c src/lib/lib_win32.c src/lib/lib_android.c src/lib/lib_typed.c src/lib/lib_vt.c src/lib/lib_zip.c $(wildcard sprintssl/c/*.c) lpcc/c/lpcc_mod.c lpcc/cc/lpcc.c
LIBSRC := $(FRONT_SRC) $(RUNTIME_SRC) $(LIB_SRC) $(GEN)/bundled.c
CLISRC := cli/main.c cli/tool_fmt.c cli/tool_lint.c cli/repl.c cli/boot_img.c
ALLSRC := $(LIBSRC) $(CLISRC)

REL_OBJ := $(patsubst %.c,$(BUILD)/rel/%.o,$(ALLSRC))
DBG_OBJ := $(patsubst %.c,$(BUILD)/dbg/%.o,$(ALLSRC))

$(GEN)/gui.sp: $(GUIPARTS) stdlib/gui
	@mkdir -p $(GEN)
	cat $(GUIPARTS) > $@

$(GEN)/love.sp: $(LOVEPARTS) stdlib/love
	@mkdir -p $(GEN)
	cat $(LOVEPARTS) > $@

$(GEN)/bundled.c: tools/embedsrc.c $(STDSRC) $(GEN)/gui.sp $(GEN)/love.sp Makefile
	@mkdir -p $(GEN)
	$(HOSTCC) -O1 -o $(GEN)/embedsrc tools/embedsrc.c
	$(GEN)/embedsrc $@ gui=$(GEN)/gui.sp love=$(GEN)/love.sp $(foreach f,$(STDSRC),$(basename $(notdir $(f)))=$(f))

# Profile-guided build (build/sprint-pgo): instrument, train on the benchmarks and the language tests, rebuild with the profile.
# Slower to build, ~5-10% faster interpreter and JIT runtime. The default `make` stays profile-free and reproducible.
pgo:
	rm -rf $(BUILD)/pgo
	$(MAKE) BUILD=$(BUILD)/pgo PGO="-fprofile-generate -fprofile-update=single" $(BUILD)/pgo/sprint
	sh tools/pgo_train.sh $(BUILD)/pgo/sprint
	find $(BUILD)/pgo -name '*.o' -delete
	rm -f $(BUILD)/pgo/sprint
	$(MAKE) BUILD=$(BUILD)/pgo PGO="-fprofile-use -fprofile-correction -Wno-error=coverage-mismatch -Wno-missing-profile -Wno-suggest-attribute=cold" $(BUILD)/pgo/sprint
	cp $(BUILD)/pgo/sprint $(BUILD)/sprint-pgo
.PHONY: pgo

.PHONY: all debug analyze test test-san test-embed test-gc-stress test-gc-stack-growth test-gc-stats test-gc-stress-san test-gc-stack-growth-san test-gc-stats-san fuzz bench clean lib
all: $(BUILD)/sprint

# stripped runtime (no debug info): the dev build keeps -g
.PHONY: min
min: $(BUILD)/sprint
	strip -o $(BUILD)/sprint-min $(BUILD)/sprint

lib: $(BUILD)/libsprint.a

$(BUILD)/libsprint.a: $(filter-out $(BUILD)/rel/cli/%,$(REL_OBJ))
	rm -f $@
	ar rcs $@ $^

debug: $(BUILD)/sprint-san

# sprint-boot compiles the programs behind `sprint lua` and `sprint love`, which then are a part of sprint (cli/boot_img.c)
BOOT_DIR = $(BUILD)/boot
$(BUILD)/sprint-boot: $(REL_OBJ)
	$(CC) $(CFLAGS_REL) $(LDHARDEN) -o $@ $^ -lm -ldl

$(BOOT_DIR)/boot_img.o: $(BUILD)/sprint-boot cli/boot_img.c cli/boot_img.h
	@mkdir -p $(BOOT_DIR)
	printf 'import lua\nlua.main()\n' > '$(BOOT_DIR)/<lua>'
	printf 'import lovelua\nlovelua.main()\n' > '$(BOOT_DIR)/<love>'
	cd $(BOOT_DIR) && ../sprint-boot compile -o lua.spc '<lua>' && ../sprint-boot compile -o love.spc '<love>'
	$(CC) $(CFLAGS_REL) -DSP_BOOT_DIR='"$(BOOT_DIR)"' -c -o $@ cli/boot_img.c

$(BUILD)/sprint: $(filter-out $(BUILD)/rel/cli/boot_img.o,$(REL_OBJ)) $(BOOT_DIR)/boot_img.o
	$(CC) $(CFLAGS_REL) $(LDHARDEN) -o $@ $^ -lm -ldl

$(BUILD)/sprint-san: $(DBG_OBJ)
	$(CC) $(CFLAGS_DBG) -o $@ $^ -lm -ldl $(LDFLAGS_DBG)

# The interpreter loop is the one file where -fno-strict-overflow costs ~30% (it blocks loop and branch folding in the
# dispatch switch). vm.c does not rely on signed wrap-around: every checked operation uses unsigned or builtin overflow
# helpers, and the UBSan build runs the whole suite. vm.c alone therefore uses the compiler default.
# Same reasoning for control-flow protection: every computed-goto handler is an indirect-branch target, and -fcf-protection=full
# plants an endbr64 at each of them. The targets are labels inside this one function (a jump table of constants, never a
# function pointer from data), so vm.o alone is built with -fcf-protection=none; everything else keeps =full.
VMEXTRA ?= -fcf-protection=none
$(BUILD)/rel/src/runtime/vm.o: CFLAGS_REL += -fstrict-overflow $(VMEXTRA)

# the native C compiler is a self-contained file with its own style: the strict interpreter warnings do not apply to it
$(BUILD)/rel/src/lib/lib_gfx.o $(BUILD)/dbg/src/lib/lib_gfx.o: src/lib/gfx2d.inc src/lib/canvas.h
$(BUILD)/rel/src/lib/lib_gl.o $(BUILD)/dbg/src/lib/lib_gl.o: src/lib/blocks.inc src/lib/glsl.inc src/lib/gl_run.inc src/lib/gl_draw.inc src/lib/gpu.inc src/lib/canvas.h
$(BUILD)/rel/src/lib/lib_x11.o $(BUILD)/dbg/src/lib/lib_x11.o: src/lib/x11_ctl.inc src/lib/glx.inc src/lib/canvas.h
$(BUILD)/rel/src/lib/lib_win32.o $(BUILD)/dbg/src/lib/lib_win32.o: src/lib/win32_ctl.inc src/lib/wgl.inc src/lib/canvas.h
$(BUILD)/rel/src/lib/lib_snd.o $(BUILD)/dbg/src/lib/lib_snd.o: src/lib/snd_dec.inc src/lib/snd_mp3.inc src/lib/snd_mp3tab.inc src/lib/snd_fx.inc src/lib/snd_theora.inc src/lib/x11_ctl.inc src/lib/win32_ctl.inc
$(BUILD)/rel/src/lib/lib_ttf.o $(BUILD)/dbg/src/lib/lib_ttf.o: src/lib/ttf.inc src/lib/ttf_mono.inc
$(BUILD)/rel/src/lib/lib_phys.o $(BUILD)/dbg/src/lib/lib_phys.o: src/lib/box2d.inc
$(BUILD)/rel/lpcc/cc/lpcc.o: lpcc/cc/prelude.inc lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc
$(BUILD)/dbg/lpcc/cc/lpcc.o: lpcc/cc/prelude.inc lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc
$(BUILD)/rel/lpcc/cc/lpcc.o: CFLAGS_REL += -w
$(BUILD)/dbg/lpcc/cc/lpcc.o: CFLAGS_DBG += -w
# the same for the Sprint OS kernel and user builds (os/os.mk)
OSLPCC = $(BUILD)/os/k/lpcc/cc/lpcc.o $(BUILD)/os/u/lpcc/cc/lpcc.o
$(OSLPCC): lpcc/cc/prelude.inc lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc
$(OSLPCC): OSKFLAGS += -w
$(OSLPCC): OSUFLAGS += -w

$(BUILD)/rel/%.o: %.c src/sp.h src/sprint.h Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_REL) -MMD -c -o $@ $<

$(BUILD)/dbg/%.o: %.c src/sp.h src/sprint.h Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_DBG) -MMD -c -o $@ $<

# image fuzzer (ASan + UBSan): make fuzz IMAGE=x.spc ITER=20000 SEED=1
IMAGE ?= build/fuzz-seed.spc
ITER  ?= 5000
SEED  ?= 1
fuzz: $(BUILD)/sprint-san
	$(CC) $(CFLAGS_DBG) -o $(BUILD)/fuzz-image tools/fuzz_image.c $(filter-out $(BUILD)/dbg/cli/%,$(DBG_OBJ)) -lm -ldl $(LDFLAGS_DBG)
	@for t in class coroutine defer2 closures match sort hof iter errors cls_super2 json; do \
	  $(BUILD)/sprint-san compile -o $(BUILD)/fuzz-seed.spc $$(ls tests/cases/*/$$t.sp) && \
	  ASAN_OPTIONS=detect_leaks=0 $(BUILD)/fuzz-image $(BUILD)/fuzz-seed.spc $(ITER) $(SEED) || exit 1; \
	done

analyze: $(GEN)/bundled.c
	@for f in $(ALLSRC); do \
	  echo "analyze $$f"; \
	  $(CC) $(STD) $(WARN) -O1 $(INC) -fanalyzer $(call cc-opt,-fstrict-flex-arrays=3) \
	    -fsyntax-only $$f || exit 1; \
	done

# clang -Weverything (minus the checks that contradict this code base on purpose: unsafe-buffer-usage wants span types,
# padded is the explicit ABI padding of SpValue, declaration-after-statement is C89 style, the C++98/pre-C11 compat checks
# are irrelevant). Together with the GCC build above and `make analyze` this is the strictest gate: `make strict`.
CLANG ?= clang
CLANG_STRICT := -std=c11 -Weverything -Werror -Wno-unsafe-buffer-usage -Wno-padded -Wno-declaration-after-statement \
                -Wno-pre-c11-compat -Wno-c++98-compat -Wno-covered-switch-default -Wno-switch-default \
                -Wno-disabled-macro-expansion -Wno-unknown-warning-option
strict-clang: $(GEN)/bundled.c
	@for f in $(ALLSRC); do \
	  echo "clang $$f"; \
	  $(CLANG) $(CLANG_STRICT) $(INC) -DNDEBUG_SP -fsyntax-only $$f || exit 1; \
	done
strict: all debug analyze strict-clang
.PHONY: strict-clang strict

# shared libraries used by the ffi tests (the C++ one only when a C++ compiler exists)
FFI_LIBS := $(BUILD)/libctest.so $(if $(shell command -v c++ 2>/dev/null),$(BUILD)/libcxxtest.so)
$(BUILD)/libctest.so: tests/ffi/ctest.c
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -shared -fPIC -o $@ $<
$(BUILD)/libcxxtest.so: tests/ffi/cxxtest.cpp
	@mkdir -p $(BUILD)
	c++ -std=c++17 -O2 -Wall -Wextra -Werror -shared -fPIC -o $@ $<

check-deps:
	@if [ -d os/drivers ]; then python3 tools/check_deps.py os/drivers uio typed str math; fi

# LPCC, the C compiler (lpcc/cc/lpcc.c, as fast as TCC): the command line build/lpcc, and the Sprint module `lpcc` (lpcc/c/lpcc_mod.c)
# the built-in headers and libc are plain C text (libc_head.h, libc_lib.c); prelude.inc is those two turned into string constants
lpcc/cc/prelude.inc: lpcc/cc/libc_head.h lpcc/cc/immintrin_head.h lpcc/cc/libc_lib.c
	{ echo '/* generated from libc_head.h and libc_lib.c by make; do not edit */'; \
	  echo 'static const char PRELUDE_HEAD[] ='; cat lpcc/cc/libc_head.h lpcc/cc/immintrin_head.h | sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/'; echo ';'; \
	  echo 'static const char PRELUDE_LIB[] ='; sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/' lpcc/cc/libc_lib.c; echo ';'; } > $@
$(BUILD)/lpcc: lpcc/cc/lpcc.c lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc lpcc/cc/lpcc_main.c lpcc/cc/prelude.inc
	@mkdir -p $(BUILD)
	$(CC) -O2 -o $@ lpcc/cc/lpcc.c lpcc/cc/lpcc_main.c

# LPCC as a static-PIE Linux program: the form SprintOS's Linux layer (linuxd) can load (a fixed-address ET_EXEC below 512 GiB cannot be)
$(BUILD)/lpcc-pie: lpcc/cc/lpcc.c lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc lpcc/cc/lpcc_main.c lpcc/cc/prelude.inc
	@mkdir -p $(BUILD)
	$(CC) -O2 -static-pie -o $@ lpcc/cc/lpcc.c lpcc/cc/lpcc_main.c

# LPCC as a program for Sprint OS (the Shell runs it through the Linux layer): static-PIE, and what it writes is PIE by default
$(BUILD)/os/lpcc: lpcc/cc/lpcc.c lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc lpcc/cc/lpcc_arm64.inc lpcc/cc/lpcc_irarm64.inc lpcc/cc/lpcc_main.c lpcc/cc/prelude.inc
	@mkdir -p $(BUILD)/os
	musl-gcc -static-pie -O2 -w -DLPCC_DEFAULT_PIE -o $@ lpcc/cc/lpcc.c lpcc/cc/lpcc_main.c

# compile the C programs of lpcc/tests (with build/lpcc and through the Sprint module) and compare them with gcc
.PHONY: lpcc-test
lpcc-test: $(BUILD)/sprint $(BUILD)/lpcc
	sh lpcc/tests/run.sh
	LPCC_NATIVE=$(BUILD)/lpcc sh lpcc/tests/run.sh

test: check-deps $(BUILD)/sprint $(FFI_LIBS) test-trace-snapshot test-gc-stress test-gc-stack-growth test-gc-stats
	@SPRINT=$(BUILD)/sprint sh tests/run_tests.sh

test-san: $(BUILD)/sprint-san $(FFI_LIBS) test-trace-snapshot-san test-gc-stress-san test-gc-stack-growth-san test-gc-stats-san
	@SPRINT=$(BUILD)/sprint-san sh tests/run_tests.sh

# AddressSanitizer with the object pools off: every VM object is its own malloc block, so a dangling pointer to a collected object
# (a missing GC root) is reported at the first use instead of corrupting a free list. This is how the failed-constructor bug was found.
$(BUILD)/nopool/sprint-san: $(ALLSRC) src/sp.h src/sprint.h Makefile
	@mkdir -p $(BUILD)/nopool
	$(MAKE) BUILD=$(BUILD)/nopool CFLAGS_DBG_EXTRA=-DSP_POOL_MAX=0 $(BUILD)/nopool/dbg-nopool
$(BUILD)/nopool/dbg-nopool: $(ALLSRC) src/sp.h src/sprint.h Makefile
	@mkdir -p $(BUILD)/nopool
	$(CC) $(CFLAGS_DBG) -DSP_POOL_MAX=0 -o $(BUILD)/nopool/sprint-san $(ALLSRC) -lm -ldl $(LDFLAGS_DBG)
	@touch $@
test-san-nopool: $(BUILD)/nopool/dbg-nopool $(FFI_LIBS)
	@SPRINT=$(BUILD)/nopool/sprint-san sh tests/run_tests.sh
# ... and with a collection at every allocation, on the language and class tests (an ASan run of the whole suite that way takes
# half an hour): the output must still equal the expected output
test-san-nopool-stress: $(BUILD)/nopool/dbg-nopool
	@fail=0; for f in $(filter-out %/stress.sp %/gc.sp,$(wildcard tests/cases/lang/*.sp)) tests/cases/class/class.sp tests/cases/class/cls_super2.sp; do \
	  b=$${f%.sp}; [ -f $$b.out ] || continue; args=""; [ -f $$b.args ] && args=$$(cat $$b.args); \
	  out=$$(SPRINT_GC_STRESS=1 ASAN_OPTIONS=detect_leaks=0 $(BUILD)/nopool/sprint-san run --deterministic $$args $$f 2>/dev/null); \
	  [ "$$out" = "$$(cat $$b.out)" ] || { echo "FAIL (gc stress, no pool) $$f"; fail=1; }; \
	done; [ $$fail = 0 ] && echo 'gc stress without pools: language and class tests clean'

# ... and the JIT tests with everything compiled at the first opportunity. In these builds the collector also checks that every stack slot
# compiled code publishes was written (stack_verify in gc.c). Slow programs are cut off after 20 seconds.
test-san-nopool-jit: $(BUILD)/nopool/dbg-nopool
	@mkdir -p $(BUILD)/gcslots
	@ls tests/cases/jit/*.sp tests/cases/class/*.sp | xargs -P $$(nproc) -I{} sh tools/gcslots.sh $(BUILD)/nopool/sprint-san {} $(BUILD)/gcslots > $(BUILD)/gcslots/all.log
	@! grep '^FAIL' $(BUILD)/gcslots/all.log
	@echo "gc stress without pools, compiled code: $$(grep -c '^ok' $(BUILD)/gcslots/all.log) clean, $$(grep -c '^cut' $(BUILD)/gcslots/all.log) cut off"
.PHONY: test-san-nopool-jit

# (about 15 minutes) The whole suite with a collection at every allocation (and, second, with the JIT compiling every loop and function at its first
# opportunity): any object a C frame or the compiled code forgot to keep reachable shows up as a crash or a wrong result.
test-gc-stress-all: $(BUILD)/sprint $(FFI_LIBS)
	@SPRINT_GC_STRESS=1 SPRINT=$(BUILD)/sprint sh tests/run_tests.sh
	@SPRINT_GC_STRESS=1 SPRINT_JIT_THRESHOLD=2 SPRINT=$(BUILD)/sprint sh tests/run_tests.sh

# valgrind memcheck over the language tests: reads of uninitialised memory (ASan does not see those) fail the build
test-valgrind: $(BUILD)/sprint
	@fail=0; for f in tests/cases/lang/*.sp tests/cases/class/class.sp tests/cases/stdlib/json.sp tests/cases/stdlib/stdlib_iter_str.sp tests/cases/jit/jit_trace_branch.sp tests/cases/jit/jit_strindex.sp; do \
	  valgrind -q --error-exitcode=99 --exit-on-first-error=yes $(BUILD)/sprint run --deterministic $$f >/dev/null 2>$(BUILD)/valgrind.log; rc=$$?; \
	  if [ $$rc = 99 ]; then echo "valgrind: $$f"; head -20 $(BUILD)/valgrind.log; fail=1; fi; \
	done; [ $$fail = 0 ] && echo 'valgrind: no uninitialised reads or invalid accesses'
.PHONY: test-san-nopool test-san-nopool-stress test-gc-stress-all test-valgrind

# Force the mark stack to one entry so the allocation-free heap-rescan fallback is exercised.
test-gc-stress: $(BUILD)/sprint
	@SPRINT_GC_STRESS=1 SPRINT_GC_MARK_LIMIT=1 $(BUILD)/sprint run tests/cases/lang/gc.sp > $(BUILD)/gc-stress.out
	@cmp $(BUILD)/gc-stress.out tests/cases/lang/gc.out && echo 'gc: stress + one-slot mark fallback + cyclic graph + stats verified'
	@SPRINT_GC_STRESS=1 $(BUILD)/sprint run tests/cases/lang/ctor_fast.sp > $(BUILD)/ctor-stress.out
	@cmp $(BUILD)/ctor-stress.out tests/cases/lang/ctor_fast.out && echo 'gc: constructors (including failed ones) survive a collection at every allocation'

test-gc-stress-san: $(BUILD)/sprint-san
	@SPRINT_GC_STRESS=1 SPRINT_GC_MARK_LIMIT=1 ASAN_OPTIONS=detect_leaks=1 $(BUILD)/sprint-san run tests/cases/lang/gc.sp > $(BUILD)/gc-stress-san.out
	@cmp $(BUILD)/gc-stress-san.out tests/cases/lang/gc.out && echo 'gc-san: stress + one-slot mark fallback + cyclic graph + stats verified'

test-gc-stack-growth: $(BUILD)/sprint
	@$(BUILD)/sprint run tests/cases/lang/gc.sp > $(BUILD)/gc-growth.out
	@cmp $(BUILD)/gc-growth.out tests/cases/lang/gc.out && echo 'gc: dynamic mark-stack growth (>1024 references) verified'

test-gc-stack-growth-san: $(BUILD)/sprint-san
	@ASAN_OPTIONS=detect_leaks=1 $(BUILD)/sprint-san run tests/cases/lang/gc.sp > $(BUILD)/gc-growth-san.out
	@cmp $(BUILD)/gc-growth-san.out tests/cases/lang/gc.out && echo 'gc-san: dynamic mark-stack growth (>1024 references) verified'

test-gc-stats: $(BUILD)/sprint
	@$(BUILD)/sprint run tests/runtime/gc_stats.sp > $(BUILD)/gc-stats.out
	@cmp $(BUILD)/gc-stats.out tests/runtime/gc_stats.out && echo 'gc: live_objects increases on allocation and decreases after collection'

test-gc-stats-san: $(BUILD)/sprint-san
	@ASAN_OPTIONS=detect_leaks=1 $(BUILD)/sprint-san run tests/runtime/gc_stats.sp > $(BUILD)/gc-stats-san.out
	@cmp $(BUILD)/gc-stats-san.out tests/runtime/gc_stats.out && echo 'gc-san: live_objects accounting verified'

# C embedding API: build the host programs against the library (release and
# ASan/UBSan builds) and run them.
$(BUILD)/libsprint-san.a: $(filter-out $(BUILD)/dbg/cli/%,$(DBG_OBJ))
	rm -f $@
	ar rcs $@ $^

test-embed: $(BUILD)/libsprint.a $(BUILD)/libsprint-san.a
	$(CC) $(STD) $(WARN) $(HARDEN) -O2 $(INC) -o $(BUILD)/embed_test tests/embed/embed_test.c $(BUILD)/libsprint.a -lm -ldl
	$(CC) $(STD) $(WARN) $(HARDEN) -O0 -g $(INC) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $(BUILD)/embed_test-san tests/embed/embed_test.c $(BUILD)/libsprint-san.a -lm -ldl -fsanitize=address,undefined
	$(BUILD)/embed_test
	$(BUILD)/embed_test-san
	$(CC) $(STD) $(WARN) $(HARDEN) -O2 $(INC) -o $(BUILD)/embed_demo examples/embed/host.c $(BUILD)/libsprint.a -lm -ldl
	$(BUILD)/embed_demo > $(BUILD)/embed_demo.out
	@cmp $(BUILD)/embed_demo.out tests/embed/host_demo.out && echo "embed demo ok"

clean:
	rm -rf $(BUILD)

-include $(REL_OBJ:.o=.d) $(DBG_OBJ:.o=.d)
# Sprint OS lives in its own repository: check it out as os/ (git clone <SprintOS> os) to get the os-* targets; Sprint-Doom goes to examples/doom
-include os/os.mk

# Deliberately not enabled:
#  -Wunsuffixed-float-constants, -Wdeclaration-after-statement, -Wtraditional-conversion   style checks, not defects
#  -Wpadded            SpValue's explicit padding is part of the ABI (SPEC 6.2)
#  -Wtraditional, -Wsystem-headers   obsolete / noise from libc
#  -fanalyzer in the normal build    slow; run `make analyze` instead
#  -Wstrict-overflow                 deprecated in favour of -fno-strict-overflow (enabled above)
#  -Winline                          noise; inlining is the optimiser's business
# Exact floating-point comparison is required by the language (SPEC 7.5/7.6), so
# -Wfloat-equal stays on and each intentional site carries a local, commented pragma.

bench: $(BUILD)/sprint
	tools/bench/run.sh $(BUILD)/sprint

# ---- Copy-and-patch JIT: regenerate the committed stencil table (needs gcc + the assembler; not part of normal builds)
jit-regen: tools/jitgen.c tools/jitlayout.c src/runtime/jit/stencils.S
	$(CC) -O1 $(INC) -o $(GEN)/jitlayout tools/jitlayout.c
	$(GEN)/jitlayout > src/runtime/jit/layout.h
	$(CC) -O1 -o $(GEN)/jitgen tools/jitgen.c
	$(CC) -O2 -c -x assembler-with-cpp -Isrc/runtime/jit -o $(GEN)/stencils.o src/runtime/jit/stencils.S
	$(GEN)/jitgen $(GEN)/stencils.o > src/runtime/jit/stencils.h
.PHONY: jit-regen

# Whole suite with the JIT compiling every loop at its first back edge (the output must equal the interpreter's).
test-jit: $(BUILD)/sprint $(FFI_LIBS) test-trace-snapshot
	@SPRINT_JIT_THRESHOLD=1 SPRINT=$(BUILD)/sprint sh tests/run_tests.sh
.PHONY: test-jit

# TraceJIT records a complete loop iteration before compiling the hot trace.
test-trace-jit: $(BUILD)/sprint $(FFI_LIBS) test-trace-snapshot test-trace-snapshot-budget test-trace-side test-trace-side-cache
	@SPRINT_JIT_THRESHOLD=2 SPRINT_TRACE_JIT=1 SPRINT_TRACE_JIT_F64=1 SPRINT=$(BUILD)/sprint sh tests/run_tests.sh
.PHONY: test-trace-jit

# The same with few registers for a trace: values go to scratch slots nearly everywhere
test-trace-regs: $(BUILD)/sprint $(FFI_LIBS)
	@SPRINT_TRACE_REGS=5 SPRINT_JIT_THRESHOLD=2 SPRINT_TRACE_MIN_ITERS=1 SPRINT=$(BUILD)/sprint sh tests/run_tests.sh
.PHONY: test-trace-regs

# Differential fuzz of the TraceJIT path builder (random branchy int/float loops under four JIT configurations)
fuzz-trace: $(BUILD)/sprint
	python3 tools/jitfuzz_trace.py $(BUILD)/sprint 300 1
	python3 tools/jitfuzz_trace.py $(BUILD)/sprint 300 2
.PHONY: fuzz-trace

# Run the in-file TraceIR verifier/optimizer invariant suite under the strict diagnostics.
test-trace-ir: | $(BUILD)
	$(CC) $(STD) $(WARN) $(HARDEN) -O2 $(INC) -DSPRINT_TRACE_IR_TEST -o $(BUILD)/trace-ir-test src/runtime/trace_ir.c
	$(BUILD)/trace-ir-test
.PHONY: test-trace-ir

# Snapshot map/token/restore invariants used by TraceJIT side exits.
test-trace-snapshot: | $(BUILD)
	$(CC) $(STD) $(WARN) $(HARDEN) -O2 $(INC) -o $(BUILD)/snapshot-test tests/runtime/snapshot_test.c src/runtime/jit/snapshot.c src/runtime/trace_ir.c
	$(BUILD)/snapshot-test
.PHONY: test-trace-snapshot

test-trace-snapshot-san: | $(BUILD)
	$(CC) $(STD) $(WARN) $(HARDEN) -O0 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer $(INC) -o $(BUILD)/snapshot-test-san tests/runtime/snapshot_test.c src/runtime/jit/snapshot.c src/runtime/trace_ir.c -fsanitize=address,undefined
	$(BUILD)/snapshot-test-san
.PHONY: test-trace-snapshot-san

test-trace-side: $(BUILD)/sprint
	# Keep the region JIT cold so this test exercises TraceJIT linking and Side Trace dispatch.
	@SPRINT_JIT_THRESHOLD=10000 SPRINT_TRACE_JIT=1 SPRINT_TRACE_JIT_F64=1 SPRINT_TRACE_JIT_DEBUG=1 $(BUILD)/sprint run tests/cases/jit/jit_trace_side.sp > $(BUILD)/trace-side.log 2>&1
	@grep -Eq 'trace-jit: side-record-request polymorphic_loop@' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: native-link linked_side@32 -> @69' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: result slot=1 kind=2 owner=linked_side@69' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: side-record-request linked_side@69' $(BUILD)/trace-side.log
	@test $$(grep -c 'trace-jit: side-compiled' $(BUILD)/trace-side.log) -ge 3
	@grep -q 'trace-jit: side-hit linked_side@69' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: side-record-request ref_loop@' $(BUILD)/trace-side.log
	@test $$(grep -c 'trace-jit: side-compiled ref_loop@' $(BUILD)/trace-side.log) -eq 5
	@grep -q 'trace-jit: side-compiled ref_loop@.*depth=1 ' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: side-compiled ref_loop@.*depth=2 ' $(BUILD)/trace-side.log
	@test $$(grep -c 'trace-jit: side-compiled ref_loop@.*depth=3 ' $(BUILD)/trace-side.log) -eq 1
	@grep -q 'trace-jit: side-record-request ref_loop@.*depth=2 ' $(BUILD)/trace-side.log
	@grep -q 'trace-jit: side-hit ref_loop@' $(BUILD)/trace-side.log
	@tail -n 18 $(BUILD)/trace-side.log > $(BUILD)/trace-side.out
	@cmp $(BUILD)/trace-side.out tests/cases/jit/jit_trace_side.out && echo 'trace-side: Root + Side-of-Side depth 1/2/3 + bounded branching + linked MISS verified'
	@SPRINT_GC_STRESS=1 SPRINT_JIT_THRESHOLD=10000 SPRINT_TRACE_JIT=1 SPRINT_TRACE_JIT_F64=1 $(BUILD)/sprint run tests/cases/jit/jit_trace_side.sp > $(BUILD)/trace-side-gc.log 2>&1
	@tail -n 18 $(BUILD)/trace-side-gc.log > $(BUILD)/trace-side-gc.out
	@cmp $(BUILD)/trace-side-gc.out tests/cases/jit/jit_trace_side.out && echo 'trace-side: reference values survive GC-stress allocations after native restore'
.PHONY: test-trace-side

# Stress root/side cache admission, parent-child eviction and re-entry across 70 loop sites.
test-trace-side-cache: $(BUILD)/sprint
	@SPRINT_JIT_THRESHOLD=10000 SPRINT_TRACE_JIT=1 SPRINT_TRACE_JIT_F64=1 SPRINT_TRACE_JIT_DEBUG=1 $(BUILD)/sprint run tests/cases/jit/jit_trace_cache.sp > $(BUILD)/trace-side-cache.log 2>&1
	@grep -q 'trace-jit: side-record-request many@' $(BUILD)/trace-side-cache.log
	@test $$(grep -c 'trace-jit: side-compiled many@' $(BUILD)/trace-side-cache.log) -ge 20
	@grep -q 'trace-jit: side-hit many@' $(BUILD)/trace-side-cache.log
	@! grep -q 'trace-jit: rejected many@' $(BUILD)/trace-side-cache.log
	@grep -Eq 'cache=64/[0-9]+B' $(BUILD)/trace-side-cache.log
	@tail -n 3 $(BUILD)/trace-side-cache.log > $(BUILD)/trace-side-cache.out
	@cmp $(BUILD)/trace-side-cache.out tests/cases/jit/jit_trace_cache.out && echo 'trace-side-cache: 70 roots + side variants + bounded LRU verified'
.PHONY: test-trace-side-cache

test-trace-snapshot-budget: $(BUILD)/sprint
	@set +e; SPRINT_JIT_THRESHOLD=2 SPRINT_TRACE_JIT=1 SPRINT_TRACE_JIT_F64=1 SPRINT_TRACE_JIT_DEBUG=1 $(BUILD)/sprint run --max-instr 2000 tests/runtime/snapshot_budget.sp > $(BUILD)/snapshot-budget.log 2>&1; status=$$?; set -e; \
	  test $$status -eq 124 && grep -q 'snapshot slot=.*kind=3' $(BUILD)/snapshot-budget.log && \
	  grep -q 'TimeoutError: instruction limit exceeded' $(BUILD)/snapshot-budget.log && \
	  echo "snapshot-budget: budget exit restored and limit error preserved"
.PHONY: test-trace-snapshot-budget

# native X11 window backend: needs Xvfb (xvfb-run) and libXtst, otherwise skipped
.PHONY: test-x11
test-x11: $(BUILD)/sprint
	@tests/x11/run.sh $(BUILD)/sprint
	@tests/x11/gpu/run.sh $(BUILD)/sprint

# ---- WebAssembly (WASI) build ---------------------------------------------------------------------------------------
# Needs a C compiler that targets wasm32-wasi, e.g. zig:  pip install ziglang  &&  make wasm ZIG="python3 -m ziglang"
# Interpreter only (no machine-code JIT, ffi or native windows); run with: node tools/wasm/run.js run FILE.sp
ZIG        ?= zig
WASM_FLAGS := -target wasm32-wasi -O2 -std=gnu11 -Isrc -DNDEBUG_SP -DSP_NO_JIT -mexception-handling -mllvm -wasm-enable-sjlj \
              -Wl,-z,stack-size=4194304 -Wl,--max-memory=2147483648
.PHONY: wasm test-wasm
wasm: $(BUILD)/sprint.wasm
$(BUILD)/sprint.wasm: $(ALLSRC) src/runtime/wasm_eh.c
	$(ZIG) cc $(WASM_FLAGS) -o $@ $(filter %.c,$^)
test-wasm: $(BUILD)/sprint.wasm
	@tools/wasm/test.sh

# ---- Windows (x86-64) cross build -------------------------------------------------------------------------------------
# make windows ZIG="python3 -m ziglang"   ->  build/sprint.exe   (interpreter + native Win32 window; no JIT / ffi yet)
.PHONY: windows
windows: $(BUILD)/sprint.exe
$(BUILD)/sprint.exe: $(ALLSRC)
	$(ZIG) cc -target x86_64-windows-gnu -O2 -fomit-frame-pointer -std=gnu11 -Isrc -DNDEBUG_SP -Wl,--stack,8388608 -o $@ $(filter %.c,$^) -lgdi32 -luser32 -ladvapi32 -lshell32

# ---- AArch64 Linux (cross build, run under qemu-user) ------------------------------------------------------------------
# apt install qemu-user libc6-arm64-cross;  make test-arm64 ZIG="python3 -m ziglang"
# The AArch64 build has the interpreter, the pure-function/leaf JIT, the region JIT and the TraceJIT (see docs/design/perf-policy.md).
# `make arm64-static` builds a static musl binary that runs on Android (adb shell) and any aarch64 Linux: see docs/design/arm64-bench.md
.PHONY: arm64 test-arm64 arm64-static
arm64: $(BUILD)/sprint-a64
A64TRACE ?= -DSP_A64_TRACE
$(BUILD)/sprint-a64: $(ALLSRC) src/runtime/jit/stencils_a64.h src/runtime/jit/layout_a64.h src/runtime/jit/trace_a64.inc src/runtime/jit/trace_a64_stubs.inc src/runtime/jit/raw_a64.inc
	$(ZIG) cc -target aarch64-linux-gnu -O2 -std=gnu11 -Isrc -DNDEBUG_SP -DSP_A64_REGION $(A64TRACE) -o $@ $(filter %.c,$^) -lm -ldl

# build on an aarch64 machine itself (Termux on Android, a Raspberry Pi ...): make arm64-native CC=clang
arm64-native: $(BUILD)/sprint-a64-native
$(BUILD)/sprint-a64-native: $(ALLSRC) src/runtime/jit/stencils_a64.h src/runtime/jit/layout_a64.h src/runtime/jit/trace_a64.inc src/runtime/jit/trace_a64_stubs.inc src/runtime/jit/raw_a64.inc
	$(CC) $(A64OPT) -std=gnu11 -Isrc -DNDEBUG_SP -DSP_A64_REGION $(A64TRACE) -o $@ $(filter %.c,$^) -lm
A64OPT ?= -O2
.PHONY: arm64-native

arm64-static: $(BUILD)/sprint-a64-static
$(BUILD)/sprint-a64-static: $(ALLSRC) src/runtime/jit/stencils_a64.h src/runtime/jit/layout_a64.h src/runtime/jit/trace_a64.inc src/runtime/jit/trace_a64_stubs.inc src/runtime/jit/raw_a64.inc
	$(ZIG) cc -target aarch64-linux-musl -static -O2 -std=gnu11 -Isrc -DNDEBUG_SP -DSP_A64_REGION $(A64TRACE) -o $@ $(filter %.c,$^) -lm

# regenerate the AArch64 stencil header (needs zig and qemu-user): layout_a64.h from a target build of tools/jitlayout.c, stencils_a64.h from
# stencils_a64.S (the stencil list and order come from the x86-64 stencils.h; stencils not yet ported are empty)
.PHONY: jit-regen-a64
jit-regen-a64: tools/jitgen.c tools/jitlayout.c src/runtime/jit/stencils_a64.S
	$(CC) -O1 -o $(GEN)/jitgen tools/jitgen.c
	$(ZIG) cc -target aarch64-linux-gnu -O1 -Isrc -DNDEBUG_SP -DSP_A64_REGION -o $(GEN)/jitlayout_a64 tools/jitlayout.c
	QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64 $(GEN)/jitlayout_a64 > src/runtime/jit/layout_a64.h
	$(ZIG) cc -target aarch64-linux-gnu -c -x assembler-with-cpp -Isrc/runtime/jit -o $(GEN)/stencils_a64.o src/runtime/jit/stencils_a64.S
	$(GEN)/jitgen $(GEN)/stencils_a64.o src/runtime/jit/stencils.h > src/runtime/jit/stencils_a64.h
test-arm64: $(BUILD)/sprint-a64
	@SPRINT_A64=$(BUILD)/sprint-a64 sh tools/arm64/test.sh

# the Sprint assembler against NASM (needs nasm): ~37000 instruction encodings in 16/32/64-bit mode plus label-heavy programs
asm-check: $(BUILD)/sprint
	python3 tools/asm/check.py
.PHONY: asm-check

# the Sprint AArch64 assembler against llvm-mc (needs llvm-mc)
asm-a64-check: $(BUILD)/sprint
	python3 tools/asm/check_a64.py
.PHONY: asm-a64-check

# boots the bootloader that examples/boot/boot.sp assembles (all in Sprint) under QEMU, up to 64-bit long mode
boot-test: $(BUILD)/sprint
	@SPRINT=$(BUILD)/sprint sh tests/boot/run.sh
.PHONY: boot-test

# long protocol fuzzing: make fuzz-sprintssl ROUNDS=40 SEEDS=10 (mutated TLS / QUIC / H2 / H3 / QPACK / HPACK input) plus the C decoders under ASan + UBSan
ROUNDS ?= 40
SEEDS ?= 10
fuzz-sprintssl: all
	@for s in $$(seq 1 $(SEEDS)); do build/sprint run --allow-read=sprintssl sprintssl/tests/fuzz_proto.sp $(ROUNDS) $$s | grep -E "FAIL|bad" ; done; true
	gcc -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -g -Isprintssl/c tools/fuzz_decoders.c sprintssl/c/brotli.c sprintssl/c/zstd.c sprintssl/c/inflate.c -o $(BUILD)/fuzz_decoders
	ASAN_OPTIONS=detect_leaks=0 $(BUILD)/fuzz_decoders 1000000 1 sprintssl/tests/data/compress/*.br sprintssl/tests/data/compress/*.zst sprintssl/tests/data/compress/*.raw
.PHONY: fuzz-sprintssl

# timing leak test (dudect-style, noisy on shared machines: run it on a quiet one): make test-sprintssl-timing N=200000
N ?= 200000
test-sprintssl-timing:
	gcc -O2 -Isprintssl/c sprintssl/tests/dudect.c sprintssl/c/bn.c sprintssl/c/curve25519.c sprintssl/c/hash.c sprintssl/c/legacy.c sprintssl/c/aead.c sprintssl/c/accel.c sprintssl/c/mlkem.c sprintssl/c/random.c -lm -o $(BUILD)/dudect
	$(BUILD)/dudect $(N)
.PHONY: test-sprintssl-timing

# SprintSSL: known answers, X.509, loopback, constant-time/Wycheproof, hardware-vs-portable, and interop with python's ssl (OpenSSL)
test-sprintssl: all
	@for t in kat_test x509_test tls_loopback cosapps_test key_test server_test server_fuzz_test ocsp_test h2_test compress_test; do build/sprint run --allow-read=sprintssl sprintssl/tests/$$t.sp | grep -E '^(FAIL|ok.*FAIL)' && exit 1; done; true
	sh sprintssl/tests/accel_test.sh
	build/sprint run --allow-read=sprintssl sprintssl/tests/fuzz_test.sp | grep -q "^true"
	build/sprint run --allow-read=sprintssl sprintssl/tests/fuzz_proto.sp 3 | tail -1 | grep -q "^true"
	build/sprint run --max-heap 268435456 --allow-read=sprintssl sprintssl/tests/dos_test.sp | tail -1 | grep -q "^true"
	sh sprintssl/tests/ct_test.sh
	GOMLKEM=$(GOMLKEM) python3 sprintssl/tests/mlkem_test.py
	python3 sprintssl/tests/interop.py
	python3 sprintssl/tests/interop_server.py $(if $(GOCLIENT),--goclient $(GOCLIENT)) $(if $(BRSSL),--brssl $(BRSSL)) $(if $(GOH2),--goh2 $(GOH2)) $(if $(OPENSSL35),--openssl35 $(OPENSSL35))
	@if [ -n "$(BRSSL)$(GOSERVER)$(GOH2)$(OPENSSL35)" ]; then python3 sprintssl/tests/interop_tcp.py $(if $(BRSSL),--brssl $(BRSSL)) $(if $(GOSERVER),--goserver $(GOSERVER)) $(if $(GOH2),--goh2 $(GOH2)) $(if $(OPENSSL35),--openssl $(OPENSSL35)); else echo "interop_tcp: set BRSSL=/path/to/brssl and/or GOSERVER=/path/to/goserver to run the BearSSL / Go peers"; fi
	@if python3 -c "import aioquic" 2>/dev/null; then python3 sprintssl/tests/interop_quic.py build/sprint; else echo "interop_quic: pip install aioquic to run the QUIC peer"; fi
.PHONY: test-sprintssl

# SprintSSL on AArch64 under qemu-user (see sprintssl/tests/a64_test.sh)
test-sprintssl-a64:
	sh sprintssl/tests/a64_test.sh
.PHONY: test-sprintssl-a64
