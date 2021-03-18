#include "movegen.h"
#include <cassert>

namespace chessbrain {

void MoveGenerator::add_move(std::vector<Move>& moves, Square from, Square to,
                              const Board& board, uint16_t base_flag) {
    Piece moving = board.piece_on(from);
    Piece target = board.piece_on(to);

    // Determine if it's a capture
    bool is_cap = (target != NO_PIECE) || (base_flag == FLAG_EP);
    if (target != NO_PIECE && color_of(target) == color_of(moving)) {
        return; // can't capture own piece
    }

    uint16_t flag = base_flag;
    if (is_cap && base_flag < FLAG_NPROM) {
        flag = FLAG_CAPTURE;
    } else if (is_cap && base_flag >= FLAG_NPROM) {
        // Promotion + capture
        flag = base_flag | FLAG_CAPTURE;
    }

    moves.push_back(build_move(from, to, flag));
}

void MoveGenerator::generate_pawn_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    Color them = ~us;
    int push_dir = (us == WHITE) ? 1 : -1;
    int start_rank = (us == WHITE) ? 1 : 6;
    int prom_rank = (us == WHITE) ? 7 : 0;
    uint64_t occ = board.all_pieces();

    for (Square from : board.piece_list(us, PAWN)) {
        int r = rank_of(from);
        int f = file_of(from);

        // Single push
        Square to = make_square(r + push_dir, f);
        if (board.piece_on(to) == NO_PIECE) {
            if (r + push_dir == prom_rank) {
                // Promotion
                if (!captures_only) {
                    moves.push_back(build_move(from, to, FLAG_QPROM));
                    moves.push_back(build_move(from, to, FLAG_NPROM));
                    moves.push_back(build_move(from, to, FLAG_RPROM));
                    moves.push_back(build_move(from, to, FLAG_BPROM));
                }
            } else {
                if (!captures_only) {
                    add_move(moves, from, to, board, FLAG_QUIET);
                }
                // Double push
                if (r == start_rank) {
                    Square to2 = make_square(r + 2 * push_dir, f);
                    if (board.piece_on(to2) == NO_PIECE) {
                        if (!captures_only) {
                            moves.push_back(build_move(from, to2, FLAG_DOUBLE_PUSH));
                        }
                    }
                }
            }
        }

        // Captures
        for (int df : {-1, 1}) {
            int nf = f + df;
            if (nf < 0 || nf > 7) continue;
            Square cap_sq = make_square(r + push_dir, nf);
            Piece target = board.piece_on(cap_sq);

            if (target != NO_PIECE && color_of(target) == them) {
                if (r + push_dir == prom_rank) {
                    moves.push_back(build_move(from, cap_sq, FLAG_QPROM | FLAG_CAPTURE));
                    moves.push_back(build_move(from, cap_sq, FLAG_NPROM | FLAG_CAPTURE));
                    moves.push_back(build_move(from, cap_sq, FLAG_RPROM | FLAG_CAPTURE));
                    moves.push_back(build_move(from, cap_sq, FLAG_BPROM | FLAG_CAPTURE));
                } else {
                    add_move(moves, from, cap_sq, board, FLAG_CAPTURE);
                }
            }

            // En passant
            Square ep = board.ep_square();
            if (ep != NO_SQ && cap_sq == ep) {
                moves.push_back(build_move(from, cap_sq, FLAG_EP));
            }
        }
    }
}

void MoveGenerator::generate_knight_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    const int deltas[8][2] = {
        {-2,-1}, {-2,1}, {-1,-2}, {-1,2}, {1,-2}, {1,2}, {2,-1}, {2,1}
    };

    for (Square from : board.piece_list(us, KNIGHT)) {
        int r = rank_of(from);
        int f = file_of(from);
        for (auto& d : deltas) {
            int nr = r + d[0];
            int nf = f + d[1];
            if (nr < 0 || nr > 7 || nf < 0 || nf > 7) continue;
            Square to = make_square(nr, nf);
            Piece target = board.piece_on(to);
            if (target != NO_PIECE && color_of(target) == us) continue;
            bool is_cap = (target != NO_PIECE);
            if (captures_only && !is_cap) continue;
            add_move(moves, from, to, board, FLAG_QUIET);
        }
    }
}

void MoveGenerator::generate_bishop_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    const int dirs[4][2] = {{-1,-1}, {-1,1}, {1,-1}, {1,1}};

    for (Square from : board.piece_list(us, BISHOP)) {
        int r = rank_of(from);
        int f = file_of(from);
        for (auto& d : dirs) {
            for (int step = 1; step < 8; ++step) {
                int nr = r + d[0] * step;
                int nf = f + d[1] * step;
                if (nr < 0 || nr > 7 || nf < 0 || nf > 7) break;
                Square to = make_square(nr, nf);
                Piece target = board.piece_on(to);
                if (target != NO_PIECE) {
                    if (color_of(target) != us) {
                        add_move(moves, from, to, board, FLAG_QUIET); // capture
                    }
                    break;
                }
                if (!captures_only) {
                    add_move(moves, from, to, board, FLAG_QUIET);
                }
            }
        }
    }
}

void MoveGenerator::generate_rook_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    const int dirs[4][2] = {{-1,0}, {1,0}, {0,-1}, {0,1}};

    for (Square from : board.piece_list(us, ROOK)) {
        int r = rank_of(from);
        int f = file_of(from);
        for (auto& d : dirs) {
            for (int step = 1; step < 8; ++step) {
                int nr = r + d[0] * step;
                int nf = f + d[1] * step;
                if (nr < 0 || nr > 7 || nf < 0 || nf > 7) break;
                Square to = make_square(nr, nf);
                Piece target = board.piece_on(to);
                if (target != NO_PIECE) {
                    if (color_of(target) != us) {
                        add_move(moves, from, to, board, FLAG_QUIET);
                    }
                    break;
                }
                if (!captures_only) {
                    add_move(moves, from, to, board, FLAG_QUIET);
                }
            }
        }
    }
}

void MoveGenerator::generate_queen_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    const int dirs[8][2] = {
        {-1,-1}, {-1,0}, {-1,1}, {0,-1}, {0,1}, {1,-1}, {1,0}, {1,1}
    };

    for (Square from : board.piece_list(us, QUEEN)) {
        int r = rank_of(from);
        int f = file_of(from);
        for (auto& d : dirs) {
            for (int step = 1; step < 8; ++step) {
                int nr = r + d[0] * step;
                int nf = f + d[1] * step;
                if (nr < 0 || nr > 7 || nf < 0 || nf > 7) break;
                Square to = make_square(nr, nf);
                Piece target = board.piece_on(to);
                if (target != NO_PIECE) {
                    if (color_of(target) != us) {
                        add_move(moves, from, to, board, FLAG_QUIET);
                    }
                    break;
                }
                if (!captures_only) {
                    add_move(moves, from, to, board, FLAG_QUIET);
                }
            }
        }
    }
}

void MoveGenerator::generate_king_moves(const Board& board, std::vector<Move>& moves, bool captures_only) {
    Color us = board.side_to_move();
    Square from = board.king_square(us);
    int r = rank_of(from);
    int f = file_of(from);

    const int deltas[8][2] = {
        {-1,-1}, {-1,0}, {-1,1}, {0,-1}, {0,1}, {1,-1}, {1,0}, {1,1}
    };

    for (auto& d : deltas) {
        int nr = r + d[0];
        int nf = f + d[1];
        if (nr < 0 || nr > 7 || nf < 0 || nf > 7) continue;
        Square to = make_square(nr, nf);
        Piece target = board.piece_on(to);
        if (target != NO_PIECE && color_of(target) == us) continue;
        bool is_cap = (target != NO_PIECE);
        if (captures_only && !is_cap) continue;
        // Quick check: is the destination attacked by the opponent?
        // We'll skip this here and filter in generate_legal.
        add_move(moves, from, to, board, FLAG_QUIET);
    }

    // Castling
    if (!captures_only) {
        generate_castling(board, moves);
    }
}

void MoveGenerator::generate_castling(const Board& board, std::vector<Move>& moves) {
    Color us = board.side_to_move();
    Square ksq = board.king_square(us);
    uint8_t cr = board.castling_rights();
    Color them = ~us;

    // King-side
    if (us == WHITE && (cr & CASTLE_WK)) {
        // Squares between king and rook must be empty: F1, G1
        if (board.piece_on(F1) == NO_PIECE && board.piece_on(G1) == NO_PIECE) {
            // King must not be in check, and must not pass through check
            if (!board.is_square_attacked(E1, them) &&
                !board.is_square_attacked(F1, them) &&
                !board.is_square_attacked(G1, them)) {
                moves.push_back(build_move(E1, G1, FLAG_KCASTLE));
            }
        }
    }
    if (us == BLACK && (cr & CASTLE_BK)) {
        if (board.piece_on(F8) == NO_PIECE && board.piece_on(G8) == NO_PIECE) {
            if (!board.is_square_attacked(E8, them) &&
                !board.is_square_attacked(F8, them) &&
                !board.is_square_attacked(G8, them)) {
                moves.push_back(build_move(E8, G8, FLAG_KCASTLE));
            }
        }
    }

    // Queen-side
    if (us == WHITE && (cr & CASTLE_WQ)) {
        // Squares between king and rook must be empty: B1, C1, D1
        if (board.piece_on(B1) == NO_PIECE && board.piece_on(C1) == NO_PIECE &&
            board.piece_on(D1) == NO_PIECE) {
            if (!board.is_square_attacked(E1, them) &&
                !board.is_square_attacked(D1, them)) {
                moves.push_back(build_move(E1, C1, FLAG_QCASTLE));
            }
        }
    }
    if (us == BLACK && (cr & CASTLE_BQ)) {
        if (board.piece_on(B8) == NO_PIECE && board.piece_on(C8) == NO_PIECE &&
            board.piece_on(D8) == NO_PIECE) {
            if (!board.is_square_attacked(E8, them) &&
                !board.is_square_attacked(D8, them)) {
                moves.push_back(build_move(E8, C8, FLAG_QCASTLE));
            }
        }
    }
}

void MoveGenerator::generate_all(const Board& board, std::vector<Move>& moves) {
    moves.clear();
    moves.reserve(MAX_MOVES);

    generate_pawn_moves(board, moves, false);
    generate_knight_moves(board, moves, false);
    generate_bishop_moves(board, moves, false);
    generate_rook_moves(board, moves, false);
    generate_queen_moves(board, moves, false);
    generate_king_moves(board, moves, false);
}

void MoveGenerator::generate_captures(const Board& board, std::vector<Move>& moves) {
    moves.clear();
    moves.reserve(64);

    generate_pawn_moves(board, moves, true);
    generate_knight_moves(board, moves, true);
    generate_bishop_moves(board, moves, true);
    generate_rook_moves(board, moves, true);
    generate_queen_moves(board, moves, true);
    generate_king_moves(board, moves, true);
}

void MoveGenerator::generate_legal(const Board& board, std::vector<Move>& moves) {
    moves.clear();
    moves.reserve(MAX_MOVES);

    // Generate pseudo-legal moves
    std::vector<Move> pseudo;
    generate_all(board, pseudo);

    Color us = board.side_to_move();

    // Filter: make the move and check if our king is in check afterward
    for (Move m : pseudo) {
        Board temp(board); // Copy is expensive but safe; in production we'd make/unmake
        temp.make_move(m);

        // After making the move, check if our king is attacked
        Square ksq = temp.king_square(us);
        if (!temp.is_square_attacked(ksq, ~us)) {
            moves.push_back(m);
        }
    }
}

} // namespace chessbrain

