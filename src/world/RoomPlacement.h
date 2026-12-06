#pragma once
#include "world/WorldGrid.h"
#include "world/RoomTemplates.h"
#include <vector>

// Une salle posée sur la carte
struct PlacedRoom
{
    RoomType type;
    int      originX;   // coin haut-gauche, en cellules
    int      originY;
};

inline bool canPlaceRoom(const WorldGrid& world, const RoomTemplate& room,
    int originX, int originY)
{
    for (int ry = 0; ry < room.height(); ++ry)
        for (int rx = 0; rx < room.width(); ++rx)
        {
            if (room.shape[ry][rx] == '.') continue;   // cellule non concernée

            int x = originX + rx;
            int y = originY + ry;
            if (!world.inBounds(x, y)) return false;

            CellType t = world.at(x, y).type;

            // Pas de chevauchement avec une salle déjà prévue
            if (world.at(x, y).digOrder != 0) return false;

            // Seulement dans une terre creusable (ni ciel, ni pierre, ni roche, ni cavité)
            if (!isDiggable(t)) return false;

            // La citerne doit être entièrement dans l'argile (imperméable)
            if (room.type == RoomType::Cistern && t != CellType::Clay && t != CellType::DeepClay)
                return false;
        }
    return true;
}

// Marque toutes les cellules de la salle comme "à creuser"
inline void placeRoom(WorldGrid& world, const RoomTemplate& room,
    int originX, int originY)
{
    for (int ry = 0; ry < room.height(); ++ry)
        for (int rx = 0; rx < room.width(); ++rx)
        {
            if (room.shape[ry][rx] == '.') continue;
            world.at(originX + rx, originY + ry).digOrder = 1;
        }
}

// Nombre de salles d'un type donné déjà posées
inline int countRooms(const std::vector<PlacedRoom>& rooms, RoomType type)
{
    int n = 0;
    for (const PlacedRoom& r : rooms)
        if (r.type == type) ++n;
    return n;
}

// Creuse immédiatement toutes les cellules de la salle (sans passer par les fourmis)
inline void carveRoom(WorldGrid& world, const RoomTemplate& room, int originX, int originY)
{
    for (int ry = 0; ry < room.height(); ++ry)
        for (int rx = 0; rx < room.width(); ++rx)
        {
            if (room.shape[ry][rx] == '.') continue;
            int x = originX + rx;
            int y = originY + ry;
            if (!world.inBounds(x, y)) continue;
            Cell& c = world.at(x, y);
            if (c.type != CellType::TunnelAir) c.wall = c.type;   // retenir la matière creusée
            c.type = CellType::TunnelAir;
            c.digOrder = 0;
            // on garde c.shade : la paroi de fond conserve son grain
        }
}