#pragma once
#include <algorithm>
#include "WorldGrid.h"
#include "../external/FastNoiseLite.h"
#include <cstdint>

// Hash déterministe : même (x, y, seed) => même résultat, toujours
inline uint32_t hashCell(int x, int y, int seed)
{
    uint32_t h = (uint32_t)x * 374761393u
        + (uint32_t)y * 668265263u
        + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Génère le terrain complet à partir d'un seed
inline void generateWorld(WorldGrid& world, int seed)
{
    // --- Bruit du relief de surface ---
    FastNoiseLite surfaceNoise(seed);
    surfaceNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    surfaceNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    surfaceNoise.SetFractalOctaves(4);
    surfaceNoise.SetFrequency(0.004f);

    // --- Bruit de la limite humus -> argile ---
    FastNoiseLite clayNoise(seed + 1);
    clayNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    clayNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    clayNoise.SetFractalOctaves(3);
    clayNoise.SetFrequency(0.008f);

    // --- Bruit de la limite argile -> roche ---
    FastNoiseLite rockNoise(seed + 2);
    rockNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    rockNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    rockNoise.SetFractalOctaves(3);
    rockNoise.SetFrequency(0.006f);

    // --- Bruit 2D des grottes ---
    FastNoiseLite caveNoise(seed + 3);
    caveNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    caveNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    caveNoise.SetFractalOctaves(2);
    caveNoise.SetFrequency(0.012f);

    // --- Bruit 2D des plaques de texture ---
    FastNoiseLite patchNoise(seed + 4);
    patchNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    patchNoise.SetFrequency(0.08f);

    for (int x = 0; x < world.width(); ++x)
    {
        // Hauteur de la surface pour cette colonne
        float n = surfaceNoise.GetNoise((float)x, 0.0f);          // -1..1
        int surfaceY = std::clamp(82 + (int)(n * 12.0f), 70, 95);

        // Limites des couches pour cette colonne
        int clayY = 170 + (int)(clayNoise.GetNoise((float)x, 0.0f) * 12.0f);
        clayY = std::max(clayY, surfaceY + 25);   // au moins 25 cellules d'humus

        int rockY = 260 + (int)(rockNoise.GetNoise((float)x, 0.0f) * 15.0f);

        for (int y = 0; y < world.height(); ++y)
        {
            Cell& c = world.at(x, y);
            if (y < surfaceY) c.type = CellType::Sky;
            else if (y < clayY)    c.type = CellType::TopSoil;
            else if (y < rockY)    c.type = CellType::Clay;
            else
            {
                // Grotte si le bruit 2D dépasse le seuil (et pas collée à l'argile)
                float cave = caveNoise.GetNoise((float)x, (float)y * 1.6f);
                if (cave > 0.6f && y > rockY + 4) c.type = CellType::Cave;
                else                               c.type = CellType::Rock;
            }
            // Texture : seulement pour les cellules solides
            c.shade = 0;
            if (c.type == CellType::TopSoil || c.type == CellType::Clay || c.type == CellType::Rock)
            {
                if (patchNoise.GetNoise((float)x, (float)y) > 0.3f) c.shade = 1; // plaque

                uint32_t h = hashCell(x, y, seed);
                if (h % 14 == 0) c.shade = 2;  // grain sombre
                else if (h % 16 == 1) c.shade = 3;  // grain clair
            }
        }
    }
}