// Fuzz Mixxx's Serato "BeatGrid" tag parser (src/track/serato/beatgrid.cpp),
// read from the GEOB / MP4 atom / Vorbis comment / FLAC tags of imported files,
// and the path SeratoTags::importBeats() takes from there: SeratoBeatsImporter
// turns the markers into a Beats object, which Mixxx then queries and, on export,
// writes back into a SeratoBeatGrid with setBeats() and dump().
//
// Input layout: [selector byte][tag payload]. Selector bits 0-1 pick the
// container format (ID3 binary, MP4 / Ogg base64, FLAC base64), bits 2-3 the
// track's sample rate, bit 4 a -10 ms or 0 ms timing offset.
#include <QByteArray>
#include <QtGlobal>
#include <cstddef>
#include <cstdint>

#include "serato_beatgrid_common.h"

namespace {
volatile double g_sink;
const mixxx::taglib::FileType kFileTypes[] = {
        mixxx::taglib::FileType::MPEG,
        mixxx::taglib::FileType::MP4,
        mixxx::taglib::FileType::FLAC,
        mixxx::taglib::FileType::OggVorbis,
};
const double kSampleRates[] = {44100, 48000, 96000, 8000};

void quietMessageHandler(QtMsgType, const QMessageLogContext&, const QString&) {
}
} // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // Drop Qt log output; qFatal still aborts after the handler returns.
    qInstallMessageHandler(quietMessageHandler);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) {
        return -1;
    }
    const uint8_t selector = data[0];
    const auto fileType = kFileTypes[selector & 3];
    const mixxx::audio::SignalInfo signalInfo(mixxx::audio::ChannelCount(2),
            mixxx::audio::SampleRate(kSampleRates[(selector >> 2) & 3]));
    const double timingOffsetMillis = (selector & 0x10) ? -10 : 0;
    const QByteArray payload(reinterpret_cast<const char*>(data + 1),
            static_cast<qsizetype>(size - 1));

    mixxx::SeratoBeatGrid beatGrid;
    if (!mixxx::SeratoBeatGrid::parse(&beatGrid, payload, fileType)) {
        return 0;
    }
    g_sink += beatGrid.dump(fileType).size();
    // SeratoTags::importBeats(): only a grid with a terminal marker is imported.
    if (beatGrid.isEmpty() || !beatGrid.terminalMarker()) {
        return 0;
    }
    mixxx::SeratoBeatsImporter importer(
            beatGrid.nonTerminalMarkers(), beatGrid.terminalMarker());
    const mixxx::BeatsPointer pBeats =
            mixxx::SeratoBeatGridTest_SerializeBeatMap_Test::import(
                    &importer, timingOffsetMillis, signalInfo);
    if (!pBeats) {
        return 0;
    }
    using mixxx::audio::FramePos;
    const FramePos first = pBeats->firstBeat();
    g_sink += pBeats->hasConstantTempo();
    g_sink += pBeats->toByteArray().size();
    if (first.isValid()) {
        const FramePos probe = first + 1000.0;
        const FramePos next = pBeats->findNextBeat(probe);
        g_sink += next.isValid() ? next.value() : 0;
        g_sink += pBeats->numBeatsInRange(first, first + 441000.0);
        g_sink += pBeats->getBpmInRange(first, first + 441000.0).valueOr(0);
    }
    // Export: write the imported beats back into a Serato BeatGrid tag.
    mixxx::SeratoBeatGrid exported;
    exported.setBeats(pBeats, signalInfo, mixxx::Duration::fromSeconds<int>(300),
            timingOffsetMillis);
    g_sink += exported.dump(fileType).size();
    return 0;
}
