#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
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
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.# 4) Beat grid / beat map protobuf blobs.
for s in beatgrid2_128bpm beatmap_120bpm beatgrid1_legacy; do
  check "beats_$s" beats "mayhem/fuzz_beats/testsuite/$s" "mayhem/golden/beats_$s.txt"
done
# 5) Waveform analysis blobs.
for s in waveform_32 waveform_stems; do
  check "$s" waveform "mayhem/fuzz_waveform/testsuite/$s" "mayhem/golden/$s.txt"
done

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

T="$SRC/build-test"
for b in "$T/hid_reportdescriptor_test" "$T/rekordbox_selftest" "$T/serato_selftest" "$T/beats_selftest" "$T/waveform_selftest" "$T/serato_beatgrid_selftest"; do
  [ -x "$b" ] || { echo "missing $b — mayhem/build.sh did not build the oracle" >&2; emit_ctrf "gtest+golden" 0 1; exit 1; }
done
passed=0; failed=0

# 1) Upstream's own gtest suite for the HID report descriptor parser.
log=$(mktemp)
"$T/hid_reportdescriptor_test" >"$log" 2>&1
rc=$?
cat "$log"
gp=$(sed -n 's/^\[  PASSED  \] \([0-9]*\) test.*/\1/p' "$log" | tail -1)
gf=$(sed -n 's/^\[  FAILED  \] \([0-9]*\) test.*/\1/p' "$log" | tail -1)
gp=${gp:-0}; gf=${gf:-0}
if [ "$gp" -eq 0 ] && [ "$gf" -eq 0 ]; then gf=1; fi   # no gtest summary = runner did not run
if [ "$rc" -ne 0 ] && [ "$gf" -eq 0 ]; then gf=1; fi
passed=$((passed+gp)); failed=$((failed+gf))
rm -f "$log"

# 2) Known-answer dumps of the Rekordbox Kaitai parsers on the committed seeds.
check() { # <name> <kind> <input> <golden>
  local out
  if [ "$2" = serato ]; then out=$("$T/serato_selftest" "$3" 2>/dev/null);
  elif [ "$2" = beats ]; then out=$("$T/beats_selftest" "$3" 2>/dev/null);
  elif [ "$2" = waveform ]; then out=$("$T/waveform_selftest" "$3" 2>/dev/null);
  elif [ "$2" = beatgrid ]; then out=$("$T/serato_beatgrid_selftest" "$3" 2>/dev/null);
  else out=$("$T/rekordbox_selftest" "$2" "$3" 2>&1); fi
  if [ "$out" == "$(cat "$4")" ]; then echo "PASS $1"; passed=$((passed+1));
  else echo "FAIL $1"; diff <(echo "$out") "$4"; failed=$((failed+1)); fi
}
check rekordbox_anlz anlz mayhem/fuzz_rekordbox_anlz/testsuite/beatgrid_path.DAT mayhem/golden/rekordbox_anlz.txt
check rekordbox_pdb pdb mayhem/fuzz_rekordbox_pdb/testsuite/artists.pdb mayhem/golden/rekordbox_pdb.txt
# 3) Serato Markers_/Markers2 tags from upstream's own test data (src/test/serato/data).
S=mayhem/fuzz_serato_markers/testsuite
for s in mp3_markers2_hotcue-colors mp3_markers2_saved-loops mp3_markers__hotcue-colors \
         mp4_markers2_hotcues-and-loops flac_markers2_bpmlock ogg_markers2_track-color-993333; do
  check "serato_$s" serato "$S/$s" "mayhem/golden/serato_$s.txt"
done
# 4) Beat grid / beat map protobuf blobs.
for s in beatgrid2_128bpm beatmap_120bpm beatgrid1_legacy; do
  check "beats_$s" beats "mayhem/fuzz_beats/testsuite/$s" "mayhem/golden/beats_$s.txt"
done
# 5) Waveform analysis blobs.
for s in waveform_32 waveform_stems; do
  check "$s" waveform "mayhem/fuzz_waveform/testsuite/$s" "mayhem/golden/$s.txt"
done
# 6) Serato BeatGrid tags from upstream's own test data, parsed, round-tripped and imported.
for s in mp3_analyzed mp3_manual-beatgrid-changing-tempo mp4_analyzed flac_analyzed; do
  check "serato_beatgrid_$s" beatgrid "mayhem/fuzz_serato_beatgrid/testsuite/$s" "mayhem/golden/serato_beatgrid_$s.txt"
done

emit_ctrf "gtest+golden" "$passed" "$failed" 0
