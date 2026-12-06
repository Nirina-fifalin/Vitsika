#include "raylib.h"
#include <algorithm>
#include "world/WorldGrid.h"
#include "world/WorldGenerator.h"
#include "world/RoomTemplates.h"
#include "render/TerrainRenderer.h"
#include "world/RoomPlacement.h"
#include <vector>
#include "world/Pathfinding.h"

constexpr int VIRTUAL_W = 480;
constexpr int VIRTUAL_H = 270;

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(VIRTUAL_W * 3, VIRTUAL_H * 3, "Vitsika");
    SetWindowMinSize(VIRTUAL_W, VIRTUAL_H);
    ToggleBorderlessWindowed(); // démarrage en plein écran (F11 pour revenir en fenêtre)
    //SetTargetFPS(60);

    RenderTexture2D canvas = LoadRenderTexture(VIRTUAL_W, VIRTUAL_H);
    SetTextureFilter(canvas.texture, TEXTURE_FILTER_POINT);

    // --- Monde ---
    WorldGrid world(2400, 360);
    generateWorld(world, 1337);

    TerrainRenderer terrain;
    terrain.init(world);

    // Caméra : coin haut-gauche de la vue, en cellules
    float camX = 0.0f;
    float camY = 0.0f;
    const float CAM_SPEED = 200.0f; // cellules par seconde

    int selectedRoom = -1; // -1 = aucune salle sélectionnée
    std::vector<PlacedRoom> rooms; // salles posées par le joueur

    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();

        // --- Mise à l'échelle entière (calculée en premier : la souris en a besoin) ---
        int scale = std::max(1, std::min(GetScreenWidth() / VIRTUAL_W,
            GetScreenHeight() / VIRTUAL_H));
        int drawW = VIRTUAL_W * scale;
        int drawH = VIRTUAL_H * scale;
        int offX = (GetScreenWidth() - drawW) / 2;   // bandes noires centrées
        int offY = (GetScreenHeight() - drawH) / 2;

        // --- Déplacement caméra (flèches ou ZQSD/WASD) ---
        float dt = GetFrameTime();
        float speed = CAM_SPEED * (IsKeyDown(KEY_LEFT_SHIFT) ? 3.0f : 1.0f);

        if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) camX -= speed * dt;
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) camX += speed * dt;
        if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) camY -= speed * dt;
        if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) camY += speed * dt;

        camX = std::clamp(camX, 0.0f, (float)(world.width() - VIRTUAL_W));
        camY = std::clamp(camY, 0.0f, (float)(world.height() - VIRTUAL_H));

        // --- Souris : écran -> canvas -> cellule de la carte ---
        Vector2 mouse = GetMousePosition();
        int canvasX = ((int)mouse.x - offX) / scale;
        int canvasY = ((int)mouse.y - offY) / scale;
        int cellX = canvasX + (int)camX;
        int cellY = canvasY + (int)camY;

        // --- Sélection d'une salle (temporaire : touches 1 à 4) ---
        if (IsKeyPressed(KEY_ONE))   selectedRoom = 0;
        if (IsKeyPressed(KEY_TWO))   selectedRoom = 1;
        if (IsKeyPressed(KEY_THREE)) selectedRoom = 2;
        if (IsKeyPressed(KEY_FOUR))  selectedRoom = 3;
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) selectedRoom = -1;

        // --- Position et validité du fantôme (en coordonnées de la carte) ---
        int  originCellX = 0;
        int  originCellY = 0;
        bool placementOk = false;
        if (selectedRoom >= 0)
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];
            originCellX = cellX - room.width() / 2;
            originCellY = cellY - room.height() / 2;
            placementOk = canPlaceRoom(world, room, originCellX, originCellY);
        }

        // --- Pose de la salle + couloir au clic gauche ---
        if (selectedRoom >= 0 && placementOk && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];

            int ex = 0, ey = 0;
            room.findEntrance(ex, ey);

            // Chemin depuis l'entrée de la salle vers le réseau existant
            std::vector<int> corridor = findCorridor(world, originCellX + ex, originCellY + ey);

            if (!corridor.empty())
            {
                placeRoom(world, room, originCellX, originCellY);
                markCorridor(world, corridor);
                rooms.push_back({ room.type, originCellX, originCellY });
                terrain.rebuild(world);
            }
        }

        // --- Dessin dans le canvas 480x270 ---
        BeginTextureMode(canvas);
        ClearBackground(BLACK);
        terrain.draw((int)camX, (int)camY, VIRTUAL_W, VIRTUAL_H);

        // Fantôme de la salle sélectionnée (vert = valide, rouge = invalide)
        if (selectedRoom >= 0)
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];
            int originX = originCellX - (int)camX;   // carte -> canvas
            int originY = originCellY - (int)camY;

            Color body = placementOk ? Color{ 120, 255, 120, 120 }
            : Color{ 255,  80,  80, 140 };

            for (int ry = 0; ry < room.height(); ++ry)
                for (int rx = 0; rx < room.width(); ++rx)
                {
                    char ch = room.shape[ry][rx];
                    if (ch == '#') DrawPixel(originX + rx, originY + ry, body);
                    if (ch == 'E') DrawPixel(originX + rx, originY + ry, Color{ 255, 220, 0, 220 });
                }
        }

        // Infos de debug
        const char* roomName = (selectedRoom >= 0) ? roomTemplates()[selectedRoom].name : "aucune";
        DrawText(TextFormat("Cellule : %d, %d   Salle : %s   Posees : %d",
            cellX, cellY, roomName, (int)rooms.size()), 4, 4, 10, WHITE);
        EndTextureMode();

        // --- Affichage du canvas agrandi dans la fenêtre ---
        BeginDrawing();
        ClearBackground(BLACK);
        // Hauteur négative : les RenderTexture sont stockées à l'envers
        Rectangle src{ 0, 0, (float)VIRTUAL_W, -(float)VIRTUAL_H };
        Rectangle dst{ (float)offX, (float)offY, (float)drawW, (float)drawH };
        DrawTexturePro(canvas.texture, src, dst, Vector2{ 0, 0 }, 0.0f, WHITE);

        DrawFPS(GetScreenWidth() - 90, 8);
        EndDrawing();
    }

    terrain.unload();
    UnloadRenderTexture(canvas);
    CloseWindow();
    return 0;
}