#pragma once

#include "records.h"

namespace goldbox {
std::vector<RecordRow> read_hillsfar_quest(const std::filesystem::path& path);
}
