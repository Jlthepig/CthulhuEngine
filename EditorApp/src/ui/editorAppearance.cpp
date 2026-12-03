#include "editorAppearance.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <locale>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

#include "log_utils.hpp"

namespace Cthulhu::Editor
{
namespace
{
void warning(std::string_view message)
{
    KalaHeaders::KalaLog::Log::Print(std::string(message),
                                     "Editor Appearance",
                                     KalaHeaders::KalaLog::LogType::LOG_WARNING);
}

std::filesystem::path appearanceFile()
{
#ifdef _WIN32
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (!size)
        return {};

    std::wstring buffer(size, L'\0');
    const DWORD written = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer.data(), size);
    if (!written || written >= size)
        return {};

    buffer.resize(written);
    return std::filesystem::path(buffer) / L"Cthulhu" / L"editor-appearance.txt";
#else
    if (const char *config = std::getenv("XDG_CONFIG_HOME"); config && *config)
        return std::filesystem::path(config) / "Cthulhu" / "editor-appearance.txt";

    if (const char *home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".config" / "Cthulhu" / "editor-appearance.txt";

    return {};
#endif
}

std::optional<EditorThemeId> readAppearance(std::istream &input)
{
    input.imbue(std::locale::classic());

    std::string magic;
    unsigned version{};
    std::string key;
    if (!(input >> magic >> version >> key) || magic != "CthulhuAppearance" || version != 1)
        return std::nullopt;

    input >> std::ws;
    if (!input.eof())
        return std::nullopt;

    return editorThemeFromKey(key);
}

void writeAppearance(std::ostream &output, EditorThemeId id)
{
    output.imbue(std::locale::classic());
    output << "CthulhuAppearance 1\n" << editorThemeKey(id) << '\n';
}

#ifndef NDEBUG
void checkAppearanceCodec()
{
    for (std::size_t i = 0; i < EditorThemeCount; ++i)
    {
        const auto id = static_cast<EditorThemeId>(i);
        std::stringstream roundTrip;
        writeAppearance(roundTrip, id);
        assert(readAppearance(roundTrip) == id);
    }

    for (const char *text :
         {"", "CthulhuAppearance 2 bathyscaphe", "CthulhuAppearance 1 unknown", "CthulhuAppearance 1 ironworks extra"})
    {
        std::istringstream invalid(text);
        assert(!readAppearance(invalid));
    }
}
#endif
} // namespace

std::string_view editorThemeKey(EditorThemeId id) noexcept
{
    switch (id)
    {
        case EditorThemeId::Classic:
            return "classic";
        case EditorThemeId::Bathyscaphe:
            return "bathyscaphe";
        case EditorThemeId::Ironworks:
            return "ironworks";
        case EditorThemeId::Grimoire:
            return "grimoire";
        case EditorThemeId::Atelier:
            return "atelier";
        case EditorThemeId::Monolith:
            return "monolith";
        case EditorThemeId::Copperplate:
            return "copperplate";
        case EditorThemeId::Obsidian:
            return "obsidian";
        case EditorThemeId::Blueprint:
            return "blueprint";
        case EditorThemeId::Kintsugi:
            return "kintsugi";
        case EditorThemeId::Count:
            break;
    }
    return "classic";
}

std::optional<EditorThemeId> editorThemeFromKey(std::string_view key) noexcept
{
    for (std::size_t i = 0; i < EditorThemeCount; ++i)
    {
        const auto id = static_cast<EditorThemeId>(i);
        if (editorThemeKey(id) == key)
            return id;
    }
    return std::nullopt;
}

EditorThemeId loadEditorAppearance()
{
#ifndef NDEBUG
    checkAppearanceCodec();
#endif

    const auto file = appearanceFile();
    if (file.empty())
        return EditorThemeId::Classic;

    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error == std::errc::no_such_file_or_directory)
        return EditorThemeId::Classic;

    if (error || size > 1024)
    {
        warning("Could not read editor appearance settings. Using Classic.");
        return EditorThemeId::Classic;
    }

    std::ifstream input(file);
    if (const auto id = readAppearance(input))
        return *id;

    warning("Invalid editor appearance settings. Using Classic.");
    return EditorThemeId::Classic;
}

void saveEditorAppearance(EditorThemeId id)
{
    const auto file = appearanceFile();
    if (file.empty())
    {
        warning("Could not save editor appearance settings.");
        return;
    }

    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error)
    {
        warning("Could not create the editor settings folder.");
        return;
    }

    auto temporary = file;
#ifdef _WIN32
    temporary += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
#else
    temporary += "." + std::to_string(getpid()) + ".tmp";
#endif

    std::ofstream output(temporary, std::ios::trunc);
    writeAppearance(output, id);
    output.flush();
    const bool written = output.good();
    output.close();

    bool saved = written && !output.fail();
    if (saved)
    {
#ifdef _WIN32
        saved = MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) !=
                FALSE;
#else
        std::filesystem::rename(temporary, file, error);
        saved = !error;
#endif
    }

    if (!saved)
    {
        std::filesystem::remove(temporary, error);
        warning("Could not save editor appearance settings. Previous settings were retained.");
    }
}
} // namespace Cthulhu::Editor
