// Known-answer dump for the Serato Markers_/Markers2 parsers (used by mayhem/test.sh).
// Usage: serato_selftest <seed file in fuzz_serato_markers' layout>. Prints the cues
// Mixxx imports from the tag; test.sh diffs it against golden output.
#include <QByteArray>
#include <QFile>
#include <cstdio>

#include "track/serato/markers.h"
#include "track/serato/markers2.h"
#include "util/logging.h"

namespace mixxx {
LogLevel Logging::s_logLevel = LogLevel::Critical;
LogLevel Logging::s_logFlushLevel = LogLevel::Critical;
} // namespace mixxx

static void printCues(const QList<mixxx::CueInfo>& cues) {
    std::printf("cues=%d\n", static_cast<int>(cues.size()));
    for (const auto& cue : cues) {
        std::printf(" cue type=%d hotcue=%d start=%.3f end=%s color=%s\n",
                static_cast<int>(cue.getType()),
                cue.getHotCueIndex().value_or(-1),
                cue.getStartPositionMillis().value_or(-1),
                cue.getEndPositionMillis()
                        ? QByteArray::number(*cue.getEndPositionMillis(), 'f', 3).constData()
                        : "none",
                cue.getColor() ? QByteArray::number(*cue.getColor(), 16).constData() : "none");
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    QFile f(QString::fromLocal8Bit(argv[1]));
    if (!f.open(QIODevice::ReadOnly)) {
        return 2;
    }
    const QByteArray all = f.readAll();
    if (all.isEmpty()) {
        return 2;
    }
    const mixxx::taglib::FileType types[] = {mixxx::taglib::FileType::MPEG,
            mixxx::taglib::FileType::MP4,
            mixxx::taglib::FileType::FLAC,
            mixxx::taglib::FileType::OggVorbis};
    const auto sel = static_cast<uint8_t>(all[0]);
    const auto fileType = types[(sel >> 1) & 3];
    const QByteArray payload = all.mid(1);
    if (sel & 1) {
        mixxx::SeratoMarkers2 m;
        const bool ok = mixxx::SeratoMarkers2::parse(&m, payload, fileType);
        std::printf("markers2 ok=%d bpmlock=%d color=%s roundtrip=%d\n",
                ok,
                m.isBpmLocked(),
                m.getTrackColor() ? "yes" : "no",
                ok && m.dump(fileType) == payload);
        printCues(m.getCues());
    } else {
        mixxx::SeratoMarkers m;
        const bool ok = mixxx::SeratoMarkers::parse(&m, payload, fileType);
        std::printf("markers ok=%d color=%s roundtrip=%d\n",
                ok,
                m.getTrackColor() ? "yes" : "no",
                ok && m.dump(fileType) == payload);
        printCues(m.getCues());
    }
    return 0;
}
