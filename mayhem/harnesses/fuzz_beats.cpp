// Fuzz Mixxx's beat grid / beat map deserializer, mixxx::Beats::fromByteArray
// (src/track/beats.cpp): the protobuf blobs (src/proto/beats.proto) stored in
// the library database's `library.beats` column and read back for every track.
//
// Input layout: [selector byte][blob]. The selector picks the beats version
// string stored next to the blob (BeatGrid-1.0 / BeatGrid-2.0 / BeatMap-1.0)
// and one of the sample rates Mixxx handles. A parsed grid is then queried the
// way the engine and waveform renderers do, and re-serialized.
#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <cstddef>
#include <cstdint>

#include "track/beats.h"

namespace {
volatile double g_sink;
const char* const kVersions[] = {BEAT_GRID_1_VERSION, BEAT_GRID_2_VERSION, BEAT_MAP_VERSION};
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
    const QString version = QString::fromLatin1(kVersions[(selector & 3) % 3]);
    const mixxx::audio::SampleRate sampleRate(kSampleRates[(selector >> 2) & 3]);
    const QByteArray blob(reinterpret_cast<const char*>(data + 1),
            static_cast<qsizetype>(size - 1));

    const mixxx::BeatsPointer pBeats =
            mixxx::Beats::fromByteArray(sampleRate, version, QString(), blob);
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
        const FramePos prev = pBeats->findPrevBeat(probe);
        g_sink += prev.isValid() ? prev.value() : 0;
        const FramePos nth = pBeats->findNthBeat(first, 4);
        g_sink += nth.isValid() ? nth.value() : 0;
        g_sink += pBeats->numBeatsInRange(first, first + 441000.0);
        g_sink += pBeats->getBpmInRange(first, first + 441000.0).valueOr(0);
        g_sink += pBeats->getBpmAroundPosition(probe, 4).valueOr(0);
    }
    return 0;
}
