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
// Génère le terrain complet à partir d'un seed
inline void generateWorld(WorldGrid& world, int seed)
{
    // Petite fabrique pour configurer un bruit en une ligne
    auto makeNoise = [seed](int offset, float frequency, int octaves)
        {
            FastNoiseLite n(seed + offset);
            n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
            if (octaves > 1)
            {
                n.SetFractalType(FastNoiseLite::FractalType_FBm);
                n.SetFractalOctaves(octaves);
            }
            n.SetFrequency(frequency);
            return n;
        };

    // --- Bruits 1D : limites des couches (lus avec y = 0) ---
    FastNoiseLite surfaceNoise = makeNoise(0, 0.0013f, 4);
    FastNoiseLite humusNoise = makeNoise(1, 0.006f, 2);
    FastNoiseLite clayNoise = makeNoise(2, 0.0025f, 3);
    FastNoiseLite deepClayNoise = makeNoise(3, 0.002f, 3);
    FastNoiseLite rockNoise = makeNoise(4, 0.002f, 3);
    FastNoiseLite bedrockNoise = makeNoise(5, 0.004f, 2);

    // --- Bruits 2D : poches et détails ---
    FastNoiseLite sandNoise = makeNoise(6, 0.008f, 2);  // poches de sable
    FastNoiseLite stoneNoise = makeNoise(7, 0.02f, 1);  // blocs de pierre
    FastNoiseLite caveNoise = makeNoise(8, 0.004f, 2);  // grottes
    FastNoiseLite patchNoise = makeNoise(9, 0.027f, 1);  // plaques de texture

    for (int x = 0; x < world.width(); ++x)
    {
        float fx = (float)x;

        // Limites des couches pour cette colonne
        int surfaceY = std::clamp(200 + (int)(surfaceNoise.GetNoise(fx, 0.0f) * 36.0f), 150, 250);
        int humusEnd = surfaceY + 90 + (int)(humusNoise.GetNoise(fx, 0.0f) * 20.0f);
        int clayY = std::max(600 + (int)(clayNoise.GetNoise(fx, 0.0f) * 36.0f), humusEnd + 60);
        int deepClayY = 975 + (int)(deepClayNoise.GetNoise(fx, 0.0f) * 40.0f);
        int rockY = 1350 + (int)(rockNoise.GetNoise(fx, 0.0f) * 45.0f);
        int bedrockY = 1650 + (int)(bedrockNoise.GetNoise(fx, 0.0f) * 30.0f);

        for (int y = 0; y < world.height(); ++y)
        {
            float fy = (float)y;
            Cell& c = world.at(x, y);

            if (y < surfaceY)
            {
                c.type = CellType::Sky;
            }
            else if (y < humusEnd)
            {
                c.type = CellType::TopSoil;
            }
            else if (y < clayY)
            {
                // Terre meuble, avec des poches de sable en profondeur
                c.type = CellType::Soil;
                if (y > 380 && sandNoise.GetNoise(fx, fy * 1.8f) > 0.45f)
                    c.type = CellType::Sand;
            }
            else if (y < deepClayY)
            {
                c.type = CellType::Clay;
            }
            else if (y < rockY)
            {
                // Argile profonde, avec des blocs de pierre
                c.type = CellType::DeepClay;
                if (stoneNoise.GetNoise(fx, fy) > 0.7f)
                    c.type = CellType::Stone;
            }
            else if (y < bedrockY)
            {
                // Roche, avec des grottes (pas collées à l'argile)
                c.type = CellType::Rock;
                if (y > rockY + 12 && caveNoise.GetNoise(fx, fy * 1.6f) > 0.6f)
                    c.type = CellType::Cave;
            }
            else
            {
                c.type = CellType::Bedrock;
            }

            // Paroi de fond : la matière elle-même (les grottes sont creusées dans la roche)
            c.wall = (c.type == CellType::Cave) ? CellType::Rock : c.type;

            // Texture : seulement pour les cellules solides
            c.shade = 0;
            if (c.type != CellType::Sky)
            {
                if (patchNoise.GetNoise(fx, fy) > 0.3f) c.shade = 1;   // plaque

                uint32_t h = hashCell(x, y, seed);
                if (h % 10 == 0) c.shade = 2;  // grain sombre
                else if (h % 16 == 1) c.shade = 3;  // grain clair
            }
        }
    }
}