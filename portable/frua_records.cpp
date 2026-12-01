#include "frua_records.h"
#include "tlb.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace goldbox {
namespace {
using Bytes = std::vector<std::uint8_t>;
unsigned word(const Bytes& b, std::size_t p) { return b.at(p) | (unsigned(b.at(p + 1)) << 8); }
std::uint32_t dword(const Bytes& b, std::size_t p) { return word(b,p) | (std::uint32_t(word(b,p+2)) << 16); }
long long signed_long(std::uint32_t n) { return n < 0x80000000u ? n : static_cast<long long>(n) - 0x100000000ll; }
std::string hex(unsigned n)
{
    std::ostringstream out;
    out << '$' << std::hex << std::uppercase << std::setfill('0') << std::setw(4) << n;
    return out.str();
}
std::string raw(const Bytes& b, std::size_t p, std::size_t end)
{
    std::ostringstream out;
    for (; p < end; ++p) out << (out.tellp() ? " " : "") << hex(b[p]).substr(3);
    return out.str();
}
void field(RecordRow& row, const std::string& name, long long n)
{
    row.fields.emplace_back(name, std::to_string(n));
}
std::string text(const Bytes& b, std::size_t p, std::size_t end)
{
    if (p > end || end > b.size()) throw std::runtime_error("Invalid FRUA text bounds");
    std::string out;
    for (; p < end && b[p]; ++p)
        out += b[p] >= 32 && b[p] < 127 ? char(b[p]) : '?';
    return out;
}

std::vector<DaxRecord> resources(const std::filesystem::path& path, bool schema)
{
    auto extension = path.extension().u8string();
    for (auto& c : extension) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (extension == ".GLB") return read_hlib_data(path, schema);
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Unable to open FRUA resource");
    Bytes bytes{std::istreambuf_iterator<char>(stream), {}};
    if (stream.bad()) throw std::runtime_error("Unable to read FRUA resource");
    const auto stem = path.stem().u8string();
    const auto id = static_cast<unsigned>(std::stoul(stem.substr(stem.size() - 3)));
    return {{id, static_cast<unsigned>(bytes.size()), std::move(bytes)}};
}

// monedit.c monst_load and saveload.c mon_load: a 450-byte native record,
// or a big-endian decoded length followed by standard PackBits runs.
Bytes monster_bytes(const Bytes& source)
{
    constexpr unsigned size = 450;
    if (source.size() == size) return source;
    if (source.size() < 3 || source.size() > size || (unsigned(source[0]) << 8 | source[1]) != size)
        throw std::runtime_error("Invalid FRUA monster size");
    Bytes out;
    for (std::size_t p = 2; out.size() < size;) {
        if (p == source.size()) throw std::runtime_error("Truncated FRUA monster PackBits stream");
        const unsigned code = source[p++];
        if (code == 128) continue;
        const unsigned count = code < 128 ? code + 1 : 257 - code;
        const unsigned input = code < 128 ? count : 1;
        if (input > source.size() - p || count > size - out.size())
            throw std::runtime_error("FRUA monster PackBits run exceeds its bounds");
        if (code < 128) out.insert(out.end(), source.begin() + p, source.begin() + p + count);
        else out.insert(out.end(), count, source[p]);
        p += input;
    }
    return out;
}

RecordRow monster(const DaxRecord& record)
{
    const auto b = monster_bytes(record.bytes);
    auto name = text(b,0x60,0x70);
    RecordRow row{record.id,0,name.empty() ? "Monster " + std::to_string(record.id) : name,{}};
    field(row,"Resource ID",record.id);
    field(row,"Stored bytes",record.bytes.size());
    field(row,"Decoded bytes",b.size());
    // create.c and hero.c's Hero layouts; no DQK offset substitutions.
    field(row,"Experience",signed_long(dword(b,0x44)));
    field(row,"Monster XP award",word(b,0x54)); // postcmbt.c Hero.xp_value
    field(row,"Age",word(b,0x52));
    field(row,"Race code",b[0x58]); field(row,"Class code",b[0x59]);
    field(row,"Gender code",b[0x5c]); field(row,"Alignment code",b[0x5d]);
    field(row,"Status code",b[0x5e]);
    constexpr const char* stats[]{"Strength","Intelligence","Wisdom","Dexterity","Constitution","Charisma"};
    for (unsigned i=0;i<6;++i) {
        field(row,std::string(stats[i])+" (base)",b[0x70+i*2]);
        field(row,std::string(stats[i])+" (current)",b[0x71+i*2]);
    }
    field(row,"Exceptional strength",b[0x7c]);
    field(row,"Base THAC0",60-int(b[0x7f]));
    field(row,"Maximum HP",b[0x81]); field(row,"Current HP",b[0x18b]);
    field(row,"Base movement",b[0x88]); field(row,"Hit dice",b[0x89]);
    field(row,"Control flags",b[0x93]);
    for (unsigned i=0;i<7;++i) {
        field(row,"Class slot "+std::to_string(i)+" level",b[0x9d+i]);
        field(row,"Class slot "+std::to_string(i)+" old level",b[0xa4+i]);
    }
    field(row,"Attack rate (stored)",b[0xab]);
    for (unsigned i=0;i<2;++i) {
        const auto prefix = "Attack "+std::to_string(i+1);
        field(row,prefix+" dice",b[0xad+i]); field(row,prefix+" die sides",b[0xaf+i]);
        field(row,prefix+" damage modifier",b[0xb1+i] < 128 ? int(b[0xb1+i]) : int(b[0xb1+i])-256);
    }
    field(row,"Base AC",60-int(b[0xb3])); field(row,"Icon body",b[0xbc]);
    field(row,"Stored monster ID",b[0x18d]);
    // saveload.c MonTail. Charge IDs select this native quantity table.
    constexpr unsigned charges[]{0,1,2,4,6,8,10,12,15,20,25,30,40,50,75,100};
    for (unsigned i=0;i<16;++i) if (b[0x18e+i]) {
        const auto label = "Item slot "+std::to_string(i+1);
        if (b[0x18e+i] == 255) row.fields.emplace_back(label,"Generated scroll");
        else field(row,label+" template ID",b[0x18e+i]);
        const auto id = b[0x19e+i];
        field(row,label+" charge-table ID",id);
        if (id && id < std::size(charges)) field(row,label+" quantity/charges override",charges[id]);
    }
    for (unsigned i=0;i<10;++i) if (b[0x1ae+i])
        field(row,"Permanent template effect "+std::to_string(i+1)+" ID",b[0x1ae+i]);
    row.fields.emplace_back("Uninterpreted tail $01B8-$01C1",raw(b,0x1b8,b.size()));
    return row;
}

// packtext.c txt_unpack: six-bit characters, high bits first; 1..31 -> A.._.
std::string label_text(const Bytes& b, std::size_t p)
{
    std::string result;
    for (unsigned i=0;i<16;++i) {
        const unsigned bit=i*6, offset=bit/8, shift=10-bit%8;
        const unsigned pair=(unsigned(b.at(p+offset)) << 8) |
            (offset+1 < 12 ? b.at(p+offset+1) : 0);
        unsigned c=(pair >> shift)&63;
        if (!c) break;
        if (c<32) c+=64;
        result+=char(c);
    }
    return result;
}

void labels(const DaxRecord& record, std::vector<RecordRow>& rows)
{
    const auto& b=record.bytes;
    if (b.size()<14 || b.size() != (std::size_t(word(b,0))+1)*14)
        throw std::runtime_error("Invalid FRUA STRG label count or record size");
    const auto count=word(b,0);
    for (unsigned i=0;i<count;++i) {
        const unsigned p=(i+1)*14, bits=b[p+1];
        auto name=label_text(b,p+2);
        RecordRow row{record.id,i,name.empty() ? "Unnamed label "+std::to_string(b[p]) : name,{}};
        field(row,"Label table ID",record.id); field(row,"Resource ID",b[p]);
        field(row,"Kind mask",bits & 63); field(row,"High kind flag ($40)",(bits&64)!=0);
        field(row,"Direction flag ($80)",(bits&128)!=0); field(row,"Table offset",p);
        row.fields.emplace_back("Label",name);
        row.fields.emplace_back("Stored label bytes",raw(b,p,p+14));
        rows.push_back(std::move(row));
    }
}

// evedit.c page_build and field_parse: SCRIPT is editor metadata, not ECL.
void schema(const DaxRecord& record, std::vector<RecordRow>& rows)
{
    const auto& b=record.bytes;
    if (b.empty()) {
        rows.push_back({record.id,0,"Unused schema entry "+std::to_string(record.id),{{"Pages","0"}}});
        return;
    }
    if (b.empty() || b[0]<2 || b[0]>=b.size()) throw std::runtime_error("Invalid FRUA SCRIPT title");
    const auto title=text(b,1,b[0]);
    const auto summary=rows.size();
    rows.push_back({record.id,0,title,{{"Resource ID",std::to_string(record.id)},
        {"Format","Event/editor page schema; not executable ECL"}}});
    unsigned page_count=0,slot=1;
    std::size_t p=b[0];
    while (p<b.size() && b[p]) {
        if (b.size()-p<4) throw std::runtime_error("Truncated FRUA SCRIPT page");
        const unsigned length=word(b,p+1),page=b[p+3];
        if (length<5 || length>b.size()-p) throw std::runtime_error("Invalid FRUA SCRIPT page length");
        const auto end=p+length;
        p+=4; ++page_count;
        while (p<end && b[p]!=2) {
            if (end-p<3) throw std::runtime_error("Truncated FRUA SCRIPT field");
            const auto begin=p;
            const unsigned kind=b[p],len=word(b,p+1);
            if (len<3 || len>end-p) throw std::runtime_error("Invalid FRUA SCRIPT field length");
            const auto finish=p+len;
            const unsigned prefix=kind>=32 ? (kind==34 ? 3 : 4) : (len>=6 ? b[p+5]+5 : 0);
            if (prefix<3 || prefix>len) throw std::runtime_error("Invalid FRUA SCRIPT field prefix");
            std::string label=kind<32 ? text(b,p+6,p+prefix) : "Page directive "+hex(kind);
            RecordRow row{record.id,slot++,"Page "+std::to_string(page)+": "+label,{}};
            field(row,"Page",page); field(row,"Field kind",kind);
            row.fields.emplace_back("Offset",hex(static_cast<unsigned>(begin)));
            if (kind<32) { field(row,"Row",b[p+3]); field(row,"Column",b[p+4]); }
            const char* types[]{"","","","Label","Checkbox","Menu","Text box","Number","Value/picker","Text field","Long text field","Value"};
            if (kind<std::size(types)) row.fields.emplace_back("Field type",types[kind]);
            p+=prefix;
            while (p<finish) {
                const unsigned op=b[p];
                unsigned n=1;
                const auto key=hex(static_cast<unsigned>(p))+" ";
                std::string name="Opcode "+hex(op),value;
                const auto need=[&](unsigned bytes) { if (bytes>finish-p) throw std::runtime_error("Truncated FRUA field opcode"); };
                if (op==0x30 || op==0x36 || op==0x45 || op==0x46) {
                    n=2;need(n);
                    name=op==0x30 ? "Colour selector" : op==0x36 ? "Display transform" :
                        op==0x45 ? "UI option" : "Default byte";
                    value=std::to_string(b[p+1]);
                } else if (op>=0x32 && op<=0x34) {
                    n=3;need(n);name=op==0x32 ? "Byte binding" : op==0x33 ? "Word binding" : "Long binding";
                    value="Record offset "+hex(word(b,p+1));
                } else if (op==0x35) {
                    need(2);n=2+b[p+1]*2;need(n);name="Bit binding";
                    for (unsigned i=0;i<b[p+1];++i) value+=(i ? ", " : "")+std::to_string(word(b,p+2+i*2));
                } else if (op==0x37) {
                    need(3);n=2+b[p+2];need(n);name="Menu entry";
                    value="Value "+std::to_string(b[p+1]+1)+": "+text(b,p+3,p+n);
                } else if (op==0x38 || op==0x39 || op==0x48) {
                    n=5;need(n);name=op==0x38 ? "Minimum" : op==0x39 ? "Maximum" : "Default long";
                    value=std::to_string(signed_long(dword(b,p+1)));
                } else if (op==0x47) {
                    n=3;need(n);name="Default word";value=std::to_string(word(b,p+1));
                } else if (op==0x49) {
                    need(2);n=1+b[p+1];need(n);
                    if (n<2) throw std::runtime_error("Invalid FRUA default text length");
                    name="Default text";value=text(b,p+2,p+n);
                } else if (op==0x31) name="Draw field label";
                else if (op>=0x3a && op<=0x3f) {name="Allowed class bit";value=std::to_string(op-0x3a);}
                else if (op>=0x40 && op<=0x43) {name="Class mask selector";value=std::to_string(op-0x40);}
                else if (op==0x44) name="Resource list binding";
                else if (op>=0x4a && op<=0x4f) {name="Resource picker class";value=std::to_string(op+0x36);}
                else value="Uninterpreted opcode";
                row.fields.emplace_back(key+name,value);
                p+=n;
            }
            row.fields.emplace_back("Stored bytes",raw(b,begin,finish));
            rows.push_back(std::move(row));
        }
        if (p+1!=end || b[p]!=2) throw std::runtime_error("Invalid FRUA SCRIPT page terminator");
        p=end;
    }
    if (p==b.size()) throw std::runtime_error("Missing FRUA SCRIPT terminator");
    field(rows[summary],"Pages",page_count);
}
}

std::vector<RecordRow> read_frua_resources(const std::filesystem::path& path, RecordKind kind)
{
    std::vector<RecordRow> rows;
    for (const auto& record : resources(path,kind==RecordKind::frua_schema)) {
        if (kind==RecordKind::frua_monsters) rows.push_back(monster(record));
        else if (kind==RecordKind::frua_labels) labels(record,rows);
        else schema(record,rows);
    }
    return rows;
}
}
