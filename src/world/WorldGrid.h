#pragma once
#include <cstdint>
#include <vector>

// Types de terrain (1 octet chacun)
enum class CellType : uint8_t
{
    Sky,        // air libre au-dessus du sol
    TunnelAir,  // galerie creusée
    Cave,       // cavité naturelle (grotte)
    TopSoil,    // litière / humus : très facile à creuser
    Soil,       // terre meuble : le cœur du nid
    Sand,       // sable / gravier : rapide, laisse passer l'eau
    Clay,       // argile : lente, imperméable
    DeepClay,   // argile profonde : très lente
    Stone,      // bloc de pierre : infranchissable
    Rock,       // roche : nécessite une évolution
    Bedrock     // roche mère : fond de la carte, infranchissable
};

// Coût pour creuser un type de cellule (-1 = impossible)
inline int digCostOf(CellType t)
{
    switch (t)
    {
    case CellType::Sand:     return 6;    // sable : le plus rapide
    case CellType::TopSoil:  return 8;    // humus
    case CellType::Soil:     return 10;   // terre meuble
    case CellType::Clay:     return 30;   // argile
    case CellType::DeepClay: return 45;   // argile profonde
    default:                 return -1;   // pierre, roche, roche mère, air...
    }
}

inline bool isDiggable(CellType t) { return digCostOf(t) > 0; }

// Une cellule de la carte
struct Cell
{
    CellType type = CellType::Sky;
    uint8_t  water = 0;  // quantité d'eau 0..255 (servira plus tard)
    uint8_t  digOrder = 0;  // 1 = marquée à creuser par le joueur
    uint8_t  shade = 0;  // petite variation de couleur pour le rendu
};

class WorldGrid
{
public:
    WorldGrid(int width, int height)
        : m_width(width), m_height(height), m_cells(width* height)
    {
    }

    int width()  const { return m_width; }
    int height() const { return m_height; }

    bool inBounds(int x, int y) const
    {
        return x >= 0 && x < m_width && y >= 0 && y < m_height;
    }

    Cell& at(int x, int y) { return m_cells[index(x, y)]; }
    const Cell& at(int x, int y) const { return m_cells[index(x, y)]; }

private:
    int index(int x, int y) const { return y * m_width + x; }

    int m_width;
    int m_height;
    std::vector<Cell> m_cells;
};