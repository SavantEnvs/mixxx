// Known-answer dump for the Rekordbox Kaitai parsers (used by mayhem/test.sh).
// Usage: rekordbox_selftest pdb|anlz <file>. Prints what Mixxx's
// RekordboxFeature reads from the file; test.sh diffs it against golden output.
#include <cstdio>
#include <fstream>
#include <iostream>

#include "kaitai/kaitaistream.h"
#include "rekordbox_anlz.h"
#include "rekordbox_pdb.h"

static std::string text(rekordbox_pdb_t::device_sql_string_t* s) {
    if (auto* a = dynamic_cast<rekordbox_pdb_t::device_sql_short_ascii_t*>(s->body())) {
        return a->text();
    }
    if (auto* l = dynamic_cast<rekordbox_pdb_t::device_sql_long_ascii_t*>(s->body())) {
        return l->text();
    }
    return "<other>";
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: rekordbox_selftest pdb|anlz <file>\n";
        return 2;
    }
    std::ifstream ifs(argv[2], std::ifstream::binary);
    kaitai::kstream ks(&ifs);
    const std::string kind = argv[1];
    if (kind == "anlz") {
        rekordbox_anlz_t anlz(&ks);
        std::cout << "len_header=" << anlz.len_header() << " len_file=" << anlz.len_file()
                  << " sections=" << anlz.sections()->size() << "\n";
        for (const auto& section : *anlz.sections()) {
            std::cout << "section fourcc=" << section->fourcc() << " len_tag=" << section->len_tag()
                      << "\n";
            if (section->fourcc() == rekordbox_anlz_t::SECTION_TAGS_BEAT_GRID) {
                auto* tag = static_cast<rekordbox_anlz_t::beat_grid_tag_t*>(section->body());
                for (const auto& b : *tag->beats()) {
                    std::cout << " beat " << b->beat_number() << " " << b->tempo() << " "
                              << b->time() << "\n";
                }
            } else if (section->fourcc() == rekordbox_anlz_t::SECTION_TAGS_PATH) {
                auto* tag = static_cast<rekordbox_anlz_t::path_tag_t*>(section->body());
                std::cout << " path_bytes=" << tag->path().size() << "\n";
            }
        }
    } else if (kind == "pdb") {
        rekordbox_pdb_t db(&ks);
        std::cout << "len_page=" << db.len_page() << " tables=" << db.tables()->size() << "\n";
        for (const auto& table : *db.tables()) {
            std::cout << "table type=" << table->type() << " first=" << table->first_page()->index()
                      << " last=" << table->last_page()->index() << "\n";
            auto* page = table->first_page()->body();
            std::cout << " page index=" << page->page_index() << " type=" << page->type()
                      << " data=" << page->is_data_page() << " rows=" << page->num_rows()
                      << "\n";
            if (page->is_data_page()) {
                for (const auto& rg : *page->row_groups()) {
                    for (const auto& row : *rg->rows()) {
                        if (row->present() && table->type() == rekordbox_pdb_t::PAGE_TYPE_ARTISTS) {
                            auto* a = static_cast<rekordbox_pdb_t::artist_row_t*>(row->body());
                            std::cout << " artist id=" << a->id() << " name=" << text(a->name())
                                      << "\n";
                        }
                    }
                }
            }
        }
    } else {
        return 2;
    }
    return 0;
}
