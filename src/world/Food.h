#pragma once
#include "raylib.h"
#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <vector>
#include "world/WorldGrid.h"

// Types de nourriture trouvés à la surface
enum class FoodType : uint8_t
{
    Seed,   // graine : petite, peu de nourriture
    Fruit   // fruit tombé : gros, beaucoup de nourriture
};

// Une source de nourriture posée sur le sol de la surface
struct FoodSource
{
    int      x = 0;        // milieu, en cellules
    int      y = 0;        // rangée sur laquelle elle repose (juste au-dessus du sol)
    FoodType type = FoodType::Seed;
    int      amount = 0;   // portions restantes (une ouvrière en emporte une à la fois)
    bool     discovered = false;   // repérée par une exploratrice ?
    float    retryAt = 0.0f;       // inaccessible : ne pas réessayer avant cet instant
};

// Éparpille des graines et des fruits le long de la surface (même seed = même carte)
inline std::vector<FoodSource> generateFood(const WorldGrid& world, int seed)
{
    std::vector<FoodSource> foods;
    std::mt19937 rng((uint32_t)seed + 100u);
    std::uniform_int_distribution<int> gap(30, 90);     // espacement entre deux sources
    std::uniform_int_distribution<int> roll(0, 99);

    for (int x = 20; x < world.width() - 20; x += gap(rng))
    {
        // Surface : première cellule non-ciel de la colonne
        int y = 0;
        while (y < world.height() && world.at(x, y).type == CellType::Sky) ++y;
        if (y <= 0 || y >= world.height()) continue;

        FoodSource f;
        f.x = x;
        f.y = y - 1;                                   // posée sur le sol
        f.type   = (roll(rng) < 75) ? FoodType::Seed : FoodType::Fruit;
        f.amount = (f.type == FoodType::Seed) ? 6 : 30;
        foods.push_back(f);
    }
    return foods;
}

// Sprites (dessin en texte, comme les fourmis)
inline const std::vector<std::string>& foodSprite(FoodType type)
{
    static const std::vector<std::string> seed =
    {
        ".ss.",
        "sSss",
        ".ss.",
    };
    static const std::vector<std::string> fruit =
    {
        "...g...",
        "..rrr..",
        ".rHrrr.",
        "rHrrrrr",
        "rrrrrrd",
        ".rrrrd.",
        "..ddd..",
    };
    return type == FoodType::Seed ? seed : fruit;
}

inline Color foodColor(char ch)
{
    switch (ch)
    {
    case 's': return Color{ 196, 160,  96, 255 };   // graine
    case 'S': return Color{ 232, 206, 140, 255 };   // reflet de graine
    case 'r': return Color{ 196,  48,  52, 255 };   // fruit
    case 'H': return Color{ 255, 140, 130, 255 };   // reflet du fruit
    case 'd': return Color{ 128,  28,  36, 255 };   // ombre du fruit
    case 'g': return Color{  76, 140,  52, 255 };   // queue (verte)
    default:  return BLANK;
    }
}

// Dessine une source (light = lumière reçue, 0..1)
inline void drawFood(const FoodSource& f, int camX, int camY, float light)
{
    if (f.amount <= 0) return;
    const std::vector<std::string>& spr = foodSprite(f.type);
    const int h = (int)spr.size();
    const int w = (int)spr[0].size();
    const int left = f.x - w / 2 - camX;
    const int top  = f.y - h + 1 - camY;
    const float k = std::max(light, 0.35f);

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < w; ++rx)
        {
            char ch = spr[ry][rx];
            if (ch == '.') continue;
            Color c = foodColor(ch);
            DrawPixel(left + rx, top + ry, Color{ (unsigned char)(c.r * k), (unsigned char)(c.g * k),
                                                  (unsigned char)(c.b * k), 255 });
        }
}
