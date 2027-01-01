#include <algorithm>
#include <utility>

#include "framebuffer.hpp"
namespace Cthulhu::Rendering
{
bool Framebuffer::create(unsigned int width, unsigned int height, GLenum colorInternalFormat, bool withDepthStencil)
{
    if (fbo != 0 || colorTexture != 0 || depthTexture != 0)
    {
        return this->width == width && this->height == height &&
               this->colorInternalFormat == colorInternalFormat && this->hasDepthStencil == withDepthStencil;
    }

    if (width == 0 || height == 0)
        return false;

    GLint maximumTextureSize{};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTextureSize);
    if (maximumTextureSize <= 0 || width > static_cast<unsigned int>(maximumTextureSize) ||
        height > static_cast<unsigned int>(maximumTextureSize))
    {
        return false;
    }

    glGenFramebuffers(1, &fbo);
    glGenTextures(1, &colorTexture);
    if (withDepthStencil)
    {
        glGenTextures(1, &depthTexture);
    }

    if (fbo == 0 || colorTexture == 0 || (withDepthStencil && depthTexture == 0))
    {
        destroy();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    const bool isFloatColor = colorInternalFormat == GL_RGBA16F || colorInternalFormat == GL_RGBA32F ||
                              colorInternalFormat == GL_R11F_G11F_B10F;
    const GLenum colorFormat = (colorInternalFormat == GL_RG8) ? GL_RG : GL_RGBA;
    const GLenum colorPixelType = isFloatColor ? GL_FLOAT : GL_UNSIGNED_BYTE;

    glBindTexture(GL_TEXTURE_2D, colorTexture);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 static_cast<GLint>(colorInternalFormat),
                 static_cast<GLsizei>(width),
                 static_cast<GLsizei>(height),
                 0,
                 colorFormat,
                 colorPixelType,
                 nullptr);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTexture, 0);

    GLint colorWidth{};
    GLint colorHeight{};
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &colorWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &colorHeight);

    bool depthValid = true;
    if (withDepthStencil)
    {
        glBindTexture(GL_TEXTURE_2D, depthTexture);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_DEPTH24_STENCIL8,
                     static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height),
                     0,
                     GL_DEPTH_STENCIL,
                     GL_UNSIGNED_INT_24_8,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depthTexture, 0);

        GLint depthWidth{};
        GLint depthHeight{};
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &depthWidth);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &depthHeight);
        depthValid = depthWidth == static_cast<GLint>(width) && depthHeight == static_cast<GLint>(height);
    }

    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
                          colorWidth == static_cast<GLint>(width) && colorHeight == static_cast<GLint>(height) &&
                          depthValid;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (!complete)
    {
        destroy();
        return false;
    }

    this->width = width;
    this->height = height;
    this->colorInternalFormat = colorInternalFormat;
    this->hasDepthStencil = withDepthStencil;
    return true;
}

void Framebuffer::bind()
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
}

void Framebuffer::unbind()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool Framebuffer::resize(unsigned int width, unsigned int height)
{
    if (fbo != 0 && this->width == width && this->height == height)
        return true;

    Framebuffer replacement;
    if (!replacement.create(width, height, colorInternalFormat, hasDepthStencil))
        return false;

    destroy();

    std::swap(fbo, replacement.fbo);
    std::swap(colorTexture, replacement.colorTexture);
    std::swap(depthTexture, replacement.depthTexture);
    std::swap(this->width, replacement.width);
    std::swap(this->height, replacement.height);
    std::swap(colorInternalFormat, replacement.colorInternalFormat);
    std::swap(hasDepthStencil, replacement.hasDepthStencil);

    return true;
}

void Framebuffer::blitToScreen(int x, int y, unsigned int screenWidth, unsigned int screenHeight)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0,
                      0,
                      static_cast<GLint>(width),
                      static_cast<GLint>(height),
                      x,
                      y,
                      x + static_cast<GLint>(screenWidth),
                      y + static_cast<GLint>(screenHeight),
                      GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

void Framebuffer::blitDepthStencilTo(const Framebuffer &destination) const
{
    if (fbo == 0 || destination.fbo == 0 || !hasDepthStencil || !destination.hasDepthStencil)
        return;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination.fbo);
    glBlitFramebuffer(0,
                      0,
                      static_cast<GLint>(width),
                      static_cast<GLint>(height),
                      0,
                      0,
                      static_cast<GLint>(destination.width),
                      static_cast<GLint>(destination.height),
                      GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT,
                      GL_NEAREST);
}

void Framebuffer::destroy()
{
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &colorTexture);
    glDeleteTextures(1, &depthTexture);
    fbo = 0;
    colorTexture = 0;
    depthTexture = 0;
    width = 0;
    height = 0;
}

GLuint Framebuffer::getFbo() const
{
    return fbo;
}

GLuint Framebuffer::getColorTexture() const
{
    return colorTexture;
}

GLuint Framebuffer::getDepthTexture() const
{
    return depthTexture;
}

GLenum Framebuffer::getColorFormat() const
{
    return colorInternalFormat;
}

unsigned int Framebuffer::getWidth() const
{
    return width;
}

unsigned int Framebuffer::getHeight() const
{
    return height;
}
} // namespace Cthulhu::Rendering
