#pragma once

#include "materialAsset.hpp"

namespace Cthulhu::Editor
{
[[nodiscard]] Assets::MaterialGraphData buildDefaultMaterialGraph(const Assets::MaterialAsset &material);
void compileMaterialGraph(Assets::MaterialAsset &material);
} // namespace Cthulhu::Editor
