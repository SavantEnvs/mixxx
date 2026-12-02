// Fuzz Mixxx's Serato "Markers_" and "Markers2" tag parsers
// (src/track/serato/markers.cpp, markers2.cpp). These blobs come from the
// GEOB / MP4 atom / Vorbis comment / FLAC tags of audio files users import.
//
// Input layout: [selector byte][tag payload]. Selector bit 0 picks Markers_ vs
// Markers2; bits 1-2 pick the container format the blob came from, which
// selects the ID3 (binary), MP4 / Ogg (base64) or FLAC (base64) decoding path.
// After a successful parse the harness reads the cues, track colour and BPM
// lock and re-serializes the tag, as SeratoTags does when importing/exporting.
#include <QByteArray>
#include <QtGlobal>
#include <cstddef>
#include <cstdint>

#include "track/serato/markers.h"
#include "track/serato/markers2.h"
#include "util/logging.h"

namespace mixxx {
// util/logging.cpp, which owns these statics, also pulls in CmdlineArgs and
// with it the whole GUI application; define the two log-level statics here
// instead (Critical: the parsers' debug/warning logging stays quiet).
LogLevel Logging::s_logLevel = LogLevel::Critical;
LogLevel Logging::s_logFlushLevel = LogLevel::Critical;
} // namespace mixxx

namespace {
volatile size_t g_sink;
const mixxx::taglib::FileType kFileTypes[] = {
        mixxx::taglib::FileType::MPEG,
        mixxx::taglib::FileType::MP4,
        mixxx::taglib::FileType::FLAC,
        mixxx::taglib::FileType::OggVorbis,
};
} // namespace

// Drop Qt log output (the parsers warn on every malformed tag). qFatal still
// aborts after the handler returns, so RELEASE_ASSERTs keep crashing.
static void quietMessageHandler(QtMsgType, const QMessageLogContext&, const QString&) {
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    qInstallMessageHandler(quietMessageHandler);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) {
        return -1;
    }
    const uint8_t selector = data[0];
    const auto fileType = kFileTypes[(selector >> 1) & 3];
    const QByteArray payload(reinterpret_cast<const char*>(data + 1),
            static_cast<qsizetype>(size - 1));

    if (selector & 1) {
        mixxx::SeratoMarkers2 markers2;
        if (mixxx::SeratoMarkers2::parse(&markers2, payload, fileType)) {
            g_sink += markers2.getCues().size();
            g_sink += markers2.getTrackColor().has_value();
            g_sink += markers2.isBpmLocked();
            g_sink += markers2.dump(fileType).size();
        }
    } else {
        mixxx::SeratoMarkers markers;
        if (mixxx::SeratoMarkers::parse(&markers, payload, fileType)) {
            g_sink += markers.getCues().size();
            g_sink += markers.getTrackColor().has_value();
            g_sink += markers.dump(fileType).size();
        }
    }
    return 0;
}
