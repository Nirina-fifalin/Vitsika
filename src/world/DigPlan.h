#pragma once
#include <algorithm>
#include <climits>
#include <queue>
#include <unordered_map>
#include <vector>
#include "world/WorldGrid.h"

// Galerie souterraine (pas le ciel)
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

// Ordre de creusement : chaque cellule prévue reçoit un "rang" = sa distance
// (à travers le plan) depuis le réseau déjà creusé. On creuse par vagues, du
// rang le plus petit au plus grand : la zone creusée grandit d'un seul bloc
// depuis l'entrée, et il ne peut plus rester d'îlot de terre flottant.
struct DigPlan
{
    std::unordered_map<int, int> rank;   // index de cellule -> rang
    int minFrontRank = INT_MAX;          // plus petit rang parmi les fronts actuels

    int rankOf(int idx) const
    {
        auto it = rank.find(idx);
        return it == rank.end() ? INT_MAX : it->second;
    }

    // À appeler après chaque pose de salle : recalcule tous les rangs
    void recompute(const WorldGrid& world)
    {
        rank.clear();
        const int W = world.width();
        std::queue<int> q;

        // Départ de la vague : les fronts actuels (rang 0)
        for (int y = 0; y < world.height(); ++y)
            for (int x = 0; x < W; ++x)
                if (world.at(x, y).digOrder != 0 && isDigFront(world, x, y))
                {
                    rank[y * W + x] = 0;
                    q.push(y * W + x);
                }

        // Propagation à travers les cellules prévues (4 directions)
        const int dx[4] = { 1, -1, 0,  0 };
        const int dy[4] = { 0,  0, 1, -1 };
        while (!q.empty())
        {
            int i = q.front();
            q.pop();
            int x = i % W, y = i / W;
            int r = rank[i];
            for (int d = 0; d < 4; ++d)
            {
                int nx = x + dx[d], ny = y + dy[d];
                if (!world.inBounds(nx, ny) || world.at(nx, ny).digOrder == 0) continue;
                int ni = ny * W + nx;
                if (rank.count(ni)) continue;
                rank[ni] = r + 1;
                q.push(ni);
            }
        }
        updateMinFront(world);
    }

    // À appeler quand des cellules ont été creusées : oublie les cellules
    // creusées et retrouve le plus petit rang parmi les fronts
    void updateMinFront(const WorldGrid& world)
    {
        minFrontRank = INT_MAX;
        const int W = world.width();
        for (auto it = rank.begin(); it != rank.end(); )
        {
            int x = it->first % W, y = it->first / W;
            if (world.at(x, y).digOrder == 0) { it = rank.erase(it); continue; }
            if (isDigFront(world, x, y)) minFrontRank = std::min(minFrontRank, it->second);
            ++it;
        }
    }

    bool hasWork() const { return minFrontRank != INT_MAX; }
};
