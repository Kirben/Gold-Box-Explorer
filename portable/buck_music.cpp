#include "buck_music.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace goldbox {
namespace {
using Bytes = std::vector<std::uint8_t>;

bool tag(const Bytes& b, std::size_t at, std::string_view value)
{
    return at <= b.size() && value.size() <= b.size() - at &&
        std::equal(value.begin(), value.end(), b.begin() + at);
}

unsigned be16(const Bytes& b, std::size_t p)
{
    return (unsigned(b.at(p)) << 8) | b.at(p + 1);
}

std::size_t be32(const Bytes& b, std::size_t p)
{
    return (std::size_t(be16(b, p)) << 16) | be16(b, p + 2);
}

std::string hex(unsigned value)
{
    std::ostringstream out;
    out << '$' << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << value;
    return out.str();
}

void field(RecordRow& row, const char* label, std::size_t value)
{
    row.fields.emplace_back(label, std::to_string(value));
}

// MUSIC.DAX driver (COM file offsets): $57A reads SLBR's ten-byte header and
// big-endian song offsets; $631 reads each fourteen-byte song header. $882
// walks the PC-speaker/Tandy events; $521 decodes their duration flags.
unsigned duration(unsigned value)
{
    unsigned result = 0x6900 >> (value & 7);
    if (value & 8) result = (result >> 1) * 3;
    const unsigned division = (value & 0x30) >> 2;
    if (division) result = (result / (division + 1)) * division;
    return result;
}
}

bool is_buck_music(const std::filesystem::path& path)
{
    try {
        const auto records = read_dax(path);
        constexpr std::array<std::uint8_t, 10> entry{0x55,0x8b,0xec,0x1e,0x06,0x8c,0xc8,0x05,0xaf,0x02};
        const auto driver = std::find_if(records.begin(), records.end(), [](const auto& r) { return r.id == 1; });
        const auto bank = std::find_if(records.begin(), records.end(), [](const auto& r) { return r.id == 2; });
        return driver != records.end() && bank != records.end() &&
            driver->bytes.size() >= entry.size() &&
            std::equal(entry.begin(), entry.end(), driver->bytes.begin()) && tag(bank->bytes, 0, "GLBR");
    } catch (const std::exception&) {
        return false; // Other games' MUSIC.DAX files keep their existing container view.
    }
}

std::vector<RecordRow> read_buck_music(const std::filesystem::path& path)
{
    std::vector<RecordRow> rows;
    for (const auto& record : read_dax(path)) {
        const auto& b = record.bytes;
        if (record.id == 1) {
            RecordRow row{record.id, 0, "PC-speaker/Tandy music driver", {}};
            field(row, "Code bytes", b.size());
            row.fields.emplace_back("Format", "16-bit DOS executable code; COM entry $100");
            row.fields.emplace_back("Commands", "0 install; 1 start song; 2 status; 3 stop");
            row.fields.emplace_back("Countdown usage", "Music.LoadDriverCode; MusDrv.DriverCall");
            rows.push_back(std::move(row));
            continue;
        }
        if (b.size() < 12 || !tag(b, 0, "GLBR"))
            throw std::runtime_error("Expected Buck Rogers GLBR music bank");
        const auto library = be32(b, 4);
        if (library < 12 || library > b.size() || b.size() - library < 10 || !tag(b, library, "SLBR"))
            throw std::runtime_error("Invalid Buck Rogers SLBR library offset");
        const auto size = be32(b, library + 4);
        if (size < 10 || size > b.size() - library)
            throw std::runtime_error("Truncated Buck Rogers song library");
        const unsigned songs = b[library + 8];
        const std::size_t header = 10 + (songs + 1) * 2;
        if (!songs || header > size)
            throw std::runtime_error("Invalid Buck Rogers song directory");
        const auto base = library + header;
        RecordRow summary{record.id, 0, "Song bank " + std::to_string(record.id), {}};
        field(summary, "Decoded bytes", b.size());
        field(summary, "SLBR offset", library);
        field(summary, "Songs", songs);
        summary.fields.emplace_back("Instrument data", "GLBR timbre definitions are not decoded");
        summary.fields.emplace_back("Usage", record.id == 2 ? "Countdown loads this bank at startup" :
            "Additional bank; no Music.LoadMusicBank call selects this record");
        summary.fields.emplace_back("Matrix Cubed", "The inspected bank matches Countdown; Matrix uses BUCK*.XMI");
        rows.push_back(std::move(summary));
        unsigned slot = 1;
        for (unsigned song = 0; song < songs; ++song) {
            const auto offset = be16(b, library + 10 + song * 2);
            const auto next = be16(b, library + 12 + song * 2);
            if (offset > next || next > size - header || next - offset < 14)
                throw std::runtime_error("Invalid Buck Rogers song bounds");
            const auto start = base + offset;
            const auto data = start + 14;
            const unsigned voices = b[start + 3];
            if (!voices || voices > 4)
                throw std::runtime_error("Invalid Buck Rogers voice count");
            RecordRow row{record.id, slot++, "Song " + std::to_string(song), {}};
            field(row, "Record offset", start);
            field(row, "Tempo word (stored)", be16(b, start));
            field(row, "Initial volume", b[start + 2]);
            field(row, "Voices", voices);
            rows.push_back(std::move(row));
            for (unsigned voice = 0; voice < voices; ++voice) {
                const auto from = be16(b, start + 4 + voice * 2);
                const auto to = be16(b, start + 6 + voice * 2);
                if (from > to || to > next - offset - 14)
                    throw std::runtime_error("Invalid Buck Rogers voice bounds");
                bool ended = false;
                for (std::size_t p = data + from; p < data + to;) {
                    const unsigned op = b[p];
                    RecordRow event{record.id, slot++, {}, {}};
                    field(event, "Song", song);
                    field(event, "Voice", voice);
                    field(event, "Record offset", p);
                    event.fields.emplace_back("Opcode", hex(op));
                    if (op == 255) {
                        event.name = "End voice";
                        rows.push_back(std::move(event));
                        ended = true;
                        break;
                    }
                    if (p + 1 >= data + to)
                        throw std::runtime_error("Truncated Buck Rogers music event");
                    const unsigned value = b[p + 1];
                    field(event, "Argument", value);
                    if (op <= 128) {
                        event.name = op == 128 ? "Rest" : "Note " + std::to_string(op);
                        field(event, "Duration units (driver)", duration(value));
                        field(event, "Sustain flag", (value & 0x40) != 0);
                        field(event, "Duration bit 7", (value & 0x80) != 0);
                    } else {
                        event.name = op == 129 ? "Silence voice" : op == 132 ? "Reset volume to 127" :
                            "Control " + hex(op);
                        event.fields.emplace_back("Speaker/Tandy handling", op == 129 || op == 132 ?
                            "Handled by the original driver" : "Argument skipped by the original speaker/Tandy handler");
                    }
                    rows.push_back(std::move(event));
                    p += 2;
                }
                if (!ended)
                    throw std::runtime_error("Buck Rogers music voice has no terminator");
            }
        }
    }
    return rows;
}
}
