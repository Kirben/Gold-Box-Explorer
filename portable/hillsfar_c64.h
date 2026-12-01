#pragma once
#include "pictures.h"
namespace goldbox {
bool is_hillsfar_c64_art(const std::filesystem::path& path);
PictureArchive read_hillsfar_c64_art(const std::filesystem::path& path);
void append_hillsfar_c64_creation(const std::filesystem::path& path, PictureArchive& archive);
}
