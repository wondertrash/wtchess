#include "search.h"
#include "eval.h"
#include <algorithm>
#include <limits>

namespace Search {

    TTEntry transpositionTable[TT_SIZE];
    std::atomic<bool> stopSearch{ false };

    static const int INF = 1'000'000;

    void clearTT() {
        for (auto& e : transpositionTable)
            e.hash = 0;
    }

    // ─── Transposition table ──────────────────────────────────────────────────────

    static TTEntry* ttProbe(uint64_t hash) {
        TTEntry* e = &transpositionTable[hash % TT_SIZE];
        return (e->hash == hash) ? e : nullptr;
    }

    static void ttStore(uint64_t hash, int score, int depth, Move best, TTFlag flag) {
        TTEntry* e = &transpositionTable[hash % TT_SIZE];
        // Always replace if new entry is deeper or slot is empty
        if (e->hash == 0 || depth >= e->depth) {
            e->hash = hash;
            e->score = score;
            e->depth = depth;
            e->bestMove = best;
            e->flag = flag;
        }
    }

    // ─── Move ordering ────────────────────────────────────────────────────────────

    static void orderMoves(std::vector<Move>& moves, const Board& board, Move ttMove) {
        std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
            // TT move first
            if (a.data == ttMove.data) return true;
            if (b.data == ttMove.data) return false;

            // Captures before quiet moves
            bool ac = a.isCapture(), bc = b.isCapture();
            if (ac != bc) return ac > bc;

            // MVV-LVA for captures
            if (ac && bc) {
                int aScore = (int)board.pieceAt(a.to()) * 10 - (int)board.pieceAt(a.from());
                int bScore = (int)board.pieceAt(b.to()) * 10 - (int)board.pieceAt(b.from());
                return aScore > bScore;
            }
            return false;
            });
    }

    // ─── Quiescence search ────────────────────────────────────────────────────────
    // Searches only captures until the position is quiet, preventing horizon effect

    static int quiesce(Board& board, int alpha, int beta) {
        if (stopSearch) return 0;

        int standPat = Eval::evaluate(board);
        if (board.sideToMove == BLACK) standPat = -standPat;

        if (standPat >= beta) return beta;
        if (standPat > alpha) alpha = standPat;

        // Generate only captures
        std::vector<Move> moves;
        MoveGen::generateMoves(board, moves);

        for (const Move& m : moves) {
            if (!m.isCapture()) continue;

            Board next = MoveGen::applyMove(board, m);
            // Verify move doesn't leave king in check
            Board check = next;
            check.sideToMove = board.sideToMove;
            if (MoveGen::inCheck(check)) continue;

            int score = -quiesce(next, -beta, -alpha);
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }

        return alpha;
    }

    // ─── Negamax with alpha-beta + TT ─────────────────────────────────────────────

    static int negamax(Board& board, int depth, int alpha, int beta,
        std::vector<uint64_t>& history) {
        if (stopSearch) return 0;

        if (Board::isThreefoldRepetition(history, board.hash)) return 0;

        // TT lookup
        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt && tt->depth >= depth) {
            if (tt->flag == TTFlag::Exact)      return tt->score;
            else if (tt->flag == TTFlag::LowerBound) alpha = std::max(alpha, tt->score);
            else if (tt->flag == TTFlag::UpperBound) beta = std::min(beta, tt->score);
            if (alpha >= beta) return tt->score;
            ttMove = tt->bestMove;
        }
        else if (tt) {
            ttMove = tt->bestMove;
        }

        if (depth == 0) return quiesce(board, alpha, beta);

        auto moves = MoveGen::legalMoves(board);
        if (moves.empty()) {
            if (MoveGen::inCheck(board))
                return -INF + (100 - depth);
            return 0;
        }

        orderMoves(moves, board, ttMove);

        TTFlag flag = TTFlag::UpperBound;
        Move bestMove = moves[0];
        int origAlpha = alpha;

        for (const Move& m : moves) {
            Board next = MoveGen::applyMove(board, m);
            history.push_back(board.hash);
            int score = -negamax(next, depth - 1, -beta, -alpha, history);
            history.pop_back();

            if (stopSearch) return 0;

            if (score >= beta) {
                ttStore(board.hash, beta, depth, m, TTFlag::LowerBound);
                return beta;
            }
            if (score > alpha) {
                alpha = score;
                bestMove = m;
                flag = TTFlag::Exact;
            }
        }

        ttStore(board.hash, alpha, depth, bestMove,
            alpha > origAlpha ? TTFlag::Exact : TTFlag::UpperBound);
        return alpha;
    }

    // ─── Iterative deepening ──────────────────────────────────────────────────────

    SearchResult findBestMove(Board& board, int maxDepth) {
        SearchResult result;
        result.score = 0;
        result.depth = 0;

        auto moves = MoveGen::legalMoves(board);
        if (moves.empty()) return result;

        // Probe TT for initial move ordering hint
        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt) ttMove = tt->bestMove;
        orderMoves(moves, board, ttMove);
        result.bestMove = moves[0]; // always have a fallback

        std::vector<uint64_t> history;
        history.reserve(128);

        for (int depth = 1; depth <= maxDepth && !stopSearch; depth++) {
            int alpha = -INF, beta = INF;
            Move best = moves[0];

            // Re-probe TT at root for move ordering
            tt = ttProbe(board.hash);
            if (tt) ttMove = tt->bestMove;
            orderMoves(moves, board, ttMove);

            for (const Move& m : moves) {
                if (stopSearch) break;
                Board next = MoveGen::applyMove(board, m);
                history.push_back(board.hash);
                int score = -negamax(next, depth - 1, -beta, -alpha, history);
                history.pop_back();

                if (score > alpha) {
                    alpha = score;
                    best = m;
                }
            }

            if (!stopSearch) {
                result.bestMove = best;
                result.score = (board.sideToMove == WHITE) ? alpha : -alpha;
                result.depth = depth;
            }
        }

        return result;
    }

} // namespace Search

// ─── SAN notation ─────────────────────────────────────────────────────────────

static std::string toSAN(const Board& board, Move m, const std::vector<Move>& allMoves) {
    int from = m.from();
    int to = m.to();
    int flags = m.flags();
    PieceType pt = board.pieceAt(from);

    if (flags == 0x2) return "O-O";
    if (flags == 0x3) return "O-O-O";

    std::string san;

    const char* letters = "PNBRQK";
    if (pt != PAWN) san += letters[pt];

    // Disambiguation using pre-computed move list
    if (pt != PAWN) {
        bool sameFile = false, sameRank = false, ambiguous = false;
        for (const Move& other : allMoves) {
            if (other.data == m.data) continue;
            if (board.pieceAt(other.from()) == pt && other.to() == to) {
                ambiguous = true;
                if (Board::fileOf(other.from()) == Board::fileOf(from)) sameFile = true;
                if (Board::rankOf(other.from()) == Board::rankOf(from)) sameRank = true;
            }
        }
        if (ambiguous) {
            if (!sameFile)      san += (char)('a' + Board::fileOf(from));
            else if (!sameRank) san += (char)('1' + Board::rankOf(from));
            else {
                san += (char)('a' + Board::fileOf(from));
                san += (char)('1' + Board::rankOf(from));
            }
        }
    }

    if (pt == PAWN && m.isCapture())
        san += (char)('a' + Board::fileOf(from));

    if (m.isCapture() || flags == 0x5) san += 'x';

    san += (char)('a' + Board::fileOf(to));
    san += (char)('1' + Board::rankOf(to));

    if (m.isPromotion()) {
        const char* promos = "NBRQ";
        san += '=';
        san += promos[flags & 0x3];
    }

    // Check/checkmate — only compute if needed
    Board after = MoveGen::applyMove(const_cast<Board&>(board), m);
    if (MoveGen::inCheck(after)) {
        auto replies = MoveGen::legalMoves(after);
        san += replies.empty() ? '#' : '+';
    }

    return san;
}

namespace Search {

    std::vector<RankedMove> findTopMoves(Board& board, int maxDepth, int n) {
        auto moves = MoveGen::legalMoves(board);
        if (moves.empty()) return {};

        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt) ttMove = tt->bestMove;
        orderMoves(moves, board, ttMove);

        stopSearch.store(false);

        // Single root pass — score all moves with shared alpha-beta window.
        // Much faster than running a separate full search per move.
        std::vector<RankedMove> ranked;
        ranked.reserve(moves.size());

        std::vector<uint64_t> history;
        history.push_back(board.hash);

        int alpha = -INF, beta = INF;

        for (const Move& m : moves) {
            Board next = MoveGen::applyMove(board, m);
            int score = -negamax(next, maxDepth - 1, -beta, -alpha, history);
            int whiteScore = (board.sideToMove == WHITE) ? score : -score;
            ranked.push_back({ m, whiteScore, toSAN(board, m, moves) });
        }

        // Sort best first (always from current player's perspective)
        std::sort(ranked.begin(), ranked.end(), [&](const RankedMove& a, const RankedMove& b) {
            return (board.sideToMove == WHITE) ? a.score > b.score : a.score < b.score;
            });

        if ((int)ranked.size() > n) ranked.resize(n);
        return ranked;
    }

} // namespace Search