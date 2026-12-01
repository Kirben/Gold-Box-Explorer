#include "hillsfar_quest.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace goldbox {
namespace {
using Bytes = std::vector<std::uint8_t>;
struct Operation {
    int opcode;
    const char* name;
    unsigned operands;
    bool branch;
    const char* effect;
    const char* alternate;
};
#include "hillsfar_quest_ops.inc"

unsigned word(const Bytes& b, std::size_t p)
{
    return b.at(p) | (unsigned(b.at(p + 1)) << 8);
}

int signed_byte(unsigned b) { return b < 128 ? int(b) : int(b) - 256; }
int signed_word(unsigned w) { return w < 32768 ? int(w) : int(w) - 65536; }

std::string hex(unsigned value, unsigned width = 4)
{
    std::ostringstream text;
    text << '$' << std::hex << std::uppercase << std::setfill('0') << std::setw(width) << value;
    return text.str();
}

std::string raw(const Bytes& b, std::size_t start, std::size_t end)
{
    std::ostringstream text;
    for (auto p = start; p < end; ++p) {
        if (p != start) text << ' ';
        text << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << unsigned(b[p]);
    }
    return text.str();
}

void field(RecordRow& row, const char* name, unsigned value)
{
    row.fields.emplace_back(name, std::to_string(value));
}

void text_fields(RecordRow& row, const std::string& text, const std::string& prefix)
{
    std::istringstream stream(text);
    std::string line;
    unsigned number = 0;
    while (std::getline(stream, line))
        row.fields.emplace_back(prefix + ' ' + std::to_string(++number), std::move(line));
}

// game_text.asm / textcodec.c TextDictionary. The last trailing byte is
// itself token $80; the original decoder expands it on the pending-token pass.
constexpr std::string_view leading = " eotahnrsiuldygc";
constexpr std::array<std::string_view, 16> trailing{
    "t ahsybo", " rnasdet", "u nroftw", "h oeiart", "rnt lsvc", "eai otr!",
    " gdoe'tk", "e oaitsy", " tehsoi.", "nstlcgmd", " rtnlsga", "le doayi",
    " eoi.rsa", "o .,!tsi", " hoeuair", "keoahtr\200"};

struct Message {
    unsigned offset;
    unsigned end;
    std::string text;
};

Message decode_text(const Bytes& bytes, unsigned start, unsigned end, bool c64 = false)
{
    constexpr std::string_view native_leading = " EATONSRIHLMCUDG";
    constexpr std::string_view native_trailing =
        "TASMIHCW NRASDCMNRTLSMPG HOEASIRU NRTMWV GTEODSI THESOC.E MIAOSUNSTLGCFOEA IOTUSEOLAR TSEAOY PB.HAOTKEURR TNSMEI EO.AISRE AHOUS\200";
    Message message{start, start, {}};
    int pending = -1;
    while (message.end < end || pending >= 0) {
        unsigned token;
        if (pending >= 0) { token = unsigned(pending); pending = -1; }
        else token = bytes[message.end++];
        if (token & 128) {
            const unsigned row = (token & 127) >> 3;
            pending = static_cast<unsigned char>(c64 ? native_trailing[token & 127] : trailing[row][token & 7]);
            token = static_cast<unsigned char>(c64 ? native_leading[row] : leading[row]);
        }
        if (!token) return message;
        if (token == 13) message.text += '\n';
        else if (token == 2 || token == 9 || token == 19 || token == (c64 ? 3u : 6u)) {
            if (message.end >= end)
                throw std::runtime_error("Truncated Hillsfar text control");
            const unsigned value = bytes[message.end++];
            const auto label = c64 && token == 2 ? "CHARACTER BANK" : c64 && token == 3 ? "COLOUR" :
                token == 2 ? "ROW" : token == 6 ? "VIDEO COLUMN" :
                token == 9 ? "COLUMN" : "PAD TO COLUMN";
            message.text += '[' + std::string(label) + ' ' + std::to_string(value) + ']';
        } else if (c64 && token == 16) message.text += "[WAIT]";
        else if (token < 32 || token == 127)
            message.text += "[CONTROL " + hex(token, 2) + ']';
        else message.text += char(token);
    }
    throw std::runtime_error("Unterminated Hillsfar quest message");
}
}

std::vector<RecordRow> read_hillsfar_quest(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Unable to open Hillsfar quest file");
    Bytes bytes{std::istreambuf_iterator<char>(file), {}};
    if (file.bad() || bytes.size() < 8 || bytes.size() > 65535)
        throw std::runtime_error("Invalid Hillsfar quest file size");
    auto name = path.stem().u8string();
    for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const bool c64 = name.size() == 2 && name[0] == 'Q' &&
        std::string_view("123456789ABC").find(name[1]) != std::string_view::npos &&
        word(bytes, 0) == 0x2000;
    if (c64) bytes.erase(bytes.begin(), bytes.begin() + 2);
    const unsigned base = c64 ? 0x400 : 0;
    const unsigned text_table = c64 ? 0x200 : word(bytes, 0);
    const unsigned code = c64 ? word(bytes, 0) - base : word(bytes, 2);
    if (code < (c64 ? 2u : 4u) || code % 2 || code >= text_table || text_table + 2 > bytes.size())
        throw std::runtime_error("Invalid Hillsfar quest directories");
    const unsigned first_text = word(bytes, text_table) - base;
    if (first_text <= text_table || first_text >= bytes.size() || (first_text - text_table) % 2)
        throw std::runtime_error("Invalid Hillsfar quest message table");
    const unsigned states = (code - (c64 ? 0 : 2)) / 2, texts = (first_text - text_table) / 2;
    if (states > 256 || texts > 256)
        throw std::runtime_error("Too many Hillsfar quest directory entries");
    std::vector<unsigned> offsets;
    for (unsigned i = 0; i < texts; ++i) {
        const unsigned offset = word(bytes, text_table + i * 2) - base;
        if (offset < first_text || offset >= bytes.size())
            throw std::runtime_error("Hillsfar message offset lies outside text data");
        offsets.push_back(offset);
    }
    std::vector<Message> messages;
    for (const auto offset : offsets) {
        unsigned end = static_cast<unsigned>(bytes.size());
        if (!c64) for (const auto next : offsets)
            if (next > offset) end = std::min(end, next);
        messages.push_back(decode_text(bytes, offset, end, c64));
    }
    RecordRow summary{0, 0, "Quest file summary", {}};
    field(summary, "File bytes", static_cast<unsigned>(bytes.size()));
    field(summary, "Quest states", states);
    field(summary, "Messages", texts);
    summary.fields.emplace_back("Code start", hex(code + base));
    summary.fields.emplace_back("Message table", hex(text_table + base));
    if (c64) summary.fields.emplace_back("Format", "C64 Hillsfar: native $0400 state/code and $0600 message tables");
    summary.fields.emplace_back("Instruction layout", c64 ? "Native C64 primary interpreter boundaries" :
        "Primary interpreter boundaries; alternate handler notes are listed separately");
    summary.fields.emplace_back("Text controls", "Newlines preserved; cursor and other controls shown in brackets");
    std::vector<RecordRow> rows{std::move(summary)};
    for (unsigned state = 0; state < states; ++state) {
        const auto offset = word(bytes, (c64 ? 0 : 2) + state * 2) - base;
        if (offset < code || offset >= text_table)
            throw std::runtime_error("Hillsfar state entry lies outside quest code");
        rows.push_back({state, 0, "State " + std::to_string(state),
            {{"Section", "State directory"}, {"Entry offset", hex(offset + base)}}});
    }
    for (unsigned p = code; p < text_table;) {
        const unsigned start = p;
        const int opcode = signed_byte(bytes[p++]);
        const auto op = std::find_if(std::begin(operations), std::end(operations),
            [&](const auto& entry) { return entry.opcode == opcode; });
        unsigned operands = op == std::end(operations) ? 0 : op->operands;
        if (opcode == -6) {
            if (p >= text_table || !bytes[p] || bytes[p] > 127)
                throw std::runtime_error("Invalid Hillsfar random branch count");
            operands = 1 + bytes[p] * 2;
        }
        if (operands > text_table - p)
            throw std::runtime_error("Truncated Hillsfar quest instruction");
        // Retain the final conditional-return opcode, but do not emit the
        // hundreds of identical filler bytes up to the fixed message table.
        const bool final_native_padding = c64 && bytes[start] == 255 &&
            std::all_of(bytes.begin() + start, bytes.begin() + text_table, [](auto b) { return b == 255; });
        const auto label = c64 && opcode == -12 ? "Compare character flags" :
            c64 && opcode == -24 ? "Compare character flags (inverse)" :
            c64 && (opcode == -19 || opcode == -18) ? "Compare signed character field" :
            op != std::end(operations) ? op->name :
            opcode >= 0 ? "Stop on nonnegative byte" : "Unrecognized negative opcode (ignored)";
        RecordRow row{start + base, 0, hex(start + base) + "  " + label, {}};
        row.fields.emplace_back("Section", "Instructions (primary)");
        row.fields.emplace_back("Offset", hex(start + base));
        if (c64) row.fields.emplace_back("File offset", hex(start + 2));
        row.fields.emplace_back("Opcode (signed)", std::to_string(opcode));
        row.fields.emplace_back("Stored bytes", raw(bytes, start, p + operands));
        const auto target = [&](unsigned at, const std::string& label) {
            const auto destination = word(bytes, at) - base;
            if (destination < code || destination >= text_table)
                throw std::runtime_error("Hillsfar branch target lies outside quest code");
            row.fields.emplace_back(label, hex(destination + base));
        };
        if (op != std::end(operations)) {
            if (!c64) {
                row.fields.emplace_back("Primary behaviour", op->effect);
                row.fields.emplace_back("Alternate behaviour", op->alternate);
            }
            if (opcode == -31 || opcode == -30 || opcode == -25)
                row.fields.emplace_back("Signed amount", std::to_string(signed_word(word(bytes, p))));
            else if (opcode == -6) {
                field(row, "Random choices", bytes[p]);
                for (unsigned i = 0; i < bytes[p]; ++i)
                    target(p + 1 + i * 2, "Choice " + std::to_string(i));
            } else if (operands && (!op->branch || operands > 2)) {
                field(row, opcode == -5 ? "Message ID" : opcode == -4 ? "New state" : "Operand", bytes[p]);
                if (opcode == -11) field(row, "Second operand", bytes[p + 1]);
                if (opcode == -19 || opcode == -18 || opcode == -16 || opcode == -5)
                    row.fields.emplace_back("Signed operand", std::to_string(signed_byte(bytes[p])));
            }
            if (op->branch) target(p + operands - 2, "Conditional branch target");
            if (opcode == -5) {
                if (bytes[p] < messages.size()) text_fields(row, messages[bytes[p]].text, "Message line");
                else row.fields.emplace_back("Message", "Outside this file's message table");
            }
        }
        p += operands;
        rows.push_back(std::move(row));
        if (final_native_padding) break;
    }
    for (unsigned i = 0; i < messages.size(); ++i) {
        const auto& message = messages[i];
        RecordRow row{i, 0, "Message " + std::to_string(i),
            {{"Section", "Messages"}, {"Offset", hex(message.offset + base)},
             {"Stored bytes", raw(bytes, message.offset, message.end)}}};
        text_fields(row, message.text, "Line");
        rows.push_back(std::move(row));
    }
    return rows;
}
}
