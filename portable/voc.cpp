#include "voc.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace goldbox {
namespace {
using Bytes=std::vector<std::uint8_t>;
struct Sample { unsigned marker=0, offset=0, rate=0, codec=0, stored=0; Bytes pcm; };
unsigned word(const Bytes& b, std::size_t p) { return b.at(p)|(unsigned(b.at(p+1))<<8); }

std::vector<Sample> read(const std::filesystem::path& path)
{
    std::ifstream file(path,std::ios::binary);
    if (!file) throw std::runtime_error("Unable to open VOC sound bank");
    const Bytes b{std::istreambuf_iterator<char>(file),{}};
    constexpr std::string_view signature="Creative Voice File\032";
    if (file.bad() || b.size()<26 || !std::equal(signature.begin(),signature.end(),b.begin()))
        throw std::runtime_error("Invalid Creative Voice header");
    const auto start=word(b,20),version=word(b,22);
    if (start<26 || start>=b.size() || word(b,24)!=((~version+0x1234)&65535))
        throw std::runtime_error("Invalid VOC header offset or version checksum");
    std::vector<Sample> samples;
    int reference=128,scale=0;
    bool format=false,ended=false;
    const auto current=[&]() -> Sample& {
        if (samples.empty()) samples.push_back({0,start,0,0,0,{}});
        return samples.back();
    };
    // Creative four-bit ADPCM in unsigned DAC units: adaptive magnitude,
    // signed difference, saturation, then scale adaptation. High nibble first.
    // Reference bytes initialise the predictor and are not DAC output samples.
    // Cross-check: DOSBox Staging soundblaster.cpp, decode_adpcm_4bit.
    const auto nibble=[&](unsigned code,Sample& sample) {
        const unsigned magnitude=code&7;
        const int difference=scale ? int((2*magnitude+1) << (scale-1)) : int(magnitude);
        reference=std::clamp(reference+((code&8) ? -difference : difference),0,255);
        sample.pcm.push_back(static_cast<std::uint8_t>(reference));
        if (!magnitude) scale=std::max(0,scale-1);
        else if (magnitude>=5) scale=std::min(3,scale+1);
    };
    for (std::size_t p=start;p<b.size();) {
        const auto block=p;
        const unsigned type=b[p++];
        if (!type) { ended=true;break; }
        if (b.size()-p<3) throw std::runtime_error("Truncated VOC block length");
        const std::size_t length=b[p]|(unsigned(b[p+1])<<8)|(unsigned(b[p+2])<<16);
        p+=3;
        if (length>b.size()-p) throw std::runtime_error("VOC block extends outside the file");
        const auto end=p+length;
        if (type==4) {
            if (length!=2) throw std::runtime_error("Invalid VOC marker");
            samples.push_back({word(b,p),static_cast<unsigned>(block),0,0,0,{}});
            format=false;
        } else if (type==1 || type==2) {
            auto& sample=current();
            if (type==1) {
                if (length<2) throw std::runtime_error("Truncated VOC sound header");
                const unsigned rate=1000000/(256-b[p]),codec=b[p+1];p+=2;
                if (codec!=0 && codec!=1) throw std::runtime_error("Unsupported VOC audio codec (expected PCM8 or Creative ADPCM4)");
                if (!sample.pcm.empty() && (rate!=sample.rate || codec!=sample.codec))
                    throw std::runtime_error("VOC changes audio format within a marked effect");
                sample.rate=rate;sample.codec=codec;format=true;scale=0;
                if (codec==1) {
                    if (p==end) throw std::runtime_error("Missing VOC ADPCM reference sample");
                    reference=b[p++];
                }
            } else if (!format) throw std::runtime_error("VOC continuation has no audio format");
            sample.stored+=static_cast<unsigned>(length);
            if (end-p>16*1024*1024 || sample.pcm.size()+2*(end-p)>32*1024*1024)
                throw std::runtime_error("VOC effect exceeds the decoded size limit");
            if (sample.codec==0) sample.pcm.insert(sample.pcm.end(),b.begin()+p,b.begin()+end);
            else for (;p<end;++p) { nibble(b[p]>>4,sample);nibble(b[p]&15,sample); }
        } else if (type==3) {
            if (length!=3) throw std::runtime_error("Invalid VOC silence block");
            auto& sample=current();
            const unsigned rate=1000000/(256-b[p+2]);
            if (sample.rate && sample.rate!=rate) throw std::runtime_error("VOC silence changes effect sample rate");
            sample.rate=rate;
            if (sample.pcm.size()+word(b,p)+1>32*1024*1024) throw std::runtime_error("VOC silence exceeds decoded size limit");
            sample.pcm.insert(sample.pcm.end(),word(b,p)+1,128);
        } else if (type!=5) throw std::runtime_error("Unsupported VOC control block "+std::to_string(type));
        p=end;
    }
    if (!ended || samples.empty()) throw std::runtime_error("Missing VOC terminator or sound effects");
    return samples;
}
}

std::vector<RecordRow> read_voc_rows(const std::filesystem::path& path)
{
    const auto samples=read(path);
    std::vector<RecordRow> rows;
    for (unsigned i=0;i<samples.size();++i) {
        const auto& s=samples[i];
        rows.push_back({i,0,"Effect "+std::to_string(i),{
            {"VOC marker value",std::to_string(s.marker)},
            {"File offset",std::to_string(s.offset)},
            {"Encoding",s.codec==1 ? "Creative ADPCM 4-bit" : "Unsigned PCM 8-bit"},
            {"Sample rate (Hz)",std::to_string(s.rate)},
            {"Stored sound-block bytes",std::to_string(s.stored)},
            {"Decoded PCM bytes",std::to_string(s.pcm.size())},
            {"Duration (ms)",s.rate ? std::to_string(s.pcm.size()*1000ull/s.rate) : "0"},
            {"Export","Unsigned 8-bit mono PCM WAV"}}});
        if (path.filename().u8string()=="SFXDQ.VOC")
            rows.back().fields.emplace_back("Native sound event",std::to_string(i+3)); // sndevent.c
    }
    return rows;
}

std::vector<std::uint8_t> voc_wav(const std::filesystem::path& path,unsigned id)
{
    const auto samples=read(path);
    if (id>=samples.size() || !samples[id].rate || samples[id].pcm.empty())
        throw std::runtime_error("VOC effect is missing or contains no audio");
    const auto& sample=samples[id];
    const auto count=static_cast<unsigned>(sample.pcm.size()),pad=count&1;
    Bytes wav{'R','I','F','F'};
    const auto integer=[&](unsigned n,unsigned bytes) { for(unsigned i=0;i<bytes;++i) wav.push_back(static_cast<std::uint8_t>(n>>(i*8))); };
    integer(36+count+pad,4);
    wav.insert(wav.end(),{'W','A','V','E','f','m','t',' '});
    integer(16,4);integer(1,2);integer(1,2);integer(sample.rate,4);integer(sample.rate,4);
    integer(1,2);integer(8,2);wav.insert(wav.end(),{'d','a','t','a'});integer(count,4);
    wav.insert(wav.end(),sample.pcm.begin(),sample.pcm.end());
    if(pad) wav.push_back(0);
    return wav;
}
}
