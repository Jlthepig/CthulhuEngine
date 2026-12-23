#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "Internal/IconAtlas.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
// STB_IMAGE_STATIC leaves the stb functions OctoGUI does not use unreferenced
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

#define STBI_ONLY_PNG
// keep stb_image private to OctoGUI so it never clashes with the host app's copy
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace octogui {

namespace {

inline constexpr u32 DefaultIconAtlasColumns = 8;
inline constexpr u32 DefaultIconAtlasRows = 7;

inline constexpr std::array<std::string_view, 53> DefaultIconNames{
    "folder",
    "folder-open",
    "file",
    "file-code",
    "settings",
    "search",
    "plus",
    "minus",

    "close",
    "check",
    "chevron-left",
    "chevron-right",
    "chevron-up",
    "chevron-down",
    "arrow-left",
    "arrow-right",

    "refresh",
    "save",
    "trash",
    "copy",
    "clipboard",
    "terminal",
    "code",
    "play",

    "stop",
    "pause",
    "eye",
    "eye-off",
    "lock",
    "unlock",
    "menu",
    "more-horizontal",

    "info",
    "warning",
    "home",
    "box",
    "sidebar-left",
    "sidebar-right",
    "sliders",
    "tool",

    "move",
    "rotation",
    "scale",
    "cursor",
    "play-current-scene",
    "entity",
    "mesh",
    "camera",

    "player",
    "character",
    "physics",
    "weapon",
    "audio"
};

}

IconAtlas::~IconAtlas() {
  shutdown();
}

void IconAtlas::setTextureBackend(TextureBackend* backend) noexcept {
  if (textureBackend == backend) {return;}

  shutdown();
  textureBackend = backend;
}

void IconAtlas::shutdown() noexcept {
  if (textureBackend) {
    for (auto& [name, data] : customIcons) {
      if (data.ownsTexture && data.texture.isValid()) {
        textureBackend->destroyTexture(data.texture);
      }
    }

    if (textureHandle.isValid()) {
      textureBackend->destroyTexture(textureHandle);
    }
  }

  for (const TextureHandle handle : ownedTextures) {
      if (handle.isValid()) {
        textureBackend->destroyTexture(handle);
      }
  }
  
  customIcons.clear();
  ownedTextures.clear();
  textureHandle = {};
  atlasWidth = 0;
  atlasHeight = 0;
}

bool IconAtlas::isLoaded() const noexcept {
  return textureHandle.isValid();
}

TextureHandle IconAtlas::texture() const noexcept {
  return textureHandle;
}

bool IconAtlas::isImageColor(std::string_view name) const noexcept {
  const auto custom = customIcons.find(std::string{name});

  if (custom == customIcons.end()) {
    return false;
  }

  return custom->second.colorMode == IconColorMode::Original;
}

bool IconAtlas::loadDefault(std::string_view path) {
  if (!textureBackend || path.empty()) {
    return false;
  }

  const std::string filePath{path};

  int width = 0;
  int height = 0;
  int channels = 0;

  stbi_uc* pixels =
      stbi_load(
          filePath.c_str(),
          &width,
          &height,
          &channels,
          4);

  if (!pixels) {
    return false;
  }

  const bool validSize =
      width > 0 && height > 0 &&
      (static_cast<u32>(width) % DefaultIconAtlasColumns) == 0 &&
      (static_cast<u32>(height) % DefaultIconAtlasRows) == 0 &&
      (static_cast<u32>(width) / DefaultIconAtlasColumns) ==
          (static_cast<u32>(height) / DefaultIconAtlasRows);

  if (!validSize) {
    stbi_image_free(pixels);
    return false;
  }

  const u32 atlasW = static_cast<u32>(width);
  const u32 atlasH = static_cast<u32>(height);
  std::vector<u8> alpha(static_cast<usize>(atlasW) * static_cast<usize>(atlasH));

  for (usize i = 0; i < alpha.size(); ++i) {
    alpha[i] =
        static_cast<u8>(
            pixels[i * 4 + 3]);
  }

  stbi_image_free(pixels);

  if (textureHandle.isValid()) {
    textureBackend->updateTexture(textureHandle, atlasW, atlasH, alpha.data(),
                                  TextureFormat::R8);
    atlasWidth = atlasW;
    atlasHeight = atlasH;
    return true;
  }

  textureHandle = textureBackend->createTexture(atlasW, atlasH, alpha.data(),
                                                TextureFormat::R8);
  if (textureHandle.isValid()) {
    atlasWidth = atlasW;
    atlasHeight = atlasH;
    return true;
  }
  return false;
}

bool IconAtlas::loadCustom(
  std::string_view name,
  std::string_view path,
  IconColorMode colorMode) {
  if (!textureBackend ||
      name.empty() ||
      path.empty()) {
    return false;
  }

  const std::string filePath{path.data(), path.size()};

  int width = 0;
  int height = 0;
  int channels = 0;

  stbi_uc* pixels =
      stbi_load(
          filePath.c_str(),
          &width,
          &height,
          &channels,
          STBI_rgb_alpha);

  if (!pixels) {
    return false;
  }

  if (width <= 0 ||
      height <= 0 ||
      width != height) {
    stbi_image_free(pixels);
    return false;
  }

  TextureHandle newTexture{};

  if (colorMode == IconColorMode::Original) {
    newTexture =
        textureBackend->createTexture(
            static_cast<u32>(width),
            static_cast<u32>(height),
            pixels,
            TextureFormat::RGBA8);
  } else {
    const usize pixelCount =
        static_cast<usize>(width) *
        static_cast<usize>(height);

    std::vector<u8> alpha(pixelCount);

    for (usize i = 0;
         i < pixelCount;
         ++i) {
      alpha[i] =
          pixels[i * 4 + 3];
    }

    newTexture =
        textureBackend->createTexture(
            static_cast<u32>(width),
            static_cast<u32>(height),
            alpha.data(),
            TextureFormat::R8);
  }

  stbi_image_free(pixels);

  if (!newTexture.isValid()) {
    return false;
  }

  const std::string iconName{ name.data(), name.size() };

  auto existing = customIcons.find(iconName);

  if (existing != customIcons.end()) {
    if (existing->second.ownsTexture && existing->second.texture.isValid()) {
      textureBackend->destroyTexture(existing->second.texture);
    }

    existing->second = CustomIconData{
        newTexture,
        colorMode,
        Rect{0.0f, 0.0f, 1.0f, 1.0f},
        true};
  } else {
    customIcons.emplace(
        iconName,
        CustomIconData{
            newTexture,
            colorMode,
            Rect{0.0f, 0.0f, 1.0f, 1.0f},
            true});
  }

  return true;
}

bool IconAtlas::loadAtlas(
    std::string_view path,
    u32 cellSize,
    std::span<const std::string_view> names,
    IconColorMode colorMode) {
  if (!textureBackend || path.empty() || cellSize == 0 || names.empty()) {
    return false;
  }

  const std::string filePath{path.data(), path.size()};
  int width = 0;
  int height = 0;
  int channels = 0;
  stbi_uc* pixels = stbi_load(filePath.c_str(), &width, &height, &channels, STBI_rgb_alpha);
  if (!pixels) {
    return false;
  }

  const bool validSize =
      width > 0 && height > 0 &&
      (static_cast<u32>(width) % cellSize) == 0 &&
      (static_cast<u32>(height) % cellSize) == 0;
  if (!validSize) {
    stbi_image_free(pixels);
    return false;
  }

  const u32 atlasW = static_cast<u32>(width);
  const u32 atlasH = static_cast<u32>(height);
  const u32 columns = atlasW / cellSize;
  const u32 rows = atlasH / cellSize;

  TextureHandle atlasTex{};
  if (colorMode == IconColorMode::Original) {
    atlasTex = textureBackend->createTexture(atlasW, atlasH, pixels, TextureFormat::RGBA8);
  } else {
    const usize pixelCount = static_cast<usize>(atlasW) * static_cast<usize>(atlasH);
    std::vector<u8> alpha(pixelCount);
    for (usize i = 0; i < pixelCount; ++i) {
      alpha[i] = pixels[i * 4 + 3];
    }
    atlasTex = textureBackend->createTexture(atlasW, atlasH, alpha.data(), TextureFormat::R8);
  }
  stbi_image_free(pixels);

  if (!atlasTex.isValid()) {
    return false;
  }

  ownedTextures.push_back(atlasTex);

  const f32 cellU = 1.0f / static_cast<f32>(columns);
  const f32 cellV = 1.0f / static_cast<f32>(rows);
  const f32 halfTexelU = 0.5f / static_cast<f32>(atlasW);
  const f32 halfTexelV = 0.5f / static_cast<f32>(atlasH);
  const usize maxCount = std::min<usize>(names.size(), static_cast<usize>(columns) * static_cast<usize>(rows));

  for (usize i = 0; i < maxCount; ++i) {
    if (names[i].empty()) {
      continue;
    }

    const u32 col = static_cast<u32>(i) % columns;
    const u32 row = static_cast<u32>(i) / columns;
    const Rect uv{
        static_cast<f32>(col) * cellU + halfTexelU,
        static_cast<f32>(row) * cellV + halfTexelV,
        cellU - 2.0f * halfTexelU,
        cellV - 2.0f * halfTexelV};

    const std::string iconName{names[i].data(), names[i].size()};
    auto existing = customIcons.find(iconName);
    if (existing != customIcons.end()) {
      if (existing->second.ownsTexture && existing->second.texture.isValid()) {
        textureBackend->destroyTexture(existing->second.texture);
      }
      existing->second = CustomIconData{atlasTex, colorMode, uv, false};
    } else {
      customIcons.emplace(iconName, CustomIconData{atlasTex, colorMode, uv, false});
    }
  }

  return true;
}

bool IconAtlas::loadDirectory(
    std::string_view directoryPath,
    IconColorMode colorMode) {
  if (!textureBackend || directoryPath.empty()) {
    return false;
  }

  std::error_code ec;
  const std::filesystem::path dir{std::string{directoryPath.data(), directoryPath.size()}};
  if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
    return false;
  }

  struct LoadedIcon {
    std::string name;
    u32 width = 0;
    u32 height = 0;
    std::vector<u8> pixels;
    u32 x = 0;
    u32 y = 0;
  };

  std::vector<std::filesystem::path> pngFiles;
  for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    if (!entry.is_regular_file(ec)) {
      continue;
    }
    std::string ext = entry.path().extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".png") {
      pngFiles.push_back(entry.path());
    }
  }

  if (pngFiles.empty()) {
    return false;
  }

  std::sort(pngFiles.begin(), pngFiles.end());

  std::vector<LoadedIcon> icons;
  icons.reserve(pngFiles.size());
  u64 totalArea = 0;
  u32 maxIconW = 0;

  for (const auto& file : pngFiles) {
    int w = 0;
    int h = 0;
    int ch = 0;
    stbi_uc* data = stbi_load(file.string().c_str(), &w, &h, &ch, STBI_rgb_alpha);
    if (!data || w <= 0 || h <= 0) {
      if (data) {
        stbi_image_free(data);
      }
      continue;
    }

    LoadedIcon item;
    item.name = file.stem().string();
    item.width = static_cast<u32>(w);
    item.height = static_cast<u32>(h);
    const usize byteCount = static_cast<usize>(w) * static_cast<usize>(h) * 4;
    item.pixels.assign(data, data + byteCount);
    stbi_image_free(data);

    totalArea += static_cast<u64>(item.width + 2) * static_cast<u64>(item.height + 2);
    maxIconW = std::max(maxIconW, item.width + 2);
    icons.push_back(std::move(item));
  }

  if (icons.empty()) {
    return false;
  }

  // Shelf-pack into a single power-of-two width atlas with 1px transparent padding.
  constexpr u32 kPadding = 1;
  u32 atlasW = 64;
  const u32 targetSide = static_cast<u32>(std::ceil(std::sqrt(static_cast<double>(totalArea))));
  while (atlasW < std::max(targetSide, maxIconW) && atlasW < 4096) {
    atlasW *= 2;
  }

  u32 cursorX = kPadding;
  u32 cursorY = kPadding;
  u32 shelfHeight = 0;
  for (auto& item : icons) {
    if (cursorX + item.width + kPadding > atlasW) {
      cursorX = kPadding;
      cursorY += shelfHeight + kPadding;
      shelfHeight = 0;
    }
    item.x = cursorX;
    item.y = cursorY;
    cursorX += item.width + kPadding;
    shelfHeight = std::max(shelfHeight, item.height);
  }
  const u32 atlasH = std::max<u32>(1, cursorY + shelfHeight + kPadding);

  TextureHandle atlasTex{};
  if (colorMode == IconColorMode::Original) {
    std::vector<u8> buffer(static_cast<usize>(atlasW) * static_cast<usize>(atlasH) * 4, 0);
    for (const auto& item : icons) {
      for (u32 row = 0; row < item.height; ++row) {
        const u8* src = item.pixels.data() + static_cast<usize>(row) * item.width * 4;
        u8* dst = buffer.data() +
                  (static_cast<usize>(item.y + row) * atlasW + item.x) * 4;
        std::copy_n(src, static_cast<usize>(item.width) * 4, dst);
      }
    }
    atlasTex = textureBackend->createTexture(atlasW, atlasH, buffer.data(), TextureFormat::RGBA8);
  } else {
    std::vector<u8> buffer(static_cast<usize>(atlasW) * static_cast<usize>(atlasH), 0);
    for (const auto& item : icons) {
      for (u32 row = 0; row < item.height; ++row) {
        const u8* src = item.pixels.data() + static_cast<usize>(row) * item.width * 4;
        u8* dst = buffer.data() +
                  (static_cast<usize>(item.y + row) * atlasW + item.x);
        for (u32 col = 0; col < item.width; ++col) {
          dst[col] = src[col * 4 + 3];
        }
      }
    }
    atlasTex = textureBackend->createTexture(atlasW, atlasH, buffer.data(), TextureFormat::R8);
  }

  if (!atlasTex.isValid()) {
    return false;
  }

  ownedTextures.push_back(atlasTex);

  const f32 invW = 1.0f / static_cast<f32>(atlasW);
  const f32 invH = 1.0f / static_cast<f32>(atlasH);
  const f32 halfTexelU = 0.5f * invW;
  const f32 halfTexelV = 0.5f * invH;

  for (const auto& item : icons) {
    const Rect uv{
        static_cast<f32>(item.x) * invW + halfTexelU,
        static_cast<f32>(item.y) * invH + halfTexelV,
        static_cast<f32>(item.width) * invW - 2.0f * halfTexelU,
        static_cast<f32>(item.height) * invH - 2.0f * halfTexelV};

    auto existing = customIcons.find(item.name);
    if (existing != customIcons.end()) {
      if (existing->second.ownsTexture && existing->second.texture.isValid()) {
        textureBackend->destroyTexture(existing->second.texture);
      }
      existing->second = CustomIconData{atlasTex, colorMode, uv, false};
    } else {
      customIcons.emplace(item.name, CustomIconData{atlasTex, colorMode, uv, false});
    }
  }

  return true;
}

bool IconAtlas::lookup(
    std::string_view name,
    ResolvedIcon& icon) const noexcept {
  icon = {};

  const auto custom = customIcons.find(std::string{name});

  if (custom != customIcons.end() && custom->second.texture.isValid()) {
    icon.texture = custom->second.texture;
    icon.uv = custom->second.uv;
    return true;
  }

  if (!textureHandle.isValid()) {
    return false;
  }

  for (usize i = 0; i < DefaultIconNames.size(); ++i) {
    if (DefaultIconNames[i] != name) {
      continue;
    }

    const u32 index =
        static_cast<u32>(i);

    const u32 column =
        index % DefaultIconAtlasColumns;

    const u32 row =
        index / DefaultIconAtlasColumns;

    const f32 u =
        static_cast<f32>(column) /
        static_cast<f32>(DefaultIconAtlasColumns);

    const f32 v =
        static_cast<f32>(row) /
        static_cast<f32>(DefaultIconAtlasRows);

    const f32 width =
        1.0f /
        static_cast<f32>(DefaultIconAtlasColumns);

    const f32 height =
        1.0f /
        static_cast<f32>(DefaultIconAtlasRows);

    const f32 halfTexelU =
        atlasWidth > 0 ? 0.5f / static_cast<f32>(atlasWidth) : 0.0f;
    const f32 halfTexelV =
        atlasHeight > 0 ? 0.5f / static_cast<f32>(atlasHeight) : 0.0f;

    icon.texture = textureHandle;
    icon.uv = Rect{
        u + halfTexelU,
        v + halfTexelV,
        width - 2.0f * halfTexelU,
        height - 2.0f * halfTexelV};
    return true;
  }

  return false;
}

TextureHandle IconAtlas::loadTexture(std::string_view path, TextureWrap wrap) {
  if (!textureBackend || path.empty()) {
    return {};
  }

  const std::string filePath{path.data(), path.size()};
  int width = 0;
  int height = 0;
  int channels = 0;
  stbi_uc* pixels = stbi_load(filePath.c_str(), &width, &height, &channels, STBI_rgb_alpha);
  if (!pixels || width <= 0 || height <= 0) {
    if (pixels) {
      stbi_image_free(pixels);
    }
    return {};
  }

  const TextureHandle handle = textureBackend->createTexture(
      static_cast<u32>(width), static_cast<u32>(height), pixels, TextureFormat::RGBA8);
  stbi_image_free(pixels);

  if (!handle.isValid()) {
    return {};
  }

  textureBackend->setTextureWrap(handle, wrap);
  ownedTextures.push_back(handle);
  return handle;
}

void IconAtlas::destroyTexture(TextureHandle handle) noexcept {
  if (!handle.isValid()) {
    return;
  }

  for (usize i = 0; i < ownedTextures.size(); ++i) {
    if (ownedTextures[i] == handle) {
      if (textureBackend) {
        textureBackend->destroyTexture(handle);
      }
      ownedTextures[i] = ownedTextures.back();
      ownedTextures.pop_back();
      return;
    }
  }
}

}