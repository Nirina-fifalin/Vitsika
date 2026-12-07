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
    bool  eating    = false;      // en train de manger (jusqu'à 100 %)

    // Vie au repos : quelques pas, des pauses, des antennes qui frémissent
    bool  walking     = false;    // en train de marcher (pattes animées)
    int   animStep    = 0;        // nombre de pas faits (pour alterner les pattes)
    float stepAccum   = 0.0f;
    float pauseTimer  = 3.0f;     // durée de la pause en cours
    int   wanderDir   = 1;        // sens de la petite marche
    int   wanderLeft  = 0;        // pas restants
    float twitchTimer = 0.0f;     // antennes qui frémissent (> 0 = en cours)
};

// Réglages de la faim de la Reine
constexpr float QUEEN_EAT_RATE     = 0.25f;  // portions mangées par seconde pendant un repas
constexpr float QUEEN_HEAL_RATE    = 2.0f;   // PV regagnés par seconde pendant un repas
constexpr float QUEEN_METABOLISM   = 0.4f;   // PV perdus par seconde le reste du temps
constexpr float QUEEN_HUNGER_RATIO = 0.75f;  // elle commence un repas sous 75 % de ses PV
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

// Sprite debout avec variantes : legFrame (0/1 = pattes pour la marche),
// twitch (antennes qui frémissent)
inline const std::vector<std::string>& queenStandingFrame(int legFrame, bool twitch)
{
    static std::vector<std::string> frames[2][2];
    static bool built = false;
    if (!built)
    {
        for (int l = 0; l < 2; ++l)
            for (int t = 0; t < 2; ++t)
            {
                std::vector<std::string> s = queenStandingSprite();
                if (l == 1)   // pattes dans l'autre position
                {
                    s[11] = ".....kk......k.k..k.....";
                    s[12] = ".....k......k...k..k....";
                }
                if (t == 1)   // antennes relevées
                {
                    s[0] = ".....................k..";
                    s[1] = "....................k...";
                }
                frames[l][t] = s;
            }
        built = true;
    }
    return frames[legFrame & 1][twitch ? 1 : 0];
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
// Animations + faim. colonyFood = réserves de la colonie (la Reine y puise)
// Elle ne mange pas en continu : sous 75 % de ses PV, elle prend un repas
// jusqu'à 100 %, puis s'arrête et perd lentement des forces (métabolisme).
inline void updateQueen(Queen& q, float& colonyFood, float dt)
{
    q.time += dt;
    if (q.health <= 0.0f) return;                       // morte

    // Début d'un repas : elle a faim, et il y a des réserves
    if (!q.eating && q.health < q.maxHealth * QUEEN_HUNGER_RATIO && colonyFood > 0.0f)
        q.eating = true;

    // Fin du repas : rassasiée, ou plus rien à manger
    if (q.eating && (q.health >= q.maxHealth || colonyFood <= 0.0f))
        q.eating = false;

    if (q.eating)
    {
        colonyFood = std::max(0.0f, colonyFood - QUEEN_EAT_RATE * dt);
        q.health   = std::min(q.maxHealth, q.health + QUEEN_HEAL_RATE * dt);
    }
    else
    {
        q.health = std::max(0.0f, q.health - QUEEN_METABOLISM * dt);
    }

    // Épuisée : couchée ; en forme : debout
    q.lying = q.health < q.maxHealth * QUEEN_STAND_RATIO;
}

// Dessine la Reine dans le canvas (camX, camY = coin haut-gauche de la vue)
// light = lumière reçue à l'endroit de la Reine (0..1)
inline void drawQueen(const Queen& q, int camX, int camY, float light)
{
    const std::vector<std::string>& spr = q.lying
        ? queenLyingSprite()
        : queenStandingFrame(q.walking ? (q.animStep / 2) : 0, q.twitchTimer > 0.0f);
    const int h = (int)spr.size();
    const int w = (int)spr[0].size();

    // Coin haut-gauche du sprite : centré sur x, pieds sur la rangée y
    const int left = (int)q.x - w / 2 - camX;
    const int top  = (int)q.y - h + 1 - camY;

    // Lumière minimale : la Reine reste lisible, même dans le noir
    const float f = std::max(light, 0.35f);
    auto shaded = [f](char ch) {
        Color c = spriteColor(ch);
        return Color{ (unsigned char)(c.r * f), (unsigned char)(c.g * f),
                      (unsigned char)(c.b * f), 255 };
    };

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < w; ++rx)
        {
            char ch = spr[ry][q.facingRight ? rx : (w - 1 - rx)];
            if (ch != '.') DrawPixel(left + rx, top + ry, shaded(ch));
        }

    // Respiration : brève inspiration toutes les 3 secondes (pas pendant la marche).
    // Le haut de l'abdomen remonte d'une cellule : il « gonfle ».
    if (!q.walking)
    {
        const float PI_F = 3.14159265f;
        bool inhale = std::sin(q.time * 2.0f * PI_F / 3.0f) > (q.lying ? 0.5f : 0.6f);
        if (inhale)
        {
            const int ABDOMEN_W = 12;                    // colonnes de l'abdomen (à l'arrière)
            const int top0 = q.lying ? 0 : 3;            // première rangée de l'abdomen
            for (int ry = top0; ry <= top0 + 3; ++ry)
                for (int i = 0; i < ABDOMEN_W; ++i)
                {
                    int rx = q.facingRight ? i : (w - 1 - i);
                    char ch = spr[ry][i];
                    if (ch != '.') DrawPixel(left + rx, top + ry - 1, shaded(ch));
                }
        }
    }
}