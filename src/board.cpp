#include "board.h"
#include <cassert>
#include <cstring>
#include <sstream>
#include <random>
#include <algorithm>

namespace chessbrain {

// --- Static member definitions ---
uint64_t Board::zobrist_pieces_[12][64];
uint64_t Board::zobrist_castling_[16];
uint64_t Board::zobrist_ep_[64];
uint64_t Board::zobrist_side_;
bool Board::zobrist_initialized_ = false;

// Xorshift64* PRNG for deterministic Zobrist key generation
static uint64_t xorshift64_state = 0xDEADBEEFCAFEBABEULL;

static uint64_t xorshift64() {
    uint64_t x = xorshift64_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    xorshift64_state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

void Board::init_zobrist() {
    if (zobrist_initialized_) return;

    // Seed with a fixed value for reproducibility
    xorshift64_state = 0x0123456789ABCDEFULL;

    for (int p = 0; p < 12; ++p) {
        for (int sq = 0; sq < 64; ++sq) {
            zobrist_pieces_[p][sq] = xorshift64();
        }
    }

    for (int i = 0; i < 16; ++i) {
        zobrist_castling_[i] = xorshift64();
    }

    for (int sq = 0; sq < 64; ++sq) {
        zobrist_ep_[sq] = (rank_of(Square(sq)) == 2 || rank_of(Square(sq)) == 5)
                          ? xorshift64() : 0ULL;
    }

    zobrist_side_ = xorshift64();
    zobrist_initialized_ = true;
}

// --- Construction ---

Board::Board() {
    if (!zobrist_initialized_) init_zobrist();
    clear();
    set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

Board::Board(const std::string& fen) {
    if (!zobrist_initialized_) init_zobrist();
    clear();
    set_fen(fen);
}

void Board::clear() {
    std::fill(std::begin(squares_), std::end(squares_), NO_PIECE);
    by_color_[WHITE] = 0ULL;
    by_color_[BLACK] = 0ULL;
    for (int t = 0; t < 6; ++t) by_type_[t] = 0ULL;
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 6; ++t)
            piece_list_[c][t].clear();
    king_sq_[WHITE] = NO_SQ;
    king_sq_[BLACK] = NO_SQ;
    side_to_move_ = WHITE;
    castling_rights_ = 0;
    ep_square_ = NO_SQ;
    halfmove_clock_ = 0;
    fullmove_number_ = 1;
    ply_ = 0;
    hash_key_ = 0ULL;
    pawn_hash_key_ = 0ULL;
    undo_stack_.clear();
}

// --- FEN parsing ---

void Board::set_fen(const std::string& fen_str) {
    clear();

    std::istringstream iss(fen_str);
    std::string board_part, side_part, castle_part, ep_part, half_part, full_part;

    if (!(iss >> board_part >> side_part >> castle_part >> ep_part >> half_part >> full_part)) {
        // Minimal FEN: just the board and side
        iss.clear();
        iss.str(fen_str);
        iss >> board_part >> side_part;
        castle_part = "-";
        ep_part = "-";
        half_part = "0";
        full_part = "1";
    }

    // Parse board
    Square sq = A8;
    for (char ch : board_part) {
        if (ch >= '1' && ch <= '8') {
            sq = Square(int(sq) + (ch - '0'));
        } else if (ch == '/') {
            // Move to next rank
            sq = Square((rank_of(sq) - 1) * 8);
        } else {
            Piece p = NO_PIECE;
            switch (ch) {
                case 'P': p = W_PAWN; break;   case 'p': p = B_PAWN; break;
                case 'N': p = W_KNIGHT; break; case 'n': p = B_KNIGHT; break;
                case 'B': p = W_BISHOP; break; case 'b': p = B_BISHOP; break;
                case 'R': p = W_ROOK; break;   case 'r': p = B_ROOK; break;
                case 'Q': p = W_QUEEN; break;  case 'q': p = B_QUEEN; break;
                case 'K': p = W_KING; break;   case 'k': p = B_KING; break;
                default: break;
            }
            if (p != NO_PIECE) {
                squares_[sq] = p;
                uint64_t bb = 1ULL << sq;
                by_color_[color_of(p)] |= bb;
                by_type_[type_of(p)] |= bb;

                if (type_of(p) == KING) {
                    king_sq_[color_of(p)] = sq;
                }

                hash_key_ ^= zobrist_pieces_[p][sq];
                if (type_of(p) == PAWN) {
                    pawn_hash_key_ ^= zobrist_pieces_[p][sq];
                }
            }
            sq = Square(int(sq) + 1);
        }
    }

    // Parse side to move
    side_to_move_ = (side_part == "b" || side_part == "B") ? BLACK : WHITE;

    // Parse castling rights
    castling_rights_ = 0;
    for (char ch : castle_part) {
        switch (ch) {
            case 'K': castling_rights_ |= CASTLE_WK; break;
            case 'Q': castling_rights_ |= CASTLE_WQ; break;
            case 'k': castling_rights_ |= CASTLE_BK; break;
            case 'q': castling_rights_ |= CASTLE_BQ; break;
            default: break;
        }
    }

    // Parse en passant square
    ep_square_ = (ep_part == "-") ? NO_SQ : str_to_square(ep_part);

    // Parse counters
    halfmove_clock_ = half_part.empty() ? 0 : std::stoi(half_part);
    fullmove_number_ = full_part.empty() ? 1 : std::stoi(full_part);

    // Update Zobrist for castling, ep, and side
    hash_key_ ^= zobrist_castling_[castling_rights_];
    if (ep_square_ != NO_SQ) hash_key_ ^= zobrist_ep_[ep_square_];
    if (side_to_move_ == BLACK) hash_key_ ^= zobrist_side_;

    // Rebuild piece lists
    update_piece_lists();
}

std::string Board::fen() const {
    std::ostringstream oss;

    // Board
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            Square sq = make_square(r, f);
            Piece p = squares_[sq];
            if (p == NO_PIECE) {
                ++empty;
            } else {
                if (empty > 0) { oss << empty; empty = 0; }
                const char* piece_chars = "PNBRQKpnbrqk";
                oss << piece_chars[p];
            }
        }
        if (empty > 0) oss << empty;
        if (r > 0) oss << '/';
    }

    // Side
    oss << (side_to_move_ == WHITE ? " w " : " b ");

    // Castling
    if (castling_rights_ == 0) {
        oss << '-';
    } else {
        if (castling_rights_ & CASTLE_WK) oss << 'K';
        if (castling_rights_ & CASTLE_WQ) oss << 'Q';
        if (castling_rights_ & CASTLE_BK) oss << 'k';
        if (castling_rights_ & CASTLE_BQ) oss << 'q';
    }

    // En passant
    oss << ' ';
    if (ep_square_ == NO_SQ) oss << '-';
    else oss << square_to_str(ep_square_);

    // Counters
    oss << ' ' << halfmove_clock_ << ' ' << fullmove_number_;

    return oss.str();
}

// --- Piece manipulation ---

void Board::place_piece(Square sq, Piece p) {
    assert(squares_[sq] == NO_PIECE);
    squares_[sq] = p;
    uint64_t bb = 1ULL << sq;
    by_color_[color_of(p)] |= bb;
    by_type_[type_of(p)] |= bb;
}

void Board::remove_piece(Square sq) {
    Piece p = squares_[sq];
    assert(p != NO_PIECE);
    squares_[sq] = NO_PIECE;
    uint64_t bb = ~(1ULL << sq);
    by_color_[color_of(p)] &= bb;
    by_type_[type_of(p)] &= bb;
}

void Board::move_piece(Square from, Square to) {
    Piece p = squares_[from];
    assert(p != NO_PIECE);
    remove_piece(from);
    squares_[to] = p;
    uint64_t bb = 1ULL << to;
    by_color_[color_of(p)] |= bb;
    by_type_[type_of(p)] |= bb;
}

void Board::update_zobrist_piece(Square sq, Piece p) {
    hash_key_ ^= zobrist_pieces_[p][sq];
    if (type_of(p) == PAWN) {
        pawn_hash_key_ ^= zobrist_pieces_[p][sq];
    }
}

void Board::update_zobrist_castling() {
    // XOR out all castling states (only one can be active at a time anyway)
    hash_key_ ^= zobrist_castling_[0]; // noop if we tracked previous properly, but safe
    hash_key_ ^= zobrist_castling_[castling_rights_];
}

void Board::update_zobrist_ep() {
    if (ep_square_ != NO_SQ) {
        hash_key_ ^= zobrist_ep_[ep_square_];
    }
}

void Board::update_piece_lists() {
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 6; ++t)
            piece_list_[c][t].clear();

    for (int sq = 0; sq < 64; ++sq) {
        Piece p = squares_[sq];
        if (p != NO_PIECE) {
            piece_list_[color_of(p)][type_of(p)].push_back(Square(sq));
        }
    }
}

// --- Move execution ---

bool Board::make_move(Move m) {
    if (m == NO_MOVE) return false;

    Square from = move_from(m);
    Square to   = move_to(m);
    uint16_t flag = move_flag(m);
    Piece moving = squares_[from];
    Color us = side_to_move_;
    Color them = ~us;

    // Save undo info
    UndoInfo undo;
    undo.move           = m;
    undo.captured       = squares_[to];
    undo.castling_rights = castling_rights_;
    undo.ep_square      = ep_square_;
    undo.halfmove_clock = halfmove_clock_;
    undo.hash_key       = hash_key_;
    undo.pawn_hash_key  = pawn_hash_key_;

    // Update Zobrist: remove old ep state
    if (ep_square_ != NO_SQ) hash_key_ ^= zobrist_ep_[ep_square_];
    ep_square_ = NO_SQ;

    // Update Zobrist: remove old castling state
    hash_key_ ^= zobrist_castling_[castling_rights_];

    // Handle captures (including en passant)
    Piece captured = NO_PIECE;
    Square capture_sq = to;

    if (flag == FLAG_CAPTURE || (flag & FLAG_CAPTURE)) {
        // Normal capture
        captured = squares_[to];
        update_zobrist_piece(to, captured);
        remove_piece(to);
    } else if (flag == FLAG_EP) {
        // En passant capture
        int ep_rank = (us == WHITE) ? 4 : 3;
        capture_sq = make_square(ep_rank, file_of(to));
        captured = squares_[capture_sq];
        update_zobrist_piece(capture_sq, captured);
        remove_piece(capture_sq);
    }

    // Remove moving piece from source
    update_zobrist_piece(from, moving);
    remove_piece(from);

    // Handle promotions
    Piece promoted = NO_PIECE;
    if (move_is_promotion(m)) {
        PieceType prom_type = move_promotion_piece(m);
        promoted = make_piece(us, prom_type);

        // Place promoted piece
        squares_[to] = promoted;
        uint64_t bb = 1ULL << to;
        by_color_[us] |= bb;
        by_type_[prom_type] |= bb;
        update_zobrist_piece(to, promoted);
    } else {
        // Normal placement
        squares_[to] = moving;
        uint64_t bb = 1ULL << to;
        by_color_[us] |= bb;
        by_type_[type_of(moving)] |= bb;
        update_zobrist_piece(to, moving);
    }

    // Handle castling (move the rook too)
    if (flag == FLAG_KCASTLE) {
        Square rook_from = (us == WHITE) ? H1 : H8;
        Square rook_to   = (us == WHITE) ? F1 : F8;
        Piece rook = make_piece(us, ROOK);
        update_zobrist_piece(rook_from, rook);
        update_zobrist_piece(rook_to, rook);
        move_piece(rook_from, rook_to);
    } else if (flag == FLAG_QCASTLE) {
        Square rook_from = (us == WHITE) ? A1 : A8;
        Square rook_to   = (us == WHITE) ? D1 : D8;
        Piece rook = make_piece(us, ROOK);
        update_zobrist_piece(rook_from, rook);
        update_zobrist_piece(rook_to, rook);
        move_piece(rook_from, rook_to);
    }

    // Set en passant square after double pawn push
    if (flag == FLAG_DOUBLE_PUSH) {
        int ep_rank = (us == WHITE) ? 2 : 5;
        ep_square_ = make_square(ep_rank, file_of(to));
        hash_key_ ^= zobrist_ep_[ep_square_];
    }

    // Update king square
    if (type_of(moving) == KING) {
        king_sq_[us] = to;
    }
    // If a rook was captured on its starting square, update king_sq_ (not needed, but safe)
    if (captured != NO_PIECE && type_of(captured) == ROOK) {
        // The piece list and king tracking just need to be consistent
    }

    // Update castling rights
    // If king moves, lose both castling rights for that side
    if (type_of(moving) == KING) {
        castling_rights_ &= (us == WHITE) ? ~(CASTLE_WK | CASTLE_WQ) : ~(CASTLE_BK | CASTLE_BQ);
    }
    // If rook moves from starting square
    if (type_of(moving) == ROOK) {
        if (us == WHITE) {
            if (from == H1) castling_rights_ &= ~CASTLE_WK;
            if (from == A1) castling_rights_ &= ~CASTLE_WQ;
        } else {
            if (from == H8) castling_rights_ &= ~CASTLE_BK;
            if (from == A8) castling_rights_ &= ~CASTLE_BQ;
        }
    }
    // If rook is captured on starting square
    if (captured != NO_PIECE && type_of(captured) == ROOK) {
        if (them == WHITE) {
            if (capture_sq == H1) castling_rights_ &= ~CASTLE_WK;
            if (capture_sq == A1) castling_rights_ &= ~CASTLE_WQ;
        } else {
            if (capture_sq == H8) castling_rights_ &= ~CASTLE_BK;
            if (capture_sq == A8) castling_rights_ &= ~CASTLE_BQ;
        }
    }

    // Update halfmove clock
    if (type_of(moving) == PAWN || captured != NO_PIECE) {
        halfmove_clock_ = 0;
    } else {
        halfmove_clock_++;
    }

    // Update fullmove number
    if (us == BLACK) fullmove_number_++;

    // Update Zobrist for new castling state
    hash_key_ ^= zobrist_castling_[castling_rights_];
    // Switch side
    side_to_move_ = them;
    hash_key_ ^= zobrist_side_;

    ply_++;
    undo_stack_.push_back(undo);

    // Rebuild piece lists (simplified: we could maintain incrementally, but this is safer)
    update_piece_lists();

    return true;
}

void Board::unmake_move() {
    if (undo_stack_.empty()) return;

    UndoInfo undo = undo_stack_.back();
    undo_stack_.pop_back();

    Move m = undo.move;
    Square from = move_from(m);
    Square to   = move_to(m);
    uint16_t flag = move_flag(m);
    Color us = side_to_move_;  // currently it's the opponent's turn
    Color them = ~us;          // the side that made the move

    // Restore state
    castling_rights_ = undo.castling_rights;
    ep_square_       = undo.ep_square;
    halfmove_clock_  = undo.halfmove_clock;
    hash_key_        = undo.hash_key;
    pawn_hash_key_   = undo.pawn_hash_key;
    side_to_move_    = them;
    ply_--;

    if (them == BLACK) fullmove_number_--;

    // Identify the moving piece at destination
    Piece moving;
    if (move_is_promotion(m)) {
        // The promoted piece is at 'to'
        moving = squares_[to];
        remove_piece(to);
        // Restore original pawn
        Piece pawn = make_piece(them, PAWN);
        squares_[from] = pawn;
        uint64_t bb = 1ULL << from;
        by_color_[them] |= bb;
        by_type_[PAWN] |= bb;
    } else {
        moving = squares_[to];
        remove_piece(to);
        squares_[from] = moving;
        uint64_t bb = 1ULL << from;
        by_color_[them] |= bb;
        by_type_[type_of(moving)] |= bb;
    }

    // Restore captured piece
    if (flag == FLAG_CAPTURE || (flag & FLAG_CAPTURE)) {
        squares_[to] = undo.captured;
        if (undo.captured != NO_PIECE) {
            uint64_t bb = 1ULL << to;
            by_color_[us] |= bb;
            by_type_[type_of(undo.captured)] |= bb;
        }
    } else if (flag == FLAG_EP) {
        int ep_rank = (them == WHITE) ? 4 : 3;
        Square cap_sq = make_square(ep_rank, file_of(to));
        squares_[cap_sq] = undo.captured;
        if (undo.captured != NO_PIECE) {
            uint64_t bb = 1ULL << cap_sq;
            by_color_[us] |= bb;
            by_type_[type_of(undo.captured)] |= bb;
        }
    }

    // Undo castling rook move
    if (flag == FLAG_KCASTLE) {
        Square rook_to   = (them == WHITE) ? F1 : F8;
        Square rook_from = (them == WHITE) ? H1 : H8;
        Piece rook = squares_[rook_to];
        remove_piece(rook_to);
        squares_[rook_from] = rook;
        uint64_t bb = 1ULL << rook_from;
        by_color_[them] |= bb;
        by_type_[ROOK] |= bb;
    } else if (flag == FLAG_QCASTLE) {
        Square rook_to   = (them == WHITE) ? D1 : D8;
        Square rook_from = (them == WHITE) ? A1 : A8;
        Piece rook = squares_[rook_to];
        remove_piece(rook_to);
        squares_[rook_from] = rook;
        uint64_t bb = 1ULL << rook_from;
        by_color_[them] |= bb;
        by_type_[ROOK] |= bb;
    }

    // Restore king square
    if (type_of(moving) == KING) {
        king_sq_[them] = from;
    }

    // Rebuild piece lists
    update_piece_lists();
}

// --- Queries ---

Piece Board::piece_on(Square sq) const {
    return squares_[sq];
}

Color Board::side_to_move() const {
    return side_to_move_;
}

uint64_t Board::hash_key() const {
    return hash_key_;
}

uint64_t Board::pawn_key() const {
    return pawn_hash_key_;
}

int Board::halfmove_clock() const {
    return halfmove_clock_;
}

int Board::fullmove_number() const {
    return fullmove_number_;
}

Square Board::ep_square() const {
    return ep_square_;
}

uint8_t Board::castling_rights() const {
    return castling_rights_;
}

int Board::ply() const {
    return ply_;
}

uint64_t Board::pieces(Color c) const {
    return by_color_[c];
}

uint64_t Board::pieces(Color c, PieceType pt) const {
    return by_color_[c] & by_type_[pt];
}

uint64_t Board::all_pieces() const {
    return by_color_[WHITE] | by_color_[BLACK];
}

const std::vector<Square>& Board::piece_list(Color c, PieceType pt) const {
    return piece_list_[c][pt];
}

Square Board::king_square(Color c) const {
    return king_sq_[c];
}

// --- Attack detection ---

bool Board::is_square_attacked(Square sq, Color by) const {
    // Pawn attacks
    int pawn_dir = (by == WHITE) ? 1 : -1;
    int r = rank_of(sq);
    int f = file_of(sq);

    // Pawn attacks from "by" perspective: they attack squares ahead-diagonally
    int attack_rank = r - pawn_dir; // The rank the attacking pawn would be on
    if (attack_rank >= 0 && attack_rank < 8) {
        for (int df : {-1, 1}) {
            int af = f + df;
            if (af >= 0 && af < 8) {
                Square pawn_sq = make_square(attack_rank, af);
                Piece p = squares_[pawn_sq];
                if (p != NO_PIECE && color_of(p) == by && type_of(p) == PAWN) {
                    return true;
                }
            }
        }
    }

    // Knight attacks
    const int knight_deltas[8][2] = {
        {-2,-1}, {-2,1}, {-1,-2}, {-1,2}, {1,-2}, {1,2}, {2,-1}, {2,1}
    };
    for (auto& d : knight_deltas) {
        int nr = r + d[0];
        int nf = f + d[1];
        if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            Square nsq = make_square(nr, nf);
            Piece p = squares_[nsq];
            if (p != NO_PIECE && color_of(p) == by && type_of(p) == KNIGHT) {
                return true;
            }
        }
    }

    // King attacks
    const int king_deltas[8][2] = {
        {-1,-1}, {-1,0}, {-1,1}, {0,-1}, {0,1}, {1,-1}, {1,0}, {1,1}
    };
    for (auto& d : king_deltas) {
        int nr = r + d[0];
        int nf = f + d[1];
        if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            Square nsq = make_square(nr, nf);
            Piece p = squares_[nsq];
            if (p != NO_PIECE && color_of(p) == by && type_of(p) == KING) {
                return true;
            }
        }
    }

    // Sliding pieces: bishop/queen (diagonal), rook/queen (orthogonal)
    const int diag_dirs[4][2] = {{-1,-1}, {-1,1}, {1,-1}, {1,1}};
    const int orth_dirs[4][2] = {{-1,0}, {1,0}, {0,-1}, {0,1}};

    // Diagonals (bishop, queen)
    for (auto& d : diag_dirs) {
        for (int step = 1; step < 8; ++step) {
            int nr = r + d[0] * step;
            int nf = f + d[1] * step;
            if (nr < 0 || nr >= 8 || nf < 0 || nf >= 8) break;
            Square nsq = make_square(nr, nf);
            Piece p = squares_[nsq];
            if (p != NO_PIECE) {
                if (color_of(p) == by && (type_of(p) == BISHOP || type_of(p) == QUEEN)) {
                    return true;
                }
                break; // blocked
            }
        }
    }

    // Orthogonals (rook, queen)
    for (auto& d : orth_dirs) {
        for (int step = 1; step < 8; ++step) {
            int nr = r + d[0] * step;
            int nf = f + d[1] * step;
            if (nr < 0 || nr >= 8 || nf < 0 || nf >= 8) break;
            Square nsq = make_square(nr, nf);
            Piece p = squares_[nsq];
            if (p != NO_PIECE) {
                if (color_of(p) == by && (type_of(p) == ROOK || type_of(p) == QUEEN)) {
                    return true;
                }
                break; // blocked
            }
        }
    }

    return false;
}

bool Board::in_check() const {
    Square ksq = king_sq_[side_to_move_];
    return is_square_attacked(ksq, ~side_to_move_);
}

bool Board::is_legal(Move m) const {
    // For true legality check, we'd need to make the move and verify
    // the king isn't in check. But for efficiency during move generation,
    // we do a quick sanity check here and rely on the search to validate.
    // Full legality is enforced in movegen by filtering.
    Square from = move_from(m);
    Square to   = move_to(m);
    Piece moving = squares_[from];
    if (moving == NO_PIECE) return false;
    if (color_of(moving) != side_to_move_) return false;
    // Basic: can't capture own pieces
    Piece target = squares_[to];
    if (target != NO_PIECE && color_of(target) == side_to_move_) return false;
    return true;
}

// --- String conversion implementations ---

std::string square_to_str(Square sq) {
    if (sq == NO_SQ || sq < 0 || sq > 63) return "-";
    char buf[3] = { file_char(file_of(sq)), rank_char(rank_of(sq)), '\0' };
    return std::string(buf);
}

Square str_to_square(const std::string& s) {
    if (s.length() < 2) return NO_SQ;
    int f = s[0] - 'a';
    int r = s[1] - '1';
    if (f < 0 || f > 7 || r < 0 || r > 7) return NO_SQ;
    return make_square(r, f);
}

std::string move_to_str(Move m, bool long_format) {
    if (m == NO_MOVE) return "0000";
    std::string s = square_to_str(move_from(m)) + square_to_str(move_to(m));
    if (move_is_promotion(m)) {
        const char* prom_chars = "nbrq";
        PieceType pt = move_promotion_piece(m);
        s += prom_chars[pt];
    }
    return s;
}

Move str_to_move(const std::string& s) {
    if (s.length() < 4) return NO_MOVE;
    Square from = str_to_square(s.substr(0, 2));
    Square to   = str_to_square(s.substr(2, 2));
    if (from == NO_SQ || to == NO_SQ) return NO_MOVE;

    uint16_t flag = FLAG_QUIET;
    if (s.length() >= 5) {
        switch (s[4]) {
            case 'n': flag = FLAG_NPROM; break;
            case 'b': flag = FLAG_BPROM; break;
            case 'r': flag = FLAG_RPROM; break;
            case 'q': flag = FLAG_QPROM; break;
            default: break;
        }
    }

    return build_move(from, to, flag);
}

} // namespace chessbrain

