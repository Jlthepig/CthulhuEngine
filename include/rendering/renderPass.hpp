#pragma once

#include <string_view>

#include "renderTypes.hpp"

namespace Cthulhu::Rendering
{
class RenderContext;

class RenderPass
{
  public:
    virtual ~RenderPass() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    virtual bool init(RenderContext &ctx) = 0;
    virtual void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) = 0;
    virtual void shutdown() = 0;

    [[nodiscard]] bool isEnabled() const noexcept
    {
        return enabled;
    }

    void setEnabled(bool value) noexcept
    {
        enabled = value;
    }

  private:
    bool enabled = true;
};
} // namespace Cthulhu::Rendering