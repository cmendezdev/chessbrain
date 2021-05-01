#pragma once

#include "types.h"
#include "board.h"
#include <vector>

namespace chessbrain {

/**
 * Pseudo-legal move generator.
 *
 * Generates all moves that are pseudo-legal (piece movement rules
 * satisfied, but the king may be left in check). The caller is
 * responsible for filtering to strictly legal moves via Board::make_move
 * and in_check checks.
 */
class MoveGenerator {
public:
    /**
     * Generate all pseudo-legal moves for the current side.
     * Appends to the provided vector.
     */
    static void generate_all(const Board& board, std::vector<Move>& moves);

    /**
     * Generate only capture moves (for quiescence search).
     */
    static void generate_captures(const Board& board, std::vector<Move>& moves);

    /**
     * Generate pseudo-legal moves, then filter to legal only.
     * This is the main entry point for search.
     */
    static void generate_legal(const Board& board, std::vector<Move>& moves);

private:
    static void generate_pawn_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_knight_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_bishop_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_rook_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_queen_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_king_moves(const Board& board, std::vector<Move>& moves, bool captures_only);
    static void generate_castling(const Board& board, std::vector<Move>& moves);

    // Add a move to the list, determining the correct flag
    static void add_move(std::vector<Move>& moves, Square from, Square to, const Board& board, uint16_t base_flag);
};

} // namespace chessbrain

