// Fuzz the Kaitai-generated Rekordbox ANLZ (.DAT/.EXT) parser the way Mixxx's
// readAnalyze() (src/library/rekordbox/rekordboxfeature.cpp) consumes it:
// beat grid, cue lists, extended cues, plus the path tag.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <sstream>
#include <string>

#include "kaitai/kaitaistream.h"
#include "rekordbox_anlz.h"

namespace {
volatile size_t g_sink;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::istringstream is(std::string(reinterpret_cast<const char*>(data), size));
    try {
        kaitai::kstream ks(&is);
        rekordbox_anlz_t anlz(&ks);
        for (const auto& section : *anlz.sections()) {
            switch (section->fourcc()) {
            case rekordbox_anlz_t::SECTION_TAGS_BEAT_GRID: {
                auto* tag = static_cast<rekordbox_anlz_t::beat_grid_tag_t*>(section->body());
                for (const auto& beat : *tag->beats()) {
                    g_sink += beat->time() + beat->tempo() + beat->beat_number();
                }
            } break;
            case rekordbox_anlz_t::SECTION_TAGS_CUES: {
                auto* tag = static_cast<rekordbox_anlz_t::cue_tag_t*>(section->body());
                g_sink += tag->type();
                for (const auto& cue : *tag->cues()) {
                    g_sink += cue->time() + cue->type() + cue->loop_time() + cue->hot_cue();
                }
            } break;
            case rekordbox_anlz_t::SECTION_TAGS_CUES_2: {
                auto* tag = static_cast<rekordbox_anlz_t::cue_extended_tag_t*>(section->body());
                g_sink += tag->type();
                for (const auto& cue : *tag->cues()) {
                    g_sink += cue->time() + cue->type() + cue->loop_time() + cue->hot_cue() +
                            cue->color_id() + cue->comment().size();
                }
            } break;
            case rekordbox_anlz_t::SECTION_TAGS_PATH: {
                auto* tag = static_cast<rekordbox_anlz_t::path_tag_t*>(section->body());
                g_sink += tag->path().size();
            } break;
            default:
                break;
            }
        }
    } catch (const std::exception&) {
        // Kaitai reports truncated/invalid input by throwing; Mixxx would too.
    }
    return 0;
}
