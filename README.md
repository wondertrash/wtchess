# wtchess

A chess analysis tool built in C++ with SDL3. Play through positions, explore variations, and get real-time engine suggestions - all in a clean, native GUI.

## Features

**Gameplay**
- Full legal move generation for all piece types - castling, en passant, promotion
- Promotion picker - choose between Queen, Rook, Bishop, or Knight
- Threefold repetition detection

**Analysis**
- Real-time top 3 move suggestions in Standard Algebraic Notation, computed on a background thread
- Evaluation bar - sigmoid-mapped score display (like chess.com), always from White's perspective
- Adjustable engine search depth (1–10)

**History & Navigation**
- Full move history - step backward and forward through any position
- Branching - navigate to a past position and play a different move to explore an alternative line
- Arrow keys and sidebar buttons for navigation

**Engine - Shannon-inspired evaluation**
- Material balance (Shannon's KQRBNP weights)
- Piece-square tables for positional bonuses
- Piece mobility scoring - penalizes cramped pieces
- Pawn structure - penalties for doubled and isolated pawns
- Passed pawn detection with rank-scaled bonuses
- Phase-interpolated king safety - hides in middlegame, centralizes in endgame
- Passed pawn endgame incentive - aggressively rewards pushing advanced pawns

**Search**
- Negamax with alpha-beta pruning
- Iterative deepening
- Transposition table (1M entries, ~16MB)
- Quiescence search - extends through captures to prevent horizon effect
- MVV-LVA and TT move ordering

## Tech Stack

- **C++20**
- **SDL3** - window, rendering, input
- **SDL3_ttf** - sidebar text rendering
- **stb_image** - header-only PNG loader, no extra runtime dependency
- **CMake 3.20+**
- **vcpkg** - dependency management (Windows)

## Building

### Windows (Visual Studio + vcpkg)

**1. Install dependencies via vcpkg**
```powershell
vcpkg install sdl3 sdl3-ttf --triplet x64-windows
```

**2. Add vcpkg toolchain to `CMakePresets.json`**

In the `windows-base` configuration:
```json
"cacheVariables": {
    "CMAKE_TOOLCHAIN_FILE": "C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake"
}
```

**3. Open in Visual Studio**, select the `x64-Debug` preset, and build.

### macOS (Homebrew)

```bash
brew install sdl3 sdl3_ttf
cmake -B build && cmake --build build
```

### Linux

SDL3 and SDL3_ttf are not yet in most package managers - build from source:

```bash
# SDL3
git clone https://github.com/libsdl-org/SDL.git -b main
cd SDL && cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build && sudo cmake --install build && cd ..

# SDL3_ttf
git clone https://github.com/libsdl-org/SDL_ttf.git -b main
cd SDL_ttf && cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build && sudo cmake --install build && cd ..

# wtchess
cmake -B build && cmake --build build
```

## Running

```bash
./chess
```

> **Note:** Run the executable directly (not through the Visual Studio debugger) - SDL3's renderer can conflict with the MSVC debug runtime. Use `Ctrl+F5` in Visual Studio, or run the `.exe` from File Explorer.

### Piece images

Drop 12 PNG files into `assets/pieces/` next to the executable:

```
wP.png  wN.png  wB.png  wR.png  wQ.png  wK.png
bP.png  bN.png  bB.png  bR.png  bQ.png  bK.png
```

The [Lichess piece sets](https://github.com/lichess-org/lila/tree/master/public/piece) are free (CC BY 4.0). The **cburnett** set is recommended.

Without images, pieces render as colored rectangles.

## Controls

| Input | Action |
|---|---|
| Left click | Select piece / make move |
| Left click (promotion) | Choose promotion piece from picker |
| `←` / `,` | Previous move |
| `→` / `.` | Next move |
| `<<` button | Jump to start |
| `>>` button | Jump to latest move |
| `+` / `=` | Increase analysis depth |
| `-` | Decrease analysis depth |
| `Escape` | Quit |

**Branching:** Navigate to any past position and make a move - the future history is discarded and a new line begins from that point. Useful for undoing mistakes or exploring what-ifs.

## Project Structure

```
src/
├── main.cpp          Entry point, initialization
├── board.h/cpp       Bitboard representation, FEN parsing, Zobrist hashing
├── movegen.h/cpp     Legal move generation (all piece types, special moves)
├── eval.h/cpp        Position evaluation (Shannon-inspired)
├── search.h/cpp      Negamax alpha-beta, iterative deepening, transposition table
└── gui.h/cpp         SDL3 rendering, input, sidebar, history navigation
assets/
└── pieces/           PNG piece images (not included, see above)
```

## Evaluation

The evaluation function is directly inspired by Claude Shannon's 1950 paper *Programming a Computer for Playing Chess*, which first formalized chess engine design. Shannon's formula:

```
f(p) = 200(K-K') + 9(Q-Q') + 5(R-R') + 3(B-B'+N-N') + (P-P')
       - 0.5(D-D' + S-S' + I-I') + 0.1(M-M')
```

Where D = doubled pawns, S = blocked pawns, I = isolated pawns, M = mobility.

This engine implements all of the above plus:
- Piece-square tables for positional refinement
- Phase detection (middlegame → endgame) to interpolate king safety behavior
- Rank-scaled passed pawn bonuses that grow aggressively in endgames
