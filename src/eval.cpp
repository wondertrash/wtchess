#include "eval.h"
#include <bit>
#include <cstdlib>
#include <algorithm>

namespace Eval {

    static const int PIECE_VALUE[6] = {
        100, 320, 330, 500, 900, 20000
    };

    static const int PST_PAWN[64] = {
         0,  0,  0,  0,  0,  0,  0,  0,
        50, 50, 50, 50, 50, 50, 50, 50,
        10, 10, 20, 30, 30, 20, 10, 10,
         5,  5, 10, 25, 25, 10,  5,  5,
         0,  0,  0, 20, 20,  0,  0,  0,
         5, -5,-10,  0,  0,-10, -5,  5,
         5, 10, 10,-20,-20, 10, 10,  5,
         0,  0,  0,  0,  0,  0,  0,  0
    };
    static const int PST_KNIGHT[64] = {
        -50,-40,-30,-30,-30,-30,-40,-50,
        -40,-20,  0,  0,  0,  0,-20,-40,
        -30,  0, 10, 15, 15, 10,  0,-30,
        -30,  5, 15, 20, 20, 15,  5,-30,
        -30,  0, 15, 20, 20, 15,  0,-30,
        -30,  5, 10, 15, 15, 10,  5,-30,
        -40,-20,  0,  5,  5,  0,-20,-40,
        -50,-40,-30,-30,-30,-30,-40,-50
    };
    static const int PST_BISHOP[64] = {
        -20,-10,-10,-10,-10,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5, 10, 10,  5,  0,-10,
        -10,  5,  5, 10, 10,  5,  5,-10,
        -10,  0, 10, 10, 10, 10,  0,-10,
        -10, 10, 10, 10, 10, 10, 10,-10,
        -10,  5,  0,  0,  0,  0,  5,-10,
        -20,-10,-10,-10,-10,-10,-10,-20
    };
    static const int PST_ROOK[64] = {
         0,  0,  0,  0,  0,  0,  0,  0,
         5, 10, 10, 10, 10, 10, 10,  5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
         0,  0,  0,  5,  5,  0,  0,  0
    };
    static const int PST_QUEEN[64] = {
        -20,-10,-10, -5, -5,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5,  5,  5,  5,  0,-10,
         -5,  0,  5,  5,  5,  5,  0, -5,
          0,  0,  5,  5,  5,  5,  0, -5,
        -10,  5,  5,  5,  5,  5,  0,-10,
        -10,  0,  5,  0,  0,  0,  0,-10,
        -20,-10,-10, -5, -5,-10,-10,-20
    };

    static const int PST_KING_MG[64] = {
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -20,-30,-30,-40,-40,-30,-30,-20,
        -10,-20,-20,-20,-20,-20,-20,-10,
         20, 20,  0,  0,  0,  0, 20, 20,
         20, 30, 10,  0,  0, 10, 30, 20
    };

    static const int PST_KING_EG[64] = {
        -50,-40,-30,-20,-20,-30,-40,-50,
        -30,-20,-10,  0,  0,-10,-20,-30,
        -30,-10, 20, 30, 30, 20,-10,-30,
        -30,-10, 30, 40, 40, 30,-10,-30,
        -30,-10, 30, 40, 40, 30,-10,-30,
        -30,-10, 20, 30, 30, 20,-10,-30,
        -30,-30,  0,  0,  0,  0,-30,-30,
        -50,-30,-30,-30,-30,-30,-30,-50
    };

    static const int* PST[6] = {
        PST_PAWN, PST_KNIGHT, PST_BISHOP,
        PST_ROOK, PST_QUEEN,  PST_KING_MG
    };

    static int mirror(int sq) { return (7 - sq / 8) * 8 + (sq % 8); }

    static int gamePhase(const Board& board) {
        const int PHASE_WEIGHT[6] = { 0, 1, 1, 2, 4, 0 };
        const int TOTAL_PHASE = 24;
        int phase = 0;
        for (int c = 0; c < 2; c++)
            for (int pt = KNIGHT; pt <= QUEEN; pt++)
                phase += std::popcount(board.pieces[c][pt]) * PHASE_WEIGHT[pt];
        if (phase > TOTAL_PHASE) phase = TOTAL_PHASE;
        return (phase * 256 + TOTAL_PHASE / 2) / TOTAL_PHASE;
    }

    static bool isPassedPawn(const Board& board, int sq, Color c) {
        int file = Board::fileOf(sq);
        int rank = Board::rankOf(sq);
        Color them = Color(1 - c);
        uint64_t enemyPawns = board.pieces[them][PAWN];

        for (int f = std::max(0, file - 1); f <= std::min(7, file + 1); f++) {
            int rankStart = (c == WHITE) ? rank + 1 : 0;
            int rankEnd = (c == WHITE) ? 7 : rank - 1;
            for (int r = rankStart; r <= rankEnd; r++) {
                if (Board::testBit(enemyPawns, Board::sqFrom(f, r)))
                    return false;
            }
        }
        return true;
    }

    static const int PASSED_PAWN_BONUS[8] = { 0, 10, 20, 40, 65, 100, 150, 0 };

    static int passedPawnEndgameBonus(const Board& board, Color c, int phase) {
        if (phase > 128) return 0;

        int score = 0;
        uint64_t pawns = board.pieces[c][PAWN];
        uint64_t egWeight = 128 - phase;

        while (pawns) {
            int sq = std::countr_zero(pawns); pawns &= pawns - 1;
            if (!isPassedPawn(board, sq, c)) continue;

            int rank = (c == WHITE) ? Board::rankOf(sq) : 7 - Board::rankOf(sq);

            score += (egWeight * rank * rank) / 32;
        }
        return score;
    }

    static const int DOUBLED_PAWN_PENALTY = 20;
    static const int ISOLATED_PAWN_PENALTY = 15;

    static uint64_t fileMask(int file) {
        uint64_t mask = 0;
        for (int r = 0; r < 8; r++) Board::setBit(mask, Board::sqFrom(file, r));
        return mask;
    }

    static const int BISHOP_PAIR_BONUS = 30;
    static const int ROOK_OPEN_FILE = 20;
    static const int ROOK_SEMIOPEN_FILE = 10;
    static const int TEMPO_BONUS = 10;

    static int rookFileScore(const Board& board, Color c) {
        int score = 0;
        uint64_t rooks = board.pieces[c][ROOK];
        uint64_t ownPawns = board.pieces[c][PAWN];
        uint64_t theirPawns = board.pieces[1 - c][PAWN];
        while (rooks) {
            int sq = std::countr_zero(rooks); rooks &= rooks - 1;
            uint64_t fm = fileMask(Board::fileOf(sq));
            if (!(ownPawns & fm))
                score += (theirPawns & fm) ? ROOK_SEMIOPEN_FILE : ROOK_OPEN_FILE;
        }
        return score;
    }

    static uint64_t adjacentFilesMask(int file) {
        uint64_t mask = 0;
        if (file > 0) mask |= fileMask(file - 1);
        if (file < 7) mask |= fileMask(file + 1);
        return mask;
    }

    static int pawnStructureScore(const Board& board, Color c) {
        int score = 0;
        uint64_t pawns = board.pieces[c][PAWN];

        for (int file = 0; file < 8; file++) {
            uint64_t fm = fileMask(file);
            uint64_t onFile = pawns & fm;
            if (!onFile) continue;

            int count = std::popcount(onFile);

            if (count > 1)
                score -= DOUBLED_PAWN_PENALTY * (count - 1);

            uint64_t adjMask = adjacentFilesMask(file);
            if (!(pawns & adjMask))
                score -= ISOLATED_PAWN_PENALTY * count;
        }

        return score;
    }

    static uint64_t slideRay(int sq, uint64_t occ, int df, int dr) {
        uint64_t attacks = 0;
        int f = Board::fileOf(sq) + df, r = Board::rankOf(sq) + dr;
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            int s = Board::sqFrom(f, r);
            Board::setBit(attacks, s);
            if ((occ >> s) & 1) break;
            f += df; r += dr;
        }
        return attacks;
    }
    static uint64_t rookMob(int sq, uint64_t o) { return slideRay(sq, o, 0, 1) | slideRay(sq, o, 0, -1) | slideRay(sq, o, 1, 0) | slideRay(sq, o, -1, 0); }
    static uint64_t bishopMob(int sq, uint64_t o) { return slideRay(sq, o, 1, 1) | slideRay(sq, o, 1, -1) | slideRay(sq, o, -1, 1) | slideRay(sq, o, -1, -1); }

    static int mobilityScore(const Board& board, Color c) {
        int score = 0;
        uint64_t own = board.occupancy[c], occ = board.allOccupancy;
        static const int KD[8][2] = { { -2,-1 },{ -2,1 },{ -1,-2 },{ -1,2 },{ 1,-2 },{ 1,2 },{ 2,-1 },{ 2,1 } };

        uint64_t bb = board.pieces[c][KNIGHT];
        while (bb) {
            int sq = std::countr_zero(bb); bb &= bb - 1;
            uint64_t att = 0;
            for (auto& d : KD) { int f = Board::fileOf(sq) + d[0], r = Board::rankOf(sq) + d[1]; if (f >= 0 && f < 8 && r >= 0 && r < 8)Board::setBit(att, Board::sqFrom(f, r)); }
            score += 4 * (std::popcount(att & ~own) - 4);
        }
        bb = board.pieces[c][BISHOP];
        while (bb) { int sq = std::countr_zero(bb); bb &= bb - 1; score += 4 * (std::popcount(bishopMob(sq, occ) & ~own) - 5); }
        bb = board.pieces[c][ROOK];
        while (bb) { int sq = std::countr_zero(bb); bb &= bb - 1; score += 2 * (std::popcount(rookMob(sq, occ) & ~own) - 7); }
        bb = board.pieces[c][QUEEN];
        while (bb) { int sq = std::countr_zero(bb); bb &= bb - 1; score += 1 * (std::popcount((rookMob(sq, occ) | bishopMob(sq, occ)) & ~own) - 14); }
        return score;
    }


    static int chebyshev(int a, int b) {
        return std::max(std::abs(Board::fileOf(a) - Board::fileOf(b)),
                        std::abs(Board::rankOf(a) - Board::rankOf(b)));
    }

    // endgame-only terms: pawn advancement, king help for passed pawns, unstoppable passers
    static int pawnEndgameScore(const Board& board, Color c, int phase) {
        int egw = 256 - phase;                      // 0 in the opening .. 256 in a bare ending
        if (egw <= 0) return 0;
        Color them = Color(1 - c);
        int ownK = std::countr_zero(board.pieces[c][KING]);
        int oppK = std::countr_zero(board.pieces[them][KING]);
        bool oppHasPieces = (board.pieces[them][KNIGHT] | board.pieces[them][BISHOP] |
                             board.pieces[them][ROOK] | board.pieces[them][QUEEN]) != 0;
        int score = 0;
        uint64_t pawns = board.pieces[c][PAWN];
        while (pawns) {
            int sq = std::countr_zero(pawns); pawns &= pawns - 1;
            int rel = (c == WHITE) ? Board::rankOf(sq) : 7 - Board::rankOf(sq);   // 1..6
            score += (egw * rel * 4) / 256;                                      // push pawns in endings

            if (!isPassedPawn(board, sq, c)) continue;
            int dir = (c == WHITE) ? 8 : -8;
            int stop = sq + dir;
            score += (egw * (chebyshev(oppK, stop) - chebyshev(ownK, stop)) * rel) / 256;

            if (!oppHasPieces) {
                // rule of the square, only if the path is clear
                int promo = Board::sqFrom(Board::fileOf(sq), (c == WHITE) ? 7 : 0);
                bool clear = true;
                for (int s = stop; s != promo + dir; s += dir)
                    if (!board.isEmpty(s)) { clear = false; break; }
                int steps = 7 - rel;
                if (rel == 1) steps -= 1;                                        // double step
                int oppTempo = (board.sideToMove == them) ? 1 : 0;
                if (clear && chebyshev(oppK, promo) - oppTempo > steps)
                    score += (egw * (250 + 20 * rel)) / 256;
            }
        }
        return score;
    }


    // Winning side drives a pawnless enemy king to the edge and brings its own king close.
    static int mopUpScore(const Board& board, Color winner) {
        int wk = std::countr_zero(board.pieces[winner][KING]);
        int lk = std::countr_zero(board.pieces[1 - winner][KING]);
        int lf = Board::fileOf(lk), lr = Board::rankOf(lk);
        int cd = std::max(3 - std::min(lf, 7 - lf), 0) + std::max(3 - std::min(lr, 7 - lr), 0);
        int manhattan = std::abs(Board::fileOf(wk) - lf) + std::abs(Board::rankOf(wk) - lr);
        return 10 * cd + 4 * (14 - manhattan);
    }

    static int materialOf(const Board& board, Color c) {
        int m = 0;
        for (int pt = PAWN; pt <= QUEEN; pt++)
            m += std::popcount(board.pieces[c][pt]) * PIECE_VALUE[pt];
        return m;
    }

    int evaluate(const Board& board) {
        int score = 0;
        int phase = gamePhase(board);

        for (int pt = PAWN; pt <= KING; pt++) {
            uint64_t white = board.pieces[WHITE][pt];
            uint64_t black = board.pieces[BLACK][pt];

            while (white) {
                int sq = std::countr_zero(white); white &= white - 1;
                int pst;
                if (pt == KING) {
                    int mg = PST_KING_MG[sq];
                    int eg = PST_KING_EG[sq];
                    pst = (mg * phase + eg * (256 - phase)) / 256;
                }
                else {
                    pst = PST[pt][sq];
                }
                score += PIECE_VALUE[pt] + pst;

                if (pt == PAWN && isPassedPawn(board, sq, WHITE))
                    score += PASSED_PAWN_BONUS[Board::rankOf(sq)];
            }

            while (black) {
                int sq = std::countr_zero(black); black &= black - 1;
                int msq = mirror(sq);
                int pst;
                if (pt == KING) {
                    int mg = PST_KING_MG[msq];
                    int eg = PST_KING_EG[msq];
                    pst = (mg * phase + eg * (256 - phase)) / 256;
                }
                else {
                    pst = PST[pt][msq];
                }
                score -= PIECE_VALUE[pt] + pst;

                if (pt == PAWN && isPassedPawn(board, sq, BLACK))
                    score -= PASSED_PAWN_BONUS[7 - Board::rankOf(sq)];
            }
        }

        score += mobilityScore(board, WHITE);
        score -= mobilityScore(board, BLACK);

        if (std::popcount(board.pieces[WHITE][BISHOP]) >= 2) score += BISHOP_PAIR_BONUS;
        if (std::popcount(board.pieces[BLACK][BISHOP]) >= 2) score -= BISHOP_PAIR_BONUS;
        score += rookFileScore(board, WHITE) - rookFileScore(board, BLACK);
        score += (board.sideToMove == WHITE) ? TEMPO_BONUS : -TEMPO_BONUS;

        score += pawnStructureScore(board, WHITE);
        score -= pawnStructureScore(board, BLACK);

        score += pawnEndgameScore(board, WHITE, phase) - pawnEndgameScore(board, BLACK, phase);

        int matW = materialOf(board, WHITE), matB = materialOf(board, BLACK);
        if (matW - matB >= 400 && !board.pieces[BLACK][PAWN]) score += mopUpScore(board, WHITE);
        if (matB - matW >= 400 && !board.pieces[WHITE][PAWN]) score -= mopUpScore(board, BLACK);
        score += passedPawnEndgameBonus(board, WHITE, phase);
        score -= passedPawnEndgameBonus(board, BLACK, phase);

        return score;
    }

}