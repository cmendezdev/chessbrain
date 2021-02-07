#pragma once

#include "types.h"
#include "board.h"

namespace chessbrain {

/**
 * Hand-tuned evaluation function.
 *
 * Uses tapered evaluation: interpolates between middlegame and endgame
 * scores based on the total material remaining on the board. The
 * piece-square tables are derived from the well-known PeSTO tables
 * (public domain, by Ronald Friederich).
 *
 * Evaluates from White's perspective: positive = white advantage.
 */
class Evaluator {
public:
    Evaluator();

    /**
     * Full static evaluation of the current position.
     * Returns score in centipawns from White's perspective.
     */
    int evaluate(const Board& board) const;

    /**
     * Material-only evaluation (for lazy eval cutoff).
     */
    int evaluate_material(const Board& board) const;

    /**
     * Game phase value: 0 = pure endgame, 24 = pure middlegame.
     * Used to interpolate between MG and EG tables.
     */
    static int game_phase(const Board& board);

    // Exposed for testing
    static int mg_table(PieceType pt, Square sq);
    static int eg_table(PieceType pt, Square sq);

private:
    // --- Tapered evaluation helpers ---
    int eval_pawns(const Board& board, Color us) const;
    int eval_knights(const Board& board, Color us) const;
    int eval_bishops(const Board& board, Color us) const;
    int eval_rooks(const Board& board, Color us) const;
    int eval_queens(const Board& board, Color us) const;
    int eval_kings(const Board& board, Color us) const;

    int eval_pawn_structure(const Board& board, Color us) const;
    int eval_bishop_pair(const Board& board, Color us) const;
    int eval_king_safety(const Board& board, Color us) const;
    int eval_mobility(const Board& board, Color us) const;

    // Piece-square tables [piece_type][square] in centipawns
    // Indexed from White's perspective; flip for Black
    static int mg_pawn_table_[64];
    static int eg_pawn_table_[64];
    static int mg_knight_table_[64];
    static int eg_knight_table_[64];
    static int mg_bishop_table_[64];
    static int eg_bishop_table_[64];
    static int mg_rook_table_[64];
    static int eg_rook_table_[64];
    static int mg_queen_table_[64];
    static int eg_queen_table_[64];
    static int mg_king_table_[64];
    static int eg_king_table_[64];

    static bool tables_initialized_;
    static void init_tables();

    // Game phase weight constants
    static constexpr int MAX_PHASE = 24;
};

} // namespace chessbrain
