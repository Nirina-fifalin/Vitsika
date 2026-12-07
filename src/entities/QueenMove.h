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

inline Texture2D& queenTexture(int frame = 0)
{
    static Texture2D tex[2]{};
    return tex[frame & 1];
}

inline void loadQueenTexture()
{
    for (int f = 0; f < 2; ++f)
    {
        const std::vector<std::string>& spr = queenStandingFrame(f, false);
        Image img = GenImageColor((int)spr[0].size(), (int)spr.size(), BLANK);
        for (int ry = 0; ry < (int)spr.size(); ++ry)
            for (int rx = 0; rx < (int)spr[0].size(); ++rx)
                if (spr[ry][rx] != '.') ImageDrawPixel(&img, rx, ry, spriteColor(spr[ry][rx]));
        queenTexture(f) = LoadTextureFromImage(img);
        UnloadImage(img);
        SetTextureFilter(queenTexture(f), TEXTURE_FILTER_POINT);
    }
}

inline void unloadQueenTexture()
{
    UnloadTexture(queenTexture(0));
    UnloadTexture(queenTexture(1));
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
        ++b.animStep;                 // pattes animées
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
    const Worker& b = m.body;
    const Texture2D& tex = queenTexture(b.animStep / 2);   // alterne les pattes
    bool flip = (b.o.fx * b.o.gy - b.o.fy * b.o.gx) < 0;

    Rectangle src{ 0, 0, flip ? -(float)tex.width : (float)tex.width, (float)tex.height };
    Rectangle dst{ b.x - camX + 0.5f, b.y - camY + 0.5f, (float)tex.width, (float)tex.height };
    Vector2   origin{ tex.width / 2.0f, tex.height - 0.5f };

    unsigned char l = (unsigned char)(std::max(light, 0.35f) * 255.0f);
    DrawTexturePro(tex, src, dst, origin, b.angle, Color{ l, l, l, 255 });
}

// ---------- Vie au repos : quelques pas, des pauses, des antennes qui frémissent ----------
// centerX = milieu de sa chambre ; range = jusqu'où elle peut s'en écarter
inline void updateQueenIdle(Queen& q, const WorldGrid& world, float dt, int centerX, int range)
{
    // Antennes : un frémissement de temps en temps
    if (q.twitchTimer > 0.0f) q.twitchTimer -= dt;
    else if (GetRandomValue(0, 1000) < 4) q.twitchTimer = 0.35f;

    // Couchée ou en train de manger : elle ne bouge pas
    if (q.lying || q.eating) { q.walking = false; return; }

    if (!q.walking)
    {
        q.pauseTimer -= dt;
        if (q.pauseTimer > 0.0f) return;

        // Fin de pause : quelques pas, vers le centre si elle s'en est éloignée
        int x = (int)q.x;
        q.wanderDir  = (x > centerX + range / 2) ? -1
                     : (x < centerX - range / 2) ?  1
                     : (GetRandomValue(0, 1) == 0 ? -1 : 1);
        q.wanderLeft = GetRandomValue(3, 10);
        q.facingRight = q.wanderDir > 0;
        q.walking = true;
        return;
    }

    // Marche lente sur le sol de la chambre
    q.stepAccum += 3.0f * dt;                  // 3 pas par seconde
    while (q.stepAccum >= 1.0f && q.walking)
    {
        q.stepAccum -= 1.0f;
        int nx = (int)q.x + q.wanderDir;
        int ny = floorYNear(world, nx, (int)q.y);
        bool ok = std::abs(nx - centerX) <= range && isStandable(world, nx, ny)
               && std::abs(ny - (int)q.y) <= 1;
        if (ok) { q.x = (float)nx; q.y = (float)ny; ++q.animStep; --q.wanderLeft; }
        if (!ok || q.wanderLeft <= 0)
        {
            q.walking    = false;
            q.pauseTimer = (float)GetRandomValue(30, 80) / 10.0f;   // pause de 3 à 8 s
        }
    }
}
