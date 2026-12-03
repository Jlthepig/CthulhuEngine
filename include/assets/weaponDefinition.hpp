#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

namespace Cthulhu::Assets
{

inline constexpr uint32_t WEAPON_DEFINITION_FORMAT_VERSION = 1;

struct WeaponDefinition
{
    float fireRate{10.0f};
    float maxRange{100.0f};
    float damage{25.0f};
    int magazineSize{30};
    int startingReserve{90};
    float reloadTime{1.5f};

    friend constexpr bool operator==(const WeaponDefinition &, const WeaponDefinition &) = default;
};

[[nodiscard]] bool isValidWeaponDefinition(const WeaponDefinition &definition) noexcept;
[[nodiscard]] std::optional<WeaponDefinition> loadWeaponDefinitionFile(const std::filesystem::path &filePath);
[[nodiscard]] bool saveWeaponDefinitionFile(const std::filesystem::path &filePath, const WeaponDefinition &definition);

} // namespace Cthulhu::Assets