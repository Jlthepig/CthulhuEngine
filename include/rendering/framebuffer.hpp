#pragma once

#include <glad.h>

namespace Cthulhu::Rendering
{
class Framebuffer
{
  public:
    Framebuffer() = default;
    ~Framebuffer() { destroy(); }
    Framebuffer(const Framebuffer &) = delete;
    Framebuffer &operator=(const Framebuffer &) = delete;

    bool create(unsigned int width, unsigned int height, GLenum colorInternalFormat = GL_RGBA16F, bool withDepthStencil = true);
    bool resize(unsigned int width, unsigned int height);
    void bind();
    void unbind();
    void destroy();

    void blitToScreen(int x, int y, unsigned int screenWidth, unsigned int screenHeight);
    void blitDepthStencilTo(const Framebuffer &destination) const;

    GLuint getFbo() const;
    GLuint getColorTexture() const;
    GLuint getDepthTexture() const;
    GLenum getColorFormat() const;
    unsigned int getWidth() const;
    unsigned int getHeight() const;

  private:
    GLuint fbo{};
    GLuint colorTexture{};
    GLuint depthTexture{};
    GLenum colorInternalFormat = GL_RGBA16F;
    bool hasDepthStencil = true;
    unsigned int width = 0, height = 0;
};
} // namespace Cthulhu::Rendering
