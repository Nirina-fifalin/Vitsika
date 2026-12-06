#pragma once
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "world/WorldGrid.h"
#include "entities/Queen.h"
#include <queue>
#include <utility>

// Orientation logique : f = direction d'avance, g = côté de la surface (les pattes)
struct Orient
{
    int fx = 1, fy = 0;
    int gx = 0, gy = 1;
};

// Une ouvrière
struct Worker
{
    int    x = 0, y = 0;         // cellule des pieds
    Orient o;                    // orientation logique (pour se déplacer)
    float  angle = 0.0f;         // angle affiché en degrés (lissé)
    float  progress = 0.0f;     // fraction de pas accumulée
    float  turnTimer = 3.0f;     // temps avant le prochain demi-tour aléatoire
    bool   canClimb  = false;    // grimper aux murs : seulement pour une tâche
    bool   hasTarget = false;  // a-t-elle un front de taille à creuser ?
    int    targetX = 0;      // cellule à creuser
    int    targetY = 0;
    float  searchTimer = 0.0f;   // délai avant la prochaine recherche de travail
};

constexpr float WORKER_SPEED = 12.0f;   // pas par seconde

inline Worker makeWorker(int x, int y, int dir, float turnTimer)
{
    Worker w;
    w.x = x;
    w.y = y;
    w.o = Orient{ dir, 0, 0, 1 };
    w.turnTimer = turnTimer;
    return w;
}

// ---------- Sprite -> texture (créée une seule fois) ----------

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

inline Texture2D& workerTexture()
{
    static Texture2D tex{};
    return tex;
}

// À appeler après InitWindow
inline void loadWorkerTexture()
{
    const std::vector<std::string>& spr = workerSprite();
    Image img = GenImageColor((int)spr[0].size(), (int)spr.size(), BLANK);
    for (int ry = 0; ry < (int)spr.size(); ++ry)
        for (int rx = 0; rx < (int)spr[0].size(); ++rx)
            if (spr[ry][rx] != '.') ImageDrawPixel(&img, rx, ry, spriteColor(spr[ry][rx]));
    workerTexture() = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(workerTexture(), TEXTURE_FILTER_POINT);
}

// À appeler avant CloseWindow
inline void unloadWorkerTexture()
{
    UnloadTexture(workerTexture());
}

// ---------- Déplacement le long des surfaces ----------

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

inline void stepWorker(Worker& w, const WorldGrid& world)
{
    Orient& o = w.o;

    // Promenade sans tâche : on reste au sol (petites marches autorisées, pas de mur)
    if (!w.canClimb && o.gy == 1)
    {
        int tx = w.x + o.fx;
        const int steps[5] = { 0, -1, 1, -2, 2 };   // tout droit, puis marches de 1 ou 2
        for (int d : steps)
        {
            int ny = w.y + d;
            // La tête (5 cellules devant, un peu en hauteur) doit avoir de la place
            bool headRoom = isOpenCell(world, tx + o.fx * 5, ny - 2);
            if (isStandable(world, tx, ny) && headRoom) { w.x = tx; w.y = ny; return; }
        }
        o.fx = -o.fx;                               // mur ou trou : demi-tour
        return;
    }

    int ax = w.x + o.fx, ay = w.y + o.fy;          // case devant

    // 1. Coin intérieur : le mur devant devient la nouvelle surface
    if (!isOpenCell(world, ax, ay))
    {
        // Nouvelle surface = la case devant (g = f). Si elle est au-dessus : plafond interdit
        if (o.fy < 0) { o.fx = -o.fx; o.fy = -o.fy; return; }   // demi-tour

        int nfx = -o.gx, nfy = -o.gy;
        o.gx = o.fx;  o.gy = o.fy;
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    // 2. Coin extérieur : plus de surface sous la case devant, on contourne
    int bx = ax + o.gx, by = ay + o.gy;
    if (isOpenCell(world, bx, by))
    {
        // Nouvelle surface = derrière (g = -f). Si elle est au-dessus : plafond interdit
        if (-o.fy < 0) { o.fx = -o.fx; o.fy = -o.fy; return; }   // demi-tour

        w.x = bx;  w.y = by;
        int nfx = o.gx, nfy = o.gy;
        o.gx = -o.fx; o.gy = -o.fy;
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    // 3. Tout droit
    w.x = ax;  w.y = ay;
}

// Angle de la surface autour de (x, y) : moyenne des cellules solides voisines.
// 0° = sol, -90° = mur à droite, 90° = mur à gauche, 180° = plafond
inline float surfaceAngle(const WorldGrid& world, int x, int y, float fallback)
{
    const int R = 3;
    float sx = 0.0f, sy = 0.0f;
    for (int dy = -R; dy <= R; ++dy)
        for (int dx = -R; dx <= R; ++dx)
            if (dx * dx + dy * dy <= R * R && !isOpenCell(world, x + dx, y + dy))
            {
                sx += (float)dx;
                sy += (float)dy;
            }
    if (sx == 0.0f && sy == 0.0f) return fallback;
    return std::atan2(sy, sx) * RAD2DEG - 90.0f;
}

// Rangée du sol la plus proche de y dans la colonne x
inline int floorYNear(const WorldGrid& world, int x, int y)
{
    const int steps[7] = { 0, -1, 1, -2, 2, -3, 3 };
    for (int d : steps)
        if (isStandable(world, x, y + d)) return y + d;
    return y;
}

// Pente du sol sous l'ouvrière (en degrés, limitée à +/- 35)
inline float floorSlopeAngle(const WorldGrid& world, int x, int y)
{
    int yl = floorYNear(world, x - 3, y);
    int yr = floorYNear(world, x + 3, y);
    float a = std::atan2((float)(yr - yl), 6.0f) * RAD2DEG;
    return std::clamp(a, -35.0f, 35.0f);
}

// ---------- Recherche de travail ----------

// Cellule de galerie : vide et souterraine (pas le ciel)
inline bool isTunnelCell(const WorldGrid& world, int x, int y)
{
    if (!world.inBounds(x, y)) return false;
    CellType t = world.at(x, y).type;
    return t == CellType::TunnelAir || t == CellType::Cave;
}

// Front de taille : cellule prévue, creusable, qui touche une galerie
inline bool isDigFront(const WorldGrid& world, int x, int y)
{
    if (!world.inBounds(x, y)) return false;
    const Cell& c = world.at(x, y);
    if (c.digOrder == 0 || !isDiggable(c.type)) return false;
    return isTunnelCell(world, x + 1, y) || isTunnelCell(world, x - 1, y)
        || isTunnelCell(world, x, y + 1) || isTunnelCell(world, x, y - 1);
}

// Parcours en largeur dans les galeries depuis (sx, sy) :
// renvoie le front de taille le plus proche en suivant les galeries
inline bool findDigTarget(const WorldGrid& world, int sx, int sy, int& tx, int& ty)
{
    const int R = 200;               // rayon de recherche
    const int S = 2 * R + 1;         // taille de la zone explorée
    std::vector<uint8_t> seen(S * S, 0);

    std::queue<std::pair<int, int>> q;
    q.push({ sx, sy });
    seen[R * S + R] = 1;

    const int dx[4] = { 1, -1, 0,  0 };
    const int dy[4] = { 0,  0, 1, -1 };

    while (!q.empty())
    {
        auto [x, y] = q.front();
        q.pop();

        for (int i = 0; i < 4; ++i)
        {
            int nx = x + dx[i];
            int ny = y + dy[i];

            // Une voisine est un front de taille : c'est le plus proche
            if (isDigFront(world, nx, ny)) { tx = nx; ty = ny; return true; }

            // Sinon, on continue d'explorer les galeries
            int lx = nx - sx + R, ly = ny - sy + R;
            if (lx < 0 || ly < 0 || lx >= S || ly >= S) continue;
            if (seen[ly * S + lx]) continue;
            if (!isTunnelCell(world, nx, ny)) continue;

            seen[ly * S + lx] = 1;
            q.push({ nx, ny });
        }
    }
    return false;   // aucun travail accessible
}

inline void updateWorker(Worker& w, const WorldGrid& world, float dt)
{
    // --- Travail : vérifier la cible actuelle, ou en chercher une ---
    if (w.hasTarget && !isDigFront(world, w.targetX, w.targetY))
        w.hasTarget = false;                  // déjà creusée ou annulée

    if (!w.hasTarget)
    {
        w.searchTimer -= dt;
        if (w.searchTimer <= 0.0f)
        {
            w.searchTimer = 0.5f;             // pas plus de 2 recherches par seconde
            w.hasTarget = findDigTarget(world, w.x, w.y, w.targetX, w.targetY);
        }
    }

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
    }

    // L'angle affiché rejoint en douceur l'angle de la surface
    // Au sol (promenade) : on suit seulement la pente du sol, pas les murs voisins
    float target = (!w.canClimb && w.o.gy == 1)
                 ? floorSlopeAngle(world, w.x, w.y)
                 : surfaceAngle(world, w.x, w.y, w.angle);
    float diff = target - w.angle;
    while (diff > 180.0f) diff -= 360.0f;   // toujours tourner par le plus court chemin
    while (diff < -180.0f) diff += 360.0f;
    w.angle += diff * std::min(1.0f, dt * 12.0f);
}

// ---------- Dessin ----------

inline void drawWorker(const Worker& w, int camX, int camY, float light)
{
    const Texture2D& tex = workerTexture();

    // Sens de la fourmi : f x g = +1 (comme le sprite) ou -1 (retourné)
    bool flip = (w.o.fx * w.o.gy - w.o.fy * w.o.gx) < 0;

    Rectangle src{ 0, 0, flip ? -(float)tex.width : (float)tex.width, (float)tex.height };
    Rectangle dst{ w.x - camX + 0.5f, w.y - camY + 0.5f, (float)tex.width, (float)tex.height };
    Vector2   origin{ tex.width / 2.0f, tex.height - 0.5f };   // pivot = pieds

    unsigned char l = (unsigned char)(std::max(light, 0.35f) * 255.0f);   // toujours lisible
    DrawTexturePro(tex, src, dst, origin, w.angle, Color{ l, l, l, 255 });
}