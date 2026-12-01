#include "audio_resources.h"
#include "buck_music.h"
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
using Bytes=std::vector<std::uint8_t>;
struct Audio { RecordRow row; Bytes pcm; unsigned rate=0; };
bool tag(const Bytes& b,std::size_t p,std::string_view s) {
    return p<=b.size() && s.size()<=b.size()-p && std::equal(s.begin(),s.end(),b.begin()+p,
        [](char a,std::uint8_t c){return static_cast<unsigned char>(a)==c;});
}
unsigned num(const Bytes& b,std::size_t p,unsigned n,bool big=true) {
    if(p>b.size() || n>b.size()-p) throw std::runtime_error("Truncated audio integer");
    unsigned v=0;for(unsigned i=0;i<n;++i) v|=unsigned(b[p+i])<<(8*(big ? n-1-i : i));return v;
}
std::string hex(std::size_t v) {std::ostringstream o;o<<'$'<<std::hex<<std::uppercase<<v;return o.str();}
std::string text(const Bytes& b,std::size_t p,std::size_t n) {
    if(p>b.size() || n>b.size()-p) throw std::runtime_error("Truncated audio text");
    std::string s;for(std::size_t i=0;i<n && b[p+i];++i) s+=b[p+i]>=32 && b[p+i]<127 ? char(b[p+i]) : '?';return s;
}
void field(Audio& a,const std::string& k,const std::string& v) {a.row.fields.emplace_back(k,v);}
void field(Audio& a,const std::string& k,std::size_t v) {field(a,k,std::to_string(v));}
std::string dump(const Bytes& b,std::size_t p,std::size_t n) {
    if(p>b.size() || n>b.size()-p) throw std::runtime_error("Truncated audio bytes");
    std::string s;for(std::size_t i=0;i<n;++i) s+=(i ? " " : "")+hex(b[p+i]);return s;
}
Bytes read(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    const auto n=f.tellg();
    if(n<0 || n>64*1024*1024) throw std::runtime_error("Audio resource missing or too large");
    Bytes b(static_cast<std::size_t>(n));f.seekg(0);
    if(!b.empty() && !f.read(reinterpret_cast<char*>(b.data()),b.size())) throw std::runtime_error("Cannot read audio resource");
    return b;
}
Audio& row(std::vector<Audio>& rows,const std::string& name,std::size_t at) {
    const auto id=static_cast<unsigned>(rows.size());
    rows.push_back({{id,0,name,{}},{},0});field(rows.back(),"File offset",hex(at));return rows.back();
}
bool chunk_id(const Bytes& b,std::size_t p) {
    return p<=b.size() && b.size()-p>=4 && std::all_of(b.begin()+p,b.begin()+p+4,[](unsigned c){return c>=32 && c<=126;});
}
// SSI's INST and soundData files sometimes omit the normal IFF odd-byte pad.
std::size_t next_chunk(const Bytes& b,std::size_t p,unsigned n,std::size_t end) {
    const auto q=p+n;
    if(!(n&1) || q==end) return q;
    if(chunk_id(b,q) && !chunk_id(b,q+1)) return q;
    if(q>=end) throw std::runtime_error("Missing IFF audio pad");
    return q+1;
}
const char* smus_op(unsigned op) {
    constexpr const char* controls[]{"Rest","Instrument","Time signature","Key signature","Dynamic / volume","MIDI channel","MIDI preset","Clef","Tempo","End track"};
    return op>=128 && op<138 ? controls[op-128] : "Control";
}
void score_events(const Bytes& b,std::size_t start,std::size_t end,unsigned track,std::vector<Audio>& out) {
    if((end-start)%2) throw std::runtime_error("Odd SMUS track length");
    for(auto p=start;p<end;p+=2) {
        const unsigned op=b[p],arg=b[p+1];
        auto& a=row(out,op<128 ? "Note "+std::to_string(op) : smus_op(op),p);
        field(a,"Track",track);field(a,"Command",hex(op));field(a,"Argument",arg);
        if(op<=128) {field(a,"Duration code",arg&63);field(a,"Tie / sustain",(arg&64)!=0);}
    }
}
void iff(const Bytes& b,std::size_t start,std::vector<Audio>& out,const std::string& alias={}) {
    if(start>b.size() || b.size()-start<12) throw std::runtime_error("Short IFF audio FORM");
    const auto n=num(b,start+4,4);
    if(n<4 || n>b.size()-start-8) throw std::runtime_error("Invalid IFF audio FORM size");
    const auto end=start+8+n;const auto type=text(b,start+8,4);
    const auto summary=out.size();row(out,alias.empty() ? type : alias,start);
    field(out[summary],"Format","IFF "+type);field(out[summary],"FORM bytes",n+8);
    std::size_t body=0,body_size=0;unsigned compression=0,octaves=1,rate=0,channels=1,tracks=0;
    bool vhdr=false;
    for(std::size_t p=start+12;p<end;) {
        if(end-p<8) throw std::runtime_error("Short IFF audio chunk");
        const auto name=text(b,p,4);const auto size=num(b,p+4,4);p+=8;
        if(size>end-p) throw std::runtime_error("IFF audio chunk outside FORM");
        auto& a=out[summary];
        if(name=="NAME" || name=="ANNO" || name=="AUTH" || name=="(c) ") {
            field(a,name,text(b,p,size));if(name=="NAME") a.row.name=text(b,p,size);
        } else if(name=="VHDR") {
            if(size<20) throw std::runtime_error("Short 8SVX VHDR");
            vhdr=true;rate=num(b,p+12,2);octaves=b[p+14];compression=b[p+15];
            field(a,"One-shot samples",num(b,p,4));field(a,"Repeat samples",num(b,p+4,4));
            field(a,"Samples per cycle",num(b,p+8,4));field(a,"Sample rate (Hz)",rate);
            field(a,"Octaves",octaves);field(a,"Compression",compression);field(a,"Volume (16.16)",num(b,p+16,4));
        } else if(name=="CHAN") {if(size<4) throw std::runtime_error("Short 8SVX CHAN");channels=num(b,p,4)==6 ? 2 : 1;field(a,"Channel mask",num(b,p,4));}
        else if(name=="BODY") {body=p;body_size=size;field(a,"BODY bytes",size);}
        else if(name=="SHDR") {
            if(size<4) throw std::runtime_error("Short SMUS SHDR");
            field(a,"Tempo (16.8)",num(b,p,2));field(a,"Volume",b[p+2]);field(a,"Declared tracks",b[p+3]);
        } else if(name=="TRAK") score_events(b,p,p+size,tracks++,out);
        else if(name=="INS1") {
            if(size<4) throw std::runtime_error("Short SMUS instrument");
            auto& instrument=row(out,text(b,p+4,size-4),p);
            field(instrument,"Instrument",b[p]);field(instrument,"Type",b[p+1]);
            field(instrument,"Data 1",b[p+2]);field(instrument,"Data 2",b[p+3]);
        } else if(type=="INST") field(a,name,text(b,p,size));
        else field(a,"Chunk "+name,std::to_string(size)+" bytes at "+hex(p));
        p=next_chunk(b,p,size,end);
    }
    if(type=="8SVX") {
        if(!vhdr || !body) throw std::runtime_error("8SVX lacks VHDR or BODY");
        auto& a=out[summary];a.rate=rate;
        if(compression==0) {a.pcm.assign(b.begin()+body,b.begin()+body+body_size);for(auto& v:a.pcm)v^=128;}
        else if(compression==1) {
            if(body_size<2) throw std::runtime_error("Short Fibonacci sample");
            constexpr int delta[]{-34,-21,-13,-8,-5,-3,-2,-1,0,1,2,3,5,8,13,21};
            unsigned value=b[body+1];
            for(auto p=body+2;p<body+body_size;++p) for(unsigned shift:{4u,0u}) {
                value=(value+delta[(b[p]>>shift)&15])&255;a.pcm.push_back(static_cast<std::uint8_t>(value^128));
            }
        } else field(a,"Decode status","Unsupported 8SVX compression; header inspection only");
        if(octaves!=1 || channels!=1) {a.pcm.clear();field(a,"WAV limitation","Multi-octave/stereo instrument: inspect metadata; no flattened sample export");}
    }
}
void slbr(const Bytes& b,std::vector<Audio>& out) {
    if(b.size()<10 || num(b,4,4)!=b.size()) throw std::runtime_error("Invalid SLBR size");
    const auto songs=b[8];const std::size_t head=10+2*(songs+1);
    if(!songs || head>b.size()) throw std::runtime_error("Invalid SLBR directory");
    for(unsigned i=0;i<songs;++i) {
        const auto from=num(b,10+i*2,2),to=num(b,12+i*2,2);
        if(from>to || to>b.size()-head || to-from<14) throw std::runtime_error("Invalid SLBR song");
        const auto p=head+from;const auto voices=b[p+3];
        if(!voices || voices>4) throw std::runtime_error("Invalid SLBR voices");
        auto& a=row(out,"Song "+std::to_string(i),p);field(a,"Tempo word",num(b,p,2));field(a,"Volume",b[p+2]);field(a,"Voices",voices);
        for(unsigned v=0;v<voices;++v) {
            const auto lo=num(b,p+4+v*2,2),hi=num(b,p+6+v*2,2);
            if(lo>hi || hi>to-from-14) throw std::runtime_error("SLBR track outside song");
            score_events(b,p+14+lo,p+14+hi,v,out);
        }
    }
}
void timbres(const Bytes& b,std::vector<Audio>& out) {
    bool ended=false;std::size_t directory_end=b.size();
    for(std::size_t p=0;p+2<=directory_end;p+=6) {
        if(b[p+1]==255) {ended=true;break;}
        if(directory_end-p<6) throw std::runtime_error("Truncated AIL timbre index");
        const auto at=num(b,p+2,4,false);
        if(at>=b.size() || b.size()-at<2) throw std::runtime_error("AIL timbre pointer outside bank");
        directory_end=std::min<std::size_t>(directory_end,at);
        const auto n=num(b,at,2,false);
        if(n<2 || n>32 || n>b.size()-at) throw std::runtime_error("Invalid AIL timbre size");
        auto& a=row(out,"Bank "+std::to_string(b[p+1])+", patch "+std::to_string(b[p]),at);
        field(a,"Bank",b[p+1]);field(a,"Patch",b[p]);field(a,"Definition bytes",n);
        field(a,"Definition data",dump(b,at+2,n-2));field(a,"Source","Dark Queen c/sounddrv/sound.c: TimbreEntry and timbre_find");
    }
    if(!ended) throw std::runtime_error("AIL timbre directory lacks terminator");
}
void adlib_bank(const Bytes& b,std::vector<Audio>& out) {
    if(b.size()<28) throw std::runtime_error("Short AdLib bank");
    const auto used=num(b,8,2,false),total=num(b,10,2,false),names=num(b,12,4,false),data=num(b,16,4,false);
    if(used>total || names>b.size() || total>(b.size()-names)/12 || data>b.size()) throw std::runtime_error("Invalid AdLib bank directory");
    for(unsigned i=0;i<total;++i) {
        const auto p=names+i*12; if(!b[p+2]) continue;
        const auto index=num(b,p,2,false);
        if(index>=(b.size()-data)/30) throw std::runtime_error("AdLib instrument outside bank");
        auto& a=row(out,text(b,p+3,9),data+index*30);
        field(a,"Instrument index",index);field(a,"Native instrument bytes",dump(b,data+index*30,30));
        field(a,"Format","AdLib BNK; named FM operator definitions, not a score");
    }
}
// Independently read the MaxTrax disk layout documented by ScummVM's
// Audio::MaxTrax::load. No player implementation is copied or linked.
void maxtrax(const Bytes& b,std::vector<Audio>& out) {
    const auto flags=num(b,6,2);std::size_t p=8;
    auto& summary=row(out,"MaxTrax music bank",0);field(summary,"Tempo",num(b,4,2));field(summary,"Flags",hex(flags));
    field(summary,"Format reference","ScummVM audio/mods/maxtrax.cpp: MaxTrax::load and Event layout");
    if(flags&0x8000) {if(b.size()-p<256)throw std::runtime_error("Short MaxTrax microtonal table");p+=256;}
    const auto scores=num(b,p,2);p+=2;field(summary,"Scores",scores);
    for(unsigned s=0;s<scores;++s) {
        const auto count=num(b,p,4);p+=4;
        if(p>b.size() || count>(b.size()-p)/6) throw std::runtime_error("MaxTrax events outside bank");
        for(unsigned i=0;i<count;++i,p+=6) {
            const auto op=b[p];
            const auto label=op<128 ? "Note "+std::to_string(op) : op==128 ? "Tempo" : op==160 ? "Special / repeat" : op==176 ? "Controller" : op==192 ? "Program" : op==224 ? "Pitch bend" : op==255 ? "End score" : "Command "+hex(op);
            auto& a=row(out,label,p);field(a,"Score",s);field(a,"Command",hex(op));field(a,"Parameter",b[p+1]);field(a,"Delta time",num(b,p+2,2));field(a,"Stop time / value",num(b,p+4,2));
        }
    }
    const auto waves=num(b,p,2);p+=2;
    for(unsigned i=0;i<waves;++i) {
        if(p>b.size() || b.size()-p<20) throw std::runtime_error("Short MaxTrax patch");
        const auto at=p;const auto patch=num(b,p,2),octaves=num(b,p+6,2);
        const auto attack=num(b,p+8,4),sustain=num(b,p+12,4),envelopes=num(b,p+16,2)+num(b,p+18,2);
        if(octaves>16) throw std::runtime_error("Invalid MaxTrax octave count");
        const auto samples=(std::uint64_t(attack)+sustain)*((1u<<octaves)-1);
        auto& a=row(out,"Sample patch "+std::to_string(patch),at);field(a,"Patch",patch);field(a,"Tune word",num(b,p+2,2));field(a,"Volume",num(b,p+4,2));
        field(a,"Octaves",octaves);field(a,"Attack samples",attack);field(a,"Sustain samples",sustain);field(a,"Envelope segments",envelopes);p+=20;
        if(envelopes>(b.size()-p)/4) throw std::runtime_error("MaxTrax envelope outside bank");
        field(a,"Envelope data",dump(b,p,envelopes*4));p+=envelopes*4;
        if(samples>b.size()-p) throw std::runtime_error("MaxTrax sample outside bank");
        field(a,"PCM file offset",hex(p));field(a,"PCM bytes",static_cast<std::size_t>(samples));
        field(a,"Encoding","Signed PCM8, pitch/tuning and octave selected at playback; no fixed-rate WAV export");p+=static_cast<std::size_t>(samples);
    }
    if(p!=b.size()) throw std::runtime_error("Trailing MaxTrax bank data");
}
void sid(const Bytes& b,const std::string& name,std::vector<Audio>& out) {
    if(tag(b,0,"PSID") || tag(b,0,"RSID")) {
        if(b.size()<118) throw std::runtime_error("Short SID header");
        const auto offset=num(b,6,2),songs=num(b,14,2);
        if(offset<118 || offset>b.size() || !songs) throw std::runtime_error("Invalid SID header");
        auto& a=row(out,text(b,22,32),0);field(a,"Format",text(b,0,4));field(a,"Version",num(b,4,2));
        field(a,"Songs",songs);field(a,"Default song",num(b,16,2));field(a,"Author",text(b,54,32));field(a,"Released",text(b,86,32));
        field(a,"Data offset",hex(offset));field(a,"Load address",hex(num(b,8,2)));field(a,"Init entry",hex(num(b,10,2)));field(a,"Play entry",hex(num(b,12,2)));
        field(a,"Playback","6502 replay program plus SID synthesis required; not PCM");return;
    }
    if(b.size()<2) throw std::runtime_error("Short C64 audio PRG");
    auto& a=row(out,name,2);field(a,"Disk load address",hex(num(b,0,2,false)));field(a,"Payload bytes",b.size()-2);
    field(a,"Format","C64 PRG SID replay code / sequence data");
    field(a,"Playback","Original 6502 player and SID synthesis required; disk load address may differ from runtime relocation");
    if(b.size()>8 && b[2]==0x4c && b[5]==0x4c) {
        field(a,"First JMP target",hex(num(b,3,2,false)));field(a,"Second JMP target",hex(num(b,6,2,false)));
        field(a,"Entry evidence","Native JMP table; targets are runtime addresses, not physical PRG offsets");
    }
    // Pool's driver bank selector table has three relative voice pointers per cue.
    std::size_t base=0;unsigned count=0;
    if(name=="MUSIC.PRG" && b.size()==2909 && num(b,2,2,false)==0x16f) {base=2;count=13;}
    else if(name=="SOUNDFX.PRG" && b.size()==1366 && num(b,0,2,false)==0xba00 && b[2]==0x4c) {base=2+0x37b;count=12;}
    else if(b.size()>1000 && b[2]==0x4c && b[5]==0x4c) {
        const bool effects=b[8]==0x4c;
        const auto runtime=num(b,3,2,false)-(effects ? 0x13 : 0x10);
        const auto table=num(b,effects ? 19 : 16,2,false);
        if(table>=runtime && table-runtime<b.size()-2) {
            base=2+table-runtime;
            std::size_t limit=b.size()-base;
            for(std::size_t p=0;p+6<=limit && p<96*6;p+=6) {
                for(unsigned v=0;v<3;++v) {
                    const auto ptr=num(b,base+p+v*2,2,false);
                    if(ptr) limit=std::min<std::size_t>(limit,ptr);
                }
                if(p+6>limit) break;
                ++count;
            }
            if(count*6!=limit) count=0; // No guessed selectors when the table cannot be bounded.
        }
    }
    if(count) for(unsigned i=0;i<count;++i) {
        auto& cue=row(out,(name=="MUSIC.PRG" && i==12 ? "Introduction" : "Selector "+std::to_string(i)),base+i*6);
        field(cue,"Selector",i);
        for(unsigned v=0;v<3;++v) {
            const auto p=num(b,base+i*6+v*2,2,false);
            if(p>=b.size()-base) throw std::runtime_error("C64 sequence pointer outside bank");
            field(cue,"Voice "+std::to_string(v)+" relative pointer",hex(p));
        }
        field(cue,"Original code",num(b,0,2,false)==0xba00 || b.size()==2909 ?
            "Pool INIT $0D4A/$0D57 selects bank; player $BA03 selects cue; $BA00 updates" :
            "Native three-voice relative-pointer table, bounded by the first sequence; runtime bank address comes from the player header");
    }
}
// Verified Pool v1.0 layout, shared with the port's AmiSfx.LoadProgram and
// AmiLive score decoder. All addresses below are physical file offsets.
void pool_amiga(const Bytes& b,std::vector<Audio>& out) {
    if(b.size()!=459028 || !tag(b,0x491c6,"(c)Wally Beben")) return;
    constexpr std::size_t music_base=0x49be4,pcm_start=0x5d144,pcm_end=0x6b4f0;
    constexpr unsigned mapping[]{5,9,8,10,12,11,6,11,4,7,0,2,2};
    for(unsigned i=0;i<13;++i) if(num(b,0x6d4e8+i*2,2)!=mapping[i])
        throw std::runtime_error("Unsupported Amiga Pool sound table revision");
    const auto address=[&](std::size_t at) {
        const auto rel=num(b,at,4);if(rel>=b.size()-music_base) throw std::runtime_error("Amiga music pointer outside executable");
        return music_base+rel;
    };
    for(unsigned i=0;i<6;++i) {
        constexpr const char* names[]{"Introduction / camp","Combat start","Music selector 3","Music selector 4","Party defeat","Music selector 6"};
        const auto at=0x4b560+i*16;auto& a=row(out,names[i],at);
        field(a,"Native selector",i+1);field(a,"Player","Wally Beben / Ariston family; four Paula voices");
        field(a,"Trigger evidence",i==0 ? "Original $16710 introduction; $7AB4 camp" : i==1 ? "Original $20F5A/$20F62 combat" : i==4 ? "Original $2A692/$2DC56 party defeat" : "No gameplay role assigned");
        for(unsigned voice=0;voice<4;++voice) {
            auto p=address(at+voice*4);std::string orders;bool ended=false;
            for(unsigned j=0;j<256 && p+j<b.size();++j) {
                const auto v=b[p+j];orders+=(j ? " " : "")+hex(v);
                if(v==255){ended=true;break;}
                if(v>=127 && v<=192) throw std::runtime_error("Invalid Amiga order block index");
            }
            if(!ended) throw std::runtime_error("Unterminated Amiga order list");
            field(a,"Voice "+std::to_string(voice)+" orders",orders);
        }
    }
    for(unsigned block=0;block<127;++block) {
        const auto start=address(0x4b5c0+block*4);
        const auto end=block==126 ? std::size_t(0x4c844) : address(0x4b5c4+block*4);
        if(start<0x4b8b8 || start>=end || end>0x4c844) throw std::runtime_error("Amiga score block outside bank");
        std::size_t p=start;bool ended=false;
        const auto get=[&]() {if(p>=end)throw std::runtime_error("Truncated Amiga score command");return unsigned(b[p++]);};
        while(p<end) {
            const auto at=p;unsigned op=get();
            auto& a=row(out,"Music block "+std::to_string(block),at);field(a,"Block",block);
            if(op==255 || op==254 || op==252) {
                a.row.name=op==255 ? "End block" : op==254 ? "Stop song" : "Select song";
                field(a,"Command",hex(op));if(op==252)field(a,"Selector",get());ended=true;break;
            }
            if(op>239) {field(a,"Global speed",op&15);op=get();}
            if(op>223) {field(a,"Sample descriptor",op&15);op=get();if(op==255){a.row.name="End block";ended=true;break;}}
            if(op>191) {field(a,"Envelope",op&31);op=get();if(op==255){a.row.name="End block";ended=true;break;}}
            if(op>127) {field(a,"Duration",op&63);op=get();}
            if(op>=122 && op<=127) {
                constexpr const char* effects[]{"Vibrato delay","Portamento","Arpeggio persistence","Arpeggio","Step down","Step up"};
                field(a,"Pitch effect",effects[op-122]);
                if(op<=125)field(a,"Pitch argument",get());if(op==123)field(a,"Pitch step",get());op=get();
            }
            if(op>=48)throw std::runtime_error("Invalid Amiga score note");
            a.row.name=op ? "Note "+std::to_string(op) : "Rest";field(a,"Period before transpose",num(b,0x4b2cc+op*2,2));
            field(a,"State","Omitted sample/envelope/duration selections persist across events and blocks");
        }
        if(!ended)throw std::runtime_error("Unterminated Amiga score block");
    }
    for(unsigned i=0;i<10;++i) {
        const auto p=0x4b510+i*8;auto& a=row(out,"Music envelope "+std::to_string(i),p);
        field(a,"Native eight-byte definition",dump(b,p,8));
        field(a,"Player fields","Volume, envelope rate/target, vibrato/arpeggio state; native player semantics, not MOD effect substitutions");
    }
    for(unsigned i=0;i<12;++i) {
        const auto desc=0x4b4a8+i*8;const auto sample=b[desc];
        if(sample>=15) throw std::runtime_error("Amiga instrument sample index outside table");
        const auto start=address(0x4b460+sample*4);
        const auto length=num(b,desc+2,2),loop=num(b,desc+4,2),repeat=num(b,desc+6,2);
        if(start<0x4c844 || start>=0x5ce8c || length>0x5ce8c-start || loop+repeat>0x5ce8c-start) throw std::runtime_error("Amiga music sample outside bank");
        auto& a=row(out,"Music sample descriptor "+std::to_string(i),desc);
        field(a,"Sample pointer",hex(start));field(a,"Sample slot",sample);field(a,"Mode",b[desc+1]);
        field(a,"First length",length);field(a,"Loop start",loop);field(a,"Loop bytes",repeat);
        field(a,"Encoding","Signed PCM8; playback pitch is selected by each score note, not one fixed sample rate");
    }
    for(unsigned i=0;i<15;++i) {
        const auto p=0x6f7d6+i*8;const auto sample=b[p],note=b[p+1],target=b[p+2];
        if(sample>=13 || note>=60 || target>=60) throw std::runtime_error("Invalid Amiga effect table");
        const auto desc=0x6f88a+sample*8;const auto start=pcm_start+num(b,0x6f84e+sample*4,4);
        const auto length=num(b,desc,2),loop=num(b,desc+2,2),repeat=num(b,desc+4,2);
        const auto period=num(b,0x6f6e8+note*2,2);
        if(start<pcm_start || start>pcm_end || length>pcm_end-start || loop+repeat>length || !period) throw std::runtime_error("Amiga effect sample outside bank");
        constexpr const char* names[]{"Ranged landing","Sound effect 1","Combat slot cue","Sound effect 3","Footsteps","Spell cast","Lightning","Fireball / script cue","Combat slot cue","Damage","Creature downed","Impact / miss / wall bump","Ranged flight","Sound effect 13","Sound effect 14"};
        auto& a=row(out,names[i],p);
        field(a,"Effect ID",i);field(a,"Sample slot",sample);field(a,"Note index",note);field(a,"Target note index",target);
        field(a,"Volume",b[p+3]);field(a,"Flags",b[p+4]);field(a,"Hold ticks",b[p+5]);field(a,"Fade",b[p+6]);field(a,"Repeats",b[p+7]);
        field(a,"Sample pointer",hex(start));field(a,"Sample bytes",length);field(a,"Loop start",loop);field(a,"Loop bytes",repeat);
        field(a,"Paula period",period);field(a,"Raw sample export","One pass at initial PAL pitch; excludes pitch sweep, envelope and repeats");
        field(a,"Label evidence","Original tune-to-effect table $6D4E8, verified in the Pool port's AmiSfx extraction; descriptive event labels");
        a.rate=3546895/period;a.pcm.assign(b.begin()+start,b.begin()+start+length);for(auto& v:a.pcm)v^=128;
        std::string tunes;for(unsigned t=0;t<13;++t)if(num(b,0x6d4e8+t*2,2)==i)tunes+=(tunes.empty()?"":", ")+std::to_string(t+1);
        field(a,"Original tune selectors",tunes.empty()?"None in tune table":tunes);
    }
}
void hillsfar_sid(const Bytes& b,std::vector<Audio>& out) {
    if(b.size()<0x20e2 || num(b,0,2,false)!=0x1400 || num(b,0x38e,2,false)!=0x1792 ||
       num(b,0x390,2,false)!=0x1798 || num(b,0x392,2,false)!=0x179e)
        throw std::runtime_error("Unknown Hillsfar H0 SID layout");
    auto& player=row(out,"Hillsfar SID sequencer",0x30fe-0x1400+2);
    field(player,"Original code","H0 $3899 selects one of three descriptors through $178C; $30FE installs voices; $31FA/$3286 decodes events");
    field(player,"Controls","$C2 waveform; $C3 pulse width; $C4 ADSR; $C7 master volume; $CD/$D1 set repeat; $CE/$D2 repeat jump; $DB/$DC pitch modulation on/off; $E2 tempo; $E6 frequency; $E8/$E9 tempo delta; $FF end");
    for(unsigned cue=0;cue<3;++cue) {
        const auto address=num(b,0x38e+cue*2,2,false),at=address-0x1400+2;
        auto& a=row(out,cue==0 ? "Silence voices" : "Hillsfar cue "+std::to_string(cue),at);
        for(unsigned voice=0;voice<3;++voice)field(a,"Voice "+std::to_string(voice)+" pointer",hex(num(b,at+voice*2,2,false)));
        for(unsigned voice=0;voice<3;++voice) {
            const auto pointer=num(b,at+voice*2,2,false);
            if(pointer==0 || pointer==65535 || pointer<0x1400 || pointer-0x1400>=b.size()-2)continue;
            std::size_t p=pointer-0x1400+2;
            for(unsigned events=0;events<1024 && p<b.size();++events) {
                const auto start=p;const unsigned op=b[p++];
                auto& event=row(out,op<128 ? (op ? "SID note "+std::to_string(op) : "Rest") : "SID control "+hex(op),start);
                field(event,"Cue",cue);field(event,"Voice",voice);field(event,"Command",hex(op));
                if(op==255){event.row.name="End voice";break;}
                const unsigned n=op<128 || op==0xc2 || op==0xc7 || op==0xcd || op==0xd1 || op==0xe2 || op==0xe8 || op==0xe9 ? 1 :
                    op==0xc3 || op==0xc4 || op==0xce || op==0xd2 || op==0xdb || op==0xe6 ? 2 : 0;
                if(!n && op!=0xdc) {field(event,"Decode status","Unverified command; sequence inspection stopped");break;}
                field(event,"Arguments",dump(b,p,n));p+=n;
                if(op==0xce || op==0xd2)field(event,"Repeat target",hex(num(b,p-2,2,false)));
                if(op<96 && op)field(event,"SID frequency word",unsigned(b[2+0x3420-0x1400+op])|(unsigned(b[2+0x3480-0x1400+op])<<8));
            }
        }
    }
}
std::string upper(std::string s) {for(auto& c:s)c=char(std::toupper(static_cast<unsigned char>(c)));return s;}
void krynn_score(const DaxRecord& record,std::vector<RecordRow>& rows) {
    const auto& b=record.bytes;
    if(b.size()<125 || num(b,0,2,false)!=125) throw std::runtime_error("Unknown Krynn score header");
    std::size_t p=125;unsigned status=0,ticks=0,slot=1;bool ended=false;
    while(p<b.size()) {
        const auto at=p;unsigned op=b[p++];
        RecordRow r{record.id,slot++,{},{{"Record offset",hex(at)},{"Elapsed driver ticks",std::to_string(ticks)}}};
        if(op==252) {
            if(p==b.size()) throw std::runtime_error("Truncated Krynn score end");
            r.name=b[p]==128 ? "Loop score" : "End score";
            r.fields.emplace_back("Command",hex(op));r.fields.emplace_back("Argument",std::to_string(b[p]));
            rows.push_back(std::move(r));ended=true;break;
        }
        if(op>=128) status=op;else {--p;if(!status)throw std::runtime_error("Krynn running status without command");}
        const auto high=status&240;const unsigned count=high==192 ? 1 : 2;
        if(b.size()-p<count+1) throw std::runtime_error("Truncated Krynn score event");
        r.name=high==144 ? "Note on" : high==128 ? "Note off" : high==192 ? "Select instrument" : high==224 ? "Pitch bend" : "Driver control";
        r.fields.emplace_back("Command",hex(status));r.fields.emplace_back("Channel",std::to_string(status&15));
        r.fields.emplace_back("Data",dump(b,p,count));p+=count;
        const auto delay=b[p++];r.fields.emplace_back("Delay ticks",std::to_string(delay));ticks+=delay;
        rows.push_back(std::move(r));
    }
    if(!ended) throw std::runtime_error("Krynn score lacks end command");
}
std::vector<Audio> parse(const std::filesystem::path& path) {
    auto b=read(path);const auto name=upper(path.filename().u8string()),ext=upper(path.extension().u8string());
    std::vector<Audio> out;
    if(name=="H0" || name=="H0.PRG") {hillsfar_sid(b,out);return out;}
    if(ext==".PRG" || ext==".SID") {sid(b,name,out);return out;}
    if(ext==".AD") {timbres(b,out);return out;}
    if(tag(b,2,"ADLIB-")) {adlib_bank(b,out);return out;}
    if(tag(b,0,"SLBR")) {slbr(b,out);return out;}
    if(tag(b,0,"MXTX")) {maxtrax(b,out);return out;}
    if(name=="SOUND.COM" && tag(b,0,std::string_view("\x55\x8b\xec\x1e\x06\x8c\xc8\x05",8))) {
        for(auto& r:read_glbr_music({DaxRecord{0,static_cast<unsigned>(b.size()),b}}))out.push_back({std::move(r),{},0});return out;
    }
    if(name=="IBMSND.COM" || name=="IBMSND.EXE" || name=="SND.COM" || name=="NOSOUND.COM" || name=="MSCDRV.EXE") {
        auto& a=row(out,name,0);field(a,"Code bytes",b.size());field(a,"Format","Native DOS sound driver executable, not a sample bank");
        const Bytes kern{'K','E','R','N'};
        if(std::search(b.begin(),b.end(),kern.begin(),kern.end())!=b.end())field(a,"Interface","KERN INT 66h resident driver; $0688 submits sample command block; $0689 polls busy");
        else field(a,"Decode status","Executable container identified; no speculative note/sample decoding");
        return out;
    }
    if(ext==".ADV") {
        if(b.size()<32 || text(b,2,25).find("Copyright")==std::string::npos) throw std::runtime_error("Unknown AIL driver header");
        auto& a=row(out,name,0);field(a,"Format","Miles AIL real-mode DOS driver executable");field(a,"Copyright",text(b,2,30));
        const auto at=num(b,0,2,false);
        if(at>b.size() || b.size()-at<2) throw std::runtime_error("AIL function table outside driver");
        for(std::size_t p=at;p+4<=b.size();p+=4) {
            const auto function=num(b,p,2,false);if(function==65535 || function==0)break;
            const auto entry=num(b,p+2,2,false);if(entry>=b.size()) throw std::runtime_error("AIL function outside driver");
            auto& f=row(out,"Driver function "+std::to_string(function),entry);field(f,"Function ID",function);field(f,"Entry offset",hex(entry));
        }
        return out;
    }
    if(name=="PERIODTABLE") {
        if(b.size()%4) throw std::runtime_error("Invalid periodTable size");
        for(std::size_t p=0;p<b.size();p+=4) {auto& a=row(out,"Period table entry "+std::to_string(p/4),p);field(a,"Big-endian longword",num(b,p,4));}
        return out;
    }
    const bool hunk=tag(b,0,std::string_view("\0\0\x03\xf3",4));
    if(tag(b,0,"FORM")) {iff(b,0,out);return out;}
    if(name=="SOUNDDATA" || hunk) {
        std::string alias;
        for(std::size_t p=0;p+12<=b.size();) {
            if(tag(b,p,"NAME") && name=="SOUNDDATA") {
                const auto n=num(b,p+4,4);if(n>b.size()-p-8) throw std::runtime_error("Invalid soundData name");
                alias=text(b,p+8,n);p+=8+n;continue;
            }
            if(tag(b,p,"FORM") && (tag(b,p+8,"8SVX") || tag(b,p+8,"SMUS") || tag(b,p+8,"INST"))) {
                const auto n=num(b,p+4,4);iff(b,p,out,alias);alias.clear();p+=8+n;
            } else ++p;
        }
        if(hunk) pool_amiga(b,out);
        if(hunk && out.empty()) {
            auto& a=row(out,"Embedded Amiga audio",0);field(a,"Format","Amiga Hunk executable");
            field(a,"Decode status","No self-describing audio container found; game-specific player tables require further tracing");
        }
        return out;
    }
    throw std::runtime_error("Unrecognized audio resource");
}
}
bool is_audio_resource(const std::filesystem::path& path) {
    const auto name=upper(path.filename().u8string()),ext=upper(path.extension().u8string());
    if(ext==".SMS") return true;
    if(name=="MUSIC.DAX" || name=="MIDI.DAX" || name=="SOUND.DAX" || name=="MUSIC.SLB" || name=="SOUNDDATA" || name=="PERIODTABLE") return true;
    if(name=="H0" || name=="H0.PRG") return true;
    if(ext==".ADV" || ext==".AD" || ext==".BNK" || ext==".SID" || ext==".SMU" || ext==".SMUS" || ext==".8SVX" || ext==".SLB" || ext==".MX") return true;
    if(name=="SOUND.COM" || name=="IBMSND.COM" || name=="IBMSND.EXE" || name=="SND.COM" || name=="NOSOUND.COM" || name=="MSCDRV.EXE") return true;
    if(ext==".PRG" && (name=="MUSIC.PRG" || name=="SOUNDFX.PRG" || name=="MDRIVER.PRG")) return true;
    // Restrict header probing to extensionless assets; do not inspect every large graphic.
    if(ext.empty()) {
        std::ifstream f(path,std::ios::binary);Bytes head(12);if(!f.read(reinterpret_cast<char*>(head.data()),12))return false;
        if(tag(head,0,"FORM")) return tag(head,8,"8SVX") || tag(head,8,"SMUS") || tag(head,8,"INST");
        return tag(head,0,std::string_view("\0\0\x03\xf3",4)) && (name=="PROGRAM" || name=="GAME" || name=="CURSE" || name=="GATEWAY" || name=="HILLSFAR" || name=="POOLS OF DARKNESS" || name=="THE DARK QUEEN OF KRYNN");
    }
    return false;
}
std::vector<RecordRow> read_audio_resources(const std::filesystem::path& path) {
    if(upper(path.extension().u8string())==".SMS") {
        const auto bytes=read(path);
        if(!tag(bytes,0,"GLBR")) throw std::runtime_error("Expected a GLBR music bank in SMS file");
        auto rows=read_glbr_music({DaxRecord{0,static_cast<unsigned>(bytes.size()),bytes}});
        if(!rows.empty()) {
            rows.front().name="Standalone GLBR music bank";
            for(auto& field:rows.front().fields) if(field.first=="Usage")
                field.second="Standalone music bank; shares the MUSIC.DAX instrument and score layout";
            rows.front().fields.emplace_back("Source container","Standalone SMS file; record offsets are file offsets");
        }
        return rows;
    }
    if(upper(path.extension().u8string())==".DAX") {
        const auto records=read_dax(path);
        if(std::any_of(records.begin(),records.end(),[](const DaxRecord& r){return tag(r.bytes,0,"GLBR");})) return read_glbr_music(records);
        std::vector<RecordRow> rows;
        for(const auto& r:records) {
            RecordRow a{r.id,0,"Native sound driver / score",{{"Decoded bytes",std::to_string(r.bytes.size())}}};
            const bool driver=upper(path.filename().u8string())=="MIDI.DAX";
            if(driver) {
                a.name=r.id ? "Sound-mode driver "+std::to_string(r.id-1) : "Unassigned driver record";
                a.fields.emplace_back("Original loader","Champions SndLoad.LoadMidiDriver: MIDI.DAX record = sound mode + 1");
                a.fields.emplace_back("Driver functions","AH=0 timer tick; AH=1 start segment CX; AH=2 stop; timer PIT reload $5555");
                for(unsigned p=0;p<18 && p+3<=r.bytes.size();p+=3) if(r.bytes[p]==0xe9)
                    a.fields.emplace_back("Jump entry "+std::to_string(p/3),hex((p+3+num(r.bytes,p+1,2,false))&65535));
            } else {
                a.name="Introduction score";a.fields.emplace_back("Original caller","Champions Intro: LoadSound(1,2), PlaySound(2); SOUND.DAX contains a driver-specific score, not PCM");
                if(r.bytes.size()>=125) {a.fields.emplace_back("Initial event offset",hex(num(r.bytes,0,2,false)));a.fields.emplace_back("Header bytes",dump(r.bytes,0,125));}
                a.fields.emplace_back("Event decoder evidence","MIDI.DAX Tandy driver $021E/$0226 reads event offset; $02CC running status; $03D6 end/loop; $037D delay");
            }
            rows.push_back(std::move(a));
            if(!driver) krynn_score(r,rows);
        }
        return rows;
    }
    auto assets=parse(path);std::vector<RecordRow> result;
    for(auto& a:assets) {if(!a.pcm.empty() && a.rate)field(a,"WAV export","Available");result.push_back(std::move(a.row));}
    return result;
}
std::vector<std::uint8_t> audio_resource_wav(const std::filesystem::path& path,unsigned id) {
    const auto assets=parse(path);
    if(id>=assets.size() || assets[id].pcm.empty() || !assets[id].rate) throw std::runtime_error("Selected audio record has no decoded mono sample");
    const auto& a=assets[id];Bytes wav;
    const auto put=[&](unsigned v,unsigned n){for(unsigned i=0;i<n;++i)wav.push_back(static_cast<std::uint8_t>(v>>(8*i)));};
    const auto str=[&](std::string_view s){wav.insert(wav.end(),s.begin(),s.end());};
    str("RIFF");put(static_cast<unsigned>(36+a.pcm.size()+(a.pcm.size()&1)),4);str("WAVEfmt ");put(16,4);put(1,2);put(1,2);
    put(a.rate,4);put(a.rate,4);put(1,2);put(8,2);str("data");put(static_cast<unsigned>(a.pcm.size()),4);
    wav.insert(wav.end(),a.pcm.begin(),a.pcm.end());if(a.pcm.size()&1)wav.push_back(0);return wav;
}
}
