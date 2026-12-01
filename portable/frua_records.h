#pragma once

#include "records.h"

namespace goldbox {
std::vector<RecordRow> read_frua_resources(const std::filesystem::path& path, RecordKind kind);
}
