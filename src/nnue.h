#pragma once

#include "types.h"
#include "board.h"
#include <string>
#include <vector>
#include <cstdint>

namespace chessbrain {

/**
 * Simplified NNUE (Efficiently Updatable Neural Network) interface.
 *
 * In 2021, Stockfish popularized NNUE for chess evaluation - a shallow
 * neural network with incremental accumulator updates that runs fast on
 * CPU. This class provides the interface for loading a trained network
 * file and using it for position evaluation.
 *
 * The network architecture:
 *   - Input: 2 x 41024 (two halves: one for each side's perspective)
 *   - Hidden layer: 256 neurons, clipped ReLU
 *   - Output: single scalar score in centipawns
 *
 * When no network is loaded, the hand-tuned Evaluator is used instead.
 * The network file format is a simple binary blob of weights and biases.
 */
class NNUE {
public:
    NNUE();

    /**
     * Attempt to load a network file from disk.
     * Returns true if successful.
     */
    bool load(const std::string& path);

    /**
     * Returns whether a network is currently loaded and ready to use.
     */
    bool is_loaded() const;

    /**
     * Evaluate a position using the neural network.
     * Returns score in centipawns from White's perspective.
     * Requires an initialized accumulator for the current board state.
     */
    int evaluate(const Board& board);

    /**
     * Reset accumulators - called when setting up a new position.
     */
    void reset(const Board& board);

    /**
     * Human-readable description of the loaded network.
     */
    std::string description() const;

    // Network architecture constants (matching Stockfish NNUE)
    static constexpr int INPUT_SIZE      = 41024 * 2;
    static constexpr int HIDDEN_SIZE     = 256;
    static constexpr int OUTPUT_SIZE     = 1;
    static constexpr int HALF_DIMENSIONS = 41024;

private:
    // Feature transformer: converts a piece-on-square to an index
    // in the accumulator. Each (color, piece_type, square) maps to
    // a unique feature index.
    static int feature_index(Color perspective, Color piece_color,
                             PieceType pt, Square sq);

    // Compute full accumulator refresh for the current board
    void refresh_accumulator(const Board& board);

    // Forward pass through the network
    int forward() const;

    // Network weights (loaded from file)
    std::vector<int16_t> feature_weights_;  // [HALF_DIMENSIONS * HIDDEN_SIZE]
    std::vector<int16_t> feature_bias_;     // [HIDDEN_SIZE]
    std::vector<int16_t> output_weights_;   // [HIDDEN_SIZE * 2]
    int16_t output_bias_;

    // Accumulators (two halves: one for each side's perspective)
    // Each accumulator is a 256-element vector
    alignas(64) int16_t accumulator_white_[HIDDEN_SIZE];
    alignas(64) int16_t accumulator_black_[HIDDEN_SIZE];

    bool loaded_;
    std::string net_description_;
};

} // namespace chessbrain
