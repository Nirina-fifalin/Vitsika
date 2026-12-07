#pragma once
#include "raylib.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <queue>
#include <string>
#include <utility>
#include <vector>
#include "world/WorldGrid.h"
#include "world/DigPlan.h"
#include "world/Food.h"
#include "entities/Colony.h"
#include "entities/Queen.h"   // pour spriteColor (même code couleur)

// Orientation logique : f = direction d'avance, g = côté de la surface (les pattes)
struct Orient
{
    int fx = 1, fy = 0;
    int gx = 0, gy = 1;
};

// Une ouvrière
// Étapes de la récolte
enum class ForageState : uint8_t
{
    None,          // pas de récolte en cours
    GoingOut,      // monte vers la surface
    Exploring,     // se promène à la surface pour trouver de la nourriture
    GoingToFood,   // va vers une source connue
    Taking,        // détache une portion
    Returning      // rapporte la portion au nid
};

struct Worker
{
    int    x = 0, y = 0;          // cellule des pieds
    Orient o;                     // orientation logique
    float  angle = 0.0f;      // angle affiché en degrés (lissé)
    float  progress = 0.0f;      // fraction de pas accumulée
    float  turnTimer = 3.0f;      // demi-tour aléatoire (promenade)
    bool   canClimb = false;     // grimper aux murs : seulement pendant une tâche

    // Travail
    bool   hasTarget = false;   // a-t-elle un front de taille ?
    int    targetX = 0;       // cellule à creuser
    int    targetY = 0;
    float  searchTimer = 0.0f;    // délai avant la prochaine recherche
    std::vector<int> path;        // chemin à suivre (index de cellules)
    size_t pathPos = 0;       // prochaine étape du chemin
    float  digTimer = 0.0f;    // temps passé à creuser la cellule actuelle

    // Retour au nid (quand il n'y a plus de travail)
    int    homeX = 0;                 // point de repos dans le nid (sol de la loge)
    int    homeY = 0;
    bool   goingHome = false;         // en train de rentrer au nid ?

    // Chantier
    int    site = 0;                  // chantier auquel elle est affectée (0 = aucun)

    // Récolte
    ForageState forage = ForageState::None;
    int    foodIndex   = -1;          // source visée
    bool   carrying    = false;       // porte une portion ?
    FoodType carriedType = FoodType::Seed;
    float  forageTimer = 0.0f;        // durée de l'exploration ou de la prise
};

constexpr float WORKER_SPEED = 12.0f;   // pas par seconde
constexpr int   DIG_REACH = 5;
constexpr int   RANK_SLACK = 6;       // on creuse jusqu'à 6 rangs au-delà de la vague
constexpr int   CLAIM_DIST = 3;       // deux ouvrières ne visent pas des cellules si proches
constexpr int   BITE_RADIUS = 1;      // une bouchée = la cible + les cellules prévues autour (3x3)
constexpr float BITE_TIME   = 2.0f;   // une bouchée prend 2 fois le temps d'une cellule
constexpr float DIG_SPEED   = 1.0f;   // multiplicateur (évolution « Excavation rapide » : 1.35)
constexpr float FOOD_PER_TRIP   = 4.0f;    // nourriture rapportée par voyage
constexpr int   DISCOVER_RANGE  = 40;      // une exploratrice repère la nourriture à 40 cellules
constexpr float EXPLORE_TIMEOUT = 60.0f;   // abandonne l'exploration au bout d'une minute
constexpr float TAKE_TIME       = 1.0f;    // temps pour détacher une portion

inline Worker makeWorker(int x, int y, int dir, float turnTimer)
{
    Worker w;
    w.x = x;
    w.y = y;
    w.o = Orient{ dir, 0, 0, 1 };
    w.turnTimer = turnTimer;
    return w;
}

// ======================= Sprite -> texture =======================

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

// ======================= Cellules =======================

// Vide (on peut s'y trouver), ciel compris
inline bool isOpenCell(const WorldGrid& world, int x, int y)
{
    if (!world.inBounds(x, y)) return false;
    CellType t = world.at(x, y).type;
    return t == CellType::TunnelAir || t == CellType::Cave || t == CellType::Sky;
}

// Vide avec un sol juste en dessous
inline bool isStandable(const WorldGrid& world, int x, int y)
{
    return isOpenCell(world, x, y) && !isOpenCell(world, x, y + 1);
}

// Praticable pendant une tâche : galerie qui touche de la terre de n'importe quel côté
// (sol, murs, et aussi plafond : autorisé uniquement pendant une tâche)
inline bool isWalkable(const WorldGrid& world, int x, int y)
{
    if (!isOpenCell(world, x, y)) return false;   // galerie, grotte, ou air libre à la surface
    return !isOpenCell(world, x, y + 1)
        || !isOpenCell(world, x - 1, y)
        || !isOpenCell(world, x + 1, y)
        || !isOpenCell(world, x, y - 1);
}

// ======================= Promenade (sans tâche) =======================

inline void stepWorker(Worker& w, const WorldGrid& world)
{
    Orient& o = w.o;

    // Sans tâche, au plafond : elle se laisse tomber jusqu'au sol
    if (!w.canClimb && o.gy == -1)
    {
        for (int i = 0; i < 2; ++i)                 // chute : 2 cellules par pas
        {
            if (!isOpenCell(world, w.x, w.y + 1)) break;
            w.y += 1;
        }
        if (!isOpenCell(world, w.x, w.y + 1))       // posée au sol : on se remet à l'endroit
        {
            o.gx = 0;  o.gy = 1;
            o.fy = 0;  if (o.fx == 0) o.fx = 1;
        }
        return;
    }

    // Au sol : on reste au sol (petites marches autorisées, pas de mur)
    if (!w.canClimb && o.gy == 1)
    {
        int tx = w.x + o.fx;
        const int steps[5] = { 0, -1, 1, -2, 2 };
        for (int d : steps)
        {
            int ny = w.y + d;
            bool headRoom = isOpenCell(world, tx + o.fx * 5, ny - 2);   // place pour la tête
            if (isStandable(world, tx, ny) && headRoom) { w.x = tx; w.y = ny; return; }
        }
        o.fx = -o.fx;   // mur ou trou : demi-tour
        return;
    }

    // Ailleurs (sur un mur) : suivi des surfaces, sans plafond
    int ax = w.x + o.fx, ay = w.y + o.fy;

    if (!isOpenCell(world, ax, ay))                       // coin intérieur
    {
        if (o.fy < 0) { o.fx = -o.fx; o.fy = -o.fy; return; }    // plafond : demi-tour
        int nfx = -o.gx, nfy = -o.gy;
        o.gx = o.fx;  o.gy = o.fy;
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    int bx = ax + o.gx, by = ay + o.gy;
    if (isOpenCell(world, bx, by))                        // coin extérieur
    {
        if (-o.fy < 0) { o.fx = -o.fx; o.fy = -o.fy; return; }   // plafond : demi-tour
        w.x = bx;  w.y = by;
        int nfx = o.gx, nfy = o.gy;
        o.gx = -o.fx; o.gy = -o.fy;
        o.fx = nfx;   o.fy = nfy;
        return;
    }

    w.x = ax;  w.y = ay;                                  // tout droit
}

// ======================= Recherche de travail + chemin =======================

// Parcours en largeur sur les cellules praticables depuis (sx, sy).
// S'arrête à la première cellule d'où un front de taille est à portée de mandibules.
// Remplit (tx, ty) = cellule à creuser, et path = chemin jusqu'à la place de travail.
inline bool findDigJob(const WorldGrid& world, int sx, int sy,
    int& tx, int& ty, std::vector<int>& path,
    const DigPlan& plan, const Worker& self, const std::vector<Worker>& all,
    int site)   // chantier visé (0 = n'importe lequel)
{
    // Front acceptable : du bon chantier, dans sa vague actuelle,
    // et pas déjà visé par une autre ouvrière
    auto acceptable = [&](int fx, int fy) -> bool
    {
        if (!isDigFront(world, fx, fy)) return false;
        int s = world.at(fx, fy).digOrder;
        if (site != 0 && s != site) return false;
        if (plan.minFrontRank[s] == INT_MAX) return false;
        if (plan.rankOf(fy * world.width() + fx) > plan.minFrontRank[s] + RANK_SLACK) return false;
        for (const Worker& o : all)
            if (&o != &self && o.hasTarget
                && std::abs(o.targetX - fx) <= CLAIM_DIST && std::abs(o.targetY - fy) <= CLAIM_DIST)
                return false;
        return true;
    };

    const int R = 200;               // rayon de recherche
    const int S = 2 * R + 1;
    std::vector<int> parent(S * S, -2);   // -2 = pas encore vue, -1 = départ

    const int start = R * S + R;
    parent[start] = -1;
    std::queue<int> q;
    q.push(start);

    const int dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
    const int dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };

    while (!q.empty())
    {
        int li = q.front();
        q.pop();
        int x = sx + (li % S) - R;
        int y = sy + (li / S) - R;

        // Un front de taille à portée depuis cette cellule ?
        for (int oy = -DIG_REACH; oy <= DIG_REACH; ++oy)
            for (int ox = -DIG_REACH; ox <= DIG_REACH; ++ox)
                if (acceptable(x + ox, y + oy))
                {
                    tx = x + ox;
                    ty = y + oy;

                    // Reconstruire le chemin (sans la cellule de départ)
                    path.clear();
                    for (int c = li; parent[c] != -1; c = parent[c])
                    {
                        int cx = sx + (c % S) - R;
                        int cy = sy + (c / S) - R;
                        path.push_back(cy * world.width() + cx);
                    }
                    std::reverse(path.begin(), path.end());
                    return true;
                }

        // Explorer les voisines praticables
        for (int i = 0; i < 8; ++i)
        {
            int nlx = (li % S) + dx[i];
            int nly = (li / S) + dy[i];
            if (nlx < 0 || nly < 0 || nlx >= S || nly >= S) continue;
            int nli = nly * S + nlx;
            if (parent[nli] != -2) continue;
            if (!isWalkable(world, sx + nlx - R, sy + nly - R)) continue;
            parent[nli] = li;
            q.push(nli);
        }
    }
    return false;   // aucun travail accessible
}

// Avance d'une cellule sur le chemin, et recalcule la surface d'appui
// Parcours en largeur sur les cellules praticables jusqu'au nid :
// une cellule de sol à moins de 4 cellules du point de repos (homeX, homeY)
inline bool findHomePath(const WorldGrid& world, int sx, int sy,
                         int homeX, int homeY, std::vector<int>& path)
{
    const int R = 300;                    // le nid peut être loin (surface)
    const int S = 2 * R + 1;
    std::vector<int> parent(S * S, -2);   // -2 = pas encore vue, -1 = départ

    const int start = R * S + R;
    parent[start] = -1;
    std::queue<int> q;
    q.push(start);

    const int dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
    const int dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };

    while (!q.empty())
    {
        int li = q.front();
        q.pop();
        int x = sx + (li % S) - R;
        int y = sy + (li / S) - R;

        // Arrivée : du sol, près du point de repos
        if (std::abs(x - homeX) <= 4 && std::abs(y - homeY) <= 1 && isStandable(world, x, y))
        {
            path.clear();
            for (int c = li; parent[c] != -1; c = parent[c])
            {
                int cx = sx + (c % S) - R;
                int cy = sy + (c / S) - R;
                path.push_back(cy * world.width() + cx);
            }
            std::reverse(path.begin(), path.end());
            return true;
        }

        for (int i = 0; i < 8; ++i)
        {
            int nlx = (li % S) + dx[i];
            int nly = (li / S) + dy[i];
            if (nlx < 0 || nly < 0 || nlx >= S || nly >= S) continue;
            int nli = nly * S + nlx;
            if (parent[nli] != -2) continue;
            if (!isWalkable(world, sx + nlx - R, sy + nly - R)) continue;
            parent[nli] = li;
            q.push(nli);
        }
    }
    return false;
}

// Parcours en largeur générique sur les cellules praticables :
// renvoie le chemin vers la première cellule qui satisfait isGoal(x, y)
template <class Goal>
inline bool bfsPath(const WorldGrid& world, int sx, int sy, int R, Goal isGoal, std::vector<int>& path)
{
    const int S = 2 * R + 1;
    std::vector<int> parent(S * S, -2);   // -2 = pas encore vue, -1 = départ
    const int start = R * S + R;
    parent[start] = -1;
    std::queue<int> q;
    q.push(start);

    const int dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
    const int dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };

    while (!q.empty())
    {
        int li = q.front();
        q.pop();
        int x = sx + (li % S) - R;
        int y = sy + (li / S) - R;

        if (isGoal(x, y))
        {
            path.clear();
            for (int c = li; parent[c] != -1; c = parent[c])
                path.push_back((sy + (c / S) - R) * world.width() + (sx + (c % S) - R));
            std::reverse(path.begin(), path.end());
            return true;
        }

        for (int i = 0; i < 8; ++i)
        {
            int nlx = (li % S) + dx[i];
            int nly = (li / S) + dy[i];
            if (nlx < 0 || nly < 0 || nlx >= S || nly >= S) continue;
            int nli = nly * S + nlx;
            if (parent[nli] != -2) continue;
            if (!isWalkable(world, sx + nlx - R, sy + nly - R)) continue;
            parent[nli] = li;
            q.push(nli);
        }
    }
    return false;
}

inline void followPathStep(Worker& w, const WorldGrid& world)
{
    int idx = w.path[w.pathPos++];
    int nx = idx % world.width();
    int ny = idx / world.width();
    int dx = nx - w.x;
    int dy = ny - w.y;
    w.x = nx;
    w.y = ny;

    Orient& o = w.o;
    auto sign = [](int v, int fallback) { return v > 0 ? 1 : (v < 0 ? -1 : fallback); };

    if (!isOpenCell(world, w.x, w.y + 1))          // terre en dessous : au sol
    {
        o.gx = 0;  o.gy = 1;
        o.fx = sign(dx, o.fx != 0 ? o.fx : 1);  o.fy = 0;
    }
    else if (!isOpenCell(world, w.x + 1, w.y))     // terre à droite : mur droit
    {
        o.gx = 1;  o.gy = 0;
        o.fx = 0;  o.fy = sign(dy, o.fy != 0 ? o.fy : -1);
    }
    else if (!isOpenCell(world, w.x - 1, w.y))     // terre à gauche : mur gauche
    {
        o.gx = -1; o.gy = 0;
        o.fx = 0;  o.fy = sign(dy, o.fy != 0 ? o.fy : -1);
    }
    else if (!isOpenCell(world, w.x, w.y - 1))     // terre au-dessus : au plafond
    {
        o.gx = 0;  o.gy = -1;
        o.fx = sign(dx, o.fx != 0 ? o.fx : 1);  o.fy = 0;
    }
}

// ======================= Angle affiché =======================

// Angle de la surface : moyenne des cellules solides voisines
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

// Pente du sol sous l'ouvrière (degrés, limitée à +/- 35)
inline float floorSlopeAngle(const WorldGrid& world, int x, int y)
{
    int yl = floorYNear(world, x - 3, y);
    int yr = floorYNear(world, x + 3, y);
    float a = std::atan2((float)(yr - yl), 6.0f) * RAD2DEG;
    return std::clamp(a, -35.0f, 35.0f);
}

// ======================= Mise à jour =======================

// L'ouvrière touche-t-elle encore de la terre ? (sinon : le sol a été creusé sous elle)
inline bool hasSupport(const WorldGrid& world, int x, int y)
{
    return !isOpenCell(world, x, y + 1) || !isOpenCell(world, x, y - 1)
        || !isOpenCell(world, x - 1, y) || !isOpenCell(world, x + 1, y);
}

// Répartit les ouvrières entre les chantiers selon leur envergure (à appeler à chaque frame)
inline void assignSites(std::vector<Worker>& workers, const DigPlan& plan)
{
    std::array<int, MAX_SITES> assigned{};

    // 1. Chantier terminé : l'ouvrière redevient libre
    for (Worker& w : workers)
    {
        if (w.site != 0 && plan.remaining[w.site] == 0) w.site = 0;
        if (w.site != 0) ++assigned[w.site];
    }

    // 2. Chantier sur-doté (il rétrécit en avançant) : libérer le surplus
    for (Worker& w : workers)
        if (w.site != 0 && assigned[w.site] > plan.need(w.site) && !w.hasTarget)
        {
            --assigned[w.site];
            w.site = 0;
        }

    // 3. Ouvrières libres : rejoindre le chantier à qui il manque le plus de monde
    for (Worker& w : workers)
    {
        if (w.site != 0 || w.carrying) continue;   // une porteuse finit sa livraison
        int best = 0, bestScore = INT_MIN;
        for (int s = 1; s < MAX_SITES; ++s)
        {
            if (plan.remaining[s] == 0) continue;
            int missing = plan.need(s) - assigned[s];                // manque d'ouvrières
            int score   = missing * 100000 + plan.remaining[s] / (assigned[s] + 1);
            if (score > bestScore) { bestScore = score; best = s; }
        }
        if (best != 0) { w.site = best; ++assigned[best]; }
    }
}

inline void updateWorker(Worker& w, WorldGrid& world, float dt, std::vector<int>& dugCells,
                         const DigPlan& plan, const std::vector<Worker>& all,
                         std::vector<FoodSource>& foods, Colony& colony)
{
    // Chercher un front de taille depuis la position actuelle
    auto acquireJob = [&]() -> bool
    {
        // D'abord son propre chantier ; s'il est bloqué, aider ailleurs (sans changer d'affectation)
        bool found = w.site != 0
                  && findDigJob(world, w.x, w.y, w.targetX, w.targetY, w.path, plan, w, all, w.site);
        if (!found && (w.site == 0 || plan.minFrontRank[w.site] == INT_MAX))
            found = findDigJob(world, w.x, w.y, w.targetX, w.targetY, w.path, plan, w, all, 0);
        if (!found) return false;
        w.hasTarget = true;
        w.forage    = ForageState::None;   // le creusement passe avant la récolte
        w.goingHome = false;    // le travail passe avant le retour au nid
        w.pathPos   = 0;
        w.canClimb  = true;     // pendant la tâche, elle peut grimper
        w.digTimer  = 0.0f;
        return true;
    };

    // Déjà au nid ? (sur le sol, près du point de repos)
    auto atHome = [&]() -> bool
    {
        return std::abs(w.x - w.homeX) <= 22 && std::abs(w.y - w.homeY) <= 3 && w.o.gy == 1;
    };

    // Plus de travail : rentrer au nid si on n'y est pas
    auto goHome = [&]()
    {
        if (atHome() || w.goingHome) { if (!w.goingHome) w.canClimb = false; return; }
        if (findHomePath(world, w.x, w.y, w.homeX, w.homeY, w.path))
        {
            w.goingHome = true;
            w.pathPos   = 0;
            w.canClimb  = true;     // pour rentrer, elle peut grimper
        }
        else
        {
            w.canClimb = false;     // aucun chemin : promenade sur place
        }
    };

    // Poser l'ouvrière à l'endroit sur le sol
    auto standUp = [&]()
    {
        w.o.gx = 0;  w.o.gy = 1;
        w.o.fy = 0;  if (w.o.fx == 0) w.o.fx = 1;
    };

    // Aller vers la source de nourriture connue la plus proche
    auto goToKnownFood = [&]() -> bool
    {
        std::vector<int> order;
        for (int i = 0; i < (int)foods.size(); ++i)
            if (foods[i].discovered && foods[i].amount > 0) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return std::abs(foods[a].x - w.x) < std::abs(foods[b].x - w.x); });
        for (size_t k = 0; k < order.size() && k < 3; ++k)
        {
            const FoodSource& f = foods[order[k]];
            auto nearFood = [&](int x, int y) {
                return std::abs(x - f.x) <= 4 && std::abs(y - f.y) <= 2 && isStandable(world, x, y); };
            if (bfsPath(world, w.x, w.y, 500, nearFood, w.path))
            {
                w.foodIndex = order[k];
                w.forage    = ForageState::GoingToFood;
                w.pathPos   = 0;
                w.canClimb  = true;
                w.goingHome = false;
                return true;
            }
        }
        return false;
    };

    // Sans chantier : partir récolter (source connue, sinon explorer la surface)
    auto startForaging = [&]() -> bool
    {
        if (w.forage != ForageState::None) return true;
        if (goToKnownFood()) return true;
        auto atSurface = [&](int x, int y) {
            return world.at(x, y).type == CellType::Sky && isStandable(world, x, y); };
        if (bfsPath(world, w.x, w.y, 400, atSurface, w.path))
        {
            w.forage    = ForageState::GoingOut;
            w.pathPos   = 0;
            w.canClimb  = true;
            w.goingHome = false;
            return true;
        }
        return false;   // pas encore de sortie vers la surface
    };

    // --- La cible a disparu (creusée par une autre, ou plan annulé) ---
    if (w.hasTarget && !isDigFront(world, w.targetX, w.targetY))
    {
        w.hasTarget = false;
        w.path.clear();
        if (!acquireJob() && !plan.hasWork() && !startForaging()) goHome();
    }

    // Porteuse sans trajet (après une chute) : rentrer au nid avec sa portion
    if (w.carrying && w.forage == ForageState::None)
    {
        auto home = [&](int x, int y) {
            return std::abs(x - w.homeX) <= 4 && std::abs(y - w.homeY) <= 1 && isStandable(world, x, y); };
        if (bfsPath(world, w.x, w.y, 500, home, w.path))
        {
            w.forage = ForageState::Returning;  w.pathPos = 0;  w.canClimb = true;
        }
    }

    // --- Sans travail : chercher de temps en temps ---
    if (!w.hasTarget && !w.carrying && w.forage != ForageState::Taking)
    {
        w.searchTimer -= dt;
        if (w.searchTimer <= 0.0f)
        {
            w.searchTimer = 0.5f;
            if (!acquireJob() && !plan.hasWork() && !startForaging()) goHome();
        }
    }

    // --- Creuser, une fois arrivée au bout du chemin ---
    if (w.hasTarget && w.pathPos >= w.path.size())
    {
        Cell& cell = world.at(w.targetX, w.targetY);
        // Une bouchée : plus longue qu'une cellule seule, mais enlève jusqu'à 9 cellules
        float needed = digCostOf(cell.type) * 0.012f * BITE_TIME / DIG_SPEED;
        w.digTimer += dt;

        if (w.digTimer >= needed)
        {
            for (int oy = -BITE_RADIUS; oy <= BITE_RADIUS; ++oy)
                for (int ox = -BITE_RADIUS; ox <= BITE_RADIUS; ++ox)
                {
                    int bx = w.targetX + ox, by = w.targetY + oy;
                    if (!world.inBounds(bx, by)) continue;
                    Cell& b = world.at(bx, by);
                    if (b.digOrder == 0 || !isDiggable(b.type)) continue;   // seulement le plan
                    b.wall     = b.type;            // la paroi de fond garde la matière
                    b.type     = CellType::TunnelAir;
                    b.digOrder = 0;
                    dugCells.push_back(by * world.width() + bx);
                }

            w.hasTarget = false;
            w.path.clear();
            w.digTimer  = 0.0f;
            if (!acquireJob() && !plan.hasWork() && !startForaging()) goHome();          // enchaîner, sinon rentrer
        }
    }

    // --- Exploration : repérer la nourriture alentour ---
    if (w.forage == ForageState::Exploring)
    {
        w.forageTimer += dt;
        for (FoodSource& f : foods)
            if (!f.discovered && f.amount > 0
                && std::abs(f.x - w.x) <= DISCOVER_RANGE && std::abs(f.y - w.y) <= DISCOVER_RANGE / 2)
                f.discovered = true;
        if (!goToKnownFood() && w.forageTimer > EXPLORE_TIMEOUT)
        {
            w.forage = ForageState::None;      // rien trouvé : rentrer
            goHome();
        }
    }

    // --- Détacher une portion, puis la rapporter ---
    if (w.forage == ForageState::Taking)
    {
        w.forageTimer += dt;
        if (w.forageTimer >= TAKE_TIME)
        {
            FoodSource& f = foods[w.foodIndex];
            w.forage = ForageState::None;
            if (f.amount > 0)
            {
                --f.amount;
                w.carrying    = true;
                w.carriedType = f.type;
                auto home = [&](int x, int y) {
                    return std::abs(x - w.homeX) <= 4 && std::abs(y - w.homeY) <= 1 && isStandable(world, x, y); };
                if (bfsPath(world, w.x, w.y, 500, home, w.path))
                {
                    w.forage   = ForageState::Returning;
                    w.pathPos  = 0;
                    w.canClimb = true;
                }
            }
        }
    }

    // --- Promenade : demi-tour aléatoire (au repos, ou en exploration) ---
    if (!w.hasTarget && !w.goingHome
        && (w.forage == ForageState::None || w.forage == ForageState::Exploring))
    {
        w.turnTimer -= dt;
        if (w.turnTimer <= 0.0f)
        {
            w.o.fx = -w.o.fx;
            w.o.fy = -w.o.fy;
            // En exploration, elle garde sa direction plus longtemps (6 à 14 s)
            w.turnTimer = (w.forage == ForageState::Exploring)
                        ? (float)GetRandomValue(60, 140) / 10.0f
                        : (float)GetRandomValue(20, 60) / 10.0f;
        }
    }

    // --- Déplacement ---
    w.progress += WORKER_SPEED * dt;
    while (w.progress >= 1.0f)
    {
        // Plus rien sous les pattes (une autre ouvrière a creusé son appui) : chute
        if (!hasSupport(world, w.x, w.y))
        {
            for (int i = 0; i < 2 && isOpenCell(world, w.x, w.y + 1); ++i) w.y += 1;
            if (!isOpenCell(world, w.x, w.y + 1))   // posée : à l'endroit, et on refait ses plans
            {
                w.o.gx = 0;  w.o.gy = 1;
                w.o.fy = 0;  if (w.o.fx == 0) w.o.fx = 1;
                w.hasTarget = false;  w.goingHome = false;
                if (w.forage == ForageState::GoingOut || w.forage == ForageState::GoingToFood)
                    w.forage = ForageState::None;              // on recommencera
                if (w.forage == ForageState::Returning)
                    w.forage = ForageState::None, w.carrying = true;   // elle garde sa portion
                w.path.clear();       w.searchTimer = 0.0f;
            }
            w.progress -= 1.0f;
            continue;
        }

        if (w.hasTarget)
        {
            if (w.pathPos < w.path.size()) followPathStep(w, world);
        }
        else if (w.goingHome)
        {
            if (w.pathPos < w.path.size())
            {
                followPathStep(w, world);
            }
            else
            {
                // Arrivée au nid : retour à la promenade, au sol
                w.goingHome = false;
                w.canClimb  = false;
                w.path.clear();
                w.o.gx = 0;  w.o.gy = 1;
                w.o.fy = 0;  if (w.o.fx == 0) w.o.fx = 1;
            }
        }
        else if (w.forage == ForageState::GoingOut || w.forage == ForageState::GoingToFood
                 || w.forage == ForageState::Returning)
        {
            if (w.pathPos < w.path.size())
            {
                followPathStep(w, world);
            }
            else if (w.forage == ForageState::GoingOut)      // à la surface : explorer
            {
                w.forage      = ForageState::Exploring;
                w.forageTimer = 0.0f;
                w.canClimb    = false;
                w.turnTimer   = (float)GetRandomValue(60, 140) / 10.0f;
                standUp();
            }
            else if (w.forage == ForageState::GoingToFood)   // arrivée : détacher une portion
            {
                w.forage      = ForageState::Taking;
                w.forageTimer = 0.0f;
                standUp();
            }
            else                                             // au nid : déposer
            {
                colony.food += FOOD_PER_TRIP;
                w.carrying = false;
                w.forage   = ForageState::None;
                w.canClimb = false;
                w.searchTimer = 0.0f;                        // repartir tout de suite
                standUp();
            }
        }
        else if (w.forage == ForageState::Taking)
        {
            // immobile pendant la prise
        }
        else
        {
            stepWorker(w, world);
        }
        w.progress -= 1.0f;
    }

    // --- Angle affiché ---
    float target = (!w.canClimb && w.o.gy == 1)
                 ? floorSlopeAngle(world, w.x, w.y)
                 : surfaceAngle(world, w.x, w.y, w.angle);
    float diff = target - w.angle;
    while (diff >  180.0f) diff -= 360.0f;
    while (diff < -180.0f) diff += 360.0f;
    w.angle += diff * std::min(1.0f, dt * 12.0f);
}


// ======================= Dessin =======================

inline void drawWorker(const Worker& w, int camX, int camY, float light)
{
    const Texture2D& tex = workerTexture();

    // Sens de la fourmi : f x g = +1 (comme le sprite) ou -1 (retourné)
    bool flip = (w.o.fx * w.o.gy - w.o.fy * w.o.gx) < 0;

    Rectangle src{ 0, 0, flip ? -(float)tex.width : (float)tex.width, (float)tex.height };
    Rectangle dst{ w.x - camX + 0.5f, w.y - camY + 0.5f, (float)tex.width, (float)tex.height };
    Vector2   origin{ tex.width / 2.0f, tex.height - 0.5f };   // pivot = pieds

    unsigned char l = (unsigned char)(std::max(light, 0.35f) * 255.0f);
    DrawTexturePro(tex, src, dst, origin, w.angle, Color{ l, l, l, 255 });

    // Portion portée dans les mandibules (devant la tête)
    if (w.carrying)
    {
        int hx = w.x + 7 * w.o.fx - 3 * w.o.gx;
        int hy = w.y + 7 * w.o.fy - 3 * w.o.gy;
        Color c = (w.carriedType == FoodType::Seed) ? Color{ 214, 180, 110, 255 } : Color{ 200, 52, 56, 255 };
        c = Color{ (unsigned char)(c.r * l / 255), (unsigned char)(c.g * l / 255), (unsigned char)(c.b * l / 255), 255 };
        DrawRectangle(hx - camX - 1, hy - camY - 1, 3, 3, c);
    }
}