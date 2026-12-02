// Fuzz Mixxx's waveform deserializer, Waveform(const QByteArray&) ->
// Waveform::readByteArray (src/waveform/waveform.cpp): the src/proto/waveform.proto
// blob WaveformFactory loads from the track's stored analysis
// (waveformfactory.cpp: `new Waveform(analysis.data)`). The harness then reads
// every visual sample the way the waveform renderers do and re-serializes it.
#include <QByteArray>
#include <QtGlobal>
#include <cstddef>
#include <cstdint>

#include "waveform/waveform.h"

namespace {
volatile size_t g_sink;
volatile double g_dsink;
void quietMessageHandler(QtMsgType, const QMessageLogContext&, const QString&) {
}
} // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // Drop Qt log output; qFatal still aborts after the handler returns.
    qInstallMessageHandler(quietMessageHandler);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const QByteArray blob(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size));
    Waveform waveform(blob);
    const int n = waveform.getDataSize();
    for (int i = 0; i < n; ++i) {
        g_sink += waveform.getLow(i) + waveform.getMid(i) + waveform.getHigh(i) +
                waveform.getAll(i);
    }
    g_sink += waveform.getTextureSize() + waveform.getTextureStride() + waveform.getCompletion();
    g_dsink += waveform.getAudioVisualRatio();
    g_sink += waveform.toByteArray().size();
    return 0;
}
