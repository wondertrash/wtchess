#pragma once
#include "board.h"
#include <vector>

namespace Eval {

    struct Params {
        int pieceValue[5] = { 100, 347, 384, 580, 1116 };
        int passed[8] = { 0, 38, 0, 22, 38, 84, 145, 0 };
        int doubled = 32, isolated = 9;
        int mobN = 4, mobB = 5, mobR = 3, mobQ = 0;
        int bishopPair = 27, rookOpen = 52, rookSemi = 20, tempo = 4;
        int ppEg = 5;
        int pawnPush = 13;
        int kingProx = 24;
        int unstoppableBase = 250, unstoppablePerRank = 20;
        int mopEdge = 10, mopClose = 4;
        int pstScale[7] = { 0, 36, 68, 56, 20, 68, 20 };
    };

    extern Params params;

    struct ParamInfo { const char* name; int* value; int lo; int hi; int step; };
    std::vector<ParamInfo> paramList();

    int evaluate(const Board& board);

}