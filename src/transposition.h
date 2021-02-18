#pragma once

#include "types.h"
#include <cstdint>
#include <cstring>
#include <vector>

namespace chessbrain {

/**
 * Transposition table entry.
 *
 * Stores previously searched positions to avoid re-searching.
 * Uses always-replace strategy for simplicity.
 */
struct TTEntry {
    uint64_t key;       // full 64-bit Zobrist hash key
    int      depth;     // search depth at which this was stored
    int      score;     // evaluation score (from the stored side's perspective)
    uint16_t flag;      // bound type: 0=exact, 1=lower bound, 2=upper bound
    Move     best_move; // best move found at this position

    TTEntry() : key(0), depth(-1), score(0), flag(0), best_move(NO_MOVE) {}
};

// TT bound flags
constexpr uint16_t TT_EXACT        = 0;
constexpr uint16_t TT_LOWER_BOUND  = 1;
constexpr uint16_t TT_UPPER_BOUND  = 2;

/**
 * Fixed-size transposition table with Zobrist-keyed lookup.
 *
 * The table size is determined at construction time by a power-of-two
 * megabyte count. Uses always-replace: new entries overwrite old ones.
 */
class TranspositionTable {
public:
    /**
     * Initialize with the given size in megabytes.
     * Default: 64 MB.
     */
    explicit TranspositionTable(int size_mb = 64);

    /**
     * Clear all entries.
     */
    void clear();

    /**
     * Probe the table for a position. Returns a pointer to the entry,
     * or nullptr if no matching entry exists.
     */
    const TTEntry* probe(uint64_t key) const;

    /**
     * Store a new entry in the table.
     */
    void store(uint64_t key, int depth, int score, uint16_t flag, Move best_move);

    /**
     * Return the number of entries currently allocated.
     */
    size_t size() const;

    /**
     * Age entries (called at the start of a new search to age old data).
     * The aging mechanism simply clears entries below a depth threshold,
     * keeping deeper entries which are more valuable.
     */
    void age();

private:
    size_t hash_index(uint64_t key) const;

    std::vector<TTEntry> table_;
    size_t mask_;
};

} // namespace chessbrain
