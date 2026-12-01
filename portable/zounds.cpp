#include "zounds.h"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace goldbox {
namespace {
unsigned be(const std::vector<std::uint8_t>& b, std::size_t p, unsigned n) {
    unsigned v=0;
    for (unsigned i=0;i<n;++i) v=(v<<8)|b.at(p+i);
    return v;
}
void add(RecordRow& r, const std::string& key, const std::string& value) {
    r.fields.emplace_back(key,value);
}
std::string text(const std::vector<std::uint8_t>& b, std::size_t p, std::size_t n) {
    std::string s;
    for (std::size_t i=0;i<n && b[p+i];++i)
        s+=b[p+i]>=32 && b[p+i]<127 ? char(b[p+i]) : '?';
    while (!s.empty() && s.back()==' ') s.pop_back();
    return s;
}
}
std::vector<RecordRow> read_zounds_rows(const std::filesystem::path& path) {
    const auto bank=read_dax(path);
    const std::vector<unsigned> gateway{2,4,5,7,8,9,10,11,12};
    const std::vector<unsigned> later{1,2,3,4,5,6,7,8,9,10,11};
    std::vector<unsigned> ids;
    for (const auto& r:bank) ids.push_back(r.id);
    std::sort(ids.begin(),ids.end());
    constexpr unsigned gateway_sizes[]{1756,2370,4956,1032,2160,1048,132,2546,2156};
    constexpr unsigned later_sizes[]{2468,558,2004,4956,1860,1804,3662,1344,1772,1804,778};
    const auto sizes_match=[&](const std::vector<unsigned>& order, const unsigned* sizes, bool alternate) {
        if(ids!=order) return false;
        for(std::size_t i=0;i<order.size();++i) {
            const auto r=std::find_if(bank.begin(),bank.end(),[&](const DaxRecord& v){return v.id==order[i];});
            if(r->bytes.size()!=(alternate && order[i]==9 ? 132u : sizes[i])) return false;
        }
        return true;
    };
    const bool gw=sizes_match(gateway,gateway_sizes,false), numbered=ids==later;
    bool pools=false, treasures=false;
    if (numbered) for (const auto& r:bank) if (r.id==9) {
        pools=r.bytes.size()==1772 && sizes_match(later,later_sizes,false);
        treasures=r.bytes.size()==132 && sizes_match(later,later_sizes,true);
    }
    const bool known=gw || pools || treasures;
    const std::string profile=gw ? "Gateway to the Savage Frontier" : pools ? "Pools of Darkness" : treasures ? "Treasures of the Savage Frontier" : "Unverified bank layout";
    constexpr unsigned rates[]{0,32,4000,0,7075,9000,0,8200,8000,8101,8107,7546,7075};
    std::vector<RecordRow> rows;
    for (const auto& rec:bank) {
        const unsigned cmd=gw ? rec.id : rec.id+1;
        RecordRow row{rec.id,rec.id,"Sample "+std::to_string(rec.id),{}};
        add(row,"Bank profile",profile);
        add(row,"Profile evidence","DAX ID directory and all decoded record lengths; structural identification, not an executable fingerprint");
        add(row,"Stored bytes",std::to_string(rec.stored_size));
        add(row,"Decoded bytes",std::to_string(rec.bytes.size()));
        if (known) {
            std::string name="No fixed gameplay trigger verified", trigger="Dynamic sound requests may still select this command.";
            switch(cmd) {
            case 2: name="Spell flight"; trigger="Magic: generic spell missile flight"; break;
            case 4: if(gw) {name="Animated effect message";trigger="CharHlp.PrintNameStringAnim: animated status/effect message";} break;
            case 5: name="Creature downed";trigger="CbtMap.CreatureDowned: creature falls, in or out of combat";break;
            case 6: name="Animated effect message";trigger="CharHlp.PrintNameStringAnim: animated status/effect message";break;
            case 7: name="Attack hit";trigger="CbtActs: successful attack or helpless defender";break;
            case 8: name="Lightning flight";trigger="Magic: spell 51 missile flight";break;
            case 9: name="Miss / thrown missile / effect message";trigger="CbtActs.AnimateMissile: thrown and fallback missiles; unarmed miss; CharHlp: non-animated effect message";break;
            case 10: name="Footsteps";trigger="Explore: party movement; CbtActs: combat movement";break;
            case 11: name="Fireball / explosion";trigger="Magic: Fireball flight and scatter/explosion effects";break;
            case 12: name="Arrow / bolt flight";trigger="CbtActs.AnimateMissile: arrow and quarrel weapon types";break;
            }
            row.name=name;
            add(row,"Logical sound command",std::to_string(cmd)+(gw && cmd==9 ? " (also commands 3 and 6, remapped to 9)" : ""));
            add(row,"Gameplay triggers",trigger);
            add(row,"Name basis","Descriptive label from original Pascal callers; embedded asset name shown separately");
            add(row,"DOS playback rate",std::to_string(gw ? rates[cmd] : 9000)+" Hz");
            add(row,"Loader mapping",gw ? "GameInit.LoadSoundDefs: record ID = command; omit 3 and 6" : "GameInit.LoadSoundDefs: record ID = command - 1");
            add(row,"Original source","gameinit.pas: LoadSoundDefs; sounddrv.pas: SoundCommand; gdconsts.pas; explore.pas; cbtacts.pas; cbtmap.pas; charhlp.pas; magic.pas");
            add(row,"Driver commands","INT 66h AX=$0688 submit DS:SI command block; AX=$0689 busy poll; KERN signature");
            add(row,"Command block","12 bytes: far sample pointer +0; byte length +4; driver workspace +6; sample rate +10");
            if(gw) add(row,"ECL trigger","EclVm native service $3201: values below $80 request sound; higher values select music");
            else if(treasures) add(row,"ECL trigger","EclVm calls Music.SendSoundCommand(attitude): dynamic command");
        }
        auto b=rec.bytes;
        for(auto& v:b) v^=0x80;
        if(b.size()>=12 && text(b,0,4)=="FORM" && text(b,8,4)=="8SVX") {
            add(row,"Format","8SVX IFF container, every byte XOR $80");
            const auto length=be(b,4,4);
            if(length<4 || length!=b.size()-8) throw std::runtime_error("Invalid ZOUNDS 8SVX FORM length");
            for(std::size_t p=12;p<b.size();) {
                if(b.size()-p<8) throw std::runtime_error("Truncated ZOUNDS IFF chunk");
                const auto tag=text(b,p,4); const auto n=be(b,p+4,4); p+=8;
                if(n>b.size()-p) throw std::runtime_error("Truncated ZOUNDS IFF payload");
                if(tag=="NAME" || tag=="ANNO") add(row,tag=="NAME" ? "Embedded asset name" : "Embedded annotation",text(b,p,n));
                if(tag=="VHDR") {
                    if(n<20) throw std::runtime_error("Short ZOUNDS VHDR");
                    add(row,"Embedded sample rate",std::to_string(be(b,p+12,2))+" Hz (not the DOS playback rate)");
                    add(row,"One-shot samples",std::to_string(be(b,p,4)));
                    add(row,"Repeat samples",std::to_string(be(b,p+4,4)));
                    add(row,"8SVX compression",std::to_string(b[p+15]));
                }
                if(tag=="BODY") add(row,"Audio BODY bytes",std::to_string(n));
                p+=n;
                if(n&1) {if(p==b.size()) throw std::runtime_error("Missing ZOUNDS IFF padding"); ++p;}
            }
            add(row,"DOS playback caveat","SoundCommand submits the full record, including the container. Pools IBMSND.COM $030B/$03A4/$0407 normalizes and converts the full buffer for PC speaker playback; it does not parse IFF.");
        } else add(row,"Format","Raw 8-bit sample buffer (unsigned amplitude)");
        rows.push_back(std::move(row));
    }
    return rows;
}
}
