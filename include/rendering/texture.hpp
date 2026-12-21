#pragma once

#include <string>
#include <filesystem>

namespace Cthulhu::Rendering
{
class Texture
{
  public:
    Texture() = default;
    ~Texture();

    Texture(const Texture &) = delete;
    Texture &operator=(const Texture &) = delete;

    Texture(Texture &&other) noexcept;
    Texture &operator=(Texture &&other) noexcept;

    void load(const std::string &path);
    bool loadFromFile(const std::filesystem::path &path, bool isSRGB = true);
    bool loadFromMemory(const unsigned char *data, int length, bool isSRGB = true);
    bool loadPackedORM(const std::filesystem::path &ormPath,
                       const std::filesystem::path &aoPath,
                       const std::filesystem::path &roughnessPath,
                       const std::filesystem::path &metallicPath);
    void bind(unsigned int slot);
    void destroy();
    unsigned int getID() const;

  private:
    unsigned int textureID{};
    int width = 128;
    int height = 128;
    int nrChannels{};
    bool isLoaded = false;
};
} // namespace Cthulhu::Rendering
