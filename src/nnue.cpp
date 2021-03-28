#include "nnue.h"
#include "evaluate.h"
#include <fstream>
#include <cstring>
#include <algorithm>
#include <iostream>

namespace chessbrain {

NNUE::NNUE()
    : output_bias_(0)
    , loaded_(false)
    , net_description_("no network loaded")
{
    std::memset(accumulator_white_, 0, sizeof(accumulator_white_));
    std::memset(accumulator_black_, 0, sizeof(accumulator_black_));
}

int NNUE::feature_index(Color perspective, Color piece_color,
                        PieceType pt, Square sq) {
    // The feature index encodes: [perspective * 41024 + piece_color * 6 * 64 + pt * 64 + sq]
    // When perspective == piece_color, use the piece's actual square.
    // When perspective != piece_color, flip the square (view from other side).
    Square transformed_sq = sq;
    if (perspective != piece_color) {
        transformed_sq = Square(sq ^ 56); // flip rank
    }

    int idx = static_cast<int>(perspective) * HALF_DIMENSIONS
            + static_cast<int>(piece_color) * 6 * 64
            + static_cast<int>(pt) * 64
            + static_cast<int>(transformed_sq);

    return idx;
}

bool NNUE::load(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        net_description_ = "failed to open: " + path;
        return false;
    }

    // Read header: magic number + network description
    char magic[4];
    file.read(magic, 4);
    if (std::memcmp(magic, "NNUE", 4) != 0) {
        net_description_ = "invalid magic number in: " + path;
        return false;
    }

    // Read description length
    uint32_t desc_len = 0;
    file.read(reinterpret_cast<char*>(&desc_len), sizeof(desc_len));
    if (desc_len > 256) {
        net_description_ = "description too long in: " + path;
        return false;
    }

    char desc_buf[257] = {};
    if (desc_len > 0) {
        file.read(desc_buf, desc_len);
    }
    net_description_ = std::string(desc_buf);

    // Read feature weights: HALF_DIMENSIONS * HIDDEN_SIZE int16 values
    size_t fw_size = HALF_DIMENSIONS * HIDDEN_SIZE;
    feature_weights_.resize(fw_size);
    file.read(reinterpret_cast<char*>(feature_weights_.data()),
              fw_size * sizeof(int16_t));

    // Read feature bias: HIDDEN_SIZE int16 values
    feature_bias_.resize(HIDDEN_SIZE);
    file.read(reinterpret_cast<char*>(feature_bias_.data()),
              HIDDEN_SIZE * sizeof(int16_t));

    // Read output weights: HIDDEN_SIZE * 2 int16 values
    output_weights_.resize(HIDDEN_SIZE * 2);
    file.read(reinterpret_cast<char*>(output_weights_.data()),
              HIDDEN_SIZE * 2 * sizeof(int16_t));

    // Read output bias
    file.read(reinterpret_cast<char*>(&output_bias_), sizeof(int16_t));

    if (file.fail()) {
        loaded_ = false;
        net_description_ = "corrupted network file: " + path;
        feature_weights_.clear();
        feature_bias_.clear();
        output_weights_.clear();
        return false;
    }

    loaded_ = true;
    return true;
}

bool NNUE::is_loaded() const {
    return loaded_;
}

std::string NNUE::description() const {
    return net_description_;
}

void NNUE::reset(const Board& board) {
    refresh_accumulator(board);
}

void NNUE::refresh_accumulator(const Board& board) {
    // Full refresh: compute both accumulators from scratch.
    // This is the slow path, used when setting up a new position.
    // Incremental updates would be used during search for speed.

    Color side = board.side_to_move();

    // Initialize accumulators with biases
    for (int i = 0; i < HIDDEN_SIZE; ++i) {
        accumulator_white_[i] = feature_bias_[i];
        accumulator_black_[i] = feature_bias_[i];
    }

    // For each piece on the board, add its feature contribution
    for (int sq = 0; sq < 64; ++sq) {
        Piece p = board.piece_on(Square(sq));
        if (p == NO_PIECE) continue;

        Color piece_col = color_of(p);
        PieceType pt = type_of(p);
        Square square = Square(sq);

        // White's perspective
        {
            int base_idx = feature_index(WHITE, piece_col, pt, square);
            for (int h = 0; h < HIDDEN_SIZE; ++h) {
                accumulator_white_[h] += feature_weights_[base_idx * HIDDEN_SIZE + h];
            }
        }

        // Black's perspective
        {
            int base_idx = feature_index(BLACK, piece_col, pt, square);
            for (int h = 0; h < HIDDEN_SIZE; ++h) {
                accumulator_black_[h] += feature_weights_[base_idx * HIDDEN_SIZE + h];
            }
        }
    }
}

int NNUE::forward() const {
    // Perform the forward pass through both halves of the network.
    // Each half computes its own output, then they're combined.

    // Clipped ReLU on the hidden layer
    auto crelu = [](int16_t x) -> int16_t {
        // Clip to [0, 255] (quantized range)
        if (x < 0) return 0;
        if (x > 255) return 255;
        return x;
    };

    // White half output
    int32_t output_white = 0;
    for (int h = 0; h < HIDDEN_SIZE; ++h) {
        int16_t activated = crelu(accumulator_white_[h]);
        output_white += static_cast<int32_t>(activated) *
                        static_cast<int32_t>(output_weights_[h]);
    }

    // Black half output
    int32_t output_black = 0;
    for (int h = 0; h < HIDDEN_SIZE; ++h) {
        int16_t activated = crelu(accumulator_black_[h]);
        output_black += static_cast<int32_t>(activated) *
                        static_cast<int32_t>(output_weights_[HIDDEN_SIZE + h]);
    }

    // Combine halves and add bias
    int32_t raw = output_white + output_black + static_cast<int32_t>(output_bias_);

    // Scale from quantized output to centipawns
    // The network is trained with a scale factor; typical scaling is /16
    return static_cast<int>(raw / 16);
}

int NNUE::evaluate(const Board& board) {
    if (!loaded_) {
        // Fall back to hand-tuned evaluation
        Evaluator eval;
        return eval.evaluate(board);
    }

    // Use the pre-computed accumulator (caller should have called reset())
    // For correctness, we refresh if needed
    refresh_accumulator(board);

    // NNUE evaluates from side-to-move perspective
    int score = forward();

    // Flip score to be from White's perspective
    if (board.side_to_move() == BLACK) {
        score = -score;
    }

    return score;
}

} // namespace chessbrain

