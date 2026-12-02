// Fuzz the Kaitai-generated Rekordbox export.pdb parser the way Mixxx's
// RekordboxFeature::parseDeviceDB (src/library/rekordbox/rekordboxfeature.cpp)
// walks it: every table, its page chain, row groups, rows and their strings.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <set>
#include <sstream>
#include <string>

#include "kaitai/kaitaistream.h"
#include "rekordbox_pdb.h"

namespace {

volatile size_t g_sink;

void touchText(rekordbox_pdb_t::device_sql_string_t* s) {
    if (!s) {
        return;
    }
    kaitai::kstruct* body = s->body();
    if (auto* a = dynamic_cast<rekordbox_pdb_t::device_sql_short_ascii_t*>(body)) {
        g_sink += a->text().size();
    } else if (auto* l = dynamic_cast<rekordbox_pdb_t::device_sql_long_ascii_t*>(body)) {
        g_sink += l->text().size();
    } else if (auto* u = dynamic_cast<rekordbox_pdb_t::device_sql_long_utf16le_t*>(body)) {
        g_sink += u->text().size();
    }
}

void touchRow(rekordbox_pdb_t::page_type_t type, kaitai::kstruct* body) {
    switch (type) {
    case rekordbox_pdb_t::PAGE_TYPE_KEYS: {
        auto* r = static_cast<rekordbox_pdb_t::key_row_t*>(body);
        g_sink += r->id();
        touchText(r->name());
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_GENRES: {
        auto* r = static_cast<rekordbox_pdb_t::genre_row_t*>(body);
        g_sink += r->id();
        touchText(r->name());
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_ARTISTS: {
        auto* r = static_cast<rekordbox_pdb_t::artist_row_t*>(body);
        g_sink += r->id();
        touchText(r->name());
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_ALBUMS: {
        auto* r = static_cast<rekordbox_pdb_t::album_row_t*>(body);
        g_sink += r->id();
        touchText(r->name());
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_ENTRIES: {
        auto* r = static_cast<rekordbox_pdb_t::playlist_entry_row_t*>(body);
        g_sink += r->playlist_id() + r->entry_index() + r->track_id();
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_TRACKS: {
        // The fields RekordboxFeature's insertTrack() reads.
        auto* t = static_cast<rekordbox_pdb_t::track_row_t*>(body);
        g_sink += t->id() + t->artist_id() + t->album_id() + t->genre_id() + t->key_id() +
                t->bitrate() + t->color_id() + t->duration() + t->rating() + t->tempo() +
                t->track_number() + t->year();
        touchText(t->title());
        touchText(t->file_path());
        touchText(t->comment());
        touchText(t->analyze_path());
    } break;
    case rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_TREE: {
        auto* r = static_cast<rekordbox_pdb_t::playlist_tree_row_t*>(body);
        g_sink += r->id() + r->parent_id() + r->sort_order() + r->is_folder();
        touchText(r->name());
    } break;
    default:
        break;
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::istringstream is(std::string(reinterpret_cast<const char*>(data), size));
    try {
        kaitai::kstream ks(&is);
        rekordbox_pdb_t db(&ks);
        for (const auto& table : *db.tables()) {
            const uint16_t lastIndex = table->last_page()->index();
            rekordbox_pdb_t::page_ref_t* currentRef = table->first_page();
            // Mixxx follows next_page() until it reaches last_page; a cyclic
            // chain never terminates there. Stop at the first revisited page
            // so the fuzzer explores parsing instead of timing out on cycles.
            std::set<uint32_t> visited;
            while (currentRef && visited.insert(currentRef->index()).second) {
                rekordbox_pdb_t::page_t* page = currentRef->body();
                // Kaitai picks each row body's class from the PAGE's type
                // (rekordbox_pdb.ksy row_ref.body: switch-on _parent._parent.type);
                // Mixxx's parseDeviceDB casts by the TABLE's type instead, which a
                // crafted file can make disagree (a type confusion reported in the
                // integration PR). The harness casts only by the page type, the class
                // Kaitai actually built, so a confusion is not reported in harness code.
                const auto type = page->type();
                if (page->is_data_page()) {
                    for (const auto& rowgroup : *page->row_groups()) {
                        for (const auto& rowRef : *rowgroup->rows()) {
                            if (rowRef->present()) {
                                touchRow(type, rowRef->body());
                            }
                        }
                    }
                }
                if (currentRef->index() == lastIndex) {
                    break;
                }
                currentRef = page->next_page();
            }
        }
    } catch (const std::exception&) {
        // Kaitai reports truncated/invalid input by throwing; Mixxx would too.
    }
    return 0;
}
