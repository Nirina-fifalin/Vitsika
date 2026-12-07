#include "render/TerrainRenderer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <utility>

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

    // Multiplie une couleur par un facteur (0.5 = deux fois plus sombre)
    Color scaleColor(Color c, float f)
    {
        return Color{ (unsigned char)(c.r * f), (unsigned char)(c.g * f),
                      (unsigned char)(c.b * f), 255 };
    }

    Color cellColor(const Cell& c);   // déclarée ici, définie juste en dessous

    // Couleur de base d'une cellule (sans tenir compte des voisines)
    Color cellColor(const Cell& c)
    {
        // Galerie ou grotte : on voit la paroi de fond, assombrie
        if (c.type == CellType::TunnelAir || c.type == CellType::Cave)
        {
            if (c.wall != CellType::Sky && c.wall != CellType::TunnelAir && c.wall != CellType::Cave)
            {
                Cell back = c;
                back.type = c.wall;                    // couleur de la matière d'origine
                return scaleColor(cellColor(back), 0.5f);
            }
        }

        Color base;
        switch (c.type)
        {
        case CellType::Sky:       return BLANK;   // transparent : on voit le décor (ciel, herbes) derrière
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
    constexpr int   LIGHT_STEPS = 8;     // nombre de paliers de lumière (plus doux)
    constexpr unsigned char PLAN_MAX_DARK = 140; // les plans restent un peu visibles
    constexpr unsigned char NEST_MAX_DARK = 228; // galeries non éclairées : presque noires
    constexpr unsigned char WALL_MAX_DARK = 238; // leurs parois : à peine devinées

    // Première cellule non-ciel de la colonne x = la surface
    int surfaceAt(const WorldGrid& world, int x)
    {
        for (int y = 0; y < world.height(); ++y)
            if (world.at(x, y).type != CellType::Sky) return y;
        return world.height();
    }

    // Couleur de la couche d'obscurité pour une cellule
    // glow = lumière des champignons déjà propagée (0..1)
    Color darknessColor(const WorldGrid& world, int x, int y, int surfaceY, float glow)
    {
        // 1. Lumière du jour : forte en surface, nulle en profondeur
        int depth = y - surfaceY;
        if (depth <= 0) return Color{ 0, 0, 0, 0 };   // ciel : aucune obscurité
        float sky = std::clamp(1.0f - (float)depth / LIGHT_FADE, 0.0f, 1.0f);

        glow *= 1.0f;   // lueur projecteur

        // 2. On garde la plus forte, découpée en paliers
        float light = std::max(sky, glow);
        light = std::floor(light * LIGHT_STEPS) / LIGHT_STEPS;

        unsigned char alpha = (unsigned char)((1.0f - light) * 255.0f);
        if (world.at(x, y).digOrder != 0) alpha = std::min(alpha, PLAN_MAX_DARK);

        // La colonie connaît son propre réseau : galeries et parois restent lisibles
        const Cell& c = world.at(x, y);
        if (c.type == CellType::TunnelAir)
        {
            alpha = std::min(alpha, NEST_MAX_DARK);
        }
        else if (isSolid(c.type))
        {
            auto tunnel = [&](int nx, int ny) {
                return world.inBounds(nx, ny) && world.at(nx, ny).type == CellType::TunnelAir; };
            if (tunnel(x + 1, y) || tunnel(x - 1, y) || tunnel(x, y + 1) || tunnel(x, y - 1))
                alpha = std::min(alpha, WALL_MAX_DARK);
        }

        // Teinte bleu-vert seulement si la lueur domine ET éclaire vraiment (corrige l'anneau)
        if (light > 0.0f && glow > sky) return Color{ 0, 28, 40, alpha };
        return Color{ 8, 6, 12, alpha };
    }
}

void TerrainRenderer::init(const WorldGrid& world)
{
    m_width = world.width();

    Image blank = GenImageColor(world.width(), world.height(), BLANK);
    m_texture = LoadTextureFromImage(blank);
    m_darkTexture = LoadTextureFromImage(blank);
    UnloadImage(blank);
    SetTextureFilter(m_texture, TEXTURE_FILTER_POINT);
    SetTextureFilter(m_darkTexture, TEXTURE_FILTER_POINT);

    m_pixels.resize(world.width() * world.height());
    m_darkPixels.resize(world.width() * world.height());
    m_glow.resize(world.width() * world.height());
    rebuild(world);
}

void TerrainRenderer::rebuild(const WorldGrid& world)
{
    computeGlow(world);
    const int W = world.width();

    // Surface de chaque colonne, calculée une seule fois
    std::vector<int> surface(W);
    for (int x = 0; x < W; ++x) surface[x] = surfaceAt(world, x);

    for (int y = 0; y < world.height(); ++y)
        for (int x = 0; x < W; ++x)
        {
            m_pixels[y * W + x] = cellColorAt(world, x, y);
            m_darkPixels[y * W + x] = darknessColor(world, x, y, surface[x], m_glow[y * W + x] / 255.0f);
        }

    UpdateTexture(m_texture, m_pixels.data());
    UpdateTexture(m_darkTexture, m_darkPixels.data());
}

void TerrainRenderer::rebuildRegion(const WorldGrid& world, int x0, int y0, int x1, int y1)
{
    computeGlow(world);   // un creux peut changer la propagation de la lumière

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
            Color dark = darknessColor(world, x, y, surface[x - x0], m_glow[y * W + x] / 255.0f);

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

// Propage la lumière de chaque champignon (Dijkstra local) :
// facile dans l'air, difficile dans la terre
void TerrainRenderer::computeGlow(const WorldGrid& world)
{
    const int W = world.width();

    // Effacer la lumière seulement autour de chaque source (pas toute la carte)
    for (const LightSource& l : m_lights)
    {
        const int R = (int)l.radius;
        for (int y = l.y - R; y <= l.y + R; ++y)
            for (int x = l.x - R; x <= l.x + R; ++x)
                if (world.inBounds(x, y)) m_glow[y * W + x] = 0;
    }

    for (const LightSource& l : m_lights)
    {
        const int R = (int)l.radius;
        const int size = 2 * R + 1;          // zone de calcul autour de la source
        const int x0 = l.x - R;
        const int y0 = l.y - R;

        std::vector<float> dist(size * size, 1e9f);
        using Node = std::pair<float, int>;  // (distance, index local)
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

        const int start = R * size + R;      // la source est au centre de la zone
        dist[start] = 0.0f;
        open.push({ 0.0f, start });

        const int   dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
        const int   dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };
        const float diag[8] = { 1, 1, 1, 1, 1.41f, 1.41f, 1.41f, 1.41f };

        while (!open.empty())
        {
            auto [d, li] = open.top();
            open.pop();
            if (d > dist[li]) continue;

            int lx = li % size, ly = li / size;
            int wx = x0 + lx, wy = y0 + ly;

            // Éclaire cette cellule (on garde la plus forte lumière reçue)
            // Décroissance douce : cœur lumineux, bord qui s'éteint progressivement
            float t = d / l.radius;
            uint8_t g = (uint8_t)((1.0f - t * t) * 255.0f);
            uint8_t& cell = m_glow[wy * W + wx];
            cell = std::max(cell, g);

            for (int i = 0; i < 8; ++i)
            {
                int nlx = lx + dx[i], nly = ly + dy[i];
                int nwx = x0 + nlx, nwy = y0 + nly;
                if (nlx < 0 || nly < 0 || nlx >= size || nly >= size) continue;
                if (!world.inBounds(nwx, nwy)) continue;

                // Air = 1, terre = 4 (la lumière s'y épuise vite)
                float cost = isSolid(world.at(nwx, nwy).type) ? 4.0f : 1.0f;
                float nd = d + cost * diag[i];
                int   nli = nly * size + nlx;
                if (nd < l.radius && nd < dist[nli])
                {
                    dist[nli] = nd;
                    open.push({ nd, nli });
                }
            }
        }
    }
}

// Lumière d'une cellule, lue dans la couche d'obscurité déjà calculée
float TerrainRenderer::lightAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_width) return 0.0f;
    size_t idx = (size_t)y * m_width + x;
    if (idx >= m_darkPixels.size()) return 0.0f;
    return 1.0f - m_darkPixels[idx].a / 255.0f;
}