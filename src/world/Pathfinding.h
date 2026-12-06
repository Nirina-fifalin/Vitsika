#pragma once
#include <climits>
#include <functional>
#include <queue>
#include <utility>
#include <vector>
#include "world/WorldGrid.h"

// Coût pour creuser une cellule (-1 = infranchissable)
inline int digCost(const Cell& c)
{
    switch (c.type)
    {
    case CellType::TopSoil: return 10;
    case CellType::Clay:    return 30;
    default:                return -1;   // roche, grotte...
    }
}

// Cellule où le couloir peut se raccorder au réseau existant
inline bool isCorridorGoal(const Cell& c)
{
    return c.type == CellType::Sky        // la surface
        || c.type == CellType::TunnelAir  // une galerie déjà creusée
        || c.digOrder != 0;               // une salle ou un couloir déjà prévu
}

// Dijkstra : chemin le moins coûteux de (startX, startY) vers le réseau.
// Renvoie la liste des index de cellules du chemin (vide si aucun chemin).
inline std::vector<int> findCorridor(const WorldGrid& world, int startX, int startY)
{
    const int W = world.width();
    const int H = world.height();

    std::vector<int> dist(W * H, INT_MAX);   // coût minimal connu pour chaque cellule
    std::vector<int> parent(W * H, -1);      // d'où on vient pour l'atteindre

    // File de priorité : la paire (coût, index) au plus petit coût sort en premier
    using Node = std::pair<int, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    const int start = startY * W + startX;
    dist[start] = 0;
    open.push({ 0, start });

    // 8 directions : 4 droites (x10) puis 4 diagonales (x14)
    const int dx[8] = { 1, -1, 0,  0, 1,  1, -1, -1 };
    const int dy[8] = { 0,  0, 1, -1, 1, -1,  1, -1 };
    const int step[8] = { 10, 10, 10, 10, 14, 14, 14, 14 };

    while (!open.empty())
    {
        auto [d, idx] = open.top();
        open.pop();
        if (d > dist[idx]) continue;   // ancienne entrée, déjà améliorée

        int x = idx % W;
        int y = idx / W;

        // Destination atteinte : on reconstruit le chemin en remontant les parents
        if (idx != start && isCorridorGoal(world.at(x, y)))
        {
            std::vector<int> path;
            for (int i = idx; i != -1; i = parent[i]) path.push_back(i);
            return path;
        }

        for (int i = 0; i < 8; ++i)
        {
            int nx = x + dx[i];
            int ny = y + dy[i];
            if (!world.inBounds(nx, ny)) continue;

            const Cell& n = world.at(nx, ny);
            int cost = isCorridorGoal(n) ? 0 : digCost(n);
            if (cost < 0) continue;    // infranchissable

            int nIdx = ny * W + nx;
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

// Marque le couloir à creuser, élargi à 3 cellules
inline void markCorridor(WorldGrid& world, const std::vector<int>& path)
{
    const int W = world.width();
    for (int idx : path)
    {
        int x = idx % W;
        int y = idx / W;
        for (int oy = -1; oy <= 1; ++oy)
            for (int ox = -1; ox <= 1; ++ox)
            {
                int cx = x + ox;
                int cy = y + oy;
                if (!world.inBounds(cx, cy)) continue;
                Cell& c = world.at(cx, cy);
                if (c.type == CellType::TopSoil || c.type == CellType::Clay)
                    c.digOrder = 1;
            }
    }
}