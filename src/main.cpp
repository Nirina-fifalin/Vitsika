#include "raylib.h"
#include <cmath>
#include <algorithm>
#include <climits>
#include <string>
#include <vector>
#include "world/WorldGrid.h"
#include "world/WorldGenerator.h"
#include "world/RoomTemplates.h"
#include "world/RoomPlacement.h"
#include "world/Pathfinding.h"
#include "world/DigPlan.h"
#include "world/Food.h"
#include "render/TerrainRenderer.h"
#include "render/Background.h"
#include "entities/Queen.h"
#include "entities/Colony.h"
#include "entities/Worker.h"
#include "entities/QueenMove.h"
#include "entities/Brood.h"
#include "entities/NurseAI.h"

constexpr int MIN_ZOOM = 8;   // 1 pixel écran par cellule (vue stratégique)
constexpr int MAX_ZOOM = 20;   // 6x6 pixels écran par cellule (très proche)

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Vitsika");
    SetWindowMinSize(480, 270);
    ToggleBorderlessWindowed(); // démarrage en plein écran (F11 pour revenir en fenêtre)
    loadWorkerTexture();   // les textures se créent après InitWindow
    loadQueenTexture();

    // --- Monde ---
    WorldGrid world(3600, 1800);
    generateWorld(world, 1337);
    std::vector<FoodSource> foods = generateFood(world, 1337);   // graines et fruits en surface

    // Hauteur du sol de chaque colonne (pour poser les herbes du décor)
    std::vector<int> surfaceHeights(world.width());
    for (int x = 0; x < world.width(); ++x)
    {
        int y = 0;
        while (y < world.height() && world.at(x, y).type == CellType::Sky) ++y;
        surfaceHeights[x] = y;
    }

    // --- Loge de fondation : milieu de la carte, 160 cellules sous la surface ---
    int startX = world.width() / 2;
    int surfaceY = 0;
    while (surfaceY < world.height() && world.at(startX, surfaceY).type == CellType::Sky)
        ++surfaceY;
    int startY = surfaceY + 160;

    const RoomTemplate& founding = templateOf(RoomType::FoundingChamber);
    int foundX = startX - founding.width() / 2;
    int foundY = startY - founding.height() / 2;
    carveRoom(world, founding, foundX, foundY);

    // Champignon luminescent posé sur le sol de la loge, un peu à droite du centre
    int mushX = startX + 11;
    int mushY = foundY + founding.height() - 1;
    std::vector<LightSource> lights = { { mushX, mushY - 3, 40.0f } };   // champignons
    std::vector<LightSource> spores;                                       // taches de spores (Nourrices)

    // --- La Reine, posée sur le sol de la loge, tournée vers le champignon ---
    std::vector<Egg> eggs;
    int nextEggId = 1;            // œufs pondus (pas encore éclos)
    float layProgress = 0.0f;         // avancement de la ponte en cours
    bool layPanelOpen = false;        // fenêtre « Que doit pondre la Reine ? »
    QueenMove queenMove;             // déménagement vers la Chambre royale
    Colony colony;                   // réserves partagées (nourriture...)
    Queen queen;
    queen.x = (float)(startX - 4);
    queen.y = (float)mushY;          // même rangée de sol que le champignon
    queen.facingRight = true;

    // --- Premières ouvrières (nanitiques), sur le sol de la loge ---
    std::vector<Worker> workers;
    workers.push_back(makeWorker(startX - 14, mushY, 1, 2.5f));
    workers.push_back(makeWorker(startX + 2, mushY, -1, 4.0f));
    workers.push_back(makeWorker(startX + 16, mushY, -1, 3.2f));
    for (Worker& w : workers) { w.homeX = startX; w.homeY = mushY; }   // point de repos : sol de la loge

    TerrainRenderer terrain;
    terrain.setLights(lights);
    terrain.init(world);

    // --- Caméra & zoom (centrée sur la loge) ---
    int zoom = 10;              // taille d'une cellule à l'écran, en pixels
    float camX = startX - (GetScreenWidth() / zoom) / 2.0f;
    float camY = startY - (GetScreenHeight() / zoom) / 2.0f;
    const float CAM_SPEED = 800.0f; // pixels ÉCRAN par seconde

    // Canvas recréé quand le zoom change (sa taille en dépend)
    RenderTexture2D canvas = LoadRenderTexture(GetScreenWidth() / zoom, GetScreenHeight() / zoom);
    SetTextureFilter(canvas.texture, TEXTURE_FILTER_POINT);

    // --- Salles ---
    int selectedRoom = -1;            // -1 = aucune salle sélectionnée
    std::vector<PlacedRoom> rooms;    // salles posées par le joueur
    rooms.push_back({ RoomType::FoundingChamber, foundX, foundY });

    // Aperçu du couloir (recalculé seulement quand le fantôme s'arrête)
    std::vector<int> previewPath;
    int   lastOriginX = INT_MIN;
    int   lastOriginY = INT_MIN;
    int   lastRoom = -1;
    float stillTime = 0.0f;
    bool  pathPending = false;
    std::vector<int> dugCells;   // cellules creusées pendant la frame
    DigPlan plan;                // ordre de creusement (par vagues depuis le réseau)

    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();

        Vector2 mouse = GetMousePosition();

        // --- Zoom à la molette, centré sur la souris ---
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f)
        {
            int newZoom = std::clamp(zoom + (wheel > 0 ? 1 : -1), MIN_ZOOM, MAX_ZOOM);
            if (newZoom != zoom)
            {
                // Cellule sous la souris avant le zoom...
                float worldMouseX = camX + mouse.x / zoom;
                float worldMouseY = camY + mouse.y / zoom;
                zoom = newZoom;
                // ...qui doit rester sous la souris après le zoom
                camX = worldMouseX - mouse.x / zoom;
                camY = worldMouseY - mouse.y / zoom;
            }
        }

        // --- Taille de la vue (en cellules) selon le zoom ---
        int viewW = std::min(GetScreenWidth() / zoom, world.width());
        int viewH = std::min(GetScreenHeight() / zoom, world.height());

        // Recréer le canvas si sa taille a changé (zoom ou fenêtre)
        if (canvas.texture.width != viewW || canvas.texture.height != viewH)
        {
            UnloadRenderTexture(canvas);
            canvas = LoadRenderTexture(viewW, viewH);
            SetTextureFilter(canvas.texture, TEXTURE_FILTER_POINT);
        }

        int drawW = viewW * zoom;
        int drawH = viewH * zoom;
        int offX = (GetScreenWidth() - drawW) / 2;   // bandes noires centrées (si besoin)
        int offY = (GetScreenHeight() - drawH) / 2;

        // --- Déplacement caméra : vitesse constante à l'écran, quel que soit le zoom ---
        float dt = GetFrameTime();
        colony.time += dt;   // horloge de la partie
        updateQueen(queen, colony.food, dt);
        if (!queenMove.active)   // vie au repos dans sa chambre
            updateQueenIdle(queen, world, dt,
                            queenMove.done ? queenMove.destX : startX - 4,   // milieu de sa chambre
                            queenMove.done ? 10 : 3);                       // la loge est étroite

        // --- Ouvrières : déplacement et creusement ---
        dugCells.clear();
        assignSites(workers, plan);   // répartir les ouvrières entre les chantiers
        for (Worker& w : workers) updateWorker(w, world, dt, dugCells, plan, workers, foods, colony);

        // Le terrain a changé : mettre à jour la zone concernée (+ portée de la lumière)
        if (!dugCells.empty())
        {
            plan.updateStats(world);      // la vague avance, les chantiers se vident
            int minX = INT_MAX, minY = INT_MAX, maxX = INT_MIN, maxY = INT_MIN;
            for (int idx : dugCells)
            {
                int cx = idx % world.width();
                int cy = idx / world.width();
                minX = std::min(minX, cx);  maxX = std::max(maxX, cx);
                minY = std::min(minY, cy);  maxY = std::max(maxY, cy);
            }
            const int M = 42;   // portée de la lumière + marge
            terrain.rebuildRegion(world, minX - M, minY - M, maxX + M, maxY + M);
        }

        float speed = (CAM_SPEED / zoom) * (IsKeyDown(KEY_LEFT_SHIFT) ? 3.0f : 1.0f);

        if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) camX -= speed * dt;
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) camX += speed * dt;
        if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) camY -= speed * dt;
        if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) camY += speed * dt;

        camX = std::clamp(camX, 0.0f, (float)(world.width() - viewW));
        camY = std::clamp(camY, 0.0f, (float)(world.height() - viewH));

        // --- Souris : écran -> canvas -> cellule de la carte ---
        int canvasX = ((int)mouse.x - offX) / zoom;
        int canvasY = ((int)mouse.y - offY) / zoom;
        int cellX = canvasX + (int)camX;
        int cellY = canvasY + (int)camY;

        // --- Sélection d'une salle (temporaire : touches 1 à 4) ---
        if (IsKeyPressed(KEY_ONE))   selectedRoom = 0;
        if (IsKeyPressed(KEY_TWO))   selectedRoom = 1;
        if (IsKeyPressed(KEY_THREE)) selectedRoom = 2;
        if (IsKeyPressed(KEY_FOUR))  selectedRoom = 3;
        if (IsKeyPressed(KEY_FIVE))  selectedRoom = 4;
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) selectedRoom = -1;

        // --- Position et validité du fantôme (en coordonnées de la carte) ---
        int  originCellX = 0;
        int  originCellY = 0;
        bool placementOk = false;
        bool limitReached = false;
        if (selectedRoom >= 0)
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];
            originCellX = cellX - room.width() / 2;
            originCellY = cellY - room.height() / 2;
            placementOk = canPlaceRoom(world, room, originCellX, originCellY);

            // Limite du nombre de salles de ce type
            limitReached = room.maxCount >= 0 && countRooms(rooms, room.type) >= room.maxCount;
            if (limitReached) placementOk = false;
        }

        // --- Aperçu du couloir (calculé seulement quand le fantôme s'arrête) ---
        if (selectedRoom >= 0)
        {
            bool moved = (originCellX != lastOriginX || originCellY != lastOriginY
                || selectedRoom != lastRoom);
            if (moved)
            {
                previewPath.clear();
                pathPending = true;
                stillTime = 0.0f;
                lastOriginX = originCellX;
                lastOriginY = originCellY;
                lastRoom = selectedRoom;
            }
            else
            {
                stillTime += dt;
            }

            // Le fantôme est immobile depuis 0,1 s : on lance Dijkstra une seule fois
            if (pathPending && stillTime >= 0.1f)
            {
                if (placementOk)
                {
                    int ex = 0, ey = 0;
                    roomTemplates()[selectedRoom].findEntrance(ex, ey);
                    previewPath = findCorridor(world, originCellX + ex, originCellY + ey);
                }
                pathPending = false;
            }

            // Calcul terminé mais aucun chemin trouvé = placement invalide
            if (!pathPending && previewPath.empty()) placementOk = false;
        }
        else
        {
            previewPath.clear();
            pathPending = false;
            lastRoom = -1;
        }

        // --- Salles terminées ---
        const PlacedRoom* royal = nullptr;   // Chambre royale terminée (s'il y en a une)
        for (PlacedRoom& r : rooms)
        {
            if (!r.built && r.site != 0 && plan.remaining[r.site] == 0) r.built = true;
            if (r.type == RoomType::RoyalChamber && r.built) royal = &r;
        }

        // --- Bouton « Déménager la Reine » (dessiné plus bas, dans l'interface) ---
        Rectangle moveButton{ 10.0f, 150.0f, 340.0f, 40.0f };
        bool showMoveButton = royal != nullptr && !queenMove.active && !queenMove.done;
        bool canMove        = showMoveButton && !queen.lying;
        bool uiClicked      = false;
        if (showMoveButton && CheckCollisionPointRec(mouse, moveButton) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            uiClicked = true;   // le clic est pour l'interface, pas pour poser une salle
            if (canMove)
            {
                const RoomTemplate& rt = templateOf(RoomType::RoyalChamber);
                int destX = royal->originX + rt.width() / 2;
                int destY = royal->originY + rt.height() - 1;   // sol de la chambre
                startQueenMove(queenMove, queen, world, destX, destY);
            }
        }

        // --- Limite de population : places de départ + Couvains terminés ---
        colony.popCap = BASE_POPULATION;
        for (const PlacedRoom& r : rooms)
            if (r.type == RoomType::Brood && r.built) colony.popCap += POP_PER_BROOD;
        const int population = (int)workers.size() + (int)eggs.size();   // le couvain compte

        // --- Stock de nourriture : base + Greniers terminés ; le premier Grenier reçoit les récoltes ---
        colony.foodCap  = BASE_FOOD_CAP;
        colony.hasDepot = false;
        for (const PlacedRoom& r : rooms)
            if (r.type == RoomType::Granary && r.built)
            {
                colony.foodCap += GRANARY_CAP;
                if (!colony.hasDepot)
                {
                    const RoomTemplate& gt = templateOf(r.type);
                    colony.hasDepot = true;
                    roomFloor(world, r, r.originX + gt.width() / 2, colony.depotX, colony.depotY);
                }
            }

        // --- Fenêtre de ponte : le joueur choisit quoi pondre (touche P ou bouton) ---
        Rectangle layOpenButton{ 10.0f, 230.0f, 160.0f, 30.0f };
        Rectangle layPanel{ 10.0f, 300.0f, 520.0f, 60.0f + CASTE_COUNT * 40.0f };
        auto casteRow = [&](int i) { return Rectangle{ layPanel.x + 10, layPanel.y + 40 + i * 40.0f, layPanel.width - 20, 34.0f }; };
        auto queueSlot = [](int i) { return Rectangle{ 180.0f + i * 34.0f, 230.0f, 30.0f, 30.0f }; };
        const bool queueRoom = (int)colony.layQueue.size() < MAX_LAY_QUEUE
                            && population + (int)colony.layQueue.size() < colony.popCap;
        if (IsKeyPressed(KEY_P)) layPanelOpen = !layPanelOpen;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            if (CheckCollisionPointRec(mouse, layOpenButton)) { layPanelOpen = !layPanelOpen; uiClicked = true; }
            for (int i = 0; i < (int)colony.layQueue.size(); ++i)          // clic sur un œuf : l'annuler
                if (CheckCollisionPointRec(mouse, queueSlot(i)))
                {
                    colony.layQueue.erase(colony.layQueue.begin() + i);
                    uiClicked = true;
                    break;
                }
            if (layPanelOpen && CheckCollisionPointRec(mouse, layPanel))
            {
                uiClicked = true;
                for (int i = 0; i < CASTE_COUNT; ++i)
                    if (CheckCollisionPointRec(mouse, casteRow(i)) && queueRoom)
                        colony.layQueue.push_back((Caste)i);
            }
        }

        // Pourquoi la Reine pond (ou pas) : affiché sous le bouton
        std::string layState;   // copie : TextFormat réutilise ses tampons
        bool canLay = false;
        if (colony.layQueue.empty())                          layState = "Aucun oeuf demande";
        else if (queen.health <= 0.0f)                        layState = "La Reine est morte";
        else if (queen.lying)                                 layState = "Pause : la Reine est epuisee";
        else if (population >= colony.popCap)                 layState = "Pause : population maximale (construisez un Couvain)";
        else if (colony.food < LAY_RESERVE + casteInfo(colony.layQueue.front()).cost)
                                                              layState = TextFormat("Pause : il faut %d de nourriture",
                                                                  (int)(LAY_RESERVE + casteInfo(colony.layQueue.front()).cost));
        else { canLay = true; layState = TextFormat("Ponte en cours : %s  (%d s)", casteInfo(colony.layQueue.front()).name,
                                                    (int)std::ceil(LAY_TIME - layProgress)); }

        // --- Ponte : la Reine pond le premier œuf de la file ---
        if (canLay && !queenMove.active)
        {
            layProgress += dt;
            if (layProgress >= LAY_TIME)
            {
                layProgress = 0.0f;
                Caste c = colony.layQueue.front();
                colony.layQueue.erase(colony.layQueue.begin());
                colony.food -= casteInfo(c).cost;
                // Les œufs s'empilent derrière la Reine, à un endroit fixe de sa chambre
                int baseX = queenMove.done ? queenMove.destX - 18 : startX - 16;
                int baseY = queenMove.done ? queenMove.destY : mushY;
                int i = 0;
                for (const Egg& e : eggs) i += !e.inBrood && !e.held;   // la pile près de la Reine
                eggs.push_back({ baseX + (i % 6) * 3, baseY - (i / 6) * 2, c, 0.0f });
                eggs.back().id = nextEggId++;
            }
        }
        else if (colony.layQueue.empty()) layProgress = 0.0f;   // file vidée : on repart de zéro
        // --- Nourrices : porter les œufs au Couvain ---
        {
            std::vector<LightSource> newSpores;
            updateNurses(workers, eggs, rooms, world, dt, terrain, spores, newSpores);
            for (const LightSource& sp : newSpores)       // nouvelle tache : éclairer autour d'elle
            {
                spores.push_back(sp);
                std::vector<LightSource> all = lights;
                all.insert(all.end(), spores.begin(), spores.end());
                terrain.setLights(all);
                int R = (int)sp.radius + 2;
                terrain.rebuildRegion(world, sp.x - R, sp.y - R, sp.x + R, sp.y + R);
            }
        }
        bool hasBroodRoom = false;
        for (const PlacedRoom& r : rooms) hasBroodRoom |= r.type == RoomType::Brood && r.built;
        int nurseCount = 0;
        for (const Worker& w : workers) nurseCount += w.caste == Caste::Nurse;
        const bool needBrood = hasBroodRoom && nurseCount > 0;   // sinon, le couvain grandit sur place
        updateBrood(eggs, colony, dt, needBrood);

        // --- Éclosion : la nymphe devient une fourmi ---
        for (size_t i = 0; i < eggs.size(); )
        {
            if (stageOf(eggs[i].age) != BroodStage::Hatched) { ++i; continue; }
            Worker w = makeWorker(eggs[i].x, eggs[i].y, GetRandomValue(0, 1) ? 1 : -1, 3.0f);
            w.caste = eggs[i].caste;
            w.homeX = queenMove.done ? queenMove.destX : startX;
            w.homeY = queenMove.done ? queenMove.destY : mushY;
            workers.push_back(w);
            eggs.erase(eggs.begin() + i);
        }

        // --- La Reine en route ---
        if (updateQueenMove(queenMove, queen, world, dt))
        {
            // Arrivée : un champignon pousse dans la nouvelle chambre, et le nid s'y installe
            lights.push_back({ queenMove.destX + 24, queenMove.destY - 3, 40.0f });   // près du mur, loin de la Reine
            {
                std::vector<LightSource> all = lights;
                all.insert(all.end(), spores.begin(), spores.end());
                terrain.setLights(all);
            }
            terrain.rebuildRegion(world, queenMove.destX - 60, queenMove.destY - 60,
                                         queenMove.destX + 60, queenMove.destY + 20);
            for (Worker& w : workers) { w.homeX = queenMove.destX; w.homeY = queenMove.destY; }
        }

        // --- Pose de la salle + couloir au clic gauche ---
        if (selectedRoom >= 0 && placementOk && !pathPending && !uiClicked && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];
            int site = plan.newSiteId();    // chaque bâtiment = un chantier
            placeRoom(world, room, originCellX, originCellY, (uint8_t)site);
            markCorridor(world, previewPath, (uint8_t)site);
            plan.recompute(world);          // nouvel ordre de creusement
            rooms.push_back({ room.type, originCellX, originCellY });
            rooms.back().site = site;
            // Rectangle englobant la salle et son couloir, élargi de 2 cellules
            int minX = originCellX - 2;
            int minY = originCellY - 2;
            int maxX = originCellX + room.width() + 1;
            int maxY = originCellY + room.height() + 1;
            for (int idx : previewPath)
            {
                int px = idx % world.width();
                int py = idx / world.width();
                minX = std::min(minX, px - (CORRIDOR_RADIUS + 1));
                minY = std::min(minY, py - (CORRIDOR_RADIUS + 1));
                maxX = std::max(maxX, px + (CORRIDOR_RADIUS + 1));
                maxY = std::max(maxY, py + (CORRIDOR_RADIUS + 1));
            }
            terrain.rebuildRegion(world, minX, minY, maxX, maxY);

            lastRoom = -1;   // le terrain a changé : forcer un nouveau calcul de l'aperçu
        }

        // --- Dessin dans le canvas (taille = vue) ---
        BeginTextureMode(canvas);
        ClearBackground(BLACK);
        drawBackground((int)camX, (int)camY, viewW, viewH, surfaceHeights, colony.time);   // ciel + herbes
        terrain.draw((int)camX, (int)camY, viewW, viewH);          // 1. le terrain
        terrain.drawDarkness((int)camX, (int)camY, viewW, viewH);  // 2. l'obscurité par-dessus

        // Nourriture en surface (éclairée par le jour)
        for (const FoodSource& f : foods)
            if (f.x >= camX - 10 && f.x <= camX + viewW + 10)
                drawFood(f, (int)camX, (int)camY, terrain.lightAt(f.x, f.y - 1));

        // Reine : après l'obscurité, avec la lumière de l'endroit où elle se trouve
        if (queenMove.active)   // en marche : sprite debout, incliné selon la surface
            drawQueenMoving(queenMove, (int)camX, (int)camY,
                terrain.lightAt((int)queen.x, (int)queen.y - 4));
        else
            drawQueen(queen, (int)camX, (int)camY,
                terrain.lightAt((int)queen.x, (int)queen.y - 4));
        {   // Réserves visibles : un tas de graines par Grenier, selon le remplissage
            for (const PlacedRoom& r : rooms)
            {
                if (r.type != RoomType::Granary || !r.built) continue;
                const RoomTemplate& gt = templateOf(r.type);
                int gx, gy;   // sur le sol de la salle, à côté du point de dépôt
                if (!roomFloor(world, r, r.originX + gt.width() / 2 + 8, gx, gy)) continue;
                float fill = std::min(1.0f, colony.food / colony.foodCap);   // tout le stock est au Grenier
                drawGrainPile(gx, gy, fill, (int)camX, (int)camY, terrain.lightAt(gx, gy - 2));
            }
        }
        for (const Egg& e : eggs)   // le couvain, devant la Reine
            drawEgg(e, (int)camX, (int)camY, terrain.lightAt(e.x, e.y - 1));

        // Ouvrières : lumière mesurée au milieu du corps (3 cellules au-dessus des pattes)
        for (const Worker& w : workers)
            drawWorker(w, (int)camX, (int)camY,
                terrain.lightAt(w.x - w.o.gx * 3, w.y - w.o.gy * 3));

        // DEBUG : trait jaune entre chaque ouvrière et son front de taille
        for (const Worker& w : workers)
        {
            if (!w.hasTarget) continue;
            int ax = w.x - (int)camX, ay = w.y - (int)camY - 3;
            int bx = w.targetX - (int)camX, by = w.targetY - (int)camY;
            // Une couleur par chantier (debug)
            static const Color siteColors[4] = { { 255, 220, 0, 255 }, { 80, 230, 255, 255 },
                                                 { 255, 110, 200, 255 }, { 140, 255, 120, 255 } };
            Color sc = siteColors[w.site % 4];
            DrawLine(ax, ay, bx, by, Color{ sc.r, sc.g, sc.b, 140 });
            DrawRectangle(bx - 1, by - 1, 3, 3, sc);
        }

        // Champignons luminescents (un par source de lumière, dessinés après l'obscurité)
        for (const LightSource& l : lights)
        {
            int px = l.x - (int)camX;
            int py = l.y + 3 - (int)camY;   // la lumière est 3 cellules au-dessus du pied
            Color stem = Color{ 150, 210, 220, 255 };
            Color cap = Color{ 80, 225, 255, 255 };
            DrawRectangle(px, py - 3, 1, 3, stem);   // pied
            DrawRectangle(px - 2, py - 5, 5, 2, cap);    // chapeau
            DrawRectangle(px - 1, py - 6, 3, 1, cap);    // sommet du chapeau
        }

        // Taches de spores : mousse luminescente sur le sol
        for (const LightSource& sp : spores)
        {
            int px = sp.x - (int)camX;
            int py = sp.y + 2 - (int)camY;   // la lumière est 2 cellules au-dessus du sol
            for (int k = -3; k <= 3; ++k)
            {
                unsigned n = (unsigned)((sp.x + k) * 2654435761u ^ sp.y * 40503u);
                int h = (k == 0) ? 2 : (int)((n >> 9) % 2);              // touffes irrégulières
                Color c = ((n >> 5) % 3 == 0) ? Color{ 150, 255, 230, 255 } : Color{ 60, 200, 210, 255 };
                if (std::abs(k) == 3 && (n >> 11) % 2) continue;
                DrawRectangle(px + k, py - h, 1, h + 1, c);
            }
        }

        // Aperçu du couloir : lignes jaunes entre les points du chemin
        for (size_t i = 1; i < previewPath.size(); ++i)
        {
            int ax = previewPath[i - 1] % world.width() - (int)camX;
            int ay = previewPath[i - 1] / world.width() - (int)camY;
            int bx = previewPath[i] % world.width() - (int)camX;
            int by = previewPath[i] / world.width() - (int)camY;
            DrawLine(ax, ay, bx, by, Color{ 255, 220, 0, 200 });
        }

        // Fantôme de la salle sélectionnée (vert = valide, rouge = invalide)
        if (selectedRoom >= 0)
        {
            const RoomTemplate& room = roomTemplates()[selectedRoom];
            int originX = originCellX - (int)camX;   // carte -> canvas
            int originY = originCellY - (int)camY;

            // Rouge = invalide, blanc = calcul du couloir en attente, vert = valide
            Color body = !placementOk ? Color{ 255,  80,  80, 140 }
                : pathPending ? Color{ 255, 255, 255, 110 }
            : Color{ 120, 255, 120, 120 };

            for (int ry = 0; ry < room.height(); ++ry)
                for (int rx = 0; rx < room.width(); ++rx)
                {
                    char ch = room.shape[ry][rx];
                    if (ch == '#') DrawPixel(originX + rx, originY + ry, body);
                    if (ch == 'E') DrawPixel(originX + rx, originY + ry, Color{ 255, 220, 0, 220 });
                }
        }
        EndTextureMode();

        // --- Affichage du canvas agrandi + texte (à la résolution de l'écran) ---
        BeginDrawing();
        ClearBackground(BLACK);
        // Hauteur négative : les RenderTexture sont stockées à l'envers
        Rectangle src{ 0, 0, (float)viewW, -(float)viewH };
        Rectangle dst{ (float)offX, (float)offY, (float)drawW, (float)drawH };
        DrawTexturePro(canvas.texture, src, dst, Vector2{ 0, 0 }, 0.0f, WHITE);

        // Infos de debug : dessinées sur l'écran, donc lisibles à tous les zooms
        const char* roomName = (selectedRoom >= 0) ? roomTemplates()[selectedRoom].name : "aucune";
        DrawText(TextFormat("Cellule : %d, %d   Zoom : x%d   Salle : %s   Posees : %d",
            cellX, cellY, zoom, roomName, (int)rooms.size()), 10, 10, 20, WHITE);
        {   // Population et chantiers
            int idle = 0;
            for (const Worker& w : workers) if (w.site == 0) ++idle;
            int foragers = 0;
            for (const Worker& w : workers) if (w.forage != ForageState::None || w.carrying) ++foragers;
            int byCaste[CASTE_COUNT] = {};
            for (const Worker& w : workers) ++byCaste[(int)w.caste];
            std::string line = TextFormat("Fourmis : %d  [O:%d N:%d E:%d S:%d]  (libres : %d, a la recolte : %d)",
                                          (int)workers.size(), byCaste[0], byCaste[1], byCaste[2], byCaste[3], idle, foragers);
            for (int s = 1; s < MAX_SITES; ++s)
            {
                if (plan.remaining[s] == 0) continue;
                int n = 0;
                for (const Worker& w : workers) if (w.site == s) ++n;
                line += TextFormat("   | Chantier %d : %d/%d", s, n, plan.need(s));
            }
            int nE = 0, nL = 0, nN = 0;
            for (const Egg& e : eggs)
            {
                BroodStage st = stageOf(e.age);
                nE += st == BroodStage::Egg;  nL += st == BroodStage::Larva;  nN += st == BroodStage::Nymph;
            }
            if (!eggs.empty())
            {
                line += TextFormat("   | Couvain : %d oeufs, %d larves, %d nymphes", nE, nL, nN);
                int waiting = 0;
                for (const Egg& e : eggs) waiting += !e.inBrood;
                if (needBrood && waiting > 0) line += TextFormat(" (%d a porter)", waiting);
            }
            DrawText(line.c_str(), 10, GetScreenHeight() - 30, 20, WHITE);
        }
        if (limitReached)
            DrawText("Limite atteinte pour cette salle", 10, 34, 20, Color{ 255, 120, 120, 255 });

        {   // Ressources et état de la Reine
            const int x0 = 10, y0 = 60;
            bool full = colony.food + FOOD_PER_TRIP > colony.foodCap;
            DrawText(TextFormat("Nourriture : %d / %d%s", (int)colony.food, (int)colony.foodCap,
                                full ? "  (stock plein : construisez un Grenier)" : ""),
                     x0, y0, 20, full ? Color{ 255, 150, 120, 255 } : Color{ 240, 200, 120, 255 });

            float ratio = queen.health / queen.maxHealth;
            Color bar = ratio > 0.6f ? Color{ 110, 210, 110, 255 }
                      : ratio > 0.3f ? Color{ 235, 190, 70, 255 }
                      :                Color{ 225, 80, 70, 255 };
            DrawText("Reine", x0, y0 + 28, 20, WHITE);
            DrawRectangle(x0 + 70, y0 + 30, 200, 16, Color{ 40, 40, 40, 200 });
            DrawRectangle(x0 + 70, y0 + 30, (int)(200 * ratio), 16, bar);
            DrawText(TextFormat("%d / %d", (int)queen.health, (int)queen.maxHealth), x0 + 280, y0 + 28, 20, WHITE);

            const char* state = queen.health <= 0.0f ? "La Reine est morte"
                              : queen.eating         ? "Elle mange..."
                              : queen.lying          ? "Epuisee : trouvez de la nourriture !"
                              : queen.health < queen.maxHealth * QUEEN_HUNGER_RATIO ? "Elle a faim"
                              :                        "En forme";
            DrawText(state, x0, y0 + 54, 20, queen.health <= 0.0f ? RED : Color{ 220, 220, 220, 255 });
        }

        if (showMoveButton)
        {
            bool hover = CheckCollisionPointRec(mouse, moveButton);
            Color bg = !canMove ? Color{ 70, 70, 70, 220 }
                     : hover    ? Color{ 90, 150, 90, 240 }
                     :            Color{ 60, 110, 60, 230 };
            DrawRectangleRec(moveButton, bg);
            DrawRectangleLinesEx(moveButton, 2, Color{ 230, 230, 230, 200 });
            DrawText(canMove ? "Demenager la Reine" : "La Reine doit etre en forme",
                     (int)moveButton.x + 12, (int)moveButton.y + 10, 20, WHITE);
        }
        if (queenMove.active)
            DrawText("La Reine demenage...", 10, 160, 20, Color{ 240, 220, 150, 255 });

        {   // Population et ponte
            DrawText(TextFormat("Population : %d / %d", population, colony.popCap), 10, 202, 20,
                     population >= colony.popCap ? Color{ 255, 150, 120, 255 } : WHITE);
            bool hoverOpen = CheckCollisionPointRec(mouse, layOpenButton);
            DrawRectangleRec(layOpenButton, layPanelOpen ? Color{ 60, 110, 60, 230 }
                                          : hoverOpen    ? Color{ 80, 80, 80, 230 } : Color{ 45, 45, 45, 200 });
            DrawRectangleLinesEx(layOpenButton, 2, Color{ 200, 200, 200, 200 });
            DrawText("Pondre (P)", 22, 235, 20, WHITE);

            // File d'attente : une case par œuf commandé (clic pour annuler)
            for (int i = 0; i < MAX_LAY_QUEUE; ++i)
            {
                Rectangle q = queueSlot(i);
                bool filled = i < (int)colony.layQueue.size();
                bool hov    = filled && CheckCollisionPointRec(mouse, q);
                DrawRectangleRec(q, hov ? Color{ 120, 50, 50, 230 } : Color{ 35, 35, 35, 200 });
                DrawRectangleLinesEx(q, 1, Color{ 120, 120, 120, 200 });
                if (filled)
                {
                    const char* letter = TextFormat("%c", casteInfo(colony.layQueue[i]).name[0]);
                    DrawText(letter, (int)q.x + 10, (int)q.y + 5, 20, Color{ 245, 235, 210, 255 });
                }
            }

            if (layPanelOpen)
            {
                DrawRectangleRec(layPanel, Color{ 20, 20, 25, 235 });
                DrawRectangleLinesEx(layPanel, 2, Color{ 200, 200, 200, 200 });
                DrawText("Que doit pondre la Reine ?", (int)layPanel.x + 12, (int)layPanel.y + 10, 20, WHITE);
                for (int i = 0; i < CASTE_COUNT; ++i)
                {
                    const CasteInfo& c = casteInfo((Caste)i);
                    Rectangle r = casteRow(i);
                    bool hov = queueRoom && CheckCollisionPointRec(mouse, r);
                    DrawRectangleRec(r, hov ? Color{ 60, 110, 60, 230 } : Color{ 40, 40, 45, 220 });
                    Color txt = queueRoom ? WHITE : Color{ 130, 130, 130, 255 };
                    DrawText(c.name, (int)r.x + 10, (int)r.y + 7, 20, txt);
                    DrawText(c.role, (int)r.x + 150, (int)r.y + 9, 16, Color{ 180, 180, 180, 255 });
                    DrawText(TextFormat("%d", (int)c.cost), (int)(r.x + r.width - 40), (int)r.y + 7, 20,
                             Color{ 240, 200, 120, 255 });
                }
                const char* hint = queueRoom ? "Clic : ajouter a la file   |   clic sur un oeuf de la file : annuler"
                                             : "File pleine ou population maximale";
                DrawText(hint, (int)layPanel.x + 12, (int)(layPanel.y + layPanel.height - 22), 16, Color{ 170, 170, 170, 255 });
            }
            DrawText(layState.c_str(), 10, 268, 20, canLay ? Color{ 150, 230, 150, 255 } : Color{ 235, 190, 70, 255 });
        }

        DrawFPS(GetScreenWidth() - 90, 8);
        EndDrawing();
    }

    terrain.unload();
    UnloadRenderTexture(canvas);
    unloadWorkerTexture();
    unloadQueenTexture();
    CloseWindow();
    return 0;
}