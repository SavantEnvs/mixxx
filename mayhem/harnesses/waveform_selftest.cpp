// Known-answer dump for Waveform(const QByteArray&) (used by mayhem/test.sh).
// Usage: waveform_selftest <waveform protobuf blob>.
#include <QByteArray>
#include <QFile>
#include <cstdio>

#include "waveform/waveform.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    QFile f(QString::fromLocal8Bit(argv[1]));
    if (!f.open(QIODevice::ReadOnly)) {
        return 2;
    }
    Waveform w(f.readAll());
    std::printf("size=%d ratio=%.1f completion=%d\n",
            w.getDataSize(),
            w.getAudioVisualRatio(),
            w.getCompletion());
    for (int i = 0; i < w.getDataSize() && i < 8; ++i) {
        std::printf(" %d: low=%d mid=%d high=%d all=%d\n",
                i, w.getLow(i), w.getMid(i), w.getHigh(i), w.getAll(i));
    }
    return 0;
}
