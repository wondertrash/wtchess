#include "search.h"
#include "eval.h"
#include <algorithm>
#include <limits>
#include <cstdlib>
#include <utility>

namespace Search {

    TTEntry transpositionTable[TT_SIZE];
    std::atomic<bool> stopSearch{ false };
    int contempt = 0;

    static const int INF = 1'000'000;
    static const int MATE_BOUND = INF - 1000;

    static int scoreToTT(int s, int ply) { return s > MATE_BOUND ? s + ply : (s < -MATE_BOUND ? s - ply : s); }
    static int scoreFromTT(int s, int ply) { return s > MATE_BOUND ? s - ply : (s < -MATE_BOUND ? s + ply : s); }

    void clearTT() {
        for (auto& e : transpositionTable)
            e.hash = 0;
    }

    static TTEntry* ttProbe(uint64_t hash) {
        TTEntry* e = &transpositionTable[hash % TT_SIZE];
        return (e->hash == hash) ? e : nullptr;
    }

    static void ttStore(uint64_t hash, int score, int depth, Move best, TTFlag flag) {
        TTEntry* e = &transpositionTable[hash % TT_SIZE];
        if (e->hash == 0 || depth >= e->depth) {
            e->hash = hash;
            e->score = score;
            e->depth = depth;
            e->bestMove = best;
            e->flag = flag;
        }
    }

    static bool isRepetition(const std::vector<uint64_t>& h, uint64_t hash) {
        int n = (int)h.size();
        int lim = std::max(0, n - 100);
        int count = 0;
        for (int i = n - 2; i >= lim; i -= 2)
            if (h[i] == hash && ++count >= 2) return true;
        return false;
    }

    static int drawScore(int ply) { return (ply & 1) ? contempt : -contempt; }

    static int captureScore(const Board& b, Move m) {
        PieceType victim = b.pieceAt(m.to());
        if (victim == NONE) victim = PAWN;
        return (int)victim * 10 - (int)b.pieceAt(m.from());
    }

    constexpr int MAX_PLY = 64;
    static Move killers[MAX_PLY][2];
    static int  history[2][64][64];

    static void resetHeuristics() {
        for (auto& k : killers) k[0] = k[1] = Move();
        for (auto& side : history) for (auto& from : side) for (auto& v : from) v = 0;
    }

    static int moveScore(const Board& b, Move m, Move ttMove, int ply) {
        if (m.data == ttMove.data) return 1'000'000;
        int s = 0;
        if (m.isPromotion()) s += 20000 + (m.flags() & 3) * 1000;
        if (m.isCapture())   s += 10000 + captureScore(b, m);
        if (!m.isCapture() && !m.isPromotion()) {
            if (m.data == killers[ply][0].data)      s = 9000;
            else if (m.data == killers[ply][1].data) s = 8000;
            else s = std::min(history[b.sideToMove][m.from()][m.to()], 7000);
        }
        return s;
    }

    static void orderMoves(std::vector<Move>& moves, const Board& board, Move ttMove, int ply) {
        std::vector<std::pair<int, Move>> scored;
        scored.reserve(moves.size());
        for (const Move& m : moves)
            scored.push_back({ moveScore(board, m, ttMove, ply), m });
        std::stable_sort(scored.begin(), scored.end(),
            [](const auto& a, const auto& b) { return a.first > b.first; });
        for (size_t i = 0; i < moves.size(); i++)
            moves[i] = scored[i].second;
    }

    static const int QVAL[7] = { 100, 320, 330, 500, 900, 20000, 0 };

    static int quiesce(Board& board, int alpha, int beta) {
        if (stopSearch) return 0;

        int standPat = Eval::evaluate(board);
        if (board.sideToMove == BLACK) standPat = -standPat;

        if (standPat >= beta) return beta;
        if (standPat > alpha) alpha = standPat;

        std::vector<Move> moves;
        MoveGen::generateMoves(board, moves);

        std::vector<Move> caps;
        for (const Move& m : moves)
            if (m.isCapture()) caps.push_back(m);
        std::sort(caps.begin(), caps.end(), [&](const Move& a, const Move& b) {
            return captureScore(board, a) > captureScore(board, b);
            });

        for (const Move& m : caps) {
            PieceType victim = board.pieceAt(m.to());
            if (victim == NONE) victim = PAWN;
            PieceType attacker = board.pieceAt(m.from());
            if (!m.isPromotion() && standPat + QVAL[victim] + 200 <= alpha) continue;

            Board next = MoveGen::applyMove(board, m);
            Board check = next;
            check.sideToMove = board.sideToMove;
            if (MoveGen::inCheck(check)) continue;

            if (!m.isPromotion() && QVAL[attacker] > QVAL[victim] + 50 &&
                MoveGen::isAttacked(next, m.to(), Color(1 - board.sideToMove)))
                continue;

            int score = -quiesce(next, -beta, -alpha);
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }

        return alpha;
    }

    static bool hasNonPawnMaterial(const Board& b, Color c) {
        return (b.pieces[c][KNIGHT] | b.pieces[c][BISHOP] |
            b.pieces[c][ROOK] | b.pieces[c][QUEEN]) != 0;
    }

    static int negamax(Board& board, int depth, int alpha, int beta,
        std::vector<uint64_t>& posHistory, int ply, bool allowNull = true) {
        if (stopSearch) return 0;

        if (isRepetition(posHistory, board.hash)) return drawScore(ply);

        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt && tt->depth >= depth) {
            int ttScore = scoreFromTT(tt->score, ply);
            if (tt->flag == TTFlag::Exact)      return ttScore;
            else if (tt->flag == TTFlag::LowerBound) alpha = std::max(alpha, ttScore);
            else if (tt->flag == TTFlag::UpperBound) beta = std::min(beta, ttScore);
            if (alpha >= beta) return ttScore;
            ttMove = tt->bestMove;
        }

        else if (tt) {
            ttMove = tt->bestMove;
        }

        if (depth <= 0) return quiesce(board, alpha, beta);

        bool inChk = MoveGen::inCheck(board);

        if (allowNull && !inChk && depth >= 3 &&
            std::abs(beta) < INF - 1000 &&
            hasNonPawnMaterial(board, board.sideToMove)) {
            Board nullBoard = board;
            nullBoard.sideToMove = Color(1 - board.sideToMove);
            if (nullBoard.enPassantSq >= 0)
                nullBoard.hash ^= Zobrist::enPassantKeys[Board::fileOf(nullBoard.enPassantSq)];
            nullBoard.enPassantSq = -1;
            nullBoard.hash ^= Zobrist::sideKey;

            int R = 2 + depth / 6;
            posHistory.push_back(board.hash);
            int score = -negamax(nullBoard, depth - 1 - R, -beta, -beta + 1,
                posHistory, ply + 1, false);
            posHistory.pop_back();

            if (stopSearch) return 0;
            if (score >= beta) return beta;
        }

        auto moves = MoveGen::legalMoves(board);
        if (moves.empty()) {
            if (MoveGen::inCheck(board))
                return -INF + ply;
            return drawScore(ply);
        }

        orderMoves(moves, board, ttMove, ply);

        TTFlag flag = TTFlag::UpperBound;
        Move bestMove = moves[0];
        int origAlpha = alpha;
        int moveIndex = 0;

        for (const Move& m : moves) {
            Board next = MoveGen::applyMove(board, m);
            posHistory.push_back(board.hash);
            int score;
            int newDepth = depth - 1;
            if (moveIndex == 0) {
                score = -negamax(next, newDepth, -beta, -alpha, posHistory, ply + 1);
            }
            else {
                int reduction = 0;
                if (depth >= 3 && moveIndex >= 3 && !inChk &&
                    !m.isCapture() && !m.isPromotion() &&
                    m.data != killers[ply][0].data && m.data != killers[ply][1].data &&
                    !MoveGen::inCheck(next)) {
                    reduction = 1;
                    if (depth >= 6 && moveIndex >= 8) reduction = 2;
                }

                score = -negamax(next, newDepth - reduction, -alpha - 1, -alpha, posHistory, ply + 1);
                if (reduction > 0 && score > alpha)
                    score = -negamax(next, newDepth, -alpha - 1, -alpha, posHistory, ply + 1);
                if (score > alpha && score < beta)
                    score = -negamax(next, newDepth, -beta, -alpha, posHistory, ply + 1);
            }
            moveIndex++;
            posHistory.pop_back();

            if (stopSearch) return 0;

            if (score >= beta) {
                if (!m.isCapture() && !m.isPromotion()) {
                    if (m.data != killers[ply][0].data) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = m;
                    }
                    history[board.sideToMove][m.from()][m.to()] += depth * depth;
                }
                ttStore(board.hash, scoreToTT(beta, ply), depth, m, TTFlag::LowerBound);
                return beta;
            }
            if (score > alpha) {
                alpha = score;
                bestMove = m;
                flag = TTFlag::Exact;
            }
        }

        ttStore(board.hash, scoreToTT(alpha, ply), depth, bestMove,
            alpha > origAlpha ? TTFlag::Exact : TTFlag::UpperBound);
        return alpha;
    }

    SearchResult findBestMove(Board& board, int maxDepth,
        const std::vector<uint64_t>& gameHistory) {
        resetHeuristics();
        SearchResult result;
        result.score = 0;
        result.depth = 0;

        auto moves = MoveGen::legalMoves(board);
        if (moves.empty()) return result;

        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt) ttMove = tt->bestMove;
        orderMoves(moves, board, ttMove, 0);
        result.bestMove = moves[0];

        std::vector<uint64_t> history = gameHistory;
        history.reserve(gameHistory.size() + 128);

        for (int depth = 1; depth <= maxDepth && !stopSearch; depth++) {
            int alpha = -INF, beta = INF;
            Move best = moves[0];

            tt = ttProbe(board.hash);
            if (tt) ttMove = tt->bestMove;
            orderMoves(moves, board, ttMove, 0);

            for (const Move& m : moves) {
                if (stopSearch) break;
                Board next = MoveGen::applyMove(board, m);
                history.push_back(board.hash);
                int score = -negamax(next, depth - 1, -beta, -alpha, history, 1);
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

}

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

    Board after = MoveGen::applyMove(const_cast<Board&>(board), m);
    if (MoveGen::inCheck(after)) {
        auto replies = MoveGen::legalMoves(after);
        san += replies.empty() ? '#' : '+';
    }

    return san;
}

namespace Search {

    std::vector<RankedMove> findTopMoves(Board& board, int maxDepth, int n,
        const std::vector<uint64_t>& gameHistory) {
        auto allMoves = MoveGen::legalMoves(board);
        if (allMoves.empty()) return {};
        auto moves = allMoves;

        stopSearch.store(false);
        resetHeuristics();

        std::vector<uint64_t> history = gameHistory;
        history.push_back(board.hash);

        Move ttMove;
        TTEntry* tt = ttProbe(board.hash);
        if (tt) ttMove = tt->bestMove;
        orderMoves(moves, board, ttMove, 0);

        struct Scored { Move move; int score; };
        std::vector<Scored> top;

        for (int depth = 1; depth <= maxDepth && !stopSearch; depth++) {
            std::vector<Scored> found;
            for (const Move& m : moves) {
                if (stopSearch) break;

                int floorScore = ((int)found.size() >= n) ? found[n - 1].score : -INF;

                Board next = MoveGen::applyMove(board, m);
                int score = -negamax(next, depth - 1, -INF, -floorScore, history, 1);
                if (stopSearch) break;

                if (score > floorScore) {
                    found.push_back({ m, score });
                    std::sort(found.begin(), found.end(),
                        [](const Scored& a, const Scored& b) { return a.score > b.score; });
                    if ((int)found.size() > n) found.resize(n);
                }
            }
            if (stopSearch) break;
            top = found;

            std::vector<Move> reordered;
            for (const Scored& t : top) reordered.push_back(t.move);
            for (const Move& m : moves) {
                bool inTop = false;
                for (const Scored& t : top) if (t.move.data == m.data) { inTop = true; break; }
                if (!inTop) reordered.push_back(m);
            }
            moves = reordered;
        }

        std::vector<RankedMove> ranked;
        for (const Scored& t : top) {
            int whiteScore = (board.sideToMove == WHITE) ? t.score : -t.score;
            ranked.push_back({ t.move, whiteScore, toSAN(board, t.move, allMoves) });
        }
        return ranked;
    }

}
