#pragma once
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include "world/WorldGrid.h"
#include "entities/Queen.h"
#include "entities/Worker.h"

// Déménagement de la Reine : elle traverse les galeries jusqu'à sa nouvelle chambre.
// Pour se déplacer, elle utilise le même "corps" qu'une ouvrière (chemin, surfaces,
// orientation), mais en plus lent, et elle est dessinée avec son propre sprite.
struct QueenMove
{
    bool   active = false;    // déménagement en cours
    bool   done   = false;    // déjà déménagée
    Worker body;              // position et orientation pendant le trajet
    int    destX = 0;         // sol de la nouvelle chambre
    int    destY = 0;
};

constexpr float QUEEN_SPEED = 5.0f;   // pas par seconde : elle est lourde et lente

// ---------- Texture de la Reine debout (pour la dessiner tournée) ----------

inline Texture2D& queenTexture()
{
    static Texture2D tex{};
    return tex;
}

inline void loadQueenTexture()
{
    const std::vector<std::string>& spr = queenStandingSprite();
    Image img = GenImageColor((int)spr[0].size(), (int)spr.size(), BLANK);
    for (int ry = 0; ry < (int)spr.size(); ++ry)
        for (int rx = 0; rx < (int)spr[0].size(); ++rx)
            if (spr[ry][rx] != '.') ImageDrawPixel(&img, rx, ry, spriteColor(spr[ry][rx]));
    queenTexture() = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(queenTexture(), TEXTURE_FILTER_POINT);
}

inline void unloadQueenTexture()
{
    UnloadTexture(queenTexture());
}

// ---------- Déménagement ----------

// Lance le trajet vers (destX, destY). Renvoie false s'il n'existe pas de chemin.
inline bool startQueenMove(QueenMove& m, const Queen& q, const WorldGrid& world, int destX, int destY)
{
    m.body = makeWorker((int)q.x, (int)q.y, q.facingRight ? 1 : -1, 0.0f);
    m.body.canClimb = true;
    m.destX = destX;
    m.destY = destY;

    auto arrived = [&](int x, int y) {
        return std::abs(x - destX) <= 3 && std::abs(y - destY) <= 1 && isStandable(world, x, y); };
    // La Reine est lourde : sol et murs, jamais au plafond ; sinon on accepte le plafond
    if (!bfsPath(world, m.body.x, m.body.y, 500, arrived, m.body.path, false)
        && !bfsPath(world, m.body.x, m.body.y, 500, arrived, m.body.path, true)) return false;

    m.body.pathPos = 0;
    m.active = true;
    return true;
}

// Fait avancer la Reine. Renvoie true au moment où elle arrive.
inline bool updateQueenMove(QueenMove& m, Queen& q, const WorldGrid& world, float dt)
{
    if (!m.active) return false;
    Worker& b = m.body;

    b.progress += QUEEN_SPEED * dt;
    while (b.progress >= 1.0f && b.pathPos < b.path.size())
    {
        followPathStep(b, world);
        b.progress -= 1.0f;
    }

    // Inclinaison douce selon la surface (comme les ouvrières)
    float target = surfaceAngle(world, b.x, b.y, b.angle);
    float diff = target - b.angle;
    while (diff >  180.0f) diff -= 360.0f;
    while (diff < -180.0f) diff += 360.0f;
    b.angle += diff * std::min(1.0f, dt * 8.0f);

    q.x = (float)b.x;
    q.y = (float)b.y;

    if (b.pathPos >= b.path.size())
    {
        m.active = false;
        m.done   = true;
        q.facingRight = b.o.fx >= 0;
        return true;
    }
    return false;
}

// Dessine la Reine en marche (tournée selon la surface)
inline void drawQueenMoving(const QueenMove& m, int camX, int camY, float light)
{
    const Texture2D& tex = queenTexture();
    const Worker& b = m.body;
    bool flip = (b.o.fx * b.o.gy - b.o.fy * b.o.gx) < 0;

    Rectangle src{ 0, 0, flip ? -(float)tex.width : (float)tex.width, (float)tex.height };
    Rectangle dst{ b.x - camX + 0.5f, b.y - camY + 0.5f, (float)tex.width, (float)tex.height };
    Vector2   origin{ tex.width / 2.0f, tex.height - 0.5f };

    unsigned char l = (unsigned char)(std::max(light, 0.35f) * 255.0f);
    DrawTexturePro(tex, src, dst, origin, b.angle, Color{ l, l, l, 255 });
}
