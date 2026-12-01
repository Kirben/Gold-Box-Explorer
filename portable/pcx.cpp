#include "pcx.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace goldbox {
bool is_pcx(const std::filesystem::path& path)
{
    auto ext = path.extension().u8string();
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext == ".pcx";
}

PictureArchive read_pcx(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Unable to open PCX image");
    const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(stream), {}};
    if (stream.bad() || data.size() < 128 || data[0] != 10 || data[2] > 1)
        throw std::runtime_error("Invalid PCX header");
    const auto word = [&](unsigned p) { return unsigned(data[p]) | (unsigned(data[p + 1]) << 8); };
    if (word(8) < word(4) || word(10) < word(6))
        throw std::runtime_error("Invalid PCX bounds");
    const unsigned width = word(8) - word(4) + 1, height = word(10) - word(6) + 1;
    const unsigned bits = data[3], planes = data[65], stride = word(66);
    const bool indexed = bits == 8 && planes == 1;
    const bool planar = bits == 1 && planes >= 1 && planes <= 4;
    if (!indexed && !planar) throw std::runtime_error("Unsupported PCX pixel layout");
    if (stride < (width * bits + 7) / 8 || std::uint64_t(width) * height > 16777216)
        throw std::runtime_error("Invalid or excessive PCX dimensions");
    std::array<std::array<std::uint8_t, 3>, 256> palette{};
    std::size_t end = data.size();
    if (indexed) {
        if (end < 128 + 769 || data[end - 769] != 12)
            throw std::runtime_error("Missing PCX 256-colour palette");
        end -= 769;
        for (unsigned i = 0; i < 256; ++i)
            std::copy_n(data.begin() + end + 1 + i * 3, 3, palette[i].begin());
    } else {
        for (unsigned i = 0; i < 16; ++i)
            std::copy_n(data.begin() + 16 + i * 3, 3, palette[i].begin());
    }
    Frame frame{0, 0, width, height, std::vector<std::uint8_t>(std::size_t(width) * height * 4)};
    std::vector<std::uint8_t> row(std::size_t(stride) * planes);
    std::size_t pos = 128;
    for (unsigned y = 0; y < height; ++y) {
        for (std::size_t out = 0; out < row.size();) {
            if (pos >= end) throw std::runtime_error("Truncated PCX scanline");
            auto value = data[pos++];
            unsigned count = 1;
            if (data[2] == 1 && (value & 0xc0) == 0xc0) {
                count = value & 63;
                if (!count || pos >= end) throw std::runtime_error("Invalid PCX run");
                value = data[pos++];
            }
            if (count > row.size() - out) throw std::runtime_error("PCX run exceeds scanline");
            std::fill_n(row.begin() + out, count, value);
            out += count;
        }
        for (unsigned x = 0; x < width; ++x) {
            unsigned index = indexed ? row[x] : 0;
            if (planar) for (unsigned plane = 0; plane < planes; ++plane)
                index |= ((row[plane * stride + x / 8] >> (7 - x % 8)) & 1) << plane;
            const auto dest = (std::size_t(y) * width + x) * 4;
            std::copy(palette[index].begin(), palette[index].end(), frame.rgba.begin() + dest);
            frame.rgba[dest + 3] = 255;
        }
    }
    PictureArchive result;
    result.frames.push_back(std::move(frame));
    result.frame_labels.push_back(path.stem().u8string());
    return result;
}
}
