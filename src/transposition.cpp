#include "transposition.h"
#include <cmath>
#include <algorithm>

namespace chessbrain {

TranspositionTable::TranspositionTable(int size_mb) {
    // Calculate number of entries that fit in size_mb megabytes
    // Each TTEntry is approximately 24 bytes. We round to power of two.
    size_t entry_size = sizeof(TTEntry);
    size_t num_entries = (static_cast<size_t>(size_mb) * 1024 * 1024) / entry_size;

    // Round down to power of two for fast modulo via bitmask
    size_t pow2 = 1;
    while (pow2 * 2 <= num_entries) pow2 *= 2;

    table_.resize(pow2);
    mask_ = pow2 - 1;
}

size_t TranspositionTable::hash_index(uint64_t key) const {
    return static_cast<size_t>(key & mask_);
}

const TTEntry* TranspositionTable::probe(uint64_t key) const {
    size_t idx = hash_index(key);
    const TTEntry& entry = table_[idx];
    if (entry.key == key && entry.depth >= 0) {
        return &entry;
    }
    return nullptr;
}

void TranspositionTable::store(uint64_t key, int depth, int score, uint16_t flag, Move best_move) {
    size_t idx = hash_index(key);
    TTEntry& entry = table_[idx];

    // Always-replace: new entry always overwrites, but prefer deeper searches
    // Only replace if the new entry has equal or greater depth, or if the slot
    // is empty or from a previous search (aged out).
    if (entry.key == 0 || entry.depth <= depth) {
        entry.key       = key;
        entry.depth     = depth;
        entry.score     = score;
        entry.flag      = flag;
        entry.best_move = best_move;
    }
}

void TranspositionTable::clear() {
    for (auto& entry : table_) {
        entry.key = 0;
        entry.depth = -1;
    }
}

size_t TranspositionTable::size() const {
    return table_.size();
}

void TranspositionTable::age() {
    // Simple aging: halve the depth of all entries so old data has
    // lower priority and gets overwritten more easily.
    for (auto& entry : table_) {
        if (entry.depth > 0) {
            entry.depth /= 2;
        }
    }
}

} // namespace chessbrain

