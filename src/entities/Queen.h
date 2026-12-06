#pragma once
#include "raylib.h"
#include <string>
#include <vector>

// La Reine : unique, le cœur de la colonie
struct Queen
{
    float x = 0.0f;           // milieu des pieds, en cellules
    float y = 0.0f;           // rangée du sol sur laquelle elle se tient
    bool  facingRight = true;
};

// Sprite de la Reine, tournée vers la droite (24 x 13)
inline const std::vector<std::string>& queenSprite()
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

// Dessine la Reine dans le canvas (camX, camY = coin haut-gauche de la vue)
inline void drawQueen(const Queen& q, int camX, int camY)
{
    const std::vector<std::string>& spr = queenSprite();
    const int h = (int)spr.size();
    const int w = (int)spr[0].size();

    // Coin haut-gauche du sprite : centré sur x, pieds sur la rangée y
    const int left = (int)q.x - w / 2 - camX;
    const int top = (int)q.y - h + 1 - camY;

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < w; ++rx)
        {
            // Tournée vers la gauche : on lit le dessin à l'envers
            char ch = spr[ry][q.facingRight ? rx : (w - 1 - rx)];
            if (ch == '.') continue;
            DrawPixel(left + rx, top + ry, spriteColor(ch));
        }
}