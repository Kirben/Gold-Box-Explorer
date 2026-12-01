#pragma once

#include "records.h"

namespace goldbox {
bool is_buck_music(const std::filesystem::path& path);
std::vector<RecordRow> read_buck_music(const std::filesystem::path& path);
std::vector<RecordRow> read_glbr_music(const std::vector<DaxRecord>& records, bool buck = false);
}
