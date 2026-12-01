#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "OctoGui/Rect.h"
#include "OctoGui/TextureBackend.h"

namespace octogui {

struct ResolvedIcon {
  TextureHandle texture{};
  Rect uv{};
};

struct CustomIconData {
  TextureHandle texture{};
  IconColorMode colorMode = IconColorMode::Tintable;
};

class IconAtlas {
public:
  IconAtlas() = default;
  ~IconAtlas();

  IconAtlas(const IconAtlas&) = delete;
  IconAtlas& operator=(const IconAtlas&) = delete;

  void setTextureBackend(TextureBackend* backend) noexcept;

  bool loadDefault(std::string_view path);
  bool loadCustom(std::string_view name,
                  std::string_view path,
                  IconColorMode colorMode);
  [[nodiscard]]
  TextureHandle loadTexture(std::string_view path,
                            TextureWrap wrap = TextureWrap::Clamp);
  void destroyTexture(TextureHandle handle) noexcept;

  void shutdown() noexcept;

  [[nodiscard]]
  bool isLoaded() const noexcept;

  [[nodiscard]]
  TextureHandle texture() const noexcept;

  [[nodiscard]]
  bool isImageColor(std::string_view name) const noexcept;

  [[nodiscard]]
  bool lookup(
      std::string_view name,
      ResolvedIcon& icon) const noexcept;

private:
  TextureBackend* textureBackend = nullptr;
  TextureHandle textureHandle{};
  u32 atlasWidth = 0;
  u32 atlasHeight = 0;
  std::unordered_map<std::string, CustomIconData> customIcons;
  std::vector<TextureHandle> ownedTextures;
};

} // namespace octogui