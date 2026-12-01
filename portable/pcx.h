#pragma once
#include "pictures.h"

namespace goldbox {
bool is_pcx(const std::filesystem::path& path);
PictureArchive read_pcx(const std::filesystem::path& path);
}
