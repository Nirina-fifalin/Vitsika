#pragma once
#include "raylib.h"
#include <algorithm>
#include <string>
#include <vector>
#include "world/WorldGrid.h"
#include "entities/Queen.h"   // pour spriteColor (même code couleur)

// Une ouvrière
struct Worker
{
    float x = 0.0f;          // milieu des pieds, en cellules
    int   y = 0;             // rangée du sol sur laquelle elle marche
    int   dir = 1;           // +1 = vers la droite, -1 = vers la gauche
    float turnTimer = 3.0f;  // temps avant le prochain demi-tour aléatoire
};

constexpr float WORKER_SPEED = 12.0f;   // cellules par seconde

// Sprite de l'ouvrière, tournée vers la droite (12 x 7)
inline const std::vector<std::string>& workerSprite()
{
    static const std::vector<std::string> sprite =
    {
        ".........k..",
        "........k...",
        ".kkk...kkkk.",
        "kbhbkkkbbebk",
        "kbbbkdkbbbbk",
        ".kkk.k.kkkk.",
        "..k.k.k.k...",
    };
    return sprite;
}

// Cellule vide (on peut s'y trouver)
inline bool isOpenCell(const WorldGrid& world, int x, int y)
{
    if (!world.inBounds(x, y)) return false;
    CellType t = world.at(x, y).type;
    return t == CellType::TunnelAir || t == CellType::Cave || t == CellType::Sky;
}

// Cellule praticable : vide, avec un sol solide juste en dessous
inline bool isStandable(const WorldGrid& world, int x, int y)
{
    return isOpenCell(world, x, y) && !isOpenCell(world, x, y + 1);
}

// Fait avancer une ouvrière le long du sol
inline void updateWorker(Worker& w, const WorldGrid& world, float dt)
{
    // Demi-tour aléatoire de temps en temps
    w.turnTimer -= dt;
    if (w.turnTimer <= 0.0f)
    {
        w.dir = -w.dir;
        w.turnTimer = (float)GetRandomValue(20, 60) / 10.0f;   // 2 à 6 secondes
    }

    float target = w.x + w.dir * WORKER_SPEED * dt;
    int   cx = (int)w.x;
    int   tx = (int)target;

    if (tx == cx) { w.x = target; return; }   // toujours dans la même colonne

    if (isStandable(world, tx, w.y)) { w.x = target; }            // tout droit
    else if (isStandable(world, tx, w.y - 1)) { w.x = target; w.y -= 1; }  // marche montante
    else if (isStandable(world, tx, w.y + 1)) { w.x = target; w.y += 1; }  // marche descendante
    else { w.dir = -w.dir; }          // obstacle : demi-tour
}

// Dessine une ouvrière (light = lumière reçue à son emplacement, 0..1)
inline void drawWorker(const Worker& w, int camX, int camY, float light)
{
    const std::vector<std::string>& spr = workerSprite();
    const int h = (int)spr.size();
    const int wd = (int)spr[0].size();

    const int left = (int)w.x - wd / 2 - camX;
    const int top = w.y - h + 1 - camY;

    const float f = std::max(light, 0.35f);   // toujours lisible

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < wd; ++rx)
        {
            char ch = spr[ry][w.dir > 0 ? rx : (wd - 1 - rx)];
            if (ch == '.') continue;
            Color c = spriteColor(ch);
            DrawPixel(left + rx, top + ry,
                Color{ (unsigned char)(c.r * f), (unsigned char)(c.g * f),
                       (unsigned char)(c.b * f), 255 });
        }
}