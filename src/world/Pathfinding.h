#pragma once
#include <climits>
#include <functional>
#include <queue>
#include <utility>
#include <vector>
#include "world/WorldGrid.h"

constexpr int PATH_BLOCK = 3;   // taille d'un bloc de la grille simplifiée
constexpr int CORRIDOR_RADIUS = 3;   // couloir de 2*3+1 = 7 cellules de large

// Cellule où un couloir peut se raccorder au réseau de la colonie.
// Le ciel n'en fait PAS partie : seule l'Entrée s'ouvre sur la surface.
inline bool isCorridorGoal(const Cell& c)
{
    return c.type == CellType::TunnelAir  // une galerie déjà creusée (ex. la loge)
        || c.digOrder != 0;               // une salle ou un couloir déjà prévu
}

// Un bloc est une destination si l'une de ses 9 cellules en est une
inline bool blockIsGoal(const WorldGrid& world, int bx, int by)
{
    for (int dy = 0; dy < PATH_BLOCK; ++dy)
        for (int dx = 0; dx < PATH_BLOCK; ++dx)
        {
            int x = bx * PATH_BLOCK + dx;
            int y = by * PATH_BLOCK + dy;
            if (world.inBounds(x, y) && isCorridorGoal(world.at(x, y))) return true;
        }
    return false;
}

// Coût d'un bloc = coût de sa cellule centrale (-1 = infranchissable)
inline int blockCost(const WorldGrid& world, int bx, int by)
{
    int x = bx * PATH_BLOCK + PATH_BLOCK / 2;
    int y = by * PATH_BLOCK + PATH_BLOCK / 2;
    if (!world.inBounds(x, y)) return -1;
    return digCostOf(world.at(x, y).type);
}

// Dijkstra sur la grille de blocs, du point (startX, startY) vers le réseau.
// Renvoie les index (dans la VRAIE grille) des centres des blocs du chemin.
inline std::vector<int> findCorridor(const WorldGrid& world, int startX, int startY)
{
    const int BW = world.width() / PATH_BLOCK;
    const int BH = world.height() / PATH_BLOCK;

    std::vector<int> dist(BW * BH, INT_MAX);
    std::vector<int> parent(BW * BH, -1);

    using Node = std::pair<int, int>;   // (coût, index du bloc)
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    const int start = (startY / PATH_BLOCK) * BW + (startX / PATH_BLOCK);
    dist[start] = 0;
    open.push({ 0, start });

    const int dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
    const int dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };
    const int step[8] = { 10, 10, 10, 10, 14, 14, 14, 14 };

    int expanded = 0;
    const int MAX_EXPANDED = 200000;   // sécurité : on abandonne au-delà

    while (!open.empty())
    {
        auto [d, idx] = open.top();
        open.pop();
        if (d > dist[idx]) continue;
        if (++expanded > MAX_EXPANDED) return {};

        int bx = idx % BW;
        int by = idx / BW;

        // Destination atteinte : on reconstruit le chemin en cellules réelles
        if (idx != start && blockIsGoal(world, bx, by))
        {
            std::vector<int> path;
            for (int i = idx; i != -1; i = parent[i])
            {
                int cx = (i % BW) * PATH_BLOCK + PATH_BLOCK / 2;
                int cy = (i / BW) * PATH_BLOCK + PATH_BLOCK / 2;
                path.push_back(cy * world.width() + cx);
            }
            return path;
        }

        for (int i = 0; i < 8; ++i)
        {
            int nbx = bx + dx[i];
            int nby = by + dy[i];
            if (nbx < 0 || nby < 0 || nbx >= BW || nby >= BH) continue;

            int cost = blockIsGoal(world, nbx, nby) ? 0 : blockCost(world, nbx, nby);
            if (cost < 0) continue;

            int nIdx = nby * BW + nbx;
            int nd = d + cost * step[i] / 10;
            if (nd < dist[nIdx])
            {
                dist[nIdx] = nd;
                parent[nIdx] = idx;
                open.push({ nd, nIdx });
            }
        }
    }
    return {};   // aucun chemin trouvé
}

// Marque le couloir à creuser : carré de 9x9 autour de chaque point du chemin
inline void markCorridor(WorldGrid& world, const std::vector<int>& path, uint8_t site = 1)
{
    const int W = world.width();
    for (int idx : path)
    {
        int x = idx % W;
        int y = idx / W;
        for (int oy = -CORRIDOR_RADIUS; oy <= CORRIDOR_RADIUS; ++oy)
            for (int ox = -CORRIDOR_RADIUS; ox <= CORRIDOR_RADIUS; ++ox)
            {
                int cx = x + ox;
                int cy = y + oy;
                if (!world.inBounds(cx, cy)) continue;
                Cell& c = world.at(cx, cy);
                if (isDiggable(c.type) && c.digOrder == 0) c.digOrder = site;   // déjà prévue : on la laisse à son chantier
            }
    }
}