#pragma once
#include "board.h"
#include "movegen.h"
#include <atomic>

namespace Search {

    struct SearchResult {
        Move bestMove;
        int  score;  // centipawns, white's perspective
        int  depth;  // depth actually searched
    };

    // Transposition table entry
    enum class TTFlag : uint8_t {
        Exact,      // exact score
        LowerBound, // alpha — score might be higher
        UpperBound  // beta  — score might be lower
    };

    struct TTEntry {
        uint64_t hash = 0;
        int      score = 0;
        int      depth = 0;
        Move     bestMove;
        TTFlag   flag = TTFlag::Exact;
    };

    // Global TT — 1M entries (~16MB)
    constexpr int TT_SIZE = 1 << 20; // 1,048,576 entries
    extern TTEntry transpositionTable[TT_SIZE];

    void clearTT();

    // Set this to true to stop the search early (for threading)
    extern std::atomic<bool> stopSearch;

    SearchResult findBestMove(Board& board, int maxDepth);

    struct RankedMove {
        Move move;
        int  score; // white's perspective
        std::string notation; // e.g. "e2→e4"
    };

    // Returns top N moves for the side to move, scored and sorted
    std::vector<RankedMove> findTopMoves(Board& board, int maxDepth, int n = 3);

} // namespace Search