#include "eval.h"
#include <bit>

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

    // Middlegame king — hide in corner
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

    // Endgame king — centralize and chase pawns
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
        PST_ROOK, PST_QUEEN,  PST_KING_MG // king PST chosen at runtime
    };

    static int mirror(int sq) { return (7 - sq / 8) * 8 + (sq % 8); }

    // ─── Game phase ───────────────────────────────────────────────────────────────
    // Phase 0 = endgame, 256 = full middlegame
    // Based on non-pawn material remaining
    static int gamePhase(const Board& board) {
        const int PHASE_WEIGHT[6] = { 0, 1, 1, 2, 4, 0 };
        const int TOTAL_PHASE = 2 * (1 + 1 + 2 + 4) + 2 * (1 + 1 + 2 + 4); // both sides at start = 24
        int phase = 0;
        for (int c = 0; c < 2; c++)
            for (int pt = KNIGHT; pt <= QUEEN; pt++)
                phase += std::popcount(board.pieces[c][pt]) * PHASE_WEIGHT[pt];
        return (phase * 256 + TOTAL_PHASE / 2) / TOTAL_PHASE; // 0..256
    }

    // ─── Passed pawn detection ────────────────────────────────────────────────────
    // A pawn is passed if no enemy pawns are on the same or adjacent files ahead of it
    static bool isPassedPawn(const Board& board, int sq, Color c) {
        int file = Board::fileOf(sq);
        int rank = Board::rankOf(sq);
        Color them = Color(1 - c);
        uint64_t enemyPawns = board.pieces[them][PAWN];

        for (int f = std::max(0, file - 1); f <= std::min(7, file + 1); f++) {
            // Check all ranks ahead of this pawn
            int rankStart = (c == WHITE) ? rank + 1 : 0;
            int rankEnd = (c == WHITE) ? 7 : rank - 1;
            for (int r = rankStart; r <= rankEnd; r++) {
                if (Board::testBit(enemyPawns, Board::sqFrom(f, r)))
                    return false;
            }
        }
        return true;
    }

    // Passed pawn bonus by rank — much larger in endgame to incentivize pushing
    // Values scale aggressively as the pawn approaches promotion
    static const int PASSED_PAWN_BONUS[8] = { 0, 10, 20, 40, 65, 100, 150, 0 };

    // In endgames, further reward passed pawns by how advanced they are
    // and penalize the side that doesn't push them
    static int passedPawnEndgameBonus(const Board& board, Color c, int phase) {
        if (phase > 128) return 0; // only apply in endgame (phase < 128)

        int score = 0;
        uint64_t pawns = board.pieces[c][PAWN];
        uint64_t egWeight = 128 - phase; // 0 in MG, 128 in full EG

        while (pawns) {
            int sq = std::countr_zero(pawns); pawns &= pawns - 1;
            if (!isPassedPawn(board, sq, c)) continue;

            int rank = (c == WHITE) ? Board::rankOf(sq) : 7 - Board::rankOf(sq);

            // Extra bonus scaled by endgame depth and rank
            score += (egWeight * rank * rank) / 32;
        }
        return score;
    }

    // ─── Pawn structure ───────────────────────────────────────────────────────────

    static const int DOUBLED_PAWN_PENALTY = 20; // per extra pawn on same file
    static const int ISOLATED_PAWN_PENALTY = 15; // per pawn with no friendly pawn on adjacent files

    // Precomputed file masks and adjacent file masks
    static uint64_t fileMask(int file) {
        uint64_t mask = 0;
        for (int r = 0; r < 8; r++) Board::setBit(mask, Board::sqFrom(file, r));
        return mask;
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

            // Doubled pawns — penalize each extra pawn on the file
            if (count > 1)
                score -= DOUBLED_PAWN_PENALTY * (count - 1);

            // Isolated pawns — no friendly pawns on adjacent files
            uint64_t adjMask = adjacentFilesMask(file);
            if (!(pawns & adjMask))
                score -= ISOLATED_PAWN_PENALTY * count;
        }

        return score;
    }

    // ─── Mobility ─────────────────────────────────────────────────────────────────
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
        static const int KD[8][2] = { {-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1} };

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

    // ─── Evaluate ─────────────────────────────────────────────────────────────────
    int evaluate(const Board& board) {
        int score = 0;
        int phase = gamePhase(board); // 256=middlegame, 0=endgame

        for (int pt = PAWN; pt <= KING; pt++) {
            uint64_t white = board.pieces[WHITE][pt];
            uint64_t black = board.pieces[BLACK][pt];

            while (white) {
                int sq = std::countr_zero(white); white &= white - 1;
                int pst;
                if (pt == KING) {
                    // Interpolate between MG and EG king tables
                    int mg = PST_KING_MG[sq];
                    int eg = PST_KING_EG[sq];
                    pst = (mg * phase + eg * (256 - phase)) / 256;
                }
                else {
                    pst = PST[pt][sq];
                }
                score += PIECE_VALUE[pt] + pst;

                // Passed pawn bonus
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

        // Pawn structure — doubled and isolated pawn penalties
        score += pawnStructureScore(board, WHITE);
        score -= pawnStructureScore(board, BLACK);

        // Extra passed pawn incentive in endgames
        score += passedPawnEndgameBonus(board, WHITE, phase);
        score -= passedPawnEndgameBonus(board, BLACK, phase);

        return score;
    }

} // namespace Eval