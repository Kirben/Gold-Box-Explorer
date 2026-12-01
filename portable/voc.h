#pragma once
#include "records.h"

namespace goldbox {
std::vector<RecordRow> read_voc_rows(const std::filesystem::path& path);
std::vector<std::uint8_t> voc_wav(const std::filesystem::path& path, unsigned id);
}
