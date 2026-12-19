#pragma once
#include "board.h"
#include "movegen.h"
#include <atomic>

namespace Search {

    struct SearchResult {
        Move bestMove;
        int  score;
        int  depth;
    };

    enum class TTFlag : uint8_t {
        Exact,
        LowerBound,
        UpperBound
    };

    struct TTEntry {
        uint64_t hash = 0;
        int      score = 0;
        int      depth = 0;
        Move     bestMove;
        TTFlag   flag = TTFlag::Exact;
    };

    constexpr int TT_SIZE = 1 << 20;
    extern TTEntry transpositionTable[TT_SIZE];

    void clearTT();

    extern std::atomic<bool> stopSearch;

    SearchResult findBestMove(Board& board, int maxDepth, const std::vector<uint64_t>& gameHistory = {});

    struct RankedMove {
        Move move;
        int  score;
        std::string notation;
    };

    std::vector<RankedMove> findTopMoves(Board& board, int maxDepth, int n = 3, const std::vector<uint64_t>& gameHistory = {});

}