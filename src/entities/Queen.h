#pragma once
#include "raylib.h"
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

// La Reine : unique, le cœur de la colonie
struct Queen
{
    float x = 0.0f;           // milieu des pieds, en cellules
    float y = 0.0f;           // rangée du sol sur laquelle elle se tient
    bool  facingRight = true;
    bool  lying = true;       // couchée, épuisée (début de partie)
    float time = 0.0f;       // horloge pour les animations

    // Santé : la Reine arrive épuisée après sa fondation
    float health    = 200.0f;
    float maxHealth = 500.0f;     // PV du GDD
};

// Réglages de la faim de la Reine
constexpr float QUEEN_EAT_RATE     = 0.25f;  // portions mangées par seconde pour reprendre des forces
constexpr float QUEEN_UPKEEP       = 0.05f;  // entretien quand elle est en pleine forme
constexpr float QUEEN_HEAL_RATE    = 2.0f;   // PV regagnés par seconde quand elle mange
constexpr float QUEEN_STARVE_RATE  = 0.25f;  // PV perdus par seconde sans nourriture
constexpr float QUEEN_STAND_RATIO  = 0.7f;   // elle se relève au-dessus de 70 % de ses PV

// Sprite debout, tournée vers la droite (24 x 13)
inline const std::vector<std::string>& queenStandingSprite()
{
    static const std::vector<std::string> sprite =
    {
        "....................k...",
        "...................k....",
        "..................kkkk..",
        "...kkkkkk........kbbbhk.",
        "..kbbbbbbk..kkk..kbbebbk",
        ".kbhhbbbbbk.kbbk.kbbbbkk",
        "kbhbbbbbbbbkkbbbkkbbbbkk",
        "kbbbbbbbbbbkdkbbbbkkkkk.",
        "kdbbbbbbbbdk.kddddk.....",
        ".kddbbbbddk...kkkk......",
        "..kkkddkkk...k.k.k......",
        ".....kk.....k..k..k.....",
        "....k......k...k...k....",
    };
    return sprite;
}

// Sprite couchée sur le ventre, pattes repliées, antennes tombantes (24 x 9)
inline const std::vector<std::string>& queenLyingSprite()
{
    static const std::vector<std::string> sprite =
    {
        "...kkkkkk...............",
        "..kbbbbbbk..............",
        ".kbhhbbbbbk..kkk........",
        "kbhbbbbbbbbk.kbbbk..kkk.",
        "kbbbbbbbbbbkkkbbbkkkbbhk",
        "kdbbbbbbbbdkdkbbbbkbbebk",
        ".kddbbbbddk..kddddkbbbkk",
        "..kkkddkkk..kkkkkk.kkkk.",
        "....kk.kk..k.k..k.k...kk",
    };
    return sprite;
}

// Couleur associée à chaque caractère du sprite
inline Color spriteColor(char ch)
{
    switch (ch)
    {
    case 'k': return Color{ 28,  16,  12, 255 };   // contour
    case 'd': return Color{ 78,  34,  22, 255 };   // corps foncé
    case 'b': return Color{ 122,  56,  32, 255 };   // corps
    case 'h': return Color{ 196, 120,  74, 255 };   // reflet
    case 'e': return Color{ 235, 230, 200, 255 };   // œil
    default:  return BLANK;
    }
}

// Avance les animations de la Reine
// Animations + faim. colonyFood = réserves de la colonie (la Reine y puise)
inline void updateQueen(Queen& q, float& colonyFood, float dt)
{
    q.time += dt;
    if (q.health <= 0.0f) return;                       // morte

    if (colonyFood > 0.0f)
    {
        // Blessée : elle mange beaucoup et reprend des forces ; en forme : simple entretien
        bool hurt  = q.health < q.maxHealth;
        colonyFood = std::max(0.0f, colonyFood - (hurt ? QUEEN_EAT_RATE : QUEEN_UPKEEP) * dt);
        if (hurt) q.health = std::min(q.maxHealth, q.health + QUEEN_HEAL_RATE * dt);
    }
    else
    {
        // Plus rien à manger : elle s'affaiblit
        q.health = std::max(0.0f, q.health - QUEEN_STARVE_RATE * dt);
    }

    // Épuisée : couchée ; en forme : debout
    q.lying = q.health < q.maxHealth * QUEEN_STAND_RATIO;
}

// Dessine la Reine dans le canvas (camX, camY = coin haut-gauche de la vue)
// light = lumière reçue à l'endroit de la Reine (0..1)
inline void drawQueen(const Queen& q, int camX, int camY, float light)
{
    const std::vector<std::string>& spr = q.lying ? queenLyingSprite() : queenStandingSprite();
    const int h = (int)spr.size();
    const int w = (int)spr[0].size();

    // Coin haut-gauche du sprite : centré sur x, pieds sur la rangée y
    const int left = (int)q.x - w / 2 - camX;
    const int top = (int)q.y - h + 1 - camY;

    // Lumière minimale : la Reine reste lisible, même dans le noir
    const float f = std::max(light, 0.35f);
    auto shaded = [f](char ch) {
        Color c = spriteColor(ch);
        return Color{ (unsigned char)(c.r * f), (unsigned char)(c.g * f),
                      (unsigned char)(c.b * f), 255 };
        };

    // Lit le sprite en tenant compte de l'orientation
    auto pixelAt = [&](int rx, int ry) {
        return spr[ry][q.facingRight ? rx : (w - 1 - rx)];
        };

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < w; ++rx)
        {
            char ch = pixelAt(rx, ry);
            if (ch != '.') DrawPixel(left + rx, top + ry, spriteColor(ch));
        }

    // Respiration faible (couchée) : brève inspiration toutes les 3 secondes
    if (q.lying)
    {
        const float PI_F = 3.14159265f;
        bool inhale = std::sin(q.time * 2.0f * PI_F / 3.0f) > 0.5f;
        if (inhale)
        {
            // Le haut de l'abdomen remonte d'une cellule : il "gonfle"
            const int ABDOMEN_W = 12;   // colonnes de l'abdomen (côté arrière)
            for (int ry = 0; ry <= 3; ++ry)
                for (int i = 0; i < ABDOMEN_W; ++i)
                {
                    int rx = q.facingRight ? i : (w - 1 - i);   // l'abdomen est toujours à l'arrière
                    char ch = spr[ry][i];
                    if (ch != '.') DrawPixel(left + rx, top + ry - 1, spriteColor(ch));
                }
        }
    }
}