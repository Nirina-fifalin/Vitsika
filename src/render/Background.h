#pragma once
#include "raylib.h"
#include <algorithm>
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

// Tampon d'image de la taille de la vue : les herbes y sont dessinées pixel par pixel
// sur le processeur, puis envoyées en UNE seule texture (au lieu de dizaines de
// milliers de petits rectangles, qui faisaient chuter les FPS en surface).
struct BackgroundBuffer
{
    int w = 0, h = 0;
    std::vector<Color> px;
    Texture2D tex{};

    void resize(int nw, int nh)
    {
        if (nw == w && nh == h) return;
        if (tex.id != 0) UnloadTexture(tex);
        w = nw;  h = nh;
        px.assign((size_t)w * h, BLANK);
        Image img = GenImageColor(w, h, BLANK);
        tex = LoadTextureFromImage(img);
        UnloadImage(img);
        SetTextureFilter(tex, TEXTURE_FILTER_POINT);
    }
    void put(int x, int y, Color c)
    {
        if (x >= 0 && y >= 0 && x < w && y < h) px[(size_t)y * w + x] = c;
    }
};

inline BackgroundBuffer& backgroundBuffer()
{
    static BackgroundBuffer buf;
    return buf;
}

// Un brin d'herbe façon pixel art : dessiné rangée par rangée, jamais plus fin
// qu'un pixel (pas de pointe fragmentée), avec un liseré sombre pour le volume
inline void drawBlade(BackgroundBuffer& buf, float baseX, float baseY, float height, float width, float lean, Color c)
{
    const Color dark{ (unsigned char)(c.r * 0.75f), (unsigned char)(c.g * 0.75f), (unsigned char)(c.b * 0.75f), 255 };
    const int rows = (int)height;
    for (int k = 0; k < rows; ++k)
    {
        int y = (int)baseY - k;
        if (y < 0) break;                                    // au-dessus de la vue
        if (y >= buf.h) continue;                            // sous la vue
        float t  = (float)k / rows;
        float cx = baseX + lean * t * t;                     // courbure : la pointe penche plus
        int   w  = std::max(1, (int)std::lround(width * (1.0f - t)));
        int   x0 = (int)std::lround(cx - w / 2.0f);
        for (int i = 0; i < w; ++i) buf.put(x0 + i, y, (i == 0 && w >= 2) ? dark : c);   // liseré à gauche
    }
}

// camX, camY : coin haut-gauche de la vue ; surfaceY[x] : hauteur du sol par colonne
inline void drawBackground(int camX, int camY, int viewW, int viewH,
                           const std::vector<int>& surfaceY, float time)
{
    // Rien à dessiner si toute la vue est sous terre
    const int W = (int)surfaceY.size();
    bool skyVisible = false;
    for (int x = std::max(0, camX); x < std::min(W, camX + viewW) && !skyVisible; ++x)
        skyVisible = surfaceY[x] > camY;
    if (!skyVisible) return;

    BackgroundBuffer& buf = backgroundBuffer();
    buf.resize(viewW, viewH);

    // Ciel : dégradé, plus pâle vers l'horizon
    const Color top{ 112, 172, 214, 255 }, bottom{ 176, 214, 230, 255 };
    for (int y = 0; y < viewH; ++y)
    {
        float t = (float)y / std::max(1, viewH - 1);
        Color c{ (unsigned char)(top.r + (bottom.r - top.r) * t), (unsigned char)(top.g + (bottom.g - top.g) * t),
                 (unsigned char)(top.b + (bottom.b - top.b) * t), 255 };
        std::fill(buf.px.begin() + (size_t)y * viewW, buf.px.begin() + (size_t)(y + 1) * viewW, c);
    }

    static const GrassLayer layers[3] =
    {
        { 0.35f, 5,  70, 150, Color{ 112, 150, 140, 255 }, 11u },   // lointaine : pâle, bleutée
        { 0.60f, 4,  55, 120, Color{  78, 128,  86, 255 }, 23u },   // intermédiaire
        { 0.85f, 3,  40,  95, Color{  56, 112,  52, 255 }, 37u },   // proche : verte, sombre
    };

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
            drawBlade(buf, sx, baseY, height, width, lean + sway, L.color);
        }
    }

    UpdateTexture(buf.tex, buf.px.data());
    DrawTexture(buf.tex, 0, 0, WHITE);
}
