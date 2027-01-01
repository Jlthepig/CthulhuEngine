#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include <simdjson.h>

#include "assetJson.hpp"
#include "fileReader.hpp"
#include "log_utils.hpp"
#include "pathEncoding.hpp"
#include "weaponDefinition.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Assets
{

bool isValidWeaponDefinition(const WeaponDefinition &definition) noexcept
{
    return std::isfinite(definition.fireRate) && definition.fireRate > 0.0f &&
           std::isfinite(definition.maxRange) && definition.maxRange > 0.0f &&
           std::isfinite(definition.damage) && definition.damage >= 0.0f &&
           definition.magazineSize >= 1 && definition.startingReserve >= 0 &&
           std::isfinite(definition.reloadTime) && definition.reloadTime >= 0.0f;
}

std::optional<WeaponDefinition> loadWeaponDefinitionFile(const std::filesystem::path &filePath)
{
    const std::string utf8Path = Utils::pathToUtf8(filePath);
    auto fail = [&](const std::string &message) -> std::optional<WeaponDefinition> {
        Log::Print(message + " (" + utf8Path + ")", "WeaponDefinition", LogType::LOG_ERROR);
        return std::nullopt;
    };

    const std::string text = Utils::FileReader::readFile(utf8Path);
    if (text.empty())
    {
        return fail("FAILED TO READ WEAPON DEFINITION");
    }

    simdjson::ondemand::parser parser;
    simdjson::padded_string json(text);
    auto doc = parser.iterate(json);

    simdjson::ondemand::object root;
    if (doc.get_object().get(root))
    {
        return fail("WEAPON DEFINITION ROOT MUST BE A JSON OBJECT");
    }

    WeaponDefinition definition{};
    bool hasVersion = false;

    for (auto field : root)
    {
        std::string_view key;
        if (field.unescaped_key().get(key))
        {
            return fail("INVALID FIELD KEY IN WEAPON DEFINITION");
        }

        if (key == "format_version")
        {
            int64_t version{};
            if (field.value().get_int64().get(version) ||
                version != static_cast<int64_t>(WEAPON_DEFINITION_FORMAT_VERSION))
            {
                return fail("UNSUPPORTED WEAPON DEFINITION format_version");
            }
            hasVersion = true;
        }
        else if (key == "fireRate")
        {
            if (!readJsonFloat(field.value(), definition.fireRate))
                return fail("INVALID fireRate IN WEAPON DEFINITION");
        }
        else if (key == "maxRange")
        {
            if (!readJsonFloat(field.value(), definition.maxRange))
                return fail("INVALID maxRange IN WEAPON DEFINITION");
        }
        else if (key == "damage")
        {
            if (!readJsonFloat(field.value(), definition.damage))
                return fail("INVALID damage IN WEAPON DEFINITION");
        }
        else if (key == "magazineSize")
        {
            if (!readJsonInt(field.value(), definition.magazineSize))
                return fail("INVALID magazineSize IN WEAPON DEFINITION");
        }
        else if (key == "startingReserve")
        {
            if (!readJsonInt(field.value(), definition.startingReserve))
                return fail("INVALID startingReserve IN WEAPON DEFINITION");
        }
        else if (key == "reloadTime")
        {
            if (!readJsonFloat(field.value(), definition.reloadTime))
                return fail("INVALID reloadTime IN WEAPON DEFINITION");
        }
        else
        {
            if (field.value().type().error())
                return fail("MALFORMED FIELD VALUE IN WEAPON DEFINITION: " + std::string(key));
            Log::Print("UNKNOWN FIELD IGNORED IN WEAPON DEFINITION: " + std::string(key),
                       "WeaponDefinition",
                       LogType::LOG_WARNING);
        }
    }

    if (!hasVersion)
    {
        return fail("WEAPON DEFINITION IS MISSING format_version");
    }

    if (!isValidWeaponDefinition(definition))
    {
        return fail("WEAPON DEFINITION HAS OUT-OF-RANGE VALUES");
    }

    return definition;
}

bool saveWeaponDefinitionFile(const std::filesystem::path &filePath, const WeaponDefinition &definition)
{
    if (!isValidWeaponDefinition(definition))
    {
        Log::Print("REFUSING TO SAVE INVALID WEAPON DEFINITION", "WeaponDefinition", LogType::LOG_ERROR);
        return false;
    }

    return writeFileAtomically(filePath, "WeaponDefinition", "WEAPON DEFINITION", [&](std::ostream &out) {
        out << "{\n"
            << "    \"format_version\": " << WEAPON_DEFINITION_FORMAT_VERSION << ",\n"
            << "    \"fireRate\": " << definition.fireRate << ",\n"
            << "    \"maxRange\": " << definition.maxRange << ",\n"
            << "    \"damage\": " << definition.damage << ",\n"
            << "    \"magazineSize\": " << definition.magazineSize << ",\n"
            << "    \"startingReserve\": " << definition.startingReserve << ",\n"
            << "    \"reloadTime\": " << definition.reloadTime << "\n"
            << "}\n";
    });
}

} // namespace Cthulhu::Assets