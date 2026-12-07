#pragma once
#include <climits>

// Ressources et connaissances partagées par toute la colonie
struct Colony
{
    float food = 0.0f;        // réserves de nourriture (portions)

    // Surface déjà explorée : de exploredMinX à exploredMaxX (colonnes)
    int exploredMinX = INT_MAX;
    int exploredMaxX = INT_MIN;

    // Plus tard : eau, biomasse, capacité des greniers...
};
