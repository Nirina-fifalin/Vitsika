#include "render/TerrainRenderer.h"
#include <algorithm>
#include <cstdint>

// Fonctions utilitaires visibles uniquement dans ce fichier
namespace
{
    // Applique la variation de teinte (shade) à une couleur de base
    Color applyShade(Color base, uint8_t shade)
    {
        static const int offsets[4] = { 0, -10, -22, +14 };
        int o = offsets[shade & 3];
        auto ch = [o](unsigned char v) {
            return (unsigned char)std::clamp((int)v + o, 0, 255);
            };
        return Color{ ch(base.r), ch(base.g), ch(base.b), 255 };
    }

    // Couleur de base d'une cellule (sans tenir compte des voisines)
    Color cellColor(const Cell& c)
    {
        Color base;
        switch (c.type)
        {
        case CellType::Sky:       base = Color{ 120, 180, 220, 255 }; break;
        case CellType::TunnelAir: base = Color{ 40,  28,  20, 255 }; break;
        case CellType::Cave:      base = Color{ 30,  30,  38, 255 }; break;
        case CellType::TopSoil:   base = Color{ 110,  78,  48, 255 }; break;
        case CellType::Clay:      base = Color{ 150,  90,  60, 255 }; break;
        case CellType::Rock:      base = Color{ 90,  90, 100, 255 }; break;
        default:                  return MAGENTA;
        }
        return applyShade(base, c.shade);
    }

    bool isOpen(CellType t) { return t == CellType::TunnelAir || t == CellType::Cave; }
    bool isSolid(CellType t) { return t == CellType::TopSoil || t == CellType::Clay || t == CellType::Rock; }

    // Assombrit une couleur d'une quantité donnée
    Color darken(Color c, int amount)
    {
        auto ch = [amount](unsigned char v) {
            return (unsigned char)std::clamp((int)v - amount, 0, 255);
            };
        return Color{ ch(c.r), ch(c.g), ch(c.b), 255 };
    }

    // Couleur finale d'une cellule, en tenant compte de ses voisines
    Color cellColorAt(const WorldGrid& world, int x, int y)
    {
        const Cell& c = world.at(x, y);
        Color col = cellColor(c);
        if (!isSolid(c.type)) return col;

        // Plan de construction : damier jaune pâle sur les cellules à creuser
        if (c.digOrder != 0)
        {
            if ((x + y) % 2 == 0)
                return Color{ (unsigned char)((col.r + 230) / 2),
                              (unsigned char)((col.g + 210) / 2),
                              (unsigned char)((col.b + 140) / 2), 255 };
            return col;
        }

        // Herbe : cellule solide avec du ciel juste au-dessus
        if (y > 0 && world.at(x, y - 1).type == CellType::Sky)
            return applyShade(Color{ 76, 140, 52, 255 }, c.shade & 1);

        // Contour : cellule solide qui touche une cavité (4 directions)
        const int dx[4] = { 1, -1, 0,  0 };
        const int dy[4] = { 0,  0, 1, -1 };
        for (int i = 0; i < 4; ++i)
        {
            int nx = x + dx[i];
            int ny = y + dy[i];
            if (world.inBounds(nx, ny) && isOpen(world.at(nx, ny).type))
                return darken(col, 35);
        }
        return col;
    }
}

void TerrainRenderer::init(const WorldGrid& world)
{
    Image blank = GenImageColor(world.width(), world.height(), BLACK);
    m_texture = LoadTextureFromImage(blank);
    UnloadImage(blank);
    SetTextureFilter(m_texture, TEXTURE_FILTER_POINT);

    m_pixels.resize(world.width() * world.height());
    rebuild(world);
}

void TerrainRenderer::rebuild(const WorldGrid& world)
{
    for (int y = 0; y < world.height(); ++y)
        for (int x = 0; x < world.width(); ++x)
            m_pixels[y * world.width() + x] = cellColorAt(world, x, y);
    UpdateTexture(m_texture, m_pixels.data());
}

void TerrainRenderer::draw(int camX, int camY, int viewW, int viewH) const
{
    Rectangle view{ (float)camX, (float)camY, (float)viewW, (float)viewH };
    DrawTextureRec(m_texture, view, Vector2{ 0, 0 }, WHITE);
}

void TerrainRenderer::unload()
{
    UnloadTexture(m_texture);
}