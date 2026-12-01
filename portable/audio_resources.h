#pragma once
#include "records.h"
namespace goldbox {
bool is_audio_resource(const std::filesystem::path& path);
std::vector<RecordRow> read_audio_resources(const std::filesystem::path& path);
std::vector<std::uint8_t> audio_resource_wav(const std::filesystem::path& path, unsigned id);
}
