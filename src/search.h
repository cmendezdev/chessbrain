#pragma once

#include "types.h"
#include "board.h"
#include "transposition.h"
#include "evaluate.h"
#include "nnue.h"
#include <vector>
#include <atomic>
#include <chrono>
#include <thread>

namespace chessbrain {

/**
 * Search context passed down through the recursive search.
 * Carries time controls, killer moves, history table, and the
 * stop flag for UCI "stop" command handling.
 */
struct SearchContext {
    std::atomic<bool>* stop_flag;

    // Time management
    std::chrono::steady_clock::time_point start_time;
    int64_t time_limit_ms;       // hard time limit in milliseconds
    int64_t soft_time_limit_ms;  // soft limit: finish current iteration
    bool infinite;               // true = search forever (go infinite)
    int max_depth;               // maximum search depth (from "go depth N")

    // Move ordering heuristics
    Move killer_moves[2][MAX_DEPTH];   // [0 = killer A, 1 = killer B][ply]
    int  history[64][64];              // [from][to] history scores

    // Statistics
    uint64_t nodes_searched;
    int      sel_depth;               // maximum selective depth reached

    // Best move from the root
    Move     best_move;
    int      best_score;

    SearchContext()
        : stop_flag(nullptr)
        , time_limit_ms(0)
        , soft_time_limit_ms(0)
        , infinite(false)
        , max_depth(MAX_DEPTH)
        , nodes_searched(0)
        , sel_depth(0)
        , best_move(NO_MOVE)
        , best_score(0)
    {
        std::memset(killer_moves, 0, sizeof(killer_moves));
        std::memset(history, 0, sizeof(history));
    }
};

/**
 * Alpha-beta search with iterative deepening, quiescence search,
 * transposition table, null-move pruning, and late move reductions.
 */
class SearchEngine {
public:
    SearchEngine();

    /**
     * Start a search from the given position.
     * Runs until time is up or the stop flag is set.
     * Returns the best move found.
     */
    Move search(const Board& board, SearchContext& ctx);

    /**
     * Set the transposition table size in megabytes.
     */
    void set_tt_size(int size_mb);

    /**
     * Clear the transposition table.
     */
    void clear_tt();

    /**
     * Set the NNUE evaluator (can be nullptr to use hand-tuned eval).
     */
    void set_nnue(NNUE* nnue);

private:
    // Iterative deepening loop
    Move iterative_deepen(Board& board, SearchContext& ctx);

    // Main alpha-beta search
    int alpha_beta(Board& board, int depth, int alpha, int beta,
                   SearchContext& ctx, int ply, bool do_null);

    // Quiescence search (captures only)
    int quiesce(Board& board, int alpha, int beta,
                SearchContext& ctx, int ply);

    // Move ordering: score moves for better pruning
    void score_moves(const Board& board, const std::vector<Move>& moves,
                     Move tt_move, int ply, SearchContext& ctx,
                     std::vector<int>& scores) const;

    // Check if time is up
    bool should_stop(const SearchContext& ctx) const;

    // Return mate score adjusted for ply distance
    static int mate_in(int ply);
    static int mated_in(int ply);

    TranspositionTable tt_;
    Evaluator evaluator_;
    NNUE* nnue_; // optional NNUE evaluator
};

} // namespace chessbrain
