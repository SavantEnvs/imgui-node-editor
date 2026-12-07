#!/usr/bin/env bash
#
# mayhem/test.sh — run upstream's CTest suite (tests/, built by mayhem/build.sh into build-tests/).
# The tests assert editor behaviour (node/link/group geometry, settings round-trips, crude_json
# parse/dump results, ...); tests of open upstream findings are WILL_FAIL in CTest.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

if [ ! -x build-tests/node_editor_tests ] || [ ! -f build-tests/CTestTestfile.cmake ]; then
  echo "build-tests/ is missing: mayhem/build.sh did not build the test suite" >&2
  emit_ctrf cmake-ctest 0 1 0
  exit 1
fi

log=$(mktemp)
(cd build-tests && ctest --output-on-failure -j"$MAYHEM_JOBS") 2>&1 | tee "$log"
summary=$(grep -E '[0-9]+% tests passed, [0-9]+ tests? failed out of [0-9]+' "$log" | tail -1)
if [ -z "$summary" ]; then
  echo "no CTest summary line" >&2
  emit_ctrf cmake-ctest 0 1 0
  exit 1
fi
failed=$(sed -E 's/.* ([0-9]+) tests? failed out of ([0-9]+).*/\1/' <<<"$summary")
total=$(sed -E 's/.* failed out of ([0-9]+).*/\1/' <<<"$summary")
skipped=$(grep -cE '\*\*\*Skipped|Not Run' "$log" || true)
passed=$(( total - failed - skipped ))
[ "$passed" -ge 0 ] || passed=0
rm -f "$log"
emit_ctrf cmake-ctest "$passed" "$failed" "$skipped"
