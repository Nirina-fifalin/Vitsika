#pragma once
#include "raylib.h"
#include "entities/Colony.h"
#include <algorithm>

// Le couvain : œuf -> larve -> nymphe -> nouvelle fourmi
constexpr float LAY_TIME     = 10.0f;   // durée d'une ponte (secondes)
constexpr float EGG_TIME     = 30.0f;   // œuf
constexpr float LARVA_TIME   = 40.0f;   // larve (elle mange)
constexpr float NYMPH_TIME   = 30.0f;   // nymphe (cocon)
constexpr float LARVA_HUNGER = 0.05f;   // nourriture mangée par une larve (par seconde)

enum class BroodStage { Egg, Larva, Nymph, Hatched };

inline BroodStage stageOf(float age)
{
    if (age < EGG_TIME)                           return BroodStage::Egg;
    if (age < EGG_TIME + LARVA_TIME)              return BroodStage::Larva;
    if (age < EGG_TIME + LARVA_TIME + NYMPH_TIME) return BroodStage::Nymph;
    return BroodStage::Hatched;
}

struct Egg
{
    int   x = 0, y = 0;             // cellule où l'œuf repose (sur le sol)
    Caste caste = Caste::Worker;    // ce qui en sortira
    float age = 0.0f;               // secondes depuis la ponte
    int   id = 0;                   // identifiant unique (les Nourrices s'en servent)
    int   carrier = -1;             // Nourrice qui s'en occupe (index), -1 = personne
    bool  held = false;             // dans les mandibules d'une Nourrice
    bool  inBrood = false;          // déposé dans un Couvain
    int   room = -1;                // index du Couvain où il repose
};

// Faire vieillir le couvain. Les larves mangent ; sans nourriture, elles ne grandissent plus.
// needBrood : il existe un Couvain et une Nourrice -> seul le couvain déposé grandit
inline void updateBrood(std::vector<Egg>& brood, Colony& colony, float dt, bool needBrood)
{
    for (Egg& e : brood)
    {
        if (e.held || (needBrood && !e.inBrood)) continue;   // en attente d'être porté au Couvain
        if (stageOf(e.age) == BroodStage::Larva)
        {
            float meal = LARVA_HUNGER * dt;
            if (colony.food < meal) continue;   // affamée : elle attend
            colony.food -= meal;
        }
        e.age += dt;
    }
}

// Un membre du couvain, dessiné selon son stade (avec la lumière de l'endroit)
inline void drawEgg(const Egg& e, int camX, int camY, float light)
{
    if (e.held) return;   // dessiné dans les mandibules de la Nourrice
    const float k = std::max(light, 0.35f);
    auto shade = [k](unsigned char r, unsigned char g, unsigned char b) {
        return Color{ (unsigned char)(r * k), (unsigned char)(g * k), (unsigned char)(b * k), 255 }; };
    const int left = e.x - 1 - camX;
    const int top  = e.y - 1 - camY;
    switch (stageOf(e.age))
    {
    case BroodStage::Egg:        // 3×2 crème, avec un reflet
        DrawRectangle(left, top, 3, 2, shade(232, 222, 196));
        DrawPixel(left, top, shade(255, 250, 235));
        DrawPixel(left + 2, top + 1, shade(190, 178, 150));
        break;
    case BroodStage::Larva:      // petit croissant blanc, tête plus sombre
        DrawRectangle(left, top + 1, 3, 1, shade(245, 240, 228));
        DrawPixel(left, top, shade(245, 240, 228));
        DrawPixel(left + 2, top, shade(200, 170, 120));
        break;
    case BroodStage::Nymph:      // cocon beige, plus long
        DrawRectangle(left, top, 4, 2, shade(214, 188, 140));
        DrawPixel(left + 3, top + 1, shade(170, 145, 100));
        DrawPixel(left, top, shade(235, 215, 175));
        break;
    default: break;
    }
}
