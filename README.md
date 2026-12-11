# BetaGo

A fast, from-scratch C++17 Go engine and search benchmark. No neural networks, no external libraries—just classical game-tree search and Monte Carlo methods tested head-to-head on configurable `N×N` boards.

## Algorithms

* **Plain MCTS (`src/mcts.cpp`)** — Flat Monte Carlo rollouts distributing simulations evenly across root moves.
* **MCTS + UCT (`src/mcts_uct.cpp`)** — Upper Confidence Bounds applied to Trees with a flat node-pool arena.
* **MCTS + RAVE (`src/mcts_rave.cpp`)** — Rapid Action Value Estimation (AMAF) blended with UCT to handle Go's large branching factor.
* **Alpha–Beta (`src/alpha_beta.cpp`)** — Depth-limited Minimax with alpha–beta pruning and static board evaluation.

## Benchmarks

We evaluate all four agents across:
1. Round-robin win rates (with color swapping)
2. Win rate vs. simulations per move
3. Wall-clock time per move
4. Variance of root value estimates across fixed mid-game states

## Build

Requires CMake 3.16 or newer and a C++17 compiler.

From the repository root:

```bash
cmake -S . -B build
cmake --build build --config Release
```

The CMake build copies `config/config.json` into the output directory.

## Run

Pass a configuration file as the first argument. If no argument is
provided, the executable searches for `config/config.json`.

### Windows

```powershell
.\build\Release\go_engine.exe .\config\config.json
```

### Linux and macOS

```bash
./build/go_engine ./config/config.json
```

The program prints the selected move, its estimated value, search time,
and the resulting board.
