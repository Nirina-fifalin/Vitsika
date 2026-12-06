#pragma once
#include "raylib.h"
#include <vector>
#include "world/WorldGrid.h"

class TerrainRenderer
{
public:
    void init(const WorldGrid& world);
    void rebuild(const WorldGrid& world);
    void draw(int camX, int camY, int viewW, int viewH) const;
    void unload();

private:
    Texture2D          m_texture{};
    std::vector<Color> m_pixels;
};