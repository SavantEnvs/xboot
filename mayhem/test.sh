#!/usr/bin/env bash
#
# mayhem/test.sh — run the two suites built by mayhem/build.sh:
#  * xboot_wboxtest: upstream's own whitebox suite (src/wboxtest), the host-runnable groups
#    (crypto, path, stdio/sprintf, block/ramdisk). Each assert prints [OKAY] or [FAIL].
#  * xboot_selftest: known-answer checks of the fuzzed parsers that wboxtest doesn't test (JSON,
#    URI, UTF-8, GNSS NMEA, and the FAT/tar/cpio/ext2 drivers through the VFS). Prints PASS/FAIL.
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

RUNNER="$SRC/mayhem/out/xboot_selftest"
WBT="$SRC/mayhem/out/xboot_wboxtest"
for r in "$RUNNER" "$WBT"; do
  if [ ! -x "$r" ]; then
    echo "missing $r — run mayhem/build.sh first" >&2
    emit_ctrf "xboot-selftest+wboxtest" 0 1
    exit 1
  fi
done

# Upstream wboxtest: 14 tests, 39 asserts. A missing assert line (e.g. a no-op binary) is a failure.
wout=$("$WBT" 2>&1); wrc=$?
echo "$wout"
wpassed=$(grep -c '\[OKAY\]' <<<"$wout" || true)
wfailed=$(grep -c '\[FAIL\]' <<<"$wout" || true)
WEXPECTED=39
if [ "$wpassed" -lt "$WEXPECTED" ] && [ "$wfailed" -eq 0 ]; then wfailed=$(( WEXPECTED - wpassed )); fi
if [ "$wrc" -ne 0 ] && [ "$wfailed" -eq 0 ]; then wfailed=1; fi
if ! grep -q 'wboxtest done' <<<"$wout" && [ "$wfailed" -eq 0 ]; then wfailed=1; fi

out=$("$RUNNER" "$SRC/mayhem" 2>&1); rc=$?
echo "$out"
passed=$(grep -c '^PASS ' <<<"$out" || true)
failed=$(grep -c '^FAIL ' <<<"$out" || true)
# The suite has EXPECTED checks; any missing one (e.g. a no-op binary) counts as failed.
EXPECTED=36
if [ "$passed" -lt "$EXPECTED" ] && [ "$failed" -eq 0 ]; then failed=$(( EXPECTED - passed )); fi
if [ "$rc" -ne 0 ] && [ "$failed" -eq 0 ]; then failed=1; fi
echo "wboxtest: $wpassed passed, $wfailed failed; selftest: $passed passed, $failed failed"
emit_ctrf "xboot-selftest+wboxtest" $(( passed + wpassed )) $(( failed + wfailed ))
