#pragma once
#include <climits>

#include <vector>

// Castes que la Reine peut pondre : seuls les coûts et les rôles diffèrent
enum class Caste { Worker, Nurse, Scout, Soldier };

struct CasteInfo
{
    const char* name;   // nom affiché
    const char* role;   // description courte
    float       cost;   // nourriture consommée par l'œuf
};

inline const CasteInfo& casteInfo(Caste c)
{
    static const CasteInfo infos[] =
    {
        { "Ouvriere",     "creuse et recolte",              10.0f },
        { "Nourrice",     "soigne le couvain et la lumiere", 15.0f },
        { "Exploratrice", "trouve la nourriture au loin",    15.0f },
        { "Soldat",       "defend la colonie",               25.0f },
    };
    return infos[(int)c];
}
constexpr int CASTE_COUNT = 4;

constexpr int   BASE_POPULATION = 5;     // places de départ (loge + Chambre royale)
constexpr int   POP_PER_BROOD   = 5;     // places ajoutées par Couvain terminé
constexpr float LAY_RESERVE     = 20.0f; // réserve toujours gardée pour la Reine
constexpr int   MAX_LAY_QUEUE   = 5;     // œufs commandés à l'avance au plus
constexpr float BASE_FOOD_CAP   = 50.0f;  // stock sans Grenier (dans la chambre de la Reine)
constexpr float GRANARY_CAP     = 150.0f; // stock ajouté par Grenier terminé

// Ressources et connaissances partagées par toute la colonie
struct Colony
{
    float food = 0.0f;        // réserves de nourriture (portions)
    float time = 0.0f;        // horloge de la partie (secondes)

    // Surface déjà explorée : de exploredMinX à exploredMaxX (colonnes)
    int exploredMinX = INT_MAX;
    int exploredMaxX = INT_MIN;

    std::vector<Caste> layQueue;         // œufs commandés par le joueur, dans l'ordre
    int     popCap  = BASE_POPULATION;   // population maximale (selon les salles)
    float   foodCap = BASE_FOOD_CAP;     // stock maximal de nourriture (selon les Greniers)
    bool    hasDepot = false;            // un Grenier reçoit les récoltes
    int     depotX = 0, depotY = 0;      // sol du Grenier où l'on dépose

    // Plus tard : eau, biomasse, capacité des greniers...
};
