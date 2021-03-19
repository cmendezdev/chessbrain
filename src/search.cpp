#include "search.h"
#include "movegen.h"
#include <algorithm>
#include <iostream>
#include <cstring>

namespace chessbrain {

SearchEngine::SearchEngine()
    : tt_(64)
    , evaluator_()
    , nnue_(nullptr)
{
}

void SearchEngine::set_tt_size(int size_mb) {
    tt_ = TranspositionTable(size_mb);
}

void SearchEngine::clear_tt() {
    tt_.clear();
}

void SearchEngine::set_nnue(NNUE* nnue) {
    nnue_ = nnue;
}

int SearchEngine::mate_in(int ply) {
    return MATE - ply;
}

int SearchEngine::mated_in(int ply) {
    return -MATE + ply;
}

bool SearchEngine::should_stop(const SearchContext& ctx) const {
    if (ctx.infinite) return false;
    if (ctx.stop_flag && ctx.stop_flag->load(std::memory_order_relaxed)) return true;

    auto elapsed = std::chrono::steady_clock::now() - ctx.start_time;
    auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();

    return elapsed_ms >= ctx.time_limit_ms;
}

void SearchEngine::score_moves(const Board& board, const std::vector<Move>& moves,
                                Move tt_move, int ply, SearchContext& ctx,
                                std::vector<int>& scores) const {
    scores.resize(moves.size());

    for (size_t i = 0; i < moves.size(); ++i) {
        Move m = moves[i];
        int score = 0;

        if (m == tt_move) {
            score = 1000000;
        } else if (move_is_capture(m)) {
            Piece victim = board.piece_on(move_to(m));
            Piece attacker = board.piece_on(move_from(m));
            if (victim != NO_PIECE && attacker != NO_PIECE) {
                score = 100000 + PIECE_VALUE[type_of(victim)] - type_of(attacker);
            } else {
                score = 100000 + PAWN_VAL - PAWN;
            }
        } else if (m == ctx.killer_moves[0][ply]) {
            score = 90000;
        } else if (m == ctx.killer_moves[1][ply]) {
            score = 80000;
        } else {
            score = ctx.history[move_from(m)][move_to(m)];
        }

        scores[i] = score;
    }
}

int SearchEngine::quiesce(Board& board, int alpha, int beta,
                           SearchContext& ctx, int ply) {
    ctx.nodes_searched++;
    if (ply > ctx.sel_depth) ctx.sel_depth = ply;

    if ((ctx.nodes_searched & 2047) == 0 && should_stop(ctx)) {
        return 0;
    }

    int stand_pat;
    if (nnue_ && nnue_->is_loaded()) {
        stand_pat = nnue_->evaluate(board);
    } else {
        stand_pat = evaluator_.evaluate(board);
    }

    if (board.side_to_move() == BLACK) stand_pat = -stand_pat;

    if (stand_pat >= beta) return beta;
    if (stand_pat > alpha) alpha = stand_pat;

    std::vector<Move> captures;
    MoveGenerator::generate_captures(board, captures);

    std::vector<int> scores;
    score_moves(board, captures, NO_MOVE, ply, ctx, scores);

    std::vector<size_t> indices(captures.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = i;
    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        return scores[a] > scores[b];
    });

    for (size_t idx : indices) {
        Move m = captures[idx];

        Piece victim = board.piece_on(move_to(m));
        int capture_gain = (victim != NO_PIECE) ? PIECE_VALUE[type_of(victim)] : PAWN_VAL;
        if (stand_pat + capture_gain + 200 < alpha) continue;

        if (board.make_move(m)) {
            int score = -quiesce(board, -beta, -alpha, ctx, ply + 1);
            board.unmake_move();

            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
    }

    return alpha;
}

int SearchEngine::alpha_beta(Board& board, int depth, int alpha, int beta,
                              SearchContext& ctx, int ply, bool do_null) {
    ctx.nodes_searched++;
    if (ply > ctx.sel_depth) ctx.sel_depth = ply;

    if ((ctx.nodes_searched & 2047) == 0 && should_stop(ctx)) {
        return 0;
    }

    if (board.halfmove_clock() >= 100) {
        return DRAW;
    }

    // --- Transposition table probe ---
    const TTEntry* tt_entry = tt_.probe(board.hash_key());
    Move tt_move = NO_MOVE;
    if (tt_entry && tt_entry->depth >= depth) {
        tt_move = tt_entry->best_move;
        if (tt_entry->flag == TT_EXACT) {
            return tt_entry->score;
        } else if (tt_entry->flag == TT_LOWER_BOUND && tt_entry->score >= beta) {
            return tt_entry->score;
        } else if (tt_entry->flag == TT_UPPER_BOUND && tt_entry->score <= alpha) {
            return tt_entry->score;
        }
    } else if (tt_entry) {
        tt_move = tt_entry->best_move;
    }

    // Leaf node
    if (depth <= 0) {
        return quiesce(board, alpha, beta, ctx, ply);
    }

    // Check extension
    if (board.in_check()) {
        depth++;
    }

    // Null-move pruning (stubbed - see README)
    if (do_null && depth >= 3 && !board.in_check()) {
        int piece_count =
            static_cast<int>(board.piece_list(board.side_to_move(), KNIGHT).size()) +
            static_cast<int>(board.piece_list(board.side_to_move(), BISHOP).size()) +
            static_cast<int>(board.piece_list(board.side_to_move(), ROOK).size()) +
            static_cast<int>(board.piece_list(board.side_to_move(), QUEEN).size());
        if (piece_count > 0) {
            // Null move would go here with proper pass_turn support
        }
    }

    // Generate legal moves
    std::vector<Move> moves;
    MoveGenerator::generate_legal(board, moves);

    if (moves.empty()) {
        if (board.in_check()) {
            return mated_in(ply);
        }
        return DRAW;
    }

    // Score and order moves
    std::vector<int> scores;
    score_moves(board, moves, tt_move, ply, ctx, scores);

    std::vector<size_t> indices(moves.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = i;
    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        return scores[a] > scores[b];
    });

    Move best_move_in_node = NO_MOVE;
    int best_score = -INF;
    uint16_t bound = TT_UPPER_BOUND;
    int moves_made = 0;

    for (size_t idx : indices) {
        Move m = moves[idx];

        if (!board.make_move(m)) continue;
        moves_made++;

        int score;

        // Late move reduction for moves searched late in the list
        if (moves_made >= 4 && depth >= 3 && !move_is_capture(m) &&
            !move_is_promotion(m) && !board.in_check()) {
            int reduction = 1;
            if (moves_made > 6)  reduction = 2;
            if (moves_made > 12) reduction = 3;

            // Reduced zero-window search
            score = -alpha_beta(board, depth - 1 - reduction, -alpha - 1, -alpha,
                                ctx, ply + 1, true);
            // If it looks promising, re-search with full depth
            if (score > alpha) {
                score = -alpha_beta(board, depth - 1, -alpha - 1, -alpha,
                                    ctx, ply + 1, true);
            }
        } else if (moves_made == 1) {
            // First move: full window
            score = -alpha_beta(board, depth - 1, -beta, -alpha,
                                ctx, ply + 1, true);
        } else {
            // Zero-window search for remaining moves
            score = -alpha_beta(board, depth - 1, -alpha - 1, -alpha,
                                ctx, ply + 1, true);
            if (score > alpha && score < beta) {
                // Re-search with full window (PVS)
                score = -alpha_beta(board, depth - 1, -beta, -alpha,
                                    ctx, ply + 1, true);
            }
        }

        board.unmake_move();

        if (should_stop(ctx)) return 0;

        if (score > best_score) {
            best_score = score;
            best_move_in_node = m;
        }

        if (score >= beta) {
            if (!move_is_capture(m)) {
                if (m != ctx.killer_moves[0][ply]) {
                    ctx.killer_moves[1][ply] = ctx.killer_moves[0][ply];
                    ctx.killer_moves[0][ply] = m;
                }
                ctx.history[move_from(m)][move_to(m)] += depth * depth;
                if (ctx.history[move_from(m)][move_to(m)] > 50000) {
                    for (int i = 0; i < 64; ++i)
                        for (int j = 0; j < 64; ++j)
                            ctx.history[i][j] /= 2;
                }
            }
            bound = TT_LOWER_BOUND;
            tt_.store(board.hash_key(), depth, best_score, bound, best_move_in_node);
            return beta;
        }

        if (score > alpha) {
            alpha = score;
            bound = TT_EXACT;
        }
    }

    // Store result in transposition table
    if (best_move_in_node != NO_MOVE) {
        tt_.store(board.hash_key(), depth, best_score, bound, best_move_in_node);
    }

    // At the root, remember the best move for the UCI loop
    if (ply == 0 && best_move_in_node != NO_MOVE) {
        ctx.best_move = best_move_in_node;
    }

    return alpha;
}

Move SearchEngine::iterative_deepen(Board& board, SearchContext& ctx) {
    ctx.nodes_searched = 0;
    ctx.sel_depth = 0;
    Move best_move = NO_MOVE;

    tt_.age();

    for (int depth = 1; depth <= ctx.max_depth; ++depth) {
        int score = alpha_beta(board, depth, -INF, INF, ctx, 0, true);

        if (should_stop(ctx) && !ctx.infinite) {
            break;
        }

        // Retrieve best move: prefer what alpha_beta set at ply 0,
        // fall back to TT probe
        if (ctx.best_move == NO_MOVE) {
            const TTEntry* tt_root = tt_.probe(board.hash_key());
            if (tt_root && tt_root->best_move != NO_MOVE) {
                ctx.best_move = tt_root->best_move;
            }
        }
        best_move = ctx.best_move;

        // UCI info output
        auto elapsed = std::chrono::steady_clock::now() - ctx.start_time;
        auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();

        std::cout << "info depth " << depth
                  << " seldepth " << ctx.sel_depth
                  << " score ";

        if (abs(score) >= MATE - MAX_DEPTH) {
            int mate_plies = MATE - abs(score);
            int mate_moves = (mate_plies + 1) / 2;
            std::cout << "mate " << (score > 0 ? mate_moves : -mate_moves);
        } else {
            std::cout << "cp " << score;
        }

        std::cout << " nodes " << ctx.nodes_searched
                  << " time " << elapsed_ms;

        if (best_move != NO_MOVE) {
            std::cout << " pv " << move_to_str(best_move);
        }
        std::cout << std::endl;

        if (abs(score) >= MATE - MAX_DEPTH) break;
        if (!ctx.infinite && elapsed_ms > ctx.soft_time_limit_ms) break;
    }

    return best_move;
}

Move SearchEngine::search(const Board& board, SearchContext& ctx) {
    if (nnue_ && nnue_->is_loaded()) {
        nnue_->reset(board);
    }

    Board work_board(board);
    Move best = iterative_deepen(work_board, ctx);

    if (best == NO_MOVE) {
        std::vector<Move> moves;
        MoveGenerator::generate_legal(board, moves);
        if (!moves.empty()) best = moves[0];
    }

    return best;
}

} // namespace chessbrain

