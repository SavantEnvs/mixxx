// Shared by fuzz_serato_beatgrid.cpp and serato_beatgrid_selftest.cpp.
#pragma once

#include "track/serato/beatsimporter.h"
#include "track/serato/tags.h"
#include "util/logging.h"

namespace mixxx {
// util/logging.cpp, which owns these statics, also pulls in CmdlineArgs and
// with it the whole GUI application; define the two log-level statics here.
LogLevel Logging::s_logLevel = LogLevel::Critical;
LogLevel Logging::s_logFlushLevel = LogLevel::Critical;

// Link-only shim: beatsimporter.cpp's public importBeatsAndApplyTimingOffset()
// overload calls this, and its real definition (tags.cpp) pulls in the whole
// SoundSource layer. The harness never calls that overload, so this is never run.
double SeratoTags::guessTimingOffsetMillis(
        const QString&, const QString&, const audio::SignalInfo&) {
    return 0;
}

// SeratoBeatsImporter grants this class (upstream's FRIEND_TEST for
// SeratoBeatGridTest.SerializeBeatMap) access to the overload that takes the
// timing offset directly; use it the way upstream's own test does.
class SeratoBeatGridTest_SerializeBeatMap_Test {
  public:
    static BeatsPointer import(SeratoBeatsImporter* pImporter,
            double timingOffsetMillis,
            const audio::SignalInfo& signalInfo) {
        return pImporter->importBeatsAndApplyTimingOffset(timingOffsetMillis, signalInfo);
    }
};
} // namespace mixxx
