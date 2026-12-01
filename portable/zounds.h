#pragma once
#include "records.h"
namespace goldbox {
std::vector<RecordRow> read_zounds_rows(const std::filesystem::path& path);
}
