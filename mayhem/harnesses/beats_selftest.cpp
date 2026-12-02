// Known-answer dump for mixxx::Beats::fromByteArray (used by mayhem/test.sh).
// Usage: beats_selftest <seed file in fuzz_beats' layout>.
#include <QByteArray>
#include <QFile>
#include <QString>
#include <cstdio>

#include "track/beats.h"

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
    const char* const versions[] = {BEAT_GRID_1_VERSION, BEAT_GRID_2_VERSION, BEAT_MAP_VERSION};
    const QString version = QString::fromLatin1(versions[(static_cast<uint8_t>(all[0]) & 3) % 3]);
    const auto pBeats = mixxx::Beats::fromByteArray(
            mixxx::audio::SampleRate(44100), version, QString(), all.mid(1));
    if (!pBeats) {
        std::printf("%s parsed=0\n", qPrintable(version));
        return 0;
    }
    using mixxx::audio::FramePos;
    const FramePos first = pBeats->firstBeat();
    std::printf("%s parsed=1 out=%s constant=%d first=%.1f\n",
            qPrintable(version),
            qPrintable(pBeats->getVersion()),
            pBeats->hasConstantTempo(),
            first.value());
    std::printf("next(first+1000)=%.1f nth4=%.1f beats_in_10s=%d bpm_10s=%.3f\n",
            pBeats->findNextBeat(first + 1000.0).value(),
            pBeats->findNthBeat(first, 4).value(),
            pBeats->numBeatsInRange(first, first + 441000.0),
            pBeats->getBpmInRange(first, first + 441000.0).valueOr(-1));
    return 0;
}
