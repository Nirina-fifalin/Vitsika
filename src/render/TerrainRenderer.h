#pragma once
#include "raylib.h"
#include <vector>
#include "world/WorldGrid.h"
#include <cstdint>

// Source de lumière ponctuelle (champignon luminescent...)
struct LightSource
{
    int   x;
    int   y;
    float radius;   // portée en cellules
};

// Convertit la grille en textures GPU (terrain + obscurité) et dessine la partie visible
class TerrainRenderer
{
public:
    void init(const WorldGrid& world);      // crée les textures (après InitWindow)
    void rebuild(const WorldGrid& world);   // recalcule toute la carte
    void rebuildRegion(const WorldGrid& world, int x0, int y0, int x1, int y1); // un rectangle seulement

    void draw(int camX, int camY, int viewW, int viewH) const;          // terrain
    void drawDarkness(int camX, int camY, int viewW, int viewH) const;  // obscurité par-dessus
    void setLights(const std::vector<LightSource>& lights) { m_lights = lights; }

    void unload();                          // libère les textures (avant CloseWindow)

    float lightAt(int x, int y) const;   // lumière reçue par une cellule (0 = noir, 1 = plein jour)

private:
    Texture2D          m_texture{};
    std::vector<Color> m_pixels;

    Texture2D          m_darkTexture{};
    std::vector<Color> m_darkPixels;

    std::vector<LightSource> m_lights;

    std::vector<uint8_t> m_glow;          // lumière des champignons par cellule (0..255)
    void computeGlow(const WorldGrid& world);

    int m_width = 0;
};