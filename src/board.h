#pragma once

#include "types.h"
#include <string>
#include <vector>
#include <cstdint>

namespace chessbrain {

// Forward declarations
struct UndoInfo;

/**
 * Board state with full game history for make/unmake.
 *
 * Uses a mailbox (8x8 array) representation with supplementary bitboards
 * for fast occupancy tests. Zobrist hashing is maintained incrementally
 * during make_move for efficient transposition table lookups.
 */
class Board {
public:
    Board();
    explicit Board(const std::string& fen);

    // --- Setup ---
    void set_fen(const std::string& fen);
    std::string fen() const;

    // --- Move execution ---
    bool make_move(Move m);
    void unmake_move();

    // --- Queries ---
    Piece piece_on(Square sq) const;
    Color side_to_move() const;
    uint64_t hash_key() const;
    uint64_t pawn_key() const;        // hash of pawn structure only (for pawn cache)
    int halfmove_clock() const;
    int fullmove_number() const;
    Square ep_square() const;
    uint8_t castling_rights() const;
    int ply() const;

    // --- Attack / check detection ---
    bool is_square_attacked(Square sq, Color by) const;
    bool in_check() const;
    bool is_legal(Move m) const;

    // --- Bitboard helpers ---
    uint64_t pieces(Color c) const;
    uint64_t pieces(Color c, PieceType pt) const;
    uint64_t all_pieces() const;

    // --- Piece lists (for move generation) ---
    const std::vector<Square>& piece_list(Color c, PieceType pt) const;
    Square king_square(Color c) const;

    // --- Static utility ---
    static void init_zobrist();

private:
    // --- Internal helpers ---
    void clear();
    void place_piece(Square sq, Piece p);
    void remove_piece(Square sq);
    void move_piece(Square from, Square to);
    void update_zobrist_piece(Square sq, Piece p);
    void update_zobrist_castling();
    void update_zobrist_ep();
    void update_piece_lists();

    // --- Board array ---
    Piece squares_[64];

    // --- Bitboards ---
    uint64_t by_color_[2];
    uint64_t by_type_[6];

    // --- Piece lists (fast iteration for movegen) ---
    std::vector<Square> piece_list_[2][6];  // [color][piecetype]
    Square king_sq_[2];

    // --- State ---
    Color side_to_move_;
    uint8_t castling_rights_;
    Square ep_square_;
    int halfmove_clock_;
    int fullmove_number_;
    int ply_;

    // --- Zobrist ---
    uint64_t hash_key_;
    uint64_t pawn_hash_key_;

    // --- Undo stack ---
    std::vector<UndoInfo> undo_stack_;

    // --- Zobrist tables (shared across all boards) ---
    static uint64_t zobrist_pieces_[12][64];
    static uint64_t zobrist_castling_[16];
    static uint64_t zobrist_ep_[64];
    static uint64_t zobrist_side_;
    static bool zobrist_initialized_;
};

/**
 * Stores enough information to undo a single move.
 */
struct UndoInfo {
    Move move;
    Piece captured;
    uint8_t castling_rights;
    Square ep_square;
    int halfmove_clock;
    uint64_t hash_key;
    uint64_t pawn_hash_key;

    UndoInfo() : move(NO_MOVE), captured(NO_PIECE), castling_rights(0),
                 ep_square(NO_SQ), halfmove_clock(0), hash_key(0), pawn_hash_key(0) {}
};

} // namespace chessbrain
