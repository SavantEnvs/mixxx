#!/usr/bin/env bash
#
# mayhem/build.sh — build mixxx's fuzz harnesses and the functional oracle.
#
# Mixxx itself is one huge Qt6 application library; the harnesses here compile
# just the untrusted-input parsers they fuzz, straight from the upstream tree:
#   - lib/rekordbox-metadata (Kaitai Rekordbox export.pdb / ANLZ parsers) +
#     lib/kaitai's kaitaistream runtime, with the same KS_STR_ENCODING_NONE
#     definition upstream's CMake `Kaitai` target uses;
#   - src/controllers/hid/hidreportdescriptor.cpp (USB HID descriptor parser),
#     moc'ed and linked against the distro Qt6Core like mixxx-lib;
#   - src/track/serato/markers{,2}.cpp (Serato cue/loop/colour tags) and the
#     handful of mixxx-lib sources they call, against Qt6Core/Gui + TagLib;
#   - src/track/beats.cpp (Beats::fromByteArray) with protoc-generated
#     src/proto/beats.proto code, against protobuf-lite;
#   - src/waveform/waveform.cpp (Waveform(QByteArray)) with src/proto/waveform.proto;
#   - src/track/serato/beatgrid.cpp + beatsimporter.cpp (Serato BeatGrid tag -> Beats).
# Outputs: /mayhem/fuzz_<name> (libFuzzer) and /mayhem/fuzz_<name>-standalone,
# plus the upstream gtest suite for the HID parser in build-test/ for test.sh.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STANDALONE_FUZZ_MAIN:?STANDALONE_FUZZ_MAIN must be set (provided by the base image)}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

MOC=/usr/lib/qt6/libexec/moc
read -r -a QT_CFLAGS <<< "$(pkg-config --cflags Qt6Core)"
read -r -a QT_LIBS <<< "$(pkg-config --libs Qt6Core)"
# The Serato parsers use QColor (Qt6Gui) and TagLib's file-type headers.
read -r -a SER_CFLAGS <<< "$(pkg-config --cflags Qt6Core Qt6Gui taglib)"
read -r -a SER_LIBS <<< "$(pkg-config --libs Qt6Core Qt6Gui taglib)"
# The upstream sources the Serato Markers_/Markers2 target links (from mixxx-lib's list).
# Beats::fromByteArray: the beats sources plus the generated src/proto/beats.proto code
# (mixxx-lib's `mixxx-proto` target), linked against the distro protobuf-lite.
read -r -a PB_CFLAGS <<< "$(pkg-config --cflags Qt6Core protobuf-lite)"
read -r -a PB_LIBS <<< "$(pkg-config --libs Qt6Core protobuf-lite)"
BEATS_SRCS=(src/track/beats.cpp src/track/beatutils.cpp src/track/bpm.cpp src/audio/frame.cpp
    src/util/fpclassify.cpp)
SERATO_SRCS=(src/track/serato/markers.cpp src/track/serato/markers2.cpp
    src/track/serato/color.cpp src/track/cueinfo.cpp src/util/color/colorpalette.cpp
    src/util/color/predefinedcolorpalettes.cpp src/util/logger.cpp)
BEATGRID_SRCS=(src/track/serato/beatgrid.cpp src/track/serato/beatsimporter.cpp)
read -r -a SAN <<< "$SANITIZER_FLAGS"
read -r -a DBG <<< "$DEBUG_FLAGS"
read -r -a COV <<< "$COVERAGE_FLAGS"
CXXSTD=(-std=c++20 -fPIC)

# --- sanitized fuzz build (out of tree, gitignored by upstream's /build*) -----
B="$SRC/build-fuzz"
mkdir -p "$B"
CXXF=("${CXXSTD[@]}" -O1 "${SAN[@]}" "${DBG[@]}" -fsanitize=fuzzer-no-link)

"$MOC" -I"$SRC/src" "$SRC/src/controllers/hid/hidreportdescriptor.h" \
    -o "$B/moc_hidreportdescriptor.cpp"

mkdir -p "$B/gen/proto"
protoc -I"$SRC/src/proto" --cpp_out="$B/gen/proto" "$SRC/src/proto/beats.proto" "$SRC/src/proto/waveform.proto"

compile() { # <out.o> <src> [extra flags...]
    local out="$1" src="$2"; shift 2
    "$CXX" "${CXXF[@]}" "$@" -c "$src" -o "$out"
}
KAI=(-I"$SRC/lib/kaitai" -I"$SRC/lib/rekordbox-metadata")
compile "$B/kaitaistream.o" "$SRC/lib/kaitai/kaitai/kaitaistream.cpp" -DKS_STR_ENCODING_NONE -I"$SRC/lib/kaitai" &
# The Kaitai-generated constructors call _clean_up() when _read() throws, and _clean_up()
# tests n_* presence flags that _read() had not assigned yet: UBSan's `bool` check fires on
# that uninitialized (but benign, empty-branch) load for nearly every truncated input, so
# only that one check is relaxed, only on the two generated files. ASan and the rest of UBSan
# stay on and halting.
KAI_RELAX=(-fno-sanitize=bool)
compile "$B/rekordbox_pdb.o" "$SRC/lib/rekordbox-metadata/rekordbox_pdb.cpp" "${KAI[@]}" "${KAI_RELAX[@]}" &
compile "$B/rekordbox_anlz.o" "$SRC/lib/rekordbox-metadata/rekordbox_anlz.cpp" "${KAI[@]}" "${KAI_RELAX[@]}" &
compile "$B/hidreportdescriptor.o" "$SRC/src/controllers/hid/hidreportdescriptor.cpp" \
    -I"$B" -I"$SRC/src" "${QT_CFLAGS[@]}" -include cstring -include cmath &
compile "$B/fuzz_rekordbox_pdb.o" "$SRC/mayhem/harnesses/fuzz_rekordbox_pdb.cpp" "${KAI[@]}" &
compile "$B/fuzz_rekordbox_anlz.o" "$SRC/mayhem/harnesses/fuzz_rekordbox_anlz.cpp" "${KAI[@]}" &
compile "$B/fuzz_hid_report_descriptor.o" "$SRC/mayhem/harnesses/fuzz_hid_report_descriptor.cpp" \
    -I"$SRC/src" "${QT_CFLAGS[@]}" &
compile "$B/lsan_off.o" "$SRC/mayhem/lsan_off.cc" &
SERATO_OBJS=()
for f in "${SERATO_SRCS[@]}"; do
    o="$B/serato_$(basename "$f" .cpp).o"; SERATO_OBJS+=("$o")
    compile "$o" "$SRC/$f" -I"$SRC/src" "${SER_CFLAGS[@]}" &
done
BEATS_OBJS=("$B/beats_pb.o")
compile "$B/beats_pb.o" "$B/gen/proto/beats.pb.cc" -I"$B/gen" "${PB_CFLAGS[@]}" &
for f in "${BEATS_SRCS[@]}"; do
    o="$B/beats_$(basename "$f" .cpp).o"; BEATS_OBJS+=("$o")
    compile "$o" "$SRC/$f" -I"$SRC/src" -I"$B/gen" "${PB_CFLAGS[@]}" &
done
compile "$B/fuzz_beats.o" "$SRC/mayhem/harnesses/fuzz_beats.cpp" -I"$SRC/src" "${PB_CFLAGS[@]}" &
compile "$B/waveform_pb.o" "$B/gen/proto/waveform.pb.cc" -I"$B/gen" "${PB_CFLAGS[@]}" &
compile "$B/waveform.o" "$SRC/src/waveform/waveform.cpp" -I"$SRC/src" -I"$B/gen" "${PB_CFLAGS[@]}" &
compile "$B/fuzz_waveform.o" "$SRC/mayhem/harnesses/fuzz_waveform.cpp" -I"$SRC/src" "${PB_CFLAGS[@]}" &
compile "$B/fuzz_serato_markers.o" "$SRC/mayhem/harnesses/fuzz_serato_markers.cpp" \
    -I"$SRC/src" "${SER_CFLAGS[@]}" &
# Serato BeatGrid: the parser and SeratoBeatsImporter, on top of the Serato and Beats sets.
BG_OBJS=()
for f in "${BEATGRID_SRCS[@]}"; do
    o="$B/bg_$(basename "$f" .cpp).o"; BG_OBJS+=("$o")
    compile "$o" "$SRC/$f" -I"$SRC/src" -I"$B/gen" "${SER_CFLAGS[@]}" "${PB_CFLAGS[@]}" &
done
compile "$B/fuzz_serato_beatgrid.o" "$SRC/mayhem/harnesses/fuzz_serato_beatgrid.cpp" \
    -I"$SRC/src" -I"$B/gen" "${SER_CFLAGS[@]}" "${PB_CFLAGS[@]}" &
wait
"$CC" "${SAN[@]}" "${DBG[@]}" -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"

link() { # <name> <objs...> [-- libs...]
    local name="$1"; shift
    "$CXX" "${SAN[@]}" "${DBG[@]}" $LIB_FUZZING_ENGINE "$@" "$B/lsan_off.o" -o "$SRC/$name"
    "$CXX" "${SAN[@]}" "${DBG[@]}" "$B/standalone_main.o" "$@" "$B/lsan_off.o" -o "$SRC/$name-standalone"
}
link fuzz_rekordbox_pdb "$B/fuzz_rekordbox_pdb.o" "$B/rekordbox_pdb.o" "$B/kaitaistream.o"
link fuzz_rekordbox_anlz "$B/fuzz_rekordbox_anlz.o" "$B/rekordbox_anlz.o" "$B/kaitaistream.o"
link fuzz_hid_report_descriptor "$B/fuzz_hid_report_descriptor.o" "$B/hidreportdescriptor.o" "${QT_LIBS[@]}"
link fuzz_serato_markers "$B/fuzz_serato_markers.o" "${SERATO_OBJS[@]}" "${SER_LIBS[@]}"
link fuzz_beats "$B/fuzz_beats.o" "${BEATS_OBJS[@]}" "${PB_LIBS[@]}"
link fuzz_serato_beatgrid "$B/fuzz_serato_beatgrid.o" "${BG_OBJS[@]}" "${SERATO_OBJS[@]}" \
    "${BEATS_OBJS[@]}" "${SER_LIBS[@]}" "${PB_LIBS[@]}"
link fuzz_waveform "$B/fuzz_waveform.o" "$B/waveform.o" "$B/waveform_pb.o" "${PB_LIBS[@]}"

# --- functional oracle: upstream's own gtest suite for the HID parser, -------
# --- plus a Rekordbox known-answer check, built with NORMAL flags  -----------
T="$SRC/build-test"
mkdir -p "$T"
"$MOC" -I"$SRC/src" "$SRC/src/controllers/hid/hidreportdescriptor.h" \
    -o "$T/moc_hidreportdescriptor.cpp"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -I"$T" -I"$SRC/src" "${QT_CFLAGS[@]}" \
    -include cstring -include cmath -include QByteArray \
    "$SRC/src/controllers/hid/hidreportdescriptor.cpp" \
    "$SRC/src/test/controller_hid_reportdescriptor_test.cpp" \
    -lgtest -lgtest_main -pthread "${QT_LIBS[@]}" -o "$T/hid_reportdescriptor_test"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -DKS_STR_ENCODING_NONE "${KAI[@]}" \
    "$SRC/lib/kaitai/kaitai/kaitaistream.cpp" \
    "$SRC/lib/rekordbox-metadata/rekordbox_anlz.cpp" \
    "$SRC/lib/rekordbox-metadata/rekordbox_pdb.cpp" \
    "$SRC/mayhem/harnesses/rekordbox_selftest.cpp" \
    -o "$T/rekordbox_selftest"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -I"$SRC/src" "${SER_CFLAGS[@]}" \
    "${SERATO_SRCS[@]/#/$SRC/}" "$SRC/mayhem/harnesses/serato_selftest.cpp" \
    "${SER_LIBS[@]}" -o "$T/serato_selftest"
mkdir -p "$T/gen/proto"
protoc -I"$SRC/src/proto" --cpp_out="$T/gen/proto" "$SRC/src/proto/beats.proto" "$SRC/src/proto/waveform.proto"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -I"$SRC/src" -I"$T/gen" "${PB_CFLAGS[@]}" \
    "${BEATS_SRCS[@]/#/$SRC/}" "$T/gen/proto/beats.pb.cc" "$SRC/mayhem/harnesses/beats_selftest.cpp" \
    "${PB_LIBS[@]}" -o "$T/beats_selftest"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -I"$SRC/src" -I"$T/gen" "${PB_CFLAGS[@]}" \
    "$SRC/src/waveform/waveform.cpp" "$T/gen/proto/waveform.pb.cc" "$SRC/mayhem/harnesses/waveform_selftest.cpp" \
    "${PB_LIBS[@]}" -o "$T/waveform_selftest"
"$CXX" "${CXXSTD[@]}" -O1 "${COV[@]}" -I"$SRC/src" -I"$T/gen" "${SER_CFLAGS[@]}" "${PB_CFLAGS[@]}" \
    "${BEATGRID_SRCS[@]/#/$SRC/}" "${SERATO_SRCS[@]/#/$SRC/}" "${BEATS_SRCS[@]/#/$SRC/}" \
    "$T/gen/proto/beats.pb.cc" "$SRC/mayhem/harnesses/serato_beatgrid_selftest.cpp" \
    "${SER_LIBS[@]}" "${PB_LIBS[@]}" -o "$T/serato_beatgrid_selftest"
echo "build.sh: done"
