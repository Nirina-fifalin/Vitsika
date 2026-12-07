#pragma once
#include <cmath>
#include <climits>
#include <vector>
#include "world/WorldGrid.h"
#include "world/RoomTemplates.h"
#include "world/RoomPlacement.h"
#include "entities/Worker.h"
#include "entities/Brood.h"

// ======================= Nourrices =======================
// Elles portent les œufs pondus près de la Reine jusqu'au Couvain.
// Leurs trajets réutilisent le « retour au nid » des ouvrières (goingHome + path).

constexpr int   NURSE_PICK_DIST = 3;     // distance pour saisir / déposer un œuf
constexpr float NURSE_RETRY     = 2.0f;  // attente après un chemin introuvable (s)

// Première cellule de sol sous (x, y) dans une salle
inline int floorBelow(const WorldGrid& world, int x, int y)
{
    for (int k = 0; k < 40; ++k)
        if (isStandable(world, x, y + k)) return y + k;
    return y;
}

// Sol à l'intérieur d'une salle, le plus près possible de la colonne prefX.
// On ne descend jamais sous la salle (sinon, au-dessus d'un couloir, on tomberait dans le couloir).
inline bool roomFloor(const WorldGrid& world, const PlacedRoom& r, int prefX, int& fx, int& fy)
{
    const RoomTemplate& t = templateOf(r.type);
    for (int d = 0; d < t.width(); ++d)
        for (int side = 0; side < 2; ++side)
        {
            int x = prefX + (side ? -d : d);
            if (x < r.originX || x >= r.originX + t.width()) continue;
            for (int y = r.originY + t.height() / 2; y < r.originY + t.height(); ++y)
            {
                if (t.shape[y - r.originY][x - r.originX] == '.') continue;   // hors de la salle
                if (isStandable(world, x, y)) { fx = x; fy = y; return true; }
            }
        }
    fx = prefX;  fy = r.originY + t.height() - 1;
    return false;
}

// Emplacement de dépôt du k-ième œuf d'un Couvain : alignés sur le sol, 6 par rangée
inline void broodSlot(const WorldGrid& world, const PlacedRoom& r, int k, int& sx, int& sy)
{
    const RoomTemplate& t = templateOf(r.type);
    int cx = r.originX + t.width() / 2;
    roomFloor(world, r, cx - 8 + (k % 6) * 3, sx, sy);
    sy -= (k / 6) * 2;
}

// Première place libre du Couvain (une place libérée par une éclosion est réutilisée)
inline void freeBroodSlot(const WorldGrid& world, const PlacedRoom& r, int roomIndex,
                          const std::vector<Egg>& eggs, int& sx, int& sy)
{
    for (int k = 0; k < 60; ++k)
    {
        broodSlot(world, r, k, sx, sy);
        bool taken = false;
        for (const Egg& e : eggs) taken |= e.inBrood && e.room == roomIndex && e.x == sx && e.y == sy;
        if (!taken) return;
    }
}

// Chemin vers une cellule de sol proche de (tx, ty)
inline bool nursePath(const WorldGrid& world, Worker& w, int tx, int ty)
{
    auto near = [&](int x, int y) {
        return std::abs(x - tx) <= 2 && std::abs(y - ty) <= 1 && isStandable(world, x, y); };
    if (!bfsPath(world, w.x, w.y, 300, near, w.path)) return false;
    w.pathPos = 0;  w.goingHome = true;  w.canClimb = true;
    return true;
}

inline Egg* findEgg(std::vector<Egg>& eggs, int id)
{
    for (Egg& e : eggs) if (e.id == id) return &e;
    return nullptr;
}

// Une Nourrice qui lâche sa tâche (œuf éclos, chemin perdu...)
inline void releaseNurse(Worker& w, std::vector<Egg>& eggs)
{
    if (Egg* e = findEgg(eggs, w.nurseEgg)) { e->carrier = -1; e->held = false; }
    w.nurseEgg = -1;  w.nurseCarrying = false;
}

inline void updateNurses(std::vector<Worker>& workers, std::vector<Egg>& eggs,
                         const std::vector<PlacedRoom>& rooms, const WorldGrid& world, float dt)
{
    // Le premier Couvain terminé reçoit les œufs (plusieurs Couvains : plus tard)
    int broodRoom = -1;
    for (int i = 0; i < (int)rooms.size(); ++i)
        if (rooms[i].type == RoomType::Brood && rooms[i].built) { broodRoom = i; break; }

    for (int i = 0; i < (int)workers.size(); ++i)
    {
        Worker& w = workers[i];
        if (w.caste != Caste::Nurse) continue;
        if (broodRoom < 0) { if (w.nurseEgg >= 0) releaseNurse(w, eggs); continue; }

        const PlacedRoom& r = rooms[broodRoom];
        const RoomTemplate& t = templateOf(r.type);
        roomFloor(world, r, r.originX + t.width() / 2, w.homeX, w.homeY);   // sa place : le Couvain

        w.nurseTimer -= dt;
        Egg* egg = findEgg(eggs, w.nurseEgg);
        if (w.nurseEgg >= 0 && !egg) { w.nurseEgg = -1; w.nurseCarrying = false; }   // éclos entre-temps

        if (w.nurseEgg < 0)                                        // 1. choisir un œuf à porter
        {
            if (w.nurseTimer > 0.0f) continue;
            Egg* best = nullptr;  int bestD = INT_MAX;
            for (Egg& e : eggs)
            {
                if (e.inBrood || e.carrier >= 0) continue;
                int d = std::abs(e.x - w.x) + std::abs(e.y - w.y);
                if (d < bestD) { bestD = d; best = &e; }
            }
            if (!best) continue;
            if (nursePath(world, w, best->x, best->y))
            {
                best->carrier = i;
                w.nurseEgg = best->id;
            }
            else w.nurseTimer = NURSE_RETRY;
            continue;
        }

        if (w.goingHome) continue;                                 // en route

        if (!w.nurseCarrying)                                      // 2. arrivée près de l'œuf
        {
            if (std::abs(egg->x - w.x) <= NURSE_PICK_DIST && std::abs(egg->y - w.y) <= NURSE_PICK_DIST)
            {
                egg->held = true;
                w.nurseCarrying = true;
                int sx, sy;  freeBroodSlot(world, r, broodRoom, eggs, sx, sy);
                if (!nursePath(world, w, sx, sy)) { releaseNurse(w, eggs); w.nurseTimer = NURSE_RETRY; }
            }
            else if (w.nurseTimer <= 0.0f && !nursePath(world, w, egg->x, egg->y))
            {
                releaseNurse(w, eggs);  w.nurseTimer = NURSE_RETRY;
            }
            continue;
        }

        // 3. arrivée au Couvain : déposer l'œuf à sa place
        int sx, sy;  freeBroodSlot(world, r, broodRoom, eggs, sx, sy);
        if (std::abs(sx - w.x) <= NURSE_PICK_DIST + 2 && std::abs(sy - w.y) <= NURSE_PICK_DIST)
        {
            egg->x = sx;  egg->y = sy;
            egg->inBrood = true;  egg->room = broodRoom;
            egg->held = false;    egg->carrier = -1;
            w.nurseEgg = -1;      w.nurseCarrying = false;
            w.nurseTimer = 0.5f;
        }
        else if (w.nurseTimer <= 0.0f && !nursePath(world, w, sx, sy))
        {
            w.nurseTimer = NURSE_RETRY;   // elle garde l'œuf et réessaiera
        }
    }
}
