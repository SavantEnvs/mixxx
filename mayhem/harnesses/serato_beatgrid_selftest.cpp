// Known-answer dump for the Serato BeatGrid parser and importer (used by mayhem/test.sh).
// Usage: serato_beatgrid_selftest <seed file in fuzz_serato_beatgrid's layout>.
#include <QByteArray>
#include <QFile>
#include <cstdio>

#include "serato_beatgrid_common.h"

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
    const auto fileType = types[sel & 3];
    const QByteArray payload = all.mid(1);
    mixxx::SeratoBeatGrid bg;
    const bool ok = mixxx::SeratoBeatGrid::parse(&bg, payload, fileType);
    std::printf("beatgrid ok=%d roundtrip=%d nonterminal=%d\n",
            ok,
            ok && bg.dump(fileType) == payload,
            static_cast<int>(bg.nonTerminalMarkers().size()));
    for (const auto& m : bg.nonTerminalMarkers()) {
        std::printf(" marker pos=%.4f beats=%u\n", m->positionSecs(), m->beatsTillNextMarker());
    }
    if (!bg.terminalMarker()) {
        std::printf("terminal none\n");
        return 0;
    }
    std::printf("terminal pos=%.4f bpm=%.3f\n",
            bg.terminalMarker()->positionSecs(),
            bg.terminalMarker()->bpm());
    const mixxx::audio::SignalInfo signalInfo(
            mixxx::audio::ChannelCount(2), mixxx::audio::SampleRate(44100));
    mixxx::SeratoBeatsImporter importer(bg.nonTerminalMarkers(), bg.terminalMarker());
    const auto pBeats = mixxx::SeratoBeatGridTest_SerializeBeatMap_Test::import(
            &importer, 0, signalInfo);
    if (!pBeats) {
        std::printf("import failed\n");
        return 0;
    }
    const auto first = pBeats->firstBeat();
    std::printf("import first=%.1f const=%d bpm=%.3f beats60s=%d\n",
            first.value(),
            pBeats->hasConstantTempo(),
            pBeats->getBpmInRange(first, first + 44100.0 * 60).valueOr(0),
            pBeats->numBeatsInRange(first, first + 44100.0 * 60));
    return 0;
}
