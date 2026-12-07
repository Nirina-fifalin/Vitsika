#pragma once
#include <algorithm>
#include <array>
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

constexpr int MAX_SITES       = 256;   // digOrder (1 octet) = numéro du chantier, 0 = rien
constexpr int CELLS_PER_WORKER = 400;  // envergure : 1 ouvrière pour 400 cellules
constexpr int MAX_SITE_WORKERS = 4;    // pas plus de 4 ouvrières sur un même chantier

// Plan de creusement.
// - Chaque bâtiment posé est un CHANTIER : ses cellules ont digOrder = numéro du chantier.
// - Chaque cellule prévue a un RANG = distance (à travers le plan) depuis le réseau creusé.
//   On creuse par vagues, rang par rang : pas d'îlot de terre flottant.
// - Chaque chantier a sa propre vague : deux tunnels avancent indépendamment.
struct DigPlan
{
    std::unordered_map<int, int> rank;              // index de cellule -> rang
    std::array<int, MAX_SITES> minFrontRank{};      // plus petit rang parmi les fronts, par chantier
    std::array<int, MAX_SITES> remaining{};         // cellules restantes, par chantier
    int lastSite = 0;

    int rankOf(int idx) const
    {
        auto it = rank.find(idx);
        return it == rank.end() ? INT_MAX : it->second;
    }

    // Numéro libre pour un nouveau chantier
    int newSiteId()
    {
        for (int k = 1; k < MAX_SITES; ++k)
        {
            int id = (lastSite + k - 1) % (MAX_SITES - 1) + 1;
            if (remaining[id] == 0) { lastSite = id; return id; }
        }
        return 1;
    }

    // Ouvrières souhaitées pour un chantier, selon son envergure
    int need(int site) const
    {
        if (site <= 0 || remaining[site] == 0) return 0;
        int n = (remaining[site] + CELLS_PER_WORKER - 1) / CELLS_PER_WORKER;
        return std::clamp(n, 1, MAX_SITE_WORKERS);
    }

    bool hasWork() const
    {
        for (int s = 1; s < MAX_SITES; ++s)
            if (remaining[s] > 0) return true;
        return false;
    }

    // À appeler après chaque pose de bâtiment : recalcule tous les rangs
    void recompute(const WorldGrid& world)
    {
        rank.clear();
        const int W = world.width();
        std::queue<int> q;

        // Départ de la vague : les fronts actuels (rang 0)
        for (int y = 0; y < world.height(); ++y)
            for (int x = 0; x < W; ++x)
                if (world.at(x, y).digOrder != 0)
                {
                    rank[y * W + x] = INT_MAX;          // cellule connue, rang à calculer
                    if (isDigFront(world, x, y)) { rank[y * W + x] = 0; q.push(y * W + x); }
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
                if (rank[ni] <= r + 1) continue;
                rank[ni] = r + 1;
                q.push(ni);
            }
        }
        updateStats(world);
    }

    // À appeler quand des cellules ont été creusées : oublie les cellules creusées,
    // recompte chaque chantier et retrouve le plus petit rang de ses fronts
    void updateStats(const WorldGrid& world)
    {
        minFrontRank.fill(INT_MAX);
        remaining.fill(0);
        const int W = world.width();
        for (auto it = rank.begin(); it != rank.end(); )
        {
            int x = it->first % W, y = it->first / W;
            int site = world.at(x, y).digOrder;
            if (site == 0) { it = rank.erase(it); continue; }
            ++remaining[site];
            if (isDigFront(world, x, y))
                minFrontRank[site] = std::min(minFrontRank[site], it->second);
            ++it;
        }
    }
};
