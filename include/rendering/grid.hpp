#pragma once

namespace Cthulhu::Rendering
{
class GridLines
{
  public:
    GridLines() = default;
    ~GridLines() { destroy(); }
    GridLines(const GridLines &) = delete;
    GridLines &operator=(const GridLines &) = delete;

    void setupGrid();
    void draw();
    void destroy();

  private:
    unsigned int VAO{};
};

} // namespace Cthulhu::Rendering
