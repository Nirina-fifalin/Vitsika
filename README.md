# Vitsika

A 2D ant colony simulation game in C++20 and raylib. You plan the rooms, and the ants find their own way to dig, forage and feed the Queen. *Vitsika* means "ant" in Malagasy.

![Ants digging a new room](docs/demo.gif)

**Status: in development.** The main loop is playable. The interface is in French.

## Build and run

You need **CMake 3.24+**, a **C++20 compiler** and **Git**. CMake downloads raylib 5.5 automatically, so the first build needs an internet connection.

### Windows (Visual Studio 2022)

Install the "Desktop development with C++" workload, then either:

- open the folder in Visual Studio, choose `x64-Release`, select `vitsika.exe` as the startup item and run it, or
- use a terminal:

```powershell
git clone https://github.com/Nirina-fifalin/Vitsika.git
cd Vitsika
cmake -S . -B build
cmake --build build --config Release
.\build\Release\vitsika.exe
```

### Linux (Ubuntu / Debian)

```bash
sudo apt install build-essential cmake git libx11-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxi-dev libgl1-mesa-dev libwayland-dev libxkbcommon-dev wayland-protocols
git clone https://github.com/Nirina-fifalin/Vitsika.git
cd Vitsika
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/vitsika
```

## Try it in 5 minutes

The Queen starts weak and without food, so the first goal is to reach the surface.

1. Move the camera **up** until you see the grass.
2. Press **5** and place the entrance on a flat part of the surface. The shape turns **green** when the place is valid. **Left-click** to confirm.
3. The ants dig the tunnel, then bring food back. The Queen starts to eat.
4. Press **2** and place a granary underground to store more food.
5. When you have 30 food, press **P** and choose which ant the Queen should lay.
6. Press **3** and build a brood chamber to raise the population limit.

## Controls

| Action | Input |
|---|---|
| Move the camera | Arrow keys, or the W A S D positions (Z Q S D on AZERTY) |
| Move faster | Left Shift |
| Zoom | Mouse wheel |
| Royal chamber / Granary / Brood chamber / Cistern / Entrance | 1 / 2 / 3 / 4 / 5 |
| Place the room | Left click |
| Cancel the selection | Right click |
| Open the egg-laying panel | P |
| Full screen / window | F11 |
| Quit | Esc |

## How it works

- **World:** a generated grid of 3,600 × 1,800 cells with several soil types (noise by FastNoiseLite).
- **Tunnels:** Dijkstra on a simplified grid finds the cheapest corridor from a new room to the colony, depending on the soil.
- **Digging:** the work spreads in waves from the existing tunnels, and workers share the building sites.
- **Ant movement:** weighted paths make ants prefer the floor to walls and ceilings.
- **Performance:** only the changed part of the map is redrawn, and path searches have a limit.
- **Light:** glowing mushrooms and spores light the nest, and the light spreads through the tunnels.

| Folder | Content |
|---|---|
| `src/world/` | Map generation, rooms, digging plan, corridors, food |
| `src/entities/` | Queen, workers, nurses, brood, shared colony data |
| `src/render/` | Terrain, light and background |

## Still in progress

- Soldiers have no enemies to fight yet
- The cistern can be built (only in clay), but water is not used yet
- Debug lines and texts are still visible on screen
- No automated tests yet

## Credits

Built with [raylib](https://www.raylib.com/) and [FastNoiseLite](https://github.com/Auburn/FastNoiseLite) (MIT).
