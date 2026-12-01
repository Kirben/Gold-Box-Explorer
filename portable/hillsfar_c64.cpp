#include "hillsfar_c64.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <tuple>

namespace goldbox {
namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
constexpr std::array<std::array<unsigned char,4>,16> colours{{
    {0,0,0,255},{255,255,255,255},{129,51,56,255},{117,206,200,255},
    {142,60,151,255},{86,172,77,255},{46,44,155,255},{237,241,113,255},
    {142,80,41,255},{85,56,0,255},{196,108,113,255},{74,74,74,255},
    {123,123,123,255},{169,255,159,255},{112,109,235,255},{178,178,178,255}}};
std::string name(const fs::path& p) {
    auto n=p.stem().u8string();
    for(auto& c:n)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return n;
}
Bytes load(const fs::path& p) {
    std::ifstream f(p,std::ios::binary);
    if(!f)throw std::runtime_error("Missing C64 Hillsfar resource: "+p.filename().u8string());
    Bytes b{std::istreambuf_iterator<char>(f),{}};
    if(f.bad()||b.size()<2)throw std::runtime_error("Truncated C64 Hillsfar resource");
    b.erase(b.begin(),b.begin()+2);return b;
}
Bytes companion(const fs::path& p,const char* wanted) {
    // Resources on the other side are also visible from extracted sibling disks.
    const auto folder=p.parent_path().empty()?fs::path("."):p.parent_path();
    std::error_code ec;
    for(const auto& root:{folder,folder.parent_path()}) {
        for(fs::directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec)) {
            std::error_code entry;
            if(it->is_regular_file(entry)&&name(it->path())==wanted)return load(it->path());
            if(root==folder.parent_path()&&it->is_directory(entry)) {
                std::error_code sub;
                for(fs::directory_iterator s(it->path(),sub),e;!sub&&s!=e;s.increment(sub))
                    if(s->is_regular_file(entry)&&name(s->path())==wanted)return load(s->path());
            }
        }
        ec.clear();
    }
    throw std::runtime_error(std::string("C64 Hillsfar preview needs companion ")+wanted);
}
Frame frame(unsigned id,unsigned w,unsigned h) {return {id,0,w,h,Bytes(w*h*4)};}
void pixel(Frame& f,unsigned x,unsigned y,unsigned pen) {
    if(x>=f.width||y>=f.height)throw std::runtime_error("C64 Hillsfar pixel outside image");
    std::copy(colours[pen&15].begin(),colours[pen&15].end(),f.rgba.begin()+(y*f.width+x)*4);
}
void character(Frame& f,unsigned x,unsigned y,const Bytes& chars,unsigned code,unsigned ink,
               unsigned bg,unsigned c1,unsigned c2,bool multicolour=true) {
    if((code+1)*8>chars.size())throw std::runtime_error("C64 Hillsfar character outside bank");
    const unsigned pens[]{bg,c1,c2,ink&7};
    for(unsigned row=0;row<8;++row)for(unsigned col=0;col<8;++col) {
        const auto b=chars[code*8+row];
        const auto pen=multicolour&&(ink&8)?pens[(b>>(6-(col/2)*2))&3]:
            (b&(128>>col))?ink&15:bg;
        pixel(f,x+col,y+row,pen);
    }
}
void block(PictureArchive& a,const Bytes& chars,const Bytes& b,unsigned code,unsigned colour,
           unsigned size,unsigned id,unsigned c1,unsigned c2,const std::string& label,bool interleaved=false,
           bool multicolour=true) {
    const auto cells=size*size;
    if(code+(interleaved?cells*2:cells)>b.size()||(!interleaved&&colour+cells>b.size()))
        throw std::runtime_error("C64 Hillsfar picture block outside bank");
    auto f=frame(id,size*8,size*8);
    for(unsigned i=0;i<cells;++i)character(f,i%size*8,i/size*8,chars,
        b[code+i*(interleaved?2:1)],b[interleaved?code+i*2+1:colour+i],0,c1,c2,multicolour);
    a.frames.push_back(std::move(f));a.frame_labels.push_back(label);
}
void sprite(Frame& f,const Bytes& b,unsigned at,unsigned x,unsigned y,bool multi,
            unsigned own,unsigned c1,unsigned c2) {
    if(at+63>b.size())throw std::runtime_error("C64 Hillsfar sprite outside bank");
    const unsigned pens[]{0,c1,own,c2};
    for(unsigned row=0;row<21;++row)for(unsigned col=0;col<24;++col) {
        const auto bits=b[at+row*3+col/8];
        const auto v=multi?(bits>>(6-(col%8/2)*2))&3:(bits>>(7-col%8))&1;
        if(v)pixel(f,x+col,y+row,multi?pens[v]:own);
    }
}
void pair(PictureArchive& a,const Bytes& b,unsigned offset,unsigned count,unsigned c1,unsigned c2,
          unsigned own,const std::string& label) {
    for(unsigned i=0;i<count;++i) {
        auto f=frame(i,24,21);
        sprite(f,b,offset+i*128+64,0,0,true,own,c1,c2);
        sprite(f,b,offset+i*128,0,0,false,0,c1,c2);
        a.frames.push_back(std::move(f));a.frame_labels.push_back(label+" "+std::to_string(i));
    }
}
void character_sheet(PictureArchive& a,const Bytes& chars,const std::string& label) {
    const unsigned count=static_cast<unsigned>(chars.size()/8);
    auto f=frame(1000,128,((count+15)/16)*8);
    for(unsigned i=0;i<count;++i)character(f,i%16*8,i/16*8,chars,i,1,0,0,0,false);
    a.frames.push_back(std::move(f));a.frame_labels.push_back(label+" character sheet");
}
}

bool is_hillsfar_c64_art(const fs::path& p) {
    const auto n=name(p);std::error_code ec;const auto size=fs::file_size(p,ec);
    if(ec)return false;
    unsigned expected=0;
    if(n=="F2"||n=="M1"||n=="E2")expected=8194;
    else if(n=="F3"||n=="F4"||n=="F5"||n=="F6")expected=4098;
    else if(n=="C2"||n=="C3"||n=="C4"||n=="C5")expected=5706;
    else if(n=="L1")expected=6658;
    else if(n=="M2")expected=4048;
    else if(n=="E1")expected=18434;
    else if(n=="CG"||n=="MG"||n=="TG")expected=2002;
    else if(n=="C1")expected=6635;
    else if(n=="A2")expected=7527;
    else if(n=="WS")expected=size==514?514:3586;
    if(!expected||size!=expected)return false;
    std::ifstream f(p,std::ios::binary);unsigned char h[2]{};
    return f.read(reinterpret_cast<char*>(h),2)&&
        ((h[0]==0&&(h[1]==0x10||h[1]==0x18||h[1]==0x11||h[1]==0x20||h[1]==0x40||h[1]==0x70))||
         (n=="WS"&&h[0]==7&&h[1]==0x10));
}

PictureArchive read_hillsfar_c64_art(const fs::path& p) {
    if(!is_hillsfar_c64_art(p))throw std::runtime_error("Unsupported C64 Hillsfar picture layout");
    const auto n=name(p);const auto b=load(p);PictureArchive a;
    if(n=="F3"||n=="F4"||n=="F5"||n=="F6") {
        const Bytes chars(b.begin()+2048,b.end());
        constexpr unsigned first[]{10,12,5,12},second[]{2,2,2,6};
        const unsigned variant=unsigned(n[1]-'3');
        for(unsigned i=0;i<28;++i)block(a,chars,b,i*72,i*72+36,6,i,first[variant],second[variant],
            "Fighting picture "+std::to_string(i));
        character_sheet(a,chars,n);
        a.information="F0 $5599: 6x6 characters and colours, 72 bytes per picture; charset at C000. "
            "F0 $557D supplies the selected raster palette. Last 32 bytes before the charset are alignment space.";
    } else if(n=="C2"||n=="C3"||n=="C4"||n=="C5") {
        const auto c1=companion(p,"C1");
        if(c1.size()<1792)throw std::runtime_error("Truncated Hillsfar C1 base character set");
        Bytes chars(c1.begin()+768,c1.begin()+1792);chars.insert(chars.end(),b.begin(),b.begin()+1024);
        for(unsigned i=0;i<65;++i)block(a,chars,b,1024+i*36,3364+i*36,6,i,9,12,
            "City picture block "+std::to_string(i));
        character_sheet(a,chars,n);
        a.information="C0 $6190: 1024 native character bytes at D400, picture codes at 9400 and colours at 9D24. "
            "The first 128 glyphs come from C1 B400. Shared colours 9/12 are inherited from H0 $1983.";
    } else if(n=="F2") {
        for(unsigned i=0;i<16;++i) {
            auto f=frame(i,48,42);
            for(unsigned j=0;j<4;++j)sprite(f,b,i*512+(j+4)*64,j%2*24,j/2*21,true,j<2?7:6,2,15);
            for(unsigned j=0;j<4;++j)sprite(f,b,i*512+j*64,j%2*24,j/2*21,false,0,2,15);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Fighting figure "+std::to_string(i));
        }
        a.information="F0 $54A3/$5585: eight sprites per figure, four black high-resolution overlays "
            "above four multicolour sprites in a 2x2 arrangement. Shared colours 2/15, row colours 7/6.";
    } else if(n=="L1") {
        const Bytes chars(b.begin(),b.begin()+2048);
        for(unsigned i=0;i<256;++i)block(a,chars,b,2048+i*8,0,2,i,11,12,
            "Lock tile "+std::to_string(i),true);
        // L0's lock, pick and broken-pick profiles. Do not apply one palette
        // to every sprite: the native actions use different mode/colour sets.
        for(unsigned i=0;i<20;++i) {
            const bool success=i==6||i==7||i==10||i==14||i==18;
            const bool failure=i==5||i==9||i==13||i==17;
            const bool pick=i==4||i==8||i==12||i==16;
            const unsigned first=failure?1:pick?8:0,second=failure?1:pick?7:i==11?3:7;
            auto f=frame(i,24,21);
            sprite(f,b,4096+i*128+64,0,0,!failure,second,10,success?12:9);
            sprite(f,b,4096+i*128,0,0,false,first,10,success?12:9);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Lock sprite pair "+std::to_string(i));
        }
        auto closed=frame(0,24,21);
        constexpr unsigned closed_colours[]{7,2,11,1};
        for(int j=3;j>=0;--j)sprite(closed,b,4096+unsigned(j)*64,0,0,j==3,closed_colours[j],14,15);
        a.frames.push_back(std::move(closed));a.frame_labels.push_back("Closed lock (native layers)");
        auto opened=frame(1,24,41);
        constexpr unsigned open_colours[]{11,11,6,6};
        for(int j=3;j>=0;--j)sprite(opened,b,4096+unsigned(j+4)*64,0,j%2?0:20,j>=2,open_colours[j],14,15);
        a.frames.push_back(std::move(opened));a.frame_labels.push_back("Open lock (native layers)");
        character_sheet(a,chars,n);
        a.information="L0 $617C: 2x2 tiles with interleaved character/colour bytes at B800. "
            "L0 $5024 supplies character palette 11/12. C000 contains 40 hardware sprites. "
            "Native lock, pick, success and failure palettes/modes follow $5859/$58A4/$5EC0/$603B/$608C/$60EA.";
    } else if(n=="M2") {
        const Bytes chars(b.begin(),b.begin()+2048);
        constexpr unsigned first[]{15,9,11},second[]{12,5,6};
        for(unsigned v=0;v<3;++v)for(unsigned i=0;i<37;++i)
            block(a,chars,b,2048+v*666+i*18,2048+v*666+i*18+9,3,v*37+i,
                first[v],second[v],"Maze tile "+std::to_string(i)+" (set "+std::to_string(v)+")");
        character_sheet(a,chars,n);
        a.information="M0 $6E16/$7F65: three sets of 37 3x3 tiles, codes then colours in each "
            "18-byte record. Sets for maze types 7/8 begin +666/+1332; native palettes 15/12, 9/5, 11/6.";
    } else if(n=="M1") {
        pair(a,b,0,64,12,2,14,"Maze sprite pair");
        a.information="M0 $6E68: overlapping high-resolution black and multicolour sprites; "
            "shared colours 12/2 and individual colour 14. Sprite pointers advance in pairs.";
    } else if(n=="E1") {
        const Bytes ui_chars(b.begin(),b.begin()+2048);
        for(unsigned v=0;v<2;++v) {
            auto f=frame(100+v,320,72);
            for(unsigned i=0;i<360;++i)character(f,i%40*8,i/40*8,ui_chars,
                b[2048+v*400+i],b[3048+v*400+i],0,12,2);
            a.frames.push_back(std::move(f));a.frame_labels.push_back(v?"Riding results interface":"Riding interface");
        }
        const Bytes ending_chars(b.begin()+4096,b.begin()+6144);
        auto ending=frame(102,320,200);
        for(unsigned i=0;i<1000;++i)character(ending,i%40*8,i/40*8,ending_chars,
            b[6144+i],b[7144+i],5,12,0);
        a.frames.push_back(std::move(ending));a.frame_labels.push_back("Riding defeat screen");
        const Bytes chars(b.begin()+16384,b.end());
        for(unsigned i=0;i<64;++i)block(a,chars,b,8192+i*128,8192+i*128+64,8,i,5,9,
            "Riding picture "+std::to_string(i));
        character_sheet(a,ui_chars,"Riding UI");
        character_sheet(a,ending_chars,"Riding defeat");
        character_sheet(a,chars,"Riding pictures");
        a.information="E0 $5F38: 8x8 character pictures at A000 with +64 colour plane, "
            "128-byte stride. Charset is at C000; bottom raster palette 5/9 at E0 $62F0. "
            "Status/result screens follow $5284/$6A80; defeat artwork follows $6D46 (background 5, colours 12/0).";
    } else if(n=="E2") {
        constexpr unsigned riders[]{4,2,7,14},horses[]{1,6,7,8};
        for(unsigned rider:riders)for(unsigned horse:horses)for(unsigned i=0;i<16;++i) {
            auto f=frame(i,48,30);
            // VIC sprite priority: 2/3 are the rider; 4/5 are black horse
            // overlays; 6/7 are the coloured horse. Draw in reverse order.
            sprite(f,b,i*512+7*64,24,9,true,horse,15,12);
            sprite(f,b,i*512+6*64,0,9,true,horse,15,12);
            sprite(f,b,i*512+5*64,24,9,false,0,15,12);
            sprite(f,b,i*512+4*64,0,9,false,0,15,12);
            sprite(f,b,i*512+3*64,15,0,true,rider,15,12);
            sprite(f,b,i*512+2*64,15,0,false,0,15,12);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Riding pose "+std::to_string(i)+
                " (rider pen "+std::to_string(rider)+", horse pen "+std::to_string(horse)+")");
        }
        for(unsigned ink:{2u,12u})for(unsigned i=0;i<16;++i) {
            auto f=frame(i,24,21);
            sprite(f,b,i*512+64,0,0,false,ink,15,12);
            sprite(f,b,i*512,0,0,false,0,15,12);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Riding obstacle "+std::to_string(i)+
                " (pen "+std::to_string(ink)+")");
        }
        a.information="E0 $5DE0/$5EAF: native six-sprite rider/horse composition, coordinates, "
            "priority and multicolour mask $C8. Four class colours and four horse colours from $5E66/$5E6F.";
    } else if(n=="CG"||n=="MG"||n=="TG") {
        const auto chars=companion(p,"GC");
        if(chars.size()!=2048)throw std::runtime_error("Invalid Hillsfar GC character bank");
        auto f=frame(0,320,200);
        for(unsigned i=0;i<1000;++i)character(f,i%40*8,i/40*8,chars,b[i],b[1000+i],0,0,0,false);
        a.frames.push_back(std::move(f));a.frame_labels.push_back(n+" guild interior");
        a.information="C0 $5418 loads GC at 8000 and the selected guild's code/colour planes at 8800. "
            "$5464 disables multicolour mode. All four ink bits are high-resolution colours.";
    } else if(n=="C1") {
        const Bytes chars(b.begin()+768,b.begin()+1792);
        auto f=frame(0,128,64);
        for(unsigned i=0;i<128;++i)character(f,i%16*8,i/16*8,chars,i,1,0,0,0,false);
        a.frames.push_back(std::move(f));a.frame_labels.push_back("City shared characters");
        for(unsigned i=0;i<12;++i) {
            auto s=frame(i,24,21);sprite(s,b,i*64,0,0,false,1,12,9);
            a.frames.push_back(std::move(s));a.frame_labels.push_back("City sprite "+std::to_string(i)+" (monochrome component)");
        }
        a.information="C0 copies C1 B100-B3FF to sprite RAM D800-DAFF and B400-B7FF to D000-D3FF. "
            "The remaining bytes hold runtime/world data rather than a packed picture directory.";
    } else if(n=="WS") {
        auto f=frame(0,48,42);
        for(int j=7;j>=0;--j)sprite(f,b,unsigned(j)*64,unsigned(j/2)%2*24,unsigned(j/4)*21,
            (j&1)!=0,(j&1)?7:0,15,10);
        a.frames.push_back(std::move(f));a.frame_labels.push_back("Tavern figure");
        a.information="C0 $505C and $50FF: eight sprites, paired black/colour layers, "
            "48x42 composition, shared colours 15/10 and individual colour 7. "
            "The longer 1.2 file is loaded at the same address; the native table selects the first eight sprites.";
    } else if(n=="A2") {
        const auto code=companion(p,"A0");
        const auto get=[&](unsigned at) -> unsigned {
            if(at<0x5000||at-0x5000>=code.size())throw std::runtime_error("Hillsfar archery script outside A0");
            return code[at-0x5000];
        };
        const auto word=[&](unsigned at){return get(at)|(get(at+1)<<8);};
        const auto relative=[&](unsigned at){const int value=get(at);return unsigned(int(at)+(value<128?value:value-256));};
        std::set<std::tuple<unsigned,unsigned,unsigned>> poses;
        for(unsigned stage=0;stage<10;++stage)for(unsigned object=0;object<3;++object) {
            std::vector<unsigned> todo{word(0x5003+stage*6+object*2)};
            std::set<unsigned> seen;
            while(!todo.empty()) {
                const auto at=todo.back();todo.pop_back();
                if(!seen.insert(at).second)continue;
                if(seen.size()>code.size())throw std::runtime_error("Invalid Hillsfar archery graph");
                const auto op=get(at);
                if(op<128) {
                    poses.emplace(op,get(at+1)&127,(get(0x503f+stage)>>(2+object*2))&3);
                    todo.push_back(at+2);
                } else if(op==255)continue;
                else if(op==254||op==253||op==252||op==247)todo.push_back(at+2);
                else if(op==251)todo.push_back(word(at+1));
                else if(op==250){todo.push_back(at+3);todo.push_back(relative(at+2));}
                else if(op==249){todo.push_back(at+4);todo.push_back(relative(at+3));}
                else if(op==248)todo.push_back(at+3);
                else if(op==246)todo.push_back(relative(at+1));
                else throw std::runtime_error("Unsupported Hillsfar archery script opcode");
            }
        }
        unsigned id=0;
        for(const auto& pose:poses) {
            const auto [first,second,mode]=pose;
            if(first>=115||second>=115)throw std::runtime_error("Archery sprite overlaps colour table");
            auto f=frame(id++,24,21);
            sprite(f,b,second*64,0,0,(mode&2)!=0,b[7392+second]&15,1,10);
            sprite(f,b,first*64,0,0,(mode&1)!=0,b[7392+first]&15,1,10);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Archery target (sprites "+
                std::to_string(first)+"/"+std::to_string(second)+")");
        }
        // Also expose the source components. Sprite mode is selected by the
        // actor script, not encoded in its 63 bitmap bytes; show both modes.
        for(unsigned i=0;i<115;++i)for(unsigned multi=0;multi<2;++multi) {
            auto f=frame(i,24,21);sprite(f,b,i*64,0,0,multi!=0,b[7392+i]&15,1,10);
            a.frames.push_back(std::move(f));a.frame_labels.push_back("Archery component "+std::to_string(i)+
                (multi?" (multicolour)":" (high resolution)"));
        }
        a.information="A0 $65E2/$6657: all ten native target-script graphs, including random and conditional "
            "branches. Layer modes come from $503F; per-sprite colours come from A2 FCE0 (copied to A0 $5072). "
            "Native shared colours 1/10, sprite priority and overlapping placement are applied. "
            "The colour table and five-byte bank marker are not treated as bitmap data.";
    }
    return a;
}

void append_hillsfar_c64_creation(const fs::path& p,PictureArchive& a) {
    if(name(p)!="CG1"||a.frames.empty())return;
    const auto b=load(p);
    if(b.size()!=5632)throw std::runtime_error("Invalid Hillsfar creation sprite bank");
    const auto background=a.frames[0];
    constexpr unsigned x[]{201,126,126,152,185},y[]{30,20,20,8,8},ink[]{7,0,6,10,10};
    for(unsigned phase=0;phase<3;++phase) {
        auto f=background;f.index=phase;
        const unsigned indices[]{phase*8,1,2,phase*8+7,phase*8+6};
        for(int i=4;i>=0;--i)sprite(f,b,4096+indices[i]*64,x[i],y[i],i==2,ink[i],10,14);
        if(!phase){a.frames[0]=std::move(f);a.frame_labels[0]="Character creation (native sprites)";}
        else {a.frames.push_back(std::move(f));a.frame_labels.push_back("Character creation blink "+std::to_string(phase));}
    }
    a.information+="CG0 $543B/$528B: five hardware sprites, original positions, priority, colours and three blink states.\n";
}
}
