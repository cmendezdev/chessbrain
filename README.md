# chessbrain

A UCI-compatible chess engine that evaluates positions using a hand-tuned evaluation function. Still loses to my coffee maker, but it plays legal chess and occasionally finds a tactic or two.

## What is this?

chessbrain is a chess engine I wrote in 2021 to understand how modern engines work under the hood. It speaks the [UCI protocol](http://wbec-ridderkerk.nl/html/UCIProtocol.html), so it plugs into any GUI that supports it (Arena, Cute Chess, SCID vs PC, etc.). The evaluation is a hand-tuned, PeSTO-style tapered eval interpolating between middlegame and endgame piece-square tables. It also has an optional NNUE mode that can load a trained network file for significantly stronger play, though honestly the hand-tuned eval is more fun to tinker with.

## Tech Stack

- **C++17** - no exotic features, just solid modern C++
- **CMake 3.16+** - standard build system
- **Stockfish NNUE architecture** - the network interface mirrors Stockfish's half-KP feature transformer design (circa 2021)
- **PeSTO piece-square tables** - public domain tables by Ronald Friederich, the gold standard for hobby engine eval baselines

## Prerequisites

- A C++17 compiler (GCC 9+, Clang 10+, MSVC 2019+)
- CMake 3.16 or later
- A UCI-compatible chess GUI (optional, for playing against it)

## Building

```bash
git clone https://github.com/cmendezdev/chessbrain.git
cd chessbrain
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

On Windows with Visual Studio:

```powershell
mkdir build && cd build
cmake .. -G "Visual Studio 16 2019"
cmake --build . --config Release
```

The binary lands at `build/chessbrain` (or `build/Release/chessbrain.exe` on Windows).

## Usage

### In a UCI GUI

Point your chess GUI at the `chessbrain` binary as a new UCI engine. That's it.

### Command-line UCI

```bash
./chessbrain
```

Then type UCI commands:

```
uci
id name chessbrain 0.1
id author Carlos Mendez
...
uciok

isready
readyok

position startpos moves e2e4 e7e5
go depth 6
info depth 1 seldepth 1 score cp 34 nodes 20 time 0 pv e2e4
...
bestmove e2e4

quit
```

### Quick eval check

```bash
./chessbrain --eval
```

Prints the static evaluation of the starting position in centipawns.

### UCI Options

| Option | Type | Default | Description |
|--------|------|---------|-------------|
| Hash | spin | 64 | Transposition table size in MB |
| NNUE Path | string | default.nnue | Path to an NNUE network file |

## Architecture

```
src/
├── types.h          # Core types: Piece, Square, Move encoding (16-bit packed)
├── board.h/cpp      # Board representation (mailbox + bitboards), FEN, make/unmake, Zobrist
├── movegen.h/cpp    # Pseudo-legal and legal move generation
├── evaluate.h/cpp   # Hand-tuned tapered evaluation (PeSTO tables)
├── search.h/cpp     # Alpha-beta with iterative deepening, quiescence, PVS, LMR
├── transposition.h/cpp  # Zobrist-keyed always-replace transposition table
├── nnue.h/cpp       # NNUE interface (half-KP accumulator, optional network loading)
├── uci.h/cpp        # UCI protocol handler (async search thread)
└── main.cpp         # Entry point

tests/
└── test_evaluate.cpp  # Unit tests for board, eval, and movegen
```

The search uses principal variation search (PVS) with late move reductions (LMR), killer move heuristic, history heuristic, and a transposition table. The quiescence search looks at captures only with delta pruning. It's not Stockfish, but it's a solid base.

## Why I built this

I got tired of treating chess engines as black boxes. I wanted to understand every moving part: how bitboards actually work, why tapered eval matters, the difference between PVS and plain alpha-beta, and why NNUE took over computer chess in 2020. The hardest bug I hit was a Zobrist hash collision in the transposition table that caused the engine to blunder its queen in an otherwise won endgame. Took me three evenings to trace it to the en passant hash update not being restored correctly in `unmake_move`. I still check that function twice before trusting any TT probe.

## Known limitations

- No proper null-move pruning (it's stubbed out). The board doesn't support passing a turn cleanly, and I never got around to fixing the interface. This costs about 2-3 ply of search depth in middlegame positions.
- The NNUE accumulator doesn't do incremental updates during search; it recomputes from scratch each evaluation. This makes the NNUE path about 3x slower than it should be.
- Three-fold repetition is not detected. The engine will happily draw by repetition without realizing it.
- No quiescence search SEE (static exchange evaluation). Captures are ordered by MVV-LVA, which is fine most of the time but occasionally misses hanging-piece tactics.

## License

MIT - see [LICENSE](LICENSE)

