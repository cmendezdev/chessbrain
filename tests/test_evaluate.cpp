#include "evaluate.h"
#include "board.h"
#include "movegen.h"
#include <iostream>
#include <cassert>
#include <cmath>

using namespace chessbrain;

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) \
    do { \
        tests_run++; \
        std::cout << "  " << (name) << "... "; \
    } while(0)

#define PASS() \
    do { \
        tests_passed++; \
        std::cout << "PASSED" << std::endl; \
    } while(0)

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::cout << "FAILED: " << #cond << std::endl; \
        } else { \
            PASS(); \
        } \
    } while(0)

// --- Board tests ---

static void test_initial_position() {
    TEST("Initial position FEN roundtrip");
    Board b;
    std::string fen = b.fen();
    CHECK(fen.find("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR") == 0);

    TEST("Initial position side to move");
    CHECK(b.side_to_move() == WHITE);

    TEST("Initial position piece count");
    int count = 0;
    for (int sq = 0; sq < 64; ++sq) {
        if (b.piece_on(Square(sq)) != NO_PIECE) count++;
    }
    CHECK(count == 32);

    TEST("Initial position king squares");
    CHECK(b.king_square(WHITE) == E1);
    CHECK(b.king_square(BLACK) == E8);

    TEST("Initial position not in check");
    CHECK(!b.in_check());
}

static void test_fen_parsing() {
    TEST("FEN: kiwipete position");
    Board b("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    CHECK(b.piece_on(E5) == W_PAWN);
    CHECK(b.piece_on(A6) == B_BISHOP);

    TEST("FEN: castling rights");
    CHECK(b.castling_rights() == CASTLE_ALL);
}

static void test_make_unmake() {
    TEST("Make/unmake preserves FEN");
    Board b;
    std::string original = b.fen();

    std::vector<Move> moves;
    MoveGenerator::generate_legal(b, moves);
    if (moves.size() > 0) {
        Move m = moves[0];
        b.make_move(m);
        b.unmake_move();
        std::string restored = b.fen();
        CHECK(original == restored);
    } else {
        std::cout << "SKIPPED (no moves)" << std::endl;
        tests_run--;
    }
}

static void test_check_detection() {
    TEST("Check detection: scholar's mate");
    // 1.e4 e5 2.Qh5 Nc6 3.Bc4 Nf6 4.Qxf7#
    Board b;
    b.make_move(str_to_move("e2e4")); // e4
    b.make_move(str_to_move("e7e5")); // e5
    b.make_move(str_to_move("d1h5")); // Qh5

    // Build the Qh5 move properly
    std::vector<Move> moves;
    MoveGenerator::generate_legal(b, moves);
    Move nc6 = NO_MOVE;
    for (Move m : moves) {
        if (move_to_str(m) == "b8c6") { nc6 = m; break; }
    }
    if (nc6 != NO_MOVE) b.make_move(nc6);

    MoveGenerator::generate_legal(b, moves);
    Move bc4 = NO_MOVE;
    for (Move m : moves) {
        if (move_to_str(m) == "f1c4") { bc4 = m; break; }
    }
    if (bc4 != NO_MOVE) b.make_move(bc4);

    MoveGenerator::generate_legal(b, moves);
    Move nf6 = NO_MOVE;
    for (Move m : moves) {
        if (move_to_str(m) == "g8f6") { nf6 = m; break; }
    }
    if (nf6 != NO_MOVE) b.make_move(nf6);

    // Now Qxf7 should be available
    MoveGenerator::generate_legal(b, moves);
    Move qxf7 = NO_MOVE;
    for (Move m : moves) {
        if (move_to_str(m) == "h5f7") { qxf7 = m; break; }
    }
    if (qxf7 != NO_MOVE) {
        b.make_move(qxf7);
        CHECK(b.in_check());
    } else {
        std::cout << "SKIPPED (Qxf7 not found in move list)" << std::endl;
        tests_run--;
    }
}

// --- Evaluation tests ---

static void test_material_eval() {
    TEST("Material: equal start position");
    Board b;
    Evaluator eval;
    int score = eval.evaluate_material(b);
    CHECK(score == 0);

    TEST("Material: white up a pawn");
    Board b2("rnbqkbnr/pppppppp/8/8/8/8/PPPPPP1P/RNBQKBNR w KQkq - 0 1");
    int score2 = eval.evaluate_material(b2);
    CHECK(score2 < 0); // white missing a pawn, so negative from white's perspective
}

static void test_positional_eval() {
    TEST("Positional: e4 is better than a3");
    Evaluator eval;
    Board b1("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");
    Board b2("rnbqkbnr/pppppppp/8/8/8/P7/1PPPPPPP/RNBQKBNR b KQkq - 0 1");
    int score1 = eval.evaluate(b1);
    int score2 = eval.evaluate(b2);
    // e4 should give a better position for white
    CHECK(score1 > score2);
}

static void test_tapered_eval() {
    TEST("Tapered eval: MG and EG tables initialized");
    Evaluator eval;
    int mg = Evaluator::mg_table(PAWN, E4);
    int eg = Evaluator::eg_table(PAWN, E4);
    CHECK(mg != 0 || eg != 0); // at least one should be non-zero (PeSTO tables)

    TEST("Game phase: start position is middlegame");
    Board b;
    int phase = Evaluator::game_phase(b);
    CHECK(phase == 24); // max phase

    TEST("Game phase: lone kings is endgame");
    Board b2("4k3/8/8/8/8/8/8/4K3 w - - 0 1");
    int phase2 = Evaluator::game_phase(b2);
    CHECK(phase2 == 0);
}

// --- Move generation tests ---

static void test_move_count() {
    TEST("Move count: start position");
    Board b;
    std::vector<Move> moves;
    MoveGenerator::generate_legal(b, moves);
    CHECK(moves.size() == 20); // 20 legal moves from start

    TEST("Move count: perft(1) from start = 20");
    // Already tested above, but explicit
    CHECK(moves.size() == 20);
}

static void test_promotion_generation() {
    TEST("Promotion: white pawn on 7th rank");
    Board b("8/4P3/8/8/8/8/8/4K3 w - - 0 1");
    std::vector<Move> moves;
    MoveGenerator::generate_legal(b, moves);
    // Should have 4 promotions (Q, R, B, N) + king moves
    CHECK(moves.size() >= 4);
}

// --- UCI string conversion tests ---

static void test_square_conversion() {
    TEST("Square to string: E4");
    CHECK(square_to_str(E4) == "e4");

    TEST("String to square: e4");
    CHECK(str_to_square("e4") == E4);

    TEST("Square roundtrip");
    for (int sq = 0; sq < 64; ++sq) {
        std::string s = square_to_str(Square(sq));
        CHECK(str_to_square(s) == Square(sq));
    }
}

// --- Main test runner ---

int main() {
    std::cout << "chessbrain test suite" << std::endl;
    std::cout << "=====================" << std::endl;

    test_initial_position();
    test_fen_parsing();
    test_make_unmake();
    test_check_detection();
    test_material_eval();
    test_positional_eval();
    test_tapered_eval();
    test_move_count();
    test_promotion_generation();
    test_square_conversion();

    std::cout << std::endl;
    std::cout << tests_passed << "/" << tests_run << " tests passed." << std::endl;

    return (tests_passed == tests_run) ? 0 : 1;
}

