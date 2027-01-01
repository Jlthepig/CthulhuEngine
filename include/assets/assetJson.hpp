#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <ostream>
#include <string>
#include <string_view>

#include <glm.hpp>
#include <simdjson.h>

namespace Cthulhu::Assets
{
[[nodiscard]] std::string escapeJson(std::string_view text);

[[nodiscard]] bool writeFileAtomically(const std::filesystem::path &filePath,
                                       const char *logTag,
                                       const char *label,
                                       const std::function<void(std::ostream &)> &writeBody);

[[nodiscard]] bool readJsonFloat(simdjson::ondemand::value value, float &out);
[[nodiscard]] bool readJsonInt(simdjson::ondemand::value value, int &out);
[[nodiscard]] bool readJsonFloatArray(simdjson::ondemand::value value, float *out, std::size_t expectedCount);
[[nodiscard]] bool readJsonVec2(simdjson::ondemand::value value, glm::vec2 &out);
[[nodiscard]] bool readJsonVec3(simdjson::ondemand::value value, glm::vec3 &out);
[[nodiscard]] bool readJsonVec4(simdjson::ondemand::value value, glm::vec4 &out);
} // namespace Cthulhu::Assets
