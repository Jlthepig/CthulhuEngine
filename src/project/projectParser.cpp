#include <bitset>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>

#include "log_utils.hpp"
#include "pathEncoding.hpp"
#include "projectParser.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Project
{
static std::string_view trim(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
    {
        text.remove_prefix(1);
    }

    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
    {
        text.remove_suffix(1);
    }

    return text;
}

static std::string_view stripComment(std::string_view line)
{
    bool insideString = false;
    bool escaping = false;

    for (size_t i = 0; i < line.size(); ++i)
    {
        const char c = line[i];

        if (escaping)
        {
            escaping = false;
            continue;
        }

        if (insideString && c == '\\')
        {
            escaping = true;
            continue;
        }

        if (c == '"')
        {
            insideString = !insideString;
            continue;
        }

        if (c == '#' && !insideString)
        {
            return line.substr(0, i);
        }
    }

    return line;
}

static bool parseString(std::string_view value, std::string &output)
{
    value = trim(value);

    if (value.size() < 2 || value.front() != '"' || value.back() != '"')
    {
        return false;
    }

    value.remove_prefix(1);
    value.remove_suffix(1);

    std::string result;
    result.reserve(value.size());

    bool escaping = false;

    for (char c : value)
    {
        if (escaping)
        {
            switch (c)
            {
                case '"':
                    result += '"';
                    break;
                case '\\':
                    result += '\\';
                    break;
                case 'n':
                    result += '\n';
                    break;
                case 't':
                    result += '\t';
                    break;
                default:
                    return false;
            }

            escaping = false;
            continue;
        }

        if (c == '\\')
        {
            escaping = true;
            continue;
        }

        if (c == '"')
        {
            return false;
        }

        result += c;
    }

    if (escaping)
    {
        return false;
    }

    output = std::move(result);
    return true;
}

static bool parseUInt32(std::string_view value, uint32_t &output)
{
    value = trim(value);

    if (value.empty())
    {
        return false;
    }

    uint32_t parsed = 0;

    const char *begin = value.data();
    const char *end = value.data() + value.size();

    auto result = std::from_chars(begin, end, parsed);

    if (result.ec != std::errc{} || result.ptr != end)
    {
        return false;
    }

    output = parsed;
    return true;
}

static bool parseFloat(std::string_view value, float &output)
{
    value = trim(value);
    float parsed{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (error != std::errc{} || end != value.data() + value.size())
        return false;
    output = parsed;
    return true;
}

static std::string_view parseInputRecord(ProjectInputMap &input,
                                         std::bitset<inputControlCount> &seenSlots,
                                         bool &seenVersion,
                                         std::string_view key,
                                         std::string_view value)
{
    if (key == "version")
    {
        uint32_t version{};
        if (seenVersion)
            return "Duplicate input version.";
        if (!parseUInt32(value, version) || version != inputFormatVersion)
            return "Unsupported input version. Expected version 1.";
        seenVersion = true;
        return {};
    }

    if (!seenVersion)
        return "Expected input.version before input records.";

    if (key.starts_with("action."))
    {
        const auto id = inputActionIdFromString(key.substr(7));
        std::string name;
        if (!id || !parseString(value, name))
            return "Expected an action ID and quoted name.";
        input.actions.push_back({*id, std::move(name), {}});
        return {};
    }

    if (key.starts_with("binding."))
    {
        const auto id = inputActionIdFromString(key.substr(8));
        if (!id)
            return "Invalid binding owner ID.";

        const auto action = std::ranges::find(input.actions, *id, &InputAction::id);
        if (action == input.actions.end())
            return "Declare the action before its bindings.";

        const auto colon = value.find(':');
        if (colon == std::string_view::npos)
            return "Expected key:<code> or mouse:<code>.";

        const auto device = value.substr(0, colon);
        uint32_t code{};
        if ((device != "key" && device != "mouse") || !parseUInt32(value.substr(colon + 1), code) ||
            !std::in_range<int>(code))
            return "Invalid input binding.";

        action->bindings.push_back(
            {device == "key" ? InputDevice::Key : InputDevice::MouseButton, static_cast<int>(code)});
        return {};
    }

    if (key.starts_with("control."))
    {
        const auto slot = std::ranges::find(inputControlKeys, key.substr(8));
        if (slot == inputControlKeys.end())
            return "Unknown built-in input control.";

        const auto index = static_cast<std::size_t>(slot - inputControlKeys.begin());
        if (seenSlots.test(index))
            return "Duplicate control assignment.";

        if (value != "none")
        {
            const auto id = inputActionIdFromString(value);
            if (!id)
                return "Expected an action ID or none.";
            input.assignments[index] = *id;
        }
        seenSlots.set(index);
        return {};
    }

    if (key == "look.sensitivity")
    {
        float sensitivity{};
        if (!parseFloat(value, sensitivity))
            return "Expected a number for input.look.sensitivity.";
        input.look.sensitivity = sensitivity;
        return {};
    }

    if (key == "look.invert_y")
    {
        if (value != "true" && value != "false")
            return "Expected true or false for input.look.invert_y.";
        input.look.invertY = value == "true";
        return {};
    }

    return "Unknown input setting.";
}

static bool parseColor3(std::string_view value, std::array<float, 3> &out)
{
    std::array<float, 3> parsed{};
    for (std::size_t i = 0; i < 3; ++i)
    {
        const std::size_t comma = value.find(',');
        const std::string_view part = (i < 2) ? value.substr(0, comma) : value;
        if ((i < 2 && comma == std::string_view::npos) || (i == 2 && comma != std::string_view::npos))
            return false;
        if (!parseFloat(part, parsed[i]))
            return false;
        if (i < 2)
            value.remove_prefix(comma + 1);
    }
    out = parsed;
    return true;
}

static std::string_view parseRenderingRecord(ProjectRenderingSettings &rendering,
                                             std::bitset<12> &seenFields,
                                             bool &seenVersion,
                                             std::string_view key,
                                             std::string_view value)
{
    if (key == "version")
    {
        uint32_t version{};
        if (seenVersion)
            return "Duplicate rendering version.";
        if (!parseUInt32(value, version) || version != renderingFormatVersion)
            return "Unsupported rendering version. Expected version 1.";
        seenVersion = true;
        return {};
    }
    if (!seenVersion)
        return "Expected rendering.version before rendering records.";
    const auto mark = [&](std::size_t bit) -> bool {
        if (seenFields.test(bit))
            return false;
        seenFields.set(bit);
        return true;
    };
    if (key == "pipeline")
    {
        if (!mark(0))
            return "Duplicate rendering.pipeline.";
        const auto parsed = parseRenderPipeline(value);
        if (!parsed)
            return "Invalid rendering pipeline.";
        rendering.pipeline = *parsed;
        return {};
    }
    if (key == "smaa")
    {
        if (!mark(9))
            return "Duplicate rendering.smaa.";
        if (value == "true" || value == "1")
            rendering.smaaEnabled = true;
        else if (value == "false" || value == "0")
            rendering.smaaEnabled = false;
        else
            return "Invalid rendering.smaa value.";
        return {};
    }
    if (key == "msaa")
    {
        if (!mark(10))
            return "Duplicate rendering.msaa.";
        const auto parsed = parseMsaaMode(value);
        if (!parsed)
            return "Invalid MSAA mode.";
        rendering.msaaMode = *parsed;
        return {};
    }
    if (key == "aa")
    {
        if (!mark(1))
            return "Duplicate rendering.aa.";
        bool legacySmaa = true;
        MsaaMode legacyMsaa = MsaaMode::Off;
        if (!parseLegacyAntiAliasing(value, legacySmaa, legacyMsaa))
            return "Invalid anti-aliasing mode.";
        if (!seenFields.test(9))
            rendering.smaaEnabled = legacySmaa;
        if (!seenFields.test(10))
            rendering.msaaMode = legacyMsaa;
        return {};
    }
    if (key == "shadow.directional_resolution")
    {
        if (!mark(2))
            return "Duplicate rendering.shadow.directional_resolution.";
        uint32_t res{};
        if (!parseUInt32(value, res) || !isValidShadowResolution(res))
            return "Invalid directional shadow resolution.";
        rendering.directionalShadowResolution = res;
        return {};
    }
    if (key == "shadow.cascades")
    {
        if (!mark(3))
            return "Duplicate rendering.shadow.cascades.";
        uint32_t cascades{};
        if (!parseUInt32(value, cascades) || cascades < 1 || cascades > 4)
            return "Invalid directional shadow cascade count.";
        rendering.directionalShadowCascades = cascades;
        return {};
    }
    if (key == "shadow.local_resolution")
    {
        if (!mark(4))
            return "Duplicate rendering.shadow.local_resolution.";
        uint32_t res{};
        if (!parseUInt32(value, res) || !isValidShadowResolution(res))
            return "Invalid local shadow resolution.";
        rendering.localShadowResolution = res;
        return {};
    }
    if (key == "ao_technique")
    {
        if (!mark(8))
            return "Duplicate rendering.ao_technique.";
        const auto parsed = parseAOTechnique(value);
        if (!parsed)
            return "Invalid ambient occlusion technique.";
        rendering.aoTechnique = *parsed;
        return {};
    }
    if (key == "ssao")
    {
        if (!mark(5))
            return "Duplicate rendering.ssao.";
        const auto parsed = parseEffectQuality(value);
        if (!parsed)
            return "Invalid SSAO quality.";
        rendering.ssaoQuality = *parsed;
        return {};
    }
    if (key == "ssr")
    {
        if (!mark(6))
            return "Duplicate rendering.ssr.";
        const auto parsed = parseEffectQuality(value);
        if (!parsed)
            return "Invalid SSR quality.";
        rendering.ssrQuality = *parsed;
        return {};
    }
    if (key == "clear_color")
    {
        if (!mark(7))
            return "Duplicate rendering.clear_color.";
        std::array<float, 3> color{};
        if (!parseColor3(value, color))
            return "Expected three comma-separated numbers for rendering.clear_color.";
        rendering.clearColor = color;
        return {};
    }
    return "Unknown rendering setting.";
}

enum class ProjectKey
{
    Name,
    WindowWidth,
    WindowHeight,
    MainScene,
    MainSceneId,
    Unknown
};

static ProjectKey classifyKey(std::string_view key)
{
    if (key == "name")
        return ProjectKey::Name;
    if (key == "windowWidth")
        return ProjectKey::WindowWidth;
    if (key == "windowHeight")
        return ProjectKey::WindowHeight;
    if (key == "mainScene")
        return ProjectKey::MainScene;
    if (key == "mainSceneId")
        return ProjectKey::MainSceneId;
    return ProjectKey::Unknown;
}

static bool parseWindowDimension(std::string_view keyName,
                                 std::string_view value,
                                 size_t lineNumber,
                                 bool alreadyFound,
                                 uint32_t &output)
{
    if (alreadyFound)
    {
        Log::Print("DUPLICATE PROJECT SETTING '" + std::string(keyName) + "' ON LINE " + std::to_string(lineNumber),
                   "ProjectParser",
                   LogType::LOG_ERROR);
        return false;
    }

    uint32_t parsed = 0;

    uint32_t maxWindowDimensions = ProjectParser::getMaxWindowDimension();

    if (!parseUInt32(value, parsed) || parsed == 0 || parsed > maxWindowDimensions)
    {
        Log::Print("INVALID '" + std::string(keyName) + "' ON LINE " + std::to_string(lineNumber) + " (EXPECTED 1-" +
                       std::to_string(maxWindowDimensions) + ")",
                   "ProjectParser",
                   LogType::LOG_ERROR);
        return false;
    }

    output = parsed;
    return true;
}

std::optional<ProjectConfig> ProjectParser::parse(const std::string &path)
{
    const auto native = Utils::pathFromUtf8(path);
    std::ifstream file;

    if (native)
        file.open(*native, std::ios::binary);

    if (!file.is_open())
    {
        Log::Print("FAILED TO OPEN PROJECT FILE: " + path, "ProjectParser", LogType::LOG_ERROR);
        return std::nullopt;
    }

    ProjectConfig config{.input = {}};
    bool seenInputVersion = false;
    std::bitset<inputControlCount> seenSlots;
    bool seenRenderingVersion = false;
    std::bitset<12> seenRenderingFields;

    bool foundName = false;
    bool foundWindowWidth = false;
    bool foundWindowHeight = false;
    bool foundMainScene = false;

    std::string line;
    size_t lineNumber = 0;

    while (std::getline(file, line))
    {
        ++lineNumber;

        std::string_view view = line;

        if (lineNumber == 1 && view.size() >= 3 && static_cast<unsigned char>(view[0]) == 0xEF &&
            static_cast<unsigned char>(view[1]) == 0xBB && static_cast<unsigned char>(view[2]) == 0xBF)
        {
            view.remove_prefix(3);
        }

        view = stripComment(view);
        view = trim(view);

        if (view.empty())
        {
            continue;
        }

        const size_t equalsPosition = view.find('=');

        if (equalsPosition == std::string_view::npos)
        {
            Log::Print("EXPECTED '=' ON LINE " + std::to_string(lineNumber), "ProjectParser", LogType::LOG_ERROR);
            return std::nullopt;
        }

        const std::string_view key = trim(view.substr(0, equalsPosition));

        const std::string_view value = trim(view.substr(equalsPosition + 1));

        if (key.empty() || value.empty())
        {
            Log::Print("INVALID PROJECT SETTING ON LINE " + std::to_string(lineNumber),
                       "ProjectParser",
                       LogType::LOG_ERROR);
            return std::nullopt;
        }

        if (key.starts_with("input."))
        {
            const auto error = parseInputRecord(config.input, seenSlots, seenInputVersion, key.substr(6), value);
            if (!error.empty())
            {
                Log::Print("INVALID '" + std::string(key) + "' ON LINE " + std::to_string(lineNumber) + ": " +
                               std::string(error),
                           "ProjectParser",
                           LogType::LOG_ERROR);
                return std::nullopt;
            }
            continue;
        }

        if (key.starts_with("rendering."))
        {
            const auto error =
                parseRenderingRecord(config.rendering, seenRenderingFields, seenRenderingVersion, key.substr(10), value);
            if (!error.empty())
            {
                Log::Print("INVALID '" + std::string(key) + "' ON LINE " + std::to_string(lineNumber) + ": " +
                               std::string(error),
                           "ProjectParser",
                           LogType::LOG_ERROR);
                return std::nullopt;
            }
            continue;
        }

        switch (classifyKey(key))
        {
            case ProjectKey::Name: {
                if (foundName)
                {
                    Log::Print("DUPLICATE PROJECT SETTING 'name' ON LINE " + std::to_string(lineNumber),
                               "ProjectParser",
                               LogType::LOG_ERROR);
                    return std::nullopt;
                }

                std::string name;

                if (!parseString(value, name) || name.find_first_not_of(' ') == std::string::npos)
                {
                    Log::Print("INVALID STRING FOR 'name' ON LINE " + std::to_string(lineNumber),
                               "ProjectParser",
                               LogType::LOG_ERROR);
                    return std::nullopt;
                }

                for (const unsigned char character : name)
                {
                    if (character < 32 || character == 127)
                    {
                        Log::Print("INVALID CONTROL CHARACTER IN 'name' ON LINE " + std::to_string(lineNumber),
                                   "ProjectParser",
                                   LogType::LOG_ERROR);
                        return std::nullopt;
                    }
                }

                config.name = std::move(name);
                foundName = true;
                break;
            }

            case ProjectKey::WindowWidth: {
                if (!parseWindowDimension("windowWidth", value, lineNumber, foundWindowWidth, config.windowWidth))
                {
                    return std::nullopt;
                }

                foundWindowWidth = true;
                break;
            }

            case ProjectKey::WindowHeight: {
                if (!parseWindowDimension("windowHeight", value, lineNumber, foundWindowHeight, config.windowHeight))
                {
                    return std::nullopt;
                }

                foundWindowHeight = true;
                break;
            }

            case ProjectKey::MainScene:
            case ProjectKey::MainSceneId: {
                if (foundMainScene)
                {
                    Log::Print("DUPLICATE MAIN SCENE SETTING", "ProjectParser", LogType::LOG_ERROR);
                    return std::nullopt;
                }

                std::string mainScene;
                if (!parseString(value, mainScene) || mainScene.empty())
                {
                    Log::Print("INVALID MAIN SCENE SETTING", "ProjectParser", LogType::LOG_ERROR);
                    return std::nullopt;
                }

                if (key == "mainSceneId")
                {
                    config.mainSceneId = Assets::assetIdFromString(mainScene);
                    if (!config.mainSceneId || !config.mainSceneId->isValid())
                    {
                        Log::Print("INVALID MAIN SCENE ASSET ID", "ProjectParser", LogType::LOG_ERROR);
                        return std::nullopt;
                    }
                }
                else
                {
                    if (!mainScene.starts_with("res://"))
                    {
                        Log::Print("'mainScene' MUST USE A 'res://' RESOURCE PATH",
                                   "ProjectParser",
                                   LogType::LOG_ERROR);
                        return std::nullopt;
                    }

                    config.mainScene = std::move(mainScene);
                }

                foundMainScene = true;
                break;
            }

            case ProjectKey::Unknown:
            default: {
                Log::Print("UNKNOWN PROJECT SETTING '" + std::string(key) + "' ON LINE " + std::to_string(lineNumber),
                           "ProjectParser",
                           LogType::LOG_ERROR);
                return std::nullopt;
            }
        }
    }

    if (file.bad() || !file.eof())
    {
        Log::Print("FAILED TO READ PROJECT FILE: " + path, "ProjectParser", LogType::LOG_ERROR);
        return std::nullopt;
    }

    if (!foundName || !foundWindowWidth || !foundWindowHeight)
    {
        std::string missing;

        if (!foundName)
        {
            missing += " name";
        }

        if (!foundWindowWidth)
        {
            missing += " windowWidth";
        }

        if (!foundWindowHeight)
        {
            missing += " windowHeight";
        }

        Log::Print("PROJECT FILE IS MISSING REQUIRED SETTINGS:" + missing, "ProjectParser", LogType::LOG_ERROR);
        return std::nullopt;
    }

    if (!seenInputVersion)
        config.input = defaultProjectInput();
    else
    {
        for (std::size_t i = 0; i < inputControlCount; ++i)
        {
            if (!seenSlots.test(i))
            {
                Log::Print("MISSING INPUT CONTROL '" + std::string(inputControlKeys[i]) + "'.",
                           "ProjectParser",
                           LogType::LOG_ERROR);
                return std::nullopt;
            }
        }

        if (const auto error = normalizeProjectInput(config.input, true); !error.empty())
        {
            Log::Print(error, "ProjectParser", LogType::LOG_ERROR);
            return std::nullopt;
        }
    }

    if (const auto renderError = validateProjectRendering(config.rendering); !renderError.empty())
    {
        Log::Print(renderError, "ProjectParser", LogType::LOG_ERROR);
        return std::nullopt;
    }

    return config;
}
} // namespace Cthulhu::Project
