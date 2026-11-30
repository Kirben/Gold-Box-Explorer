#include "pictures.h"
#include "c64.h"
#include "tlb.h"
#include "vace.h"
#include "cmp.h"
#include "dax.h"
#include "records.h"
#include "ecl.h"
#include "ecl_containers.h"
#include "geo.h"
#include "walls.h"
#include "save_map.h"

#include <filesystem>
#include <iostream>
#include <vector>

int inspect(const std::vector<std::filesystem::path>& args)
{
    const auto argc = args.size();
    const bool override_game = argc > 1 && args[1].u8string() == "--ecl-game";
    const std::size_t first = override_game ? 3 : 1;
    if (argc <= first) {
        std::cerr << "Usage: goldbox-inspect [--ecl-game PROFILE] ARCHIVE [ARCHIVE ...]\n";
        return 2;
    }
    int status = 0;
    for (std::size_t arg = first; arg < argc; ++arg) {
        try {
            if (goldbox::is_ecl_archive(args[arg])) {
                const auto scripts = goldbox::read_ecl_rows(args[arg], override_game ? args[2].u8string() : "");
                std::cout << args[arg].u8string() << ": " << scripts.size() << " scripts\n";
                for (const auto& script : scripts)
                    goldbox::write_ecl_listing(std::cout, script);
                continue;
            }
            if (goldbox::is_saved_world(args[arg])) {
                const auto save = goldbox::read_saved_map(args[arg]);
                std::cout << args[arg].u8string() << ": disk " << save.disk << ", script " << save.script
                          << ", map " << save.map_id << ", location type " << save.location
                          << ", position " << save.x << ',' << save.y << ", facing NESW index "
                          << save.facing << '\n';
                if (save.original && save.copied)
                    std::cout << save.changed.count() << " changed cells\n";
                if (save.visited)
                    std::cout << save.visited->count() << " visited cells\n";
                continue;
            }
            if (goldbox::record_kind(args[arg]) != goldbox::RecordKind::none &&
                !goldbox::is_picture_archive(args[arg])) {
                const auto rows = goldbox::read_record_rows(args[arg]);
                std::cout << args[arg].u8string() << ": " << rows.size() << " decoded rows\n";
                for (const auto& row : rows) {
                    std::cout << row.id << ':' << row.slot + 1 << '\t' << row.name;
                    for (const auto& field : row.fields)
                        std::cout << '\t' << field.first << '=' << field.second;
                    std::cout << '\n';
                }
                continue;
            }
            const bool tlb = goldbox::is_tlb_archive(args[arg]);
            const bool glb = goldbox::is_geo_glb(args[arg]);
            const bool cmp = goldbox::is_cmp_archive(args[arg]);
            const bool anm = goldbox::is_anm_archive(args[arg]);
            const bool packwall = goldbox::is_packwall_archive(args[arg]);
            const bool vace = goldbox::is_vace_archive(args[arg]);
            const bool wall = goldbox::is_wall_archive(args[arg]);
            const bool c64 = goldbox::is_c64_picture(args[arg]);
            if (!tlb && !glb && !cmp && !anm && !packwall && !vace && !wall && !c64 && !goldbox::is_picture_archive(args[arg])) {
                auto records = goldbox::is_geo_archive(args[arg]) ? goldbox::try_amiga_dax(args[arg]) :
                               std::vector<goldbox::DaxRecord>{};
                if (records.empty())
                    records = goldbox::read_dax(args[arg]);
                std::cout << args[arg].u8string() << ": " << records.size() << " records\n";
                for (const auto& record : records)
                    std::cout << record.id << ' ' << record.stored_size << " stored, "
                              << record.bytes.size() << " decoded\n";
                continue;
            }
            const auto archive = c64 ? goldbox::read_c64_picture(args[arg])
                : wall ? goldbox::read_wall_archive(args[arg])
                : tlb ? goldbox::read_tlb(args[arg])
                : glb ? goldbox::read_geo_glb(args[arg])
                : cmp ? goldbox::read_cmp(args[arg])
                : anm ? goldbox::read_anm(args[arg])
                : packwall ? goldbox::read_packwall(args[arg])
                : vace ? goldbox::read_vace(args[arg]) : goldbox::read_pictures(args[arg]);
            std::cout << args[arg].u8string() << ": " << archive.gallery_count()
                      << (glb ? " maps" : packwall ? " wall sets" : " frames");
            if (!archive.information.empty())
                std::cout << " (decoded record information available)";
            if (!archive.skipped_ids.empty()) {
                std::cout << " (skipped record IDs:";
                for (const auto id : archive.skipped_ids)
                    std::cout << ' ' << id;
                std::cout << ')';
            }
            if (!archive.partial_ids.empty()) {
                std::cout << " (wall records with unresolved glyphs:";
                for (const auto id : archive.partial_ids)
                    std::cout << ' ' << id;
                std::cout << ')';
            }
            std::cout << '\n';
            for (const auto& clip : archive.clips) {
                if (!clip.label.empty())
                    std::cout << clip.label << ':';
                else if (clip.whole_archive)
                    std::cout << "Ending:";
                else
                    std::cout << "Animation " << clip.id << ':';
                for (const auto& step : clip.steps) {
                    if (clip.whole_archive) {
                        const auto& frame = archive.frames[step.frame];
                        std::cout << ' ' << frame.id << '.' << frame.index + 1;
                    } else if (clip.realtime || step.frame < archive.gallery_count())
                        std::cout << ' ' << archive.frames[step.frame].index + 1;
                    else
                        std::cout << " clear";
                    std::cout << '@' << step.duration_ms << "ms";
                }
                std::cout << '\n';
            }
            for (std::size_t i = 0; i < archive.gallery_count(); ++i) {
                const auto& frame = archive.frames[i];
                std::uint64_t hash = 14695981039346656037ull;
                for (auto byte : frame.rgba) {
                    hash ^= byte;
                    hash *= 1099511628211ull;
                }
                std::cout << frame.id << ':' << frame.index << ' ' << frame.width << 'x'
                          << frame.height << ' ' << std::hex << hash << std::dec << '\n';
            }
        } catch (const std::exception& error) {
            std::cerr << args[arg].u8string() << ": " << error.what() << '\n';
            status = 1;
        }
    }
    return status;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    std::vector<std::filesystem::path> args;
    for (int i = 0; i < argc; ++i)
        args.emplace_back(argv[i]);
    return inspect(args);
}
