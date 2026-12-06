#include "render/TerrainRenderer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

// Fonctions utilitaires visibles uniquement dans ce fichier
namespace
{
    // ---------- Couleurs du terrain ----------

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
        case CellType::TopSoil:   base = Color{ 92,  64,  40, 255 }; break;
        case CellType::Soil:      base = Color{ 118,  84,  54, 255 }; break;
        case CellType::Sand:      base = Color{ 176, 150, 104, 255 }; break;
        case CellType::Clay:      base = Color{ 150,  90,  60, 255 }; break;
        case CellType::DeepClay:  base = Color{ 122,  70,  52, 255 }; break;
        case CellType::Stone:     base = Color{ 110, 108, 104, 255 }; break;
        case CellType::Rock:      base = Color{ 90,  90, 100, 255 }; break;
        case CellType::Bedrock:   base = Color{ 52,  50,  58, 255 }; break;
        default:                  return MAGENTA;
        }
        return applyShade(base, c.shade);
    }

    bool isOpen(CellType t) { return t == CellType::TunnelAir || t == CellType::Cave; }

    bool isSolid(CellType t)
    {
        return t != CellType::Sky && t != CellType::TunnelAir && t != CellType::Cave;
    }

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

    // ---------- Obscurité ----------

    constexpr int   LIGHT_FADE = 30;    // épaisseur de la pénombre sous la surface (cellules)
    constexpr int   LIGHT_STEPS = 5;     // nombre de paliers de lumière
    constexpr unsigned char PLAN_MAX_DARK = 140; // les plans restent un peu visibles

    // Première cellule non-ciel de la colonne x = la surface
    int surfaceAt(const WorldGrid& world, int x)
    {
        for (int y = 0; y < world.height(); ++y)
            if (world.at(x, y).type != CellType::Sky) return y;
        return world.height();
    }

    // Couleur de la couche d'obscurité pour une cellule
    Color darknessColor(const WorldGrid& world, int x, int y, int surfaceY,
        const std::vector<LightSource>& lights)
    {
        // 1. Lumière du jour : forte en surface, nulle en profondeur
        int depth = y - surfaceY;
        if (depth <= 0) return Color{ 0, 0, 0, 0 };   // ciel : aucune obscurité
        float sky = std::clamp(1.0f - (float)depth / LIGHT_FADE, 0.0f, 1.0f);

        // 2. Lumière des champignons : forte au centre, nulle à la portée max
        float glow = 0.0f;
        for (const LightSource& l : lights)
        {
            float dx = (float)(x - l.x);
            float dy = (float)(y - l.y);
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < l.radius) glow = std::max(glow, 1.0f - d / l.radius);
        }
        glow *= 0.8f;   // une lueur, pas un projecteur

        // 3. On garde la plus forte, découpée en paliers
        float light = std::max(sky, glow);
        light = std::floor(light * LIGHT_STEPS) / LIGHT_STEPS;

        unsigned char alpha = (unsigned char)((1.0f - light) * 255.0f);
        if (world.at(x, y).digOrder != 0) alpha = std::min(alpha, PLAN_MAX_DARK);

        // Teinte bleu-vert là où la lueur du champignon domine
        if (glow > sky) return Color{ 0, 28, 40, alpha };
        return Color{ 8, 6, 12, alpha };
    }
}

void TerrainRenderer::init(const WorldGrid& world)
{
    Image blank = GenImageColor(world.width(), world.height(), BLANK);
    m_texture = LoadTextureFromImage(blank);
    m_darkTexture = LoadTextureFromImage(blank);
    UnloadImage(blank);
    SetTextureFilter(m_texture, TEXTURE_FILTER_POINT);
    SetTextureFilter(m_darkTexture, TEXTURE_FILTER_POINT);

    m_pixels.resize(world.width() * world.height());
    m_darkPixels.resize(world.width() * world.height());
    rebuild(world);
}

void TerrainRenderer::rebuild(const WorldGrid& world)
{
    const int W = world.width();

    // Surface de chaque colonne, calculée une seule fois
    std::vector<int> surface(W);
    for (int x = 0; x < W; ++x) surface[x] = surfaceAt(world, x);

    for (int y = 0; y < world.height(); ++y)
        for (int x = 0; x < W; ++x)
        {
            m_pixels[y * W + x] = cellColorAt(world, x, y);
            m_darkPixels[y * W + x] = darknessColor(world, x, y, surface[x], m_lights);
        }

    UpdateTexture(m_texture, m_pixels.data());
    UpdateTexture(m_darkTexture, m_darkPixels.data());
}

void TerrainRenderer::rebuildRegion(const WorldGrid& world, int x0, int y0, int x1, int y1)
{
    // Rester dans les limites de la carte
    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);
    x1 = std::min(x1, world.width() - 1);
    y1 = std::min(y1, world.height() - 1);
    if (x0 > x1 || y0 > y1) return;

    const int W = world.width();
    const int rw = x1 - x0 + 1;
    const int rh = y1 - y0 + 1;

    // Surface des colonnes concernées
    std::vector<int> surface(rw);
    for (int x = x0; x <= x1; ++x) surface[x - x0] = surfaceAt(world, x);

    // Tampons contigus pour la zone : UpdateTextureRec l'exige
    std::vector<Color> region(rw * rh);
    std::vector<Color> darkRegion(rw * rh);

    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            Color col = cellColorAt(world, x, y);
            Color dark = darknessColor(world, x, y, surface[x - x0], m_lights);

            m_pixels[y * W + x] = col;
            m_darkPixels[y * W + x] = dark;

            region[(y - y0) * rw + (x - x0)] = col;
            darkRegion[(y - y0) * rw + (x - x0)] = dark;
        }

    Rectangle rect{ (float)x0, (float)y0, (float)rw, (float)rh };
    UpdateTextureRec(m_texture, rect, region.data());
    UpdateTextureRec(m_darkTexture, rect, darkRegion.data());
}

void TerrainRenderer::draw(int camX, int camY, int viewW, int viewH) const
{
    Rectangle view{ (float)camX, (float)camY, (float)viewW, (float)viewH };
    DrawTextureRec(m_texture, view, Vector2{ 0, 0 }, WHITE);
}

void TerrainRenderer::drawDarkness(int camX, int camY, int viewW, int viewH) const
{
    Rectangle view{ (float)camX, (float)camY, (float)viewW, (float)viewH };
    DrawTextureRec(m_darkTexture, view, Vector2{ 0, 0 }, WHITE);
}

void TerrainRenderer::unload()
{
    UnloadTexture(m_texture);
    UnloadTexture(m_darkTexture);
}