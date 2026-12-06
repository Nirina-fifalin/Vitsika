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
    Cistern,         // Citerne
    Entrance,        // Entrée : seul bâtiment relié à la surface
    FoundingChamber // Loge de fondation (départ de la partie, non constructible)
};

// Gabarit d'une salle : '#' = à creuser, 'E' = entrée, '.' = rien
struct RoomTemplate
{
    RoomType                 type;
    const char* name;
    int                      maxCount;   // nombre maximum sur la carte (-1 = illimité)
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

// Génère une demi-ellipse de w x h cellules.
//   bowl = false : DÔME    (sol plat en bas, plafond arrondi)
//   bowl = true  : CUVETTE (haut plat, fond arrondi)
inline std::vector<std::string> makeEllipseShape(int w, int h, bool bowl)
{
    std::vector<std::string> rows(h, std::string(w, '.'));

    const float rx = w / 2.0f;                       // demi-largeur
    const float ry = (float)h;                       // hauteur complète = demi-ellipse
    const float cx = (w - 1) / 2.0f;                 // centre horizontal
    const float cy = bowl ? -0.5f : (h - 0.5f);      // centre posé en haut ou en bas

    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            float nx = (x - cx) / rx;
            float ny = (y - cy) / ry;
            if (nx * nx + ny * ny <= 1.0f) rows[y][x] = '#';
        }

    // Entrée : la cellule la plus haute de la colonne centrale
    const int mid = w / 2;
    for (int y = 0; y < h; ++y)
        if (rows[y][mid] == '#') { rows[y][mid] = 'E'; break; }

    return rows;
}

// Entonnoir d'entrée : une cuvette dont le point de raccordement 'E' est EN BAS
// (le couloir descend vers la colonie)
inline std::vector<std::string> makeEntranceShape(int w, int h)
{
    std::vector<std::string> rows = makeEllipseShape(w, h, true);
    const int mid = w / 2;

    // Retirer le 'E' placé en haut par makeEllipseShape
    for (std::string& r : rows)
        for (char& c : r)
            if (c == 'E') c = '#';

    // Placer 'E' sur la cellule la plus basse de la colonne centrale
    for (int y = h - 1; y >= 0; --y)
        if (rows[y][mid] == '#') { rows[y][mid] = 'E'; break; }

    return rows;
}

// Liste de tous les gabarits (créée une seule fois)
inline const std::vector<RoomTemplate>& roomTemplates()
{
    static const std::vector<RoomTemplate> templates =
    {
        //  type                     nom               max   forme (largeur, hauteur, cuvette ?)
        { RoomType::RoyalChamber,    "Chambre royale",    1,  makeEllipseShape(60, 24, false) },
        { RoomType::Granary,         "Grenier",          -1,  makeEllipseShape(48, 20, false) },
        { RoomType::Brood,           "Couvain",          -1,  makeEllipseShape(36, 18, false) },
        { RoomType::Cistern,         "Citerne",          -1,  makeEllipseShape(30, 24, true)  },
        { RoomType::Entrance,        "Entree",           -1,  makeEntranceShape(15, 10)       },
        { RoomType::FoundingChamber, "Loge de fondation", 0,  makeEllipseShape(48, 18, false) },
    };
    return templates;
}

// Retrouve le gabarit d'un type de salle
inline const RoomTemplate& templateOf(RoomType type)
{
    for (const RoomTemplate& t : roomTemplates())
        if (t.type == type) return t;
    return roomTemplates()[0];   // ne devrait jamais arriver
}