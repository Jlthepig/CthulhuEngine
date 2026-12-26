#include <glad.h>
#include <stb_image.h>
#include <utility>
#include <fstream>

#include "log_utils.hpp"
#include "texture.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
Texture::~Texture()
{
    destroy();
}

Texture::Texture(Texture &&other) noexcept
{
    *this = std::move(other);
}

Texture &Texture::operator=(Texture &&other) noexcept
{
    if (this == &other)
        return *this;

    destroy();

    textureID = std::exchange(other.textureID, 0);
    width = other.width;
    height = other.height;
    nrChannels = other.nrChannels;
    isLoaded = std::exchange(other.isLoaded, false);

    return *this;
}

void Texture::load(const std::string &path)
{
    if (isLoaded)
    {
        Log::Print("TEXTURE IS ALREADY LOADED, DESTROY BEFORE RELOADING" + path, "Texture(path)", LogType::LOG_WARNING);
        return;
    }

    const char *rawPath = path.c_str();
    stbi_set_flip_vertically_on_load(true);
    unsigned char *data = stbi_load(rawPath, &width, &height, &nrChannels, STBI_rgb_alpha);

    if (!data)
    {
        Log::Print("IMAGE FAILED TO LOAD: " + path, "Image", LogType::LOG_ERROR);
        return;
    }

    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR_MIPMAP_LINEAR); // Use mipmaps if generated
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    stbi_image_free(data);
    isLoaded = true;
}

bool Texture::loadFromFile(const std::filesystem::path &path, bool isSRGB)
{
    if (isLoaded || path.empty())
        return false;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open())
        return false;

    const std::streamsize size = file.tellg();
    if (size <= 0 || size > static_cast<std::streamsize>(std::numeric_limits<int>::max()))
        return false;

    file.seekg(0, std::ios::beg);
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char *>(bytes.data()), size))
        return false;

    return loadFromMemory(bytes.data(), static_cast<int>(bytes.size()), isSRGB);
}

bool Texture::loadPackedORM(const std::filesystem::path &ormPath,
                            const std::filesystem::path &aoPath,
                            const std::filesystem::path &roughnessPath,
                            const std::filesystem::path &metallicPath)
{
    if (isLoaded)
        return false;

    struct DecodedImage
    {
        unsigned char *pixels = nullptr;
        int w = 0;
        int h = 0;
        DecodedImage() = default;
        DecodedImage(const DecodedImage &) = delete;
        DecodedImage &operator=(const DecodedImage &) = delete;
        DecodedImage(DecodedImage &&other) noexcept : pixels(other.pixels), w(other.w), h(other.h)
        {
            other.pixels = nullptr;
            other.w = 0;
            other.h = 0;
        }
        DecodedImage &operator=(DecodedImage &&other) noexcept
        {
            if (this != &other)
            {
                if (pixels)
                    stbi_image_free(pixels);
                pixels = other.pixels;
                w = other.w;
                h = other.h;
                other.pixels = nullptr;
                other.w = 0;
                other.h = 0;
            }
            return *this;
        }
        ~DecodedImage()
        {
            if (pixels)
                stbi_image_free(pixels);
        }
    };

    const auto decodeFile = [](const std::filesystem::path &p) -> DecodedImage {
        DecodedImage img{};
        if (p.empty())
            return img;

        std::ifstream file(p, std::ios::binary | std::ios::ate);
        if (!file.is_open())
            return img;

        const std::streamsize size = file.tellg();
        if (size <= 0 || size > static_cast<std::streamsize>(std::numeric_limits<int>::max()))
            return img;

        file.seekg(0, std::ios::beg);
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        if (!file.read(reinterpret_cast<char *>(bytes.data()), size))
            return img;

        stbi_set_flip_vertically_on_load(false);
        int channels = 0;
        img.pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &img.w, &img.h, &channels,
                                           STBI_rgb_alpha);
        if (!img.pixels || img.w <= 0 || img.h <= 0)
        {
            if (img.pixels)
                stbi_image_free(img.pixels);
            img.pixels = nullptr;
            img.w = 0;
            img.h = 0;
        }
        return img;
    };

    const DecodedImage orm = decodeFile(ormPath);
    const DecodedImage ao = decodeFile(aoPath);
    const DecodedImage rough = decodeFile(roughnessPath);
    const DecodedImage metal = decodeFile(metallicPath);

    const int targetW = std::max({orm.w, ao.w, rough.w, metal.w});
    const int targetH = std::max({orm.h, ao.h, rough.h, metal.h});
    if (targetW <= 0 || targetH <= 0)
        return false;

    GLint maximumSize{};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumSize);
    if (targetW > maximumSize || targetH > maximumSize)
    {
        Log::Print("PACKED ORM TEXTURE EXCEEDS GPU LIMITS", "Texture", LogType::LOG_ERROR);
        return false;
    }

    const auto sampleChannel = [targetW, targetH](const DecodedImage &img, int x, int y, int channel) -> unsigned char {
        const int sx = (img.w == targetW) ? x : std::clamp(static_cast<int>((static_cast<double>(x) + 0.5) * img.w / targetW), 0, img.w - 1);
        const int sy = (img.h == targetH) ? y : std::clamp(static_cast<int>((static_cast<double>(y) + 0.5) * img.h / targetH), 0, img.h - 1);
        return img.pixels[(static_cast<std::size_t>(sy) * static_cast<std::size_t>(img.w) + static_cast<std::size_t>(sx)) * 4u +
                          static_cast<std::size_t>(channel)];
    };

    std::vector<unsigned char> packed(static_cast<std::size_t>(targetW) * static_cast<std::size_t>(targetH) * 4u);
    for (int y = 0; y < targetH; ++y)
    {
        for (int x = 0; x < targetW; ++x)
        {
            const std::size_t dst = (static_cast<std::size_t>(y) * static_cast<std::size_t>(targetW) + static_cast<std::size_t>(x)) * 4u;
            packed[dst + 0] = ao.pixels ? sampleChannel(ao, x, y, 0) : (orm.pixels ? sampleChannel(orm, x, y, 0) : 255);
            packed[dst + 1] = rough.pixels ? sampleChannel(rough, x, y, 0) : (orm.pixels ? sampleChannel(orm, x, y, 1) : 255);
            packed[dst + 2] = metal.pixels ? sampleChannel(metal, x, y, 0) : (orm.pixels ? sampleChannel(orm, x, y, 2) : 255);
            packed[dst + 3] = 255;
        }
    }

    glGenTextures(1, &textureID);
    if (textureID == 0)
        return false;

    width = targetW;
    height = targetH;
    nrChannels = 4;

    glBindTexture(GL_TEXTURE_2D, textureID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, packed.data());

    GLint allocatedWidth{};
    GLint allocatedHeight{};
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocatedWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &allocatedHeight);
    if (allocatedWidth != width || allocatedHeight != height)
    {
        glBindTexture(GL_TEXTURE_2D, 0);
        destroy();
        Log::Print("FAILED TO ALLOCATE PACKED ORM TEXTURE", "Texture", LogType::LOG_ERROR);
        return false;
    }

    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    isLoaded = true;
    return true;
}

bool Texture::loadFromMemory(const unsigned char *data, int length, bool isSRGB)
{
    if (isLoaded || data == nullptr || length <= 0)
        return false;

    stbi_set_flip_vertically_on_load(false);

    unsigned char *pixels = stbi_load_from_memory(data, length, &width, &height, &nrChannels, STBI_rgb_alpha);

    if (!pixels)
    {
        Log::Print("FAILED TO LOAD IMAGE FROM MEMORY", "Texture", LogType::LOG_ERROR);
        return false;
    }

    GLint maximumSize{};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumSize);

    if (width <= 0 || height <= 0 || width > maximumSize || height > maximumSize)
    {
        stbi_image_free(pixels);
        Log::Print("IMAGE EXCEEDS GPU TEXTURE LIMITS", "Texture", LogType::LOG_ERROR);
        return false;
    }

    glGenTextures(1, &textureID);
    if (textureID == 0)
    {
        stbi_image_free(pixels);
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, textureID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    const GLenum internalFormat = isSRGB ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

    stbi_image_free(pixels);

    GLint allocatedWidth{};
    GLint allocatedHeight{};
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocatedWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &allocatedHeight);

    if (allocatedWidth != width || allocatedHeight != height)
    {
        glBindTexture(GL_TEXTURE_2D, 0);
        destroy();
        Log::Print("FAILED TO ALLOCATE GPU TEXTURE", "Texture", LogType::LOG_ERROR);
        return false;
    }

    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    isLoaded = true;
    return true;
}

void Texture::bind(unsigned int slot)
{
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, textureID);
}

void Texture::destroy()
{
    if (textureID != 0)
        glDeleteTextures(1, &textureID);

    textureID = 0;
    isLoaded = false;
}

unsigned int Texture::getID() const
{
    return textureID;
}
} // namespace Cthulhu::Rendering
