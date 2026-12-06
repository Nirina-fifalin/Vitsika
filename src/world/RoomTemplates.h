#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Types de salles du nid
enum class RoomType : uint8_t
{
    RoyalChamber,   // Chambre royale
    Granary,        // Grenier
    Brood,          // Couvain
    Cistern         // Citerne
};

// Gabarit d'une salle : '#' = à creuser, 'E' = entrée, '.' = rien
struct RoomTemplate
{
    RoomType                 type;
    const char* name;
    int                      maxCount;
    std::vector<std::string> shape;

    int width()  const { return (int)shape[0].size(); }
    int height() const { return (int)shape.size(); }
    // Trouve la position de l'entrée 'E' dans le gabarit
    bool findEntrance(int& ex, int& ey) const
    {
        for (int y = 0; y < height(); ++y)
            for (int x = 0; x < width(); ++x)
                if (shape[y][x] == 'E') { ex = x; ey = y; return true; }
        return false;
    }
};

// Liste de tous les gabarits (créée une seule fois)
inline const std::vector<RoomTemplate>& roomTemplates()
{
    static const std::vector<RoomTemplate> templates =
    {
        { RoomType::RoyalChamber, "Chambre royale", 1, {
            "........#E##........",
            ".....##########.....",
            "..################..",
            ".##################.",
            "####################",
            "####################",
            ".##################.",
            "...##############...",
        }},
        { RoomType::Granary, "Grenier", -1, {
            "....####E###....",
            "..############..",
            ".##############.",
            "################",
            "################",
            ".##############.",
            "..############..",
        }},
        { RoomType::Brood, "Couvain", -1, {
            "...###E##...",
            ".##########.",
            "############",
            "############",
            ".##########.",
            "...######...",
        }},
        { RoomType::Cistern, "Citerne", -1, {
            "....E#....",
            "...####...",
            ".########.",
            "##########",
            "##########",
            "##########",
            ".########.",
            "..######..",
        }},
    };
    return templates;
}