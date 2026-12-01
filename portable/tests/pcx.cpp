#include "pictures.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

int main(int argc, char** argv)
{
    try {
        if (argc != 2) throw std::runtime_error("Expected fixture directory");
        const std::filesystem::path dir(argv[1]);
        std::filesystem::create_directories(dir);
        const auto path = dir / "padded.PcX";
        std::vector<unsigned char> bytes(128);
        bytes[0] = 10; bytes[1] = 5; bytes[2] = 1; bytes[3] = 8;
        bytes[8] = 2; // Width 3, padded to four bytes.
        bytes[65] = 1; bytes[66] = 4;
        bytes.insert(bytes.end(), {0xc2, 1, 2, 0});
        bytes.push_back(12);
        bytes.resize(bytes.size() + 768);
        bytes[128 + 4 + 1 + 3] = 123;
        bytes[128 + 4 + 1 + 6 + 1] = 234;
        const auto write = [&] {
            std::ofstream out(path, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        };
        write();
        if (!goldbox::is_picture_archive(path)) throw std::runtime_error("PCX dispatch failed");
        const auto a = goldbox::read_pictures(path);
        const auto& f = a.frames.at(0);
        if (f.width != 3 || f.height != 1 || f.rgba != std::vector<unsigned char>{
                123,0,0,255,123,0,0,255,0,234,0,255})
            throw std::runtime_error("PCX palette, RLE or padding incorrect");
        const auto reject = [&] {
            write();
            bool failed = false;
            try { goldbox::read_pictures(path); } catch (const std::exception&) { failed = true; }
            if (!failed) throw std::runtime_error("Malformed PCX accepted");
        };
        bytes[128] = 0xc5; reject(); // Run exceeds scanline.
        bytes[128] = 0xc0; reject(); // Zero-length run.
        bytes[128] = 0xc2; bytes.resize(132); reject(); // Missing palette.
        bytes.resize(128); bytes[3] = 1; bytes[65] = 4; bytes[66] = 2;
        bytes[16 + 3] = 25; bytes[16 + 6 + 1] = 50; bytes[16 + 9 + 2] = 75;
        bytes.insert(bytes.end(), {0xa0,0,0x60,0,0,0,0,0});
        write();
        const auto planar = goldbox::read_pictures(path).frames.at(0);
        if (planar.rgba != std::vector<unsigned char>{25,0,0,255,0,50,0,255,0,0,75,255})
            throw std::runtime_error("PCX planar pixels incorrect");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 1;
    }
}
