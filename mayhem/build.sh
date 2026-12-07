#!/usr/bin/env bash
#
# mayhem/build.sh — imgui-node-editor: four libFuzzer harnesses (+ -standalone reproducers) and
# upstream's own CTest suite (tests/), built offline against the Dear ImGui revision cached in the
# image at /opt/toolchains/deps/imgui-b085dd8 (see mayhem/Dockerfile).
#
# Re-runnable: every step overwrites its outputs; build dirs are build-fuzz/ and build-tests/,
# both covered by upstream's `/[Bb]uild*/` .gitignore entry.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${IMGUI_DEP:=/opt/toolchains/deps/imgui-b085dd8}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
[ -f "$IMGUI_DEP/lib/libimgui.a" ] || { echo "missing $IMGUI_DEP (Dear ImGui dependency)" >&2; exit 1; }

EDITOR_SOURCES="crude_json imgui_canvas imgui_node_editor imgui_node_editor_api"
HARNESSES="fuzz_crude_json fuzz_settings fuzz_editor_ops fuzz_bezier"
INC="-I$SRC -I$SRC/mayhem/harnesses -I$IMGUI_DEP/src"
# Asserts stay on (no -DNDEBUG): IM_ASSERT/CRUDE_ASSERT default to assert().
CXXSTD="-std=c++14 -O1"

OUT=build-fuzz
mkdir -p "$OUT/fuzz" "$OUT/standalone"

# 1) The editor itself, sanitized: once with SanCov for the libFuzzer binaries, once without for
#    the standalone reproducers (which have no libFuzzer runtime).
pids=()
for s in $EDITOR_SOURCES; do
  $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link $INC -c "$s.cpp" -o "$OUT/fuzz/$s.o" & pids+=($!)
  $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $INC -c "$s.cpp" -o "$OUT/standalone/$s.o" & pids+=($!)
done
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o" & pids+=($!)
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o" & pids+=($!)
for p in "${pids[@]}"; do wait "$p"; done

# 2) Each harness twice: libFuzzer binary and -standalone reproducer, both in /mayhem.
pids=()
for h in $HARNESSES; do
  ( $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $INC "mayhem/harnesses/$h.cpp" \
        "$OUT"/fuzz/*.o "$OUT/lsan_off.o" "$IMGUI_DEP/lib/libimgui.a" -o "$SRC/$h" ) & pids+=($!)
  ( $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $INC "mayhem/harnesses/$h.cpp" "$OUT/standalone_main.o" \
        "$OUT"/standalone/*.o "$OUT/lsan_off.o" "$IMGUI_DEP/lib/libimgui.a" -o "$SRC/$h-standalone" ) & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done

# 3) Upstream's test suite with its normal flags (tests/CMakeLists.txt), against the cached ImGui.
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release -DIMGUI_DIR="$IMGUI_DEP/src" \
      -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build-tests -j"$MAYHEM_JOBS"
