#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <string>

#include "log_utils.hpp"
#include "projectWriter.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Project
{

static std::string escapeString(const std::string &value)
{
    std::string result;
    result.reserve(value.size());

    for (char c : value)
    {
        switch (c)
        {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                result += c;
                break;
        }
    }

    return result;
}

bool ProjectWriter::write(const std::filesystem::path &path, const ProjectConfig &config)
{
    auto temporary = path;
    temporary += "." + Assets::assetIdToString(Assets::generateAssetId()) + ".tmp";

    std::ofstream file(temporary, std::ios::out | std::ios::trunc);
    if (!file.is_open())
    {
        Log::Print("FAILED TO OPEN TEMPORARY PROJECT FILE", "ProjectWriter", LogType::LOG_ERROR);
        return false;
    }

    file.imbue(std::locale::classic());
    file << std::setprecision(std::numeric_limits<float>::max_digits10);

    file << "name = \"" << escapeString(config.name) << "\"\n\n";
    file << "windowWidth = " << config.windowWidth << '\n';
    file << "windowHeight = " << config.windowHeight << '\n';

    if (config.mainSceneId)
        file << "\nmainSceneId = \"" << Assets::assetIdToString(*config.mainSceneId) << "\"\n";
    else if (config.mainScene)
        file << "\nmainScene = \"" << escapeString(*config.mainScene) << "\"\n";

    file << "\ninput.version = " << inputFormatVersion << '\n';
    for (const auto &action : config.input.actions)
    {
        const auto id = inputActionIdToString(action.id);
        file << "input.action." << id << " = \"" << escapeString(action.name) << "\"\n";
        for (const auto binding : action.bindings)
        {
            const char *device = binding.device == InputDevice::Key ? "key:" : "mouse:";
            file << "input.binding." << id << " = " << device << binding.code << '\n';
        }
    }
    for (std::size_t i = 0; i < inputControlCount; ++i)
    {
        const auto id = config.input.assignments[i];
        file << "input.control." << inputControlKeys[i] << " = " << (id.isValid() ? inputActionIdToString(id) : "none")
             << '\n';
    }

    file << "input.look.sensitivity = " << config.input.look.sensitivity << '\n';
    file << "input.look.invert_y = " << (config.input.look.invertY ? "true" : "false") << '\n';

    file << "\nrendering.version = " << renderingFormatVersion << '\n';
    file << "rendering.pipeline = " << renderPipelineToToken(config.rendering.pipeline) << '\n';
    file << "rendering.smaa = " << (config.rendering.smaaEnabled ? "true" : "false") << '\n';
    file << "rendering.msaa = " << msaaModeToToken(config.rendering.msaaMode) << '\n';
    file << "rendering.shadow.directional_resolution = " << config.rendering.directionalShadowResolution << '\n';
    file << "rendering.shadow.cascades = " << config.rendering.directionalShadowCascades << '\n';
    file << "rendering.shadow.local_resolution = " << config.rendering.localShadowResolution << '\n';
    file << "rendering.ao_technique = " << aoTechniqueToToken(config.rendering.aoTechnique) << '\n';
    file << "rendering.ssao = " << effectQualityToToken(config.rendering.ssaoQuality) << '\n';
    file << "rendering.ssr = " << effectQualityToToken(config.rendering.ssrQuality) << '\n';
    file << "rendering.clear_color = " << config.rendering.clearColor[0] << ", " << config.rendering.clearColor[1]
         << ", " << config.rendering.clearColor[2] << '\n';

    file.close();
    std::error_code error;
    if (file)
    {
        std::filesystem::rename(temporary, path, error);
        if (!error)
            return true;
    }

    std::filesystem::remove(temporary, error);
    Log::Print("FAILED TO SAVE PROJECT FILE", "ProjectWriter", LogType::LOG_ERROR);
    return false;
}

} // namespace Cthulhu::Project
