#pragma once
#include "raylib.h"
#include <cmath>
#include <cstdint>
#include <vector>

// Décor de la surface vu à hauteur de fourmi : un ciel, et derrière le terrain,
// plusieurs couches de hautes herbes qui défilent plus lentement que le terrain
// (parallaxe) pour donner de la profondeur. Ce n'est qu'un décor : on n'y marche pas.

struct GrassLayer
{
    float parallax;   // vitesse de défilement (1 = comme le terrain, 0 = immobile)
    int   spacing;    // écart moyen entre deux brins (cellules)
    int   minH, maxH; // hauteur des brins (cellules)
    Color color;      // couleur (plus pâle et bleutée au loin)
    uint32_t seed;
};

inline uint32_t grassHash(int i, uint32_t seed)
{
    uint32_t h = (uint32_t)i * 374761393u + seed * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Un brin d'herbe : une lame effilée, légèrement courbée, qui ondule au vent
inline void drawBlade(float baseX, float baseY, float height, float width, float lean, Color c)
{
    const int SEG = 5;
    float px = baseX, py = baseY, pw = width;
    for (int s = 1; s <= SEG; ++s)
    {
        float t  = (float)s / SEG;
        float x  = baseX + lean * t * t;          // courbure : la pointe penche plus que la base
        float y  = baseY - height * t;
        float w  = width * (1.0f - t);            // s'effile jusqu'à la pointe
        Vector2 a{ px - pw / 2, py }, b{ px + pw / 2, py };
        Vector2 d{ x - w / 2, y },   e{ x + w / 2, y };
        // Ordre des sommets attendu par raylib (sinon le triangle est invisible)
        DrawTriangle(a, b, e, c);
        DrawTriangle(a, e, d, c);
        px = x; py = y; pw = w;
    }
}

// camX, camY : coin haut-gauche de la vue ; surfaceY[x] : hauteur du sol par colonne
inline void drawBackground(int camX, int camY, int viewW, int viewH,
                           const std::vector<int>& surfaceY, float time)
{
    // Ciel : dégradé, plus pâle vers l'horizon
    DrawRectangleGradientV(0, 0, viewW, viewH, Color{ 112, 172, 214, 255 }, Color{ 176, 214, 230, 255 });

    static const GrassLayer layers[3] =
    {
        { 0.35f, 5,  70, 150, Color{ 112, 150, 140, 255 }, 11u },   // lointaine : pâle, bleutée
        { 0.60f, 4,  55, 120, Color{  78, 128,  86, 255 }, 23u },   // intermédiaire
        { 0.85f, 3,  40,  95, Color{  56, 112,  52, 255 }, 37u },   // proche : verte, sombre
    };

    const int W = (int)surfaceY.size();
    for (const GrassLayer& L : layers)
    {
        // Les brins sont rangés dans l'espace de la couche, qui défile moins vite
        float offset = camX * L.parallax;
        int first = (int)std::floor((offset - 40) / L.spacing);
        int last  = (int)std::ceil((offset + viewW + 40) / L.spacing);

        for (int i = first; i <= last; ++i)
        {
            uint32_t h = grassHash(i, L.seed);
            float sx = i * L.spacing - offset + (float)(h % L.spacing);   // position à l'écran
            int   wx = (int)sx + camX;                                    // colonne du terrain dessous
            if (wx < 0 || wx >= W) continue;

            float height = (float)(L.minH + (int)((h >> 8) % (uint32_t)(L.maxH - L.minH)));
            float width  = 2.0f + (float)((h >> 16) % 3);
            float lean   = (float)((int)((h >> 20) % 31) - 15);           // penche de -15 à +15
            float sway   = std::sin(time * 1.3f + (float)(h % 628) / 100.0f) * 3.0f;   // vent
            float baseY  = (float)(surfaceY[wx] - camY) + 2.0f;          // posé sur le sol

            if (baseY - height > viewH || baseY < -10) continue;          // hors de l'écran
            drawBlade(sx, baseY, height, width, lean + sway, L.color);
        }
    }
}
