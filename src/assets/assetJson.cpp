#include "assetJson.hpp"

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <system_error>

#include "log_utils.hpp"
#include "pathEncoding.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Assets
{
std::string escapeJson(std::string_view text)
{
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(text.size());
    for (char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (byte < 0x20)
                {
                    out += "\\u00";
                    out += hex[(byte >> 4) & 0xF];
                    out += hex[byte & 0xF];
                }
                else
                {
                    out += c;
                }
                break;
        }
    }
    return out;
}

bool writeFileAtomically(const std::filesystem::path &filePath,
                         const char *logTag,
                         const char *label,
                         const std::function<void(std::ostream &)> &writeBody)
{
    std::error_code error;
    if (!filePath.parent_path().empty())
    {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error)
        {
            Log::Print(std::string("FAILED TO CREATE DIRECTORY FOR ") + label + ": " + Utils::pathToUtf8(filePath),
                       logTag,
                       LogType::LOG_ERROR);
            return false;
        }
    }

    auto temp = filePath;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out.is_open())
        {
            Log::Print(std::string("FAILED TO WRITE ") + label + ": " + Utils::pathToUtf8(temp),
                       logTag,
                       LogType::LOG_ERROR);
            return false;
        }

        out.imbue(std::locale::classic());
        out << std::setprecision(std::numeric_limits<float>::max_digits10);
        writeBody(out);

        out.flush();
        if (!out.good())
        {
            Log::Print(std::string("FAILED WHILE WRITING ") + label + ": " + Utils::pathToUtf8(temp),
                       logTag,
                       LogType::LOG_ERROR);
            out.close();
            std::filesystem::remove(temp, error);
            return false;
        }
    }

    std::filesystem::rename(temp, filePath, error);
    if (error)
    {
        Log::Print(std::string("FAILED TO REPLACE ") + label + ": " + Utils::pathToUtf8(filePath),
                   logTag,
                   LogType::LOG_ERROR);
        std::filesystem::remove(temp, error);
        return false;
    }

    return true;
}

bool readJsonFloat(simdjson::ondemand::value value, float &out)
{
    double number{};
    if (value.get_double().get(number))
        return false;
    out = static_cast<float>(number);
    return true;
}

bool readJsonInt(simdjson::ondemand::value value, int &out)
{
    int64_t number{};
    if (value.get_int64().get(number) || number < std::numeric_limits<int>::min() ||
        number > std::numeric_limits<int>::max())
        return false;
    out = static_cast<int>(number);
    return true;
}

bool readJsonFloatArray(simdjson::ondemand::value value, float *out, std::size_t expectedCount)
{
    simdjson::ondemand::array arr;
    if (value.get_array().get(arr))
        return false;

    std::size_t count = 0;
    for (auto element : arr)
    {
        if (count >= expectedCount)
            return false;
        double number{};
        if (element.get_double().get(number))
            return false;
        out[count++] = static_cast<float>(number);
    }
    return count == expectedCount;
}

bool readJsonVec2(simdjson::ondemand::value value, glm::vec2 &out)
{
    float v[2]{};
    if (!readJsonFloatArray(value, v, 2))
        return false;
    out = glm::vec2(v[0], v[1]);
    return true;
}

bool readJsonVec3(simdjson::ondemand::value value, glm::vec3 &out)
{
    float v[3]{};
    if (!readJsonFloatArray(value, v, 3))
        return false;
    out = glm::vec3(v[0], v[1], v[2]);
    return true;
}

bool readJsonVec4(simdjson::ondemand::value value, glm::vec4 &out)
{
    float v[4]{};
    if (!readJsonFloatArray(value, v, 4))
        return false;
    out = glm::vec4(v[0], v[1], v[2], v[3]);
    return true;
}
} // namespace Cthulhu::Assets
