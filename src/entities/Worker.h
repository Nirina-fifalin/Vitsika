#pragma once
#include "raylib.h"
#include <algorithm>
#include <string>
#include <vector>
#include "world/WorldGrid.h"
#include "entities/Queen.h"   // pour spriteColor (même code couleur)

// Orientation : f = direction d'avance, g = côté de la surface (les pattes)
struct Orient
{
    int fx = 1, fy = 0;
    int gx = 0, gy = 1;
    bool operator==(const Orient& o) const
    {
        return fx == o.fx && fy == o.fy && gx == o.gx && gy == o.gy;
    }
};

// Une ouvrière
struct Worker
{
    int    x = 0, y = 0;         // cellule des pieds
    Orient o;                    // orientation réelle
    Orient shown;                // orientation affichée (stabilisée)
    Orient candidate;            // orientation en attente d'être affichée
    int    stable = 0;           // nombre de pas avec la même orientation
    float  progress = 0.0f;     // fraction de pas accumulée
    float  turnTimer = 3.0f;     // temps avant le prochain demi-tour aléatoire
};

constexpr float WORKER_SPEED = 12.0f;   // pas par seconde

// Crée une ouvrière posée au sol, tournée vers la droite (dir = 1) ou la gauche (dir = -1)
inline Worker makeWorker(int x, int y, int dir, float turnTimer)
{
    Worker w;
    w.x = x;
    w.y = y;
    w.o = Orient{ dir, 0, 0, 1 };
    w.shown = w.o;
    w.candidate = w.o;
    w.turnTimer = turnTimer;
    return w;
}

// Sprite de l'ouvrière, tournée vers la droite, pattes en bas (12 x 7)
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

// Un pas le long de la surface
inline void stepWorker(Worker& w, const WorldGrid& world)
{
    Orient& o = w.o;
    int ax = w.x + o.fx, ay = w.y + o.fy;          // case devant

    // 1. Coin intérieur : le mur devant devient la nouvelle surface
    if (!isOpenCell(world, ax, ay))
    {
        int nfx = -o.gx, nfy = -o.gy;              // on s'éloigne de l'ancienne surface
        o.gx = o.fx;  o.gy = o.fy;
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    // 2. Coin extérieur : plus de surface sous la case devant, on contourne
    int bx = ax + o.gx, by = ay + o.gy;
    if (isOpenCell(world, bx, by))
    {
        w.x = bx;  w.y = by;
        int nfx = o.gx, nfy = o.gy;                // on longe le bord vers "le bas"
        o.gx = -o.fx; o.gy = -o.fy;                // la surface est maintenant derrière
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    // 3. Tout droit
    w.x = ax;  w.y = ay;
}

inline void updateWorker(Worker& w, const WorldGrid& world, float dt)
{
    // Demi-tour aléatoire de temps en temps
    w.turnTimer -= dt;
    if (w.turnTimer <= 0.0f)
    {
        w.o.fx = -w.o.fx;
        w.o.fy = -w.o.fy;
        w.turnTimer = (float)GetRandomValue(20, 60) / 10.0f;   // 2 à 6 secondes
    }

    // Avance d'un nombre entier de pas selon la vitesse
    w.progress += WORKER_SPEED * dt;
    while (w.progress >= 1.0f)
    {
        stepWorker(w, world);
        w.progress -= 1.0f;

        // Stabilisation de l'orientation affichée (anti-scintillement)
        if (w.o == w.candidate) ++w.stable;
        else { w.candidate = w.o; w.stable = 1; }
        if (w.stable >= 3) w.shown = w.candidate;
    }
}

// Dessine une ouvrière, tournée selon son orientation affichée
inline void drawWorker(const Worker& w, int camX, int camY, float light)
{
    const std::vector<std::string>& spr = workerSprite();
    const int h = (int)spr.size();
    const int wd = (int)spr[0].size();
    const int cx = wd / 2;      // milieu du corps
    const int cy = h - 1;       // rangée des pieds
    const Orient& o = w.shown;

    const float f = std::max(light, 0.35f);   // toujours lisible

    for (int ry = 0; ry < h; ++ry)
        for (int rx = 0; rx < wd; ++rx)
        {
            char ch = spr[ry][rx];
            if (ch == '.') continue;

            // (u, v) : position par rapport aux pieds, u le long du corps, v vers les pattes
            int u = rx - cx;
            int v = ry - cy;

            // Monde = pieds + u * f + v * g  (rotation et retournement automatiques)
            int px = w.x + u * o.fx + v * o.gx - camX;
            int py = w.y + u * o.fy + v * o.gy - camY;

            Color c = spriteColor(ch);
            DrawPixel(px, py, Color{ (unsigned char)(c.r * f), (unsigned char)(c.g * f),
                                     (unsigned char)(c.b * f), 255 });
        }
}