#pragma once

#include <cstdint>
#include <string>
#include <array>

namespace chessbrain {

// --- Enumerations ---

enum Color : int { WHITE = 0, BLACK = 1, COLOR_NB = 2 };

enum PieceType : int {
    PAWN = 0, KNIGHT = 1, BISHOP = 2, ROOK = 3, QUEEN = 4, KING = 5,
    PIECE_TYPE_NB = 6, NO_TYPE = 7
};

enum Piece : int {
    W_PAWN = 0,   W_KNIGHT = 1, W_BISHOP = 2, W_ROOK = 3, W_QUEEN = 4, W_KING = 5,
    B_PAWN = 6,   B_KNIGHT = 7, B_BISHOP = 8, B_ROOK = 9, B_QUEEN = 10, B_KING = 11,
    NO_PIECE = 12, PIECE_NB = 12
};

enum Square : int {
    A1=0,  B1=1,  C1=2,  D1=3,  E1=4,  F1=5,  G1=6,  H1=7,
    A2=8,  B2=9,  C2=10, D2=11, E2=12, F2=13, G2=14, H2=15,
    A3=16, B3=17, C3=18, D3=19, E3=20, F3=21, G3=22, H3=23,
    A4=24, B4=25, C4=26, D4=27, E4=28, F4=29, G4=30, H4=31,
    A5=32, B5=33, C5=34, D5=35, E5=36, F5=37, G5=38, H5=39,
    A6=40, B6=41, C6=42, D6=43, E6=44, F6=45, G6=46, H6=47,
    A7=48, B7=49, C7=50, D7=51, E7=52, F7=53, G7=54, H7=55,
    A8=56, B8=57, C8=58, D8=59, E8=60, F8=61, G8=62, H8=63,
    NO_SQ = 64
};

// --- Move encoding (16-bit packed integer) ---
//
// bits  0-5 : from square (0-63)
// bits  6-11: to square (0-63)
// bits 12-15: move flag
//
// Move flags:
//   0  = quiet move
//   1  = double pawn push
//   2  = king-side castle
//   3  = queen-side castle
//   4  = capture
//   5  = en passant capture
//   8  = knight promotion
//   9  = bishop promotion
//   10 = rook promotion
//   11 = queen promotion
//   (promotion+capture encoded by OR-ing with flag 4)

using Move = uint16_t;

constexpr Move NO_MOVE = 0;

constexpr uint16_t MOVE_FROM_SHIFT  = 0;
constexpr uint16_t MOVE_TO_SHIFT    = 6;
constexpr uint16_t MOVE_FLAG_SHIFT  = 12;

constexpr uint16_t MOVE_FROM_MASK   = 0x003F;
constexpr uint16_t MOVE_TO_MASK     = 0x0FC0;
constexpr uint16_t MOVE_FLAG_MASK   = 0xF000;

constexpr uint16_t FLAG_QUIET       = 0;
constexpr uint16_t FLAG_DOUBLE_PUSH = 1;
constexpr uint16_t FLAG_KCASTLE     = 2;
constexpr uint16_t FLAG_QCASTLE     = 3;
constexpr uint16_t FLAG_CAPTURE     = 4;
constexpr uint16_t FLAG_EP          = 5;
constexpr uint16_t FLAG_NPROM       = 8;
constexpr uint16_t FLAG_BPROM       = 9;
constexpr uint16_t FLAG_RPROM       = 10;
constexpr uint16_t FLAG_QPROM       = 11;

// Move construction / extraction (inline for speed)
inline Move build_move(Square from, Square to, uint16_t flag) {
    return static_cast<Move>(
        (static_cast<uint16_t>(from)  << MOVE_FROM_SHIFT) |
        (static_cast<uint16_t>(to)    << MOVE_TO_SHIFT)   |
        (flag                        << MOVE_FLAG_SHIFT)
    );
}

inline Square move_from(Move m) { return Square((m >> MOVE_FROM_SHIFT) & 0x3F); }
inline Square move_to(Move m)   { return Square((m >> MOVE_TO_SHIFT)   & 0x3F); }
inline uint16_t move_flag(Move m) { return uint16_t((m >> MOVE_FLAG_SHIFT) & 0xF); }

inline bool move_is_capture(Move m) {
    uint16_t f = move_flag(m);
    return f == FLAG_CAPTURE || f == FLAG_EP ||
           f == (FLAG_CAPTURE | FLAG_NPROM) || f == (FLAG_CAPTURE | FLAG_BPROM) ||
           f == (FLAG_CAPTURE | FLAG_RPROM) || f == (FLAG_CAPTURE | FLAG_QPROM);
}

inline bool move_is_promotion(Move m) {
    uint16_t f = move_flag(m);
    return f >= FLAG_NPROM;
}

inline PieceType move_promotion_piece(Move m) {
    uint16_t f = move_flag(m) & 0x7; // strip capture bit if present
    switch (f) {
        case FLAG_NPROM: return KNIGHT;
        case FLAG_BPROM: return BISHOP;
        case FLAG_RPROM: return ROOK;
        case FLAG_QPROM: return QUEEN;
        default: return NO_TYPE;
    }
}

// --- Constants ---

// Material values in centipawns
constexpr int PAWN_VAL   = 100;
constexpr int KNIGHT_VAL = 320;
constexpr int BISHOP_VAL = 330;
constexpr int ROOK_VAL   = 500;
constexpr int QUEEN_VAL  = 900;
constexpr int KING_VAL   = 20000;

constexpr int PIECE_VALUE[6] = {
    PAWN_VAL, KNIGHT_VAL, BISHOP_VAL, ROOK_VAL, QUEEN_VAL, KING_VAL
};

// Search bounds
constexpr int INF  = 30000;
constexpr int MATE = 20000;
constexpr int DRAW = 0;

constexpr int MAX_DEPTH  = 64;
constexpr int MAX_MOVES  = 256;
constexpr int MAX_PLY    = 128;

// Castling rights bitfield
constexpr uint8_t CASTLE_WK = 1;
constexpr uint8_t CASTLE_WQ = 2;
constexpr uint8_t CASTLE_BK = 4;
constexpr uint8_t CASTLE_BQ = 8;
constexpr uint8_t CASTLE_ALL = 15;

// --- Utility functions ---

inline Color operator~(Color c) { return Color(c ^ 1); }

inline Piece make_piece(Color c, PieceType pt) {
    return Piece(static_cast<int>(c) * 6 + static_cast<int>(pt));
}

inline Color color_of(Piece p) {
    return Color(static_cast<int>(p) / 6);
}

inline PieceType type_of(Piece p) {
    return PieceType(static_cast<int>(p) % 6);
}

inline int rank_of(Square sq) { return static_cast<int>(sq) / 8; }
inline int file_of(Square sq) { return static_cast<int>(sq) % 8; }

inline Square make_square(int rank, int file) {
    return Square(rank * 8 + file);
}

inline bool sq_ok(Square sq) {
    return sq >= A1 && sq <= H8;
}

// String conversion helpers
std::string square_to_str(Square sq);
Square str_to_square(const std::string& s);
std::string move_to_str(Move m, bool long_format = false);
Move str_to_move(const std::string& s);

// File / rank character helpers
inline char file_char(int f) { return static_cast<char>('a' + f); }
inline char rank_char(int r) { return static_cast<char>('1' + r); }

} // namespace chessbrain
