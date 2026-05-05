#include "movegen.h"
#include <bit>

namespace MoveGen {

    // ─── Attack tables ────────────────────────────────────────────────────────────

    std::array<uint64_t, 64> KNIGHT_ATTACKS;
    std::array<uint64_t, 64> KING_ATTACKS;

    // Knight move offsets as (file delta, rank delta)
    static const int KNIGHT_DELTAS[8][2] = {
        {-2,-1},{-2,+1},{-1,-2},{-1,+2},
        {+1,-2},{+1,+2},{+2,-1},{+2,+1}
    };

    static const int KING_DELTAS[8][2] = {
        {-1,-1},{-1,0},{-1,+1},{0,-1},
        {0,+1},{+1,-1},{+1,0},{+1,+1}
    };

    void init() {
        for (int sq = 0; sq < 64; sq++) {
            int file = Board::fileOf(sq);
            int rank = Board::rankOf(sq);

            KNIGHT_ATTACKS[sq] = 0;
            KING_ATTACKS[sq] = 0;

            for (auto& d : KNIGHT_DELTAS) {
                int f = file + d[0];
                int r = rank + d[1];
                if (f >= 0 && f < 8 && r >= 0 && r < 8)
                    Board::setBit(KNIGHT_ATTACKS[sq], Board::sqFrom(f, r));
            }

            for (auto& d : KING_DELTAS) {
                int f = file + d[0];
                int r = rank + d[1];
                if (f >= 0 && f < 8 && r >= 0 && r < 8)
                    Board::setBit(KING_ATTACKS[sq], Board::sqFrom(f, r));
            }
        }
    }

    // ─── Sliding piece helpers ────────────────────────────────────────────────────

    // Generate attacks for a sliding piece in one direction (file+rank delta)
    // Stops at first occupied square (includes it if enemy, excludes if friendly)
    static uint64_t slideAttacks(int sq, uint64_t occupied, int df, int dr) {
        uint64_t attacks = 0;
        int f = Board::fileOf(sq) + df;
        int r = Board::rankOf(sq) + dr;
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            int s = Board::sqFrom(f, r);
            Board::setBit(attacks, s);
            if ((occupied >> s) & 1) break; // blocked
            f += df;
            r += dr;
        }
        return attacks;
    }

    static uint64_t rookAttacks(int sq, uint64_t occupied) {
        return slideAttacks(sq, occupied, 0, +1)
            | slideAttacks(sq, occupied, 0, -1)
            | slideAttacks(sq, occupied, +1, 0)
            | slideAttacks(sq, occupied, -1, 0);
    }

    static uint64_t bishopAttacks(int sq, uint64_t occupied) {
        return slideAttacks(sq, occupied, +1, +1)
            | slideAttacks(sq, occupied, +1, -1)
            | slideAttacks(sq, occupied, -1, +1)
            | slideAttacks(sq, occupied, -1, -1);
    }

    static uint64_t queenAttacks(int sq, uint64_t occupied) {
        return rookAttacks(sq, occupied) | bishopAttacks(sq, occupied);
    }

    // ─── isAttacked ───────────────────────────────────────────────────────────────

    bool isAttacked(const Board& board, int sq, Color by) {
        // Check knight attacks
        if (KNIGHT_ATTACKS[sq] & board.pieces[by][KNIGHT]) return true;

        // Check king attacks
        if (KING_ATTACKS[sq] & board.pieces[by][KING]) return true;

        // Check pawn attacks
        int pawnDir = (by == WHITE) ? -1 : +1; // direction pawns attack FROM
        int f = Board::fileOf(sq);
        int r = Board::rankOf(sq) + pawnDir;
        if (r >= 0 && r < 8) {
            if (f > 0 && Board::testBit(board.pieces[by][PAWN], Board::sqFrom(f - 1, r))) return true;
            if (f < 7 && Board::testBit(board.pieces[by][PAWN], Board::sqFrom(f + 1, r))) return true;
        }

        // Check sliding pieces
        if (rookAttacks(sq, board.allOccupancy) & (board.pieces[by][ROOK] | board.pieces[by][QUEEN])) return true;
        if (bishopAttacks(sq, board.allOccupancy) & (board.pieces[by][BISHOP] | board.pieces[by][QUEEN])) return true;

        return false;
    }

    bool inCheck(const Board& board) {
        // Find the king of the side to move
        uint64_t kingBB = board.pieces[board.sideToMove][KING];
        if (!kingBB) return false;
        int kingSq = std::countr_zero(kingBB); // index of lowest set bit
        return isAttacked(board, kingSq, Color(1 - board.sideToMove));
    }

    // ─── applyMove ────────────────────────────────────────────────────────────────

    Board applyMove(const Board& board, Move move) {
        Board b = board;
        int from = move.from();
        int to = move.to();
        int flags = move.flags();
        Color us = board.sideToMove;
        Color them = Color(1 - us);

        PieceType pt = board.pieceAt(from);

        // Remove moving piece from source
        Board::clearBit(b.pieces[us][pt], from);

        // Handle captures
        if (flags == 0x4 || (flags >= 0xC)) { // regular capture or promo+capture
            PieceType captured = board.pieceAt(to);
            Board::clearBit(b.pieces[them][captured], to);
        }

        // En passant capture
        if (flags == 0x5) {
            int epPawn = (us == WHITE) ? to - 8 : to + 8;
            Board::clearBit(b.pieces[them][PAWN], epPawn);
        }

        // Place piece at destination
        PieceType placed = pt;
        if (move.isPromotion()) {
            switch (flags & 0x3) {
            case 0: placed = KNIGHT; break;
            case 1: placed = BISHOP; break;
            case 2: placed = ROOK;   break;
            case 3: placed = QUEEN;  break;
            }
        }
        Board::setBit(b.pieces[us][placed], to);

        // Castling: move the rook too
        if (flags == 0x2) { // kingside
            int rookFrom = Board::sqFrom(7, Board::rankOf(from));
            int rookTo = Board::sqFrom(5, Board::rankOf(from));
            Board::clearBit(b.pieces[us][ROOK], rookFrom);
            Board::setBit(b.pieces[us][ROOK], rookTo);
        }
        if (flags == 0x3) { // queenside
            int rookFrom = Board::sqFrom(0, Board::rankOf(from));
            int rookTo = Board::sqFrom(3, Board::rankOf(from));
            Board::clearBit(b.pieces[us][ROOK], rookFrom);
            Board::setBit(b.pieces[us][ROOK], rookTo);
        }

        // Update en passant square
        b.enPassantSq = -1;
        if (flags == 0x1) // double pawn push
            b.enPassantSq = (us == WHITE) ? to - 8 : to + 8;

        // Update castling rights
        // If king moved, lose both castling rights for that side
        if (pt == KING) {
            if (us == WHITE) b.castlingRights &= 0b0011;
            else             b.castlingRights &= 0b1100;
        }
        // If a rook moved from its starting square, lose that right
        if (pt == ROOK) {
            if (from == Board::sqFrom(7, 0)) b.castlingRights &= ~0b1000;
            else if (from == Board::sqFrom(0, 0)) b.castlingRights &= ~0b0100;
            else if (from == Board::sqFrom(7, 7)) b.castlingRights &= ~0b0010;
            else if (from == Board::sqFrom(0, 7)) b.castlingRights &= ~0b0001;
        }

        b.sideToMove = them;
        b.updateOccupancy();
        b.computeHash();
        return b;
    }

    // ─── Move generation ─────────────────────────────────────────────────────────

    static void addMoves(int from, uint64_t targets, std::vector<Move>& moves, const Board& board, int flags = 0) {
        while (targets) {
            int to = std::countr_zero(targets);
            targets &= targets - 1; // clear lowest bit

            // Determine flags if not specified
            int f = flags;
            if (f == 0 && !board.isEmpty(to))
                f = 0x4; // capture

            moves.emplace_back(from, to, f);
        }
    }

    void generateMoves(const Board& board, std::vector<Move>& moves) {
        Color us = board.sideToMove;
        Color them = Color(1 - us);

        // ── Knights ──────────────────────────────────────────────────────────────
        uint64_t knights = board.pieces[us][KNIGHT];
        while (knights) {
            int sq = std::countr_zero(knights);
            knights &= knights - 1;

            uint64_t targets = KNIGHT_ATTACKS[sq] & ~board.occupancy[us];
            addMoves(sq, targets, moves, board);
        }

        // ── King ─────────────────────────────────────────────────────────────────
        {
            uint64_t kingBB = board.pieces[us][KING];
            if (kingBB) {
                int sq = std::countr_zero(kingBB);
                uint64_t targets = KING_ATTACKS[sq] & ~board.occupancy[us];
                addMoves(sq, targets, moves, board);

                // Castling
                int rank = (us == WHITE) ? 0 : 7;
                // Kingside
                if (board.castlingRights & ((us == WHITE) ? 0b1000 : 0b0010)) {
                    int rookSq = Board::sqFrom(7, rank);
                    int f = Board::sqFrom(5, rank);
                    int g = Board::sqFrom(6, rank);
                    if (Board::testBit(board.pieces[us][ROOK], rookSq)
                        && board.isEmpty(f) && board.isEmpty(g)
                        && !isAttacked(board, sq, them)
                        && !isAttacked(board, f, them)
                        && !isAttacked(board, g, them))
                        moves.emplace_back(sq, g, 0x2);
                }
                // Queenside
                if (board.castlingRights & ((us == WHITE) ? 0b0100 : 0b0001)) {
                    int rookSq = Board::sqFrom(0, rank);
                    int b2 = Board::sqFrom(1, rank);
                    int c = Board::sqFrom(2, rank);
                    int d = Board::sqFrom(3, rank);
                    if (Board::testBit(board.pieces[us][ROOK], rookSq)
                        && board.isEmpty(b2) && board.isEmpty(c) && board.isEmpty(d)
                        && !isAttacked(board, sq, them)
                        && !isAttacked(board, d, them)
                        && !isAttacked(board, c, them))
                        moves.emplace_back(sq, c, 0x3);
                }
            }
        }

        // ── Pawns ─────────────────────────────────────────────────────────────────
        {
            uint64_t pawns = board.pieces[us][PAWN];
            int dir = (us == WHITE) ? 8 : -8;
            int startRank = (us == WHITE) ? 1 : 6;
            int promoRank = (us == WHITE) ? 7 : 0;

            while (pawns) {
                int sq = std::countr_zero(pawns);
                pawns &= pawns - 1;

                int rank = Board::rankOf(sq);
                int file = Board::fileOf(sq);

                // Single push
                int push1 = sq + dir;
                if (push1 >= 0 && push1 < 64 && board.isEmpty(push1)) {
                    if (Board::rankOf(push1) == promoRank) {
                        // Promotions
                        for (int p = 0; p < 4; p++)
                            moves.emplace_back(sq, push1, 0x8 | p);
                    }
                    else {
                        moves.emplace_back(sq, push1, 0);
                        // Double push
                        if (rank == startRank) {
                            int push2 = sq + dir * 2;
                            if (board.isEmpty(push2))
                                moves.emplace_back(sq, push2, 0x1);
                        }
                    }
                }

                // Captures
                int captureFiles[2] = { file - 1, file + 1 };
                for (int cf : captureFiles) {
                    if (cf < 0 || cf > 7) continue;
                    int capSq = Board::sqFrom(cf, rank + (us == WHITE ? 1 : -1));
                    if (capSq < 0 || capSq >= 64) continue;

                    bool isEnPassant = (capSq == board.enPassantSq);
                    bool isCapture = Board::testBit(board.occupancy[them], capSq);

                    if (isCapture) {
                        if (Board::rankOf(capSq) == promoRank) {
                            for (int p = 0; p < 4; p++)
                                moves.emplace_back(sq, capSq, 0xC | p);
                        }
                        else {
                            moves.emplace_back(sq, capSq, 0x4);
                        }
                    }
                    else if (isEnPassant) {
                        moves.emplace_back(sq, capSq, 0x5);
                    }
                }
            }
        }

        // ── Sliding pieces ────────────────────────────────────────────────────────
        // Rooks
        uint64_t rooks = board.pieces[us][ROOK];
        while (rooks) {
            int sq = std::countr_zero(rooks);
            rooks &= rooks - 1;
            uint64_t targets = rookAttacks(sq, board.allOccupancy) & ~board.occupancy[us];
            addMoves(sq, targets, moves, board);
        }

        // Bishops
        uint64_t bishops = board.pieces[us][BISHOP];
        while (bishops) {
            int sq = std::countr_zero(bishops);
            bishops &= bishops - 1;
            uint64_t targets = bishopAttacks(sq, board.allOccupancy) & ~board.occupancy[us];
            addMoves(sq, targets, moves, board);
        }

        // Queens
        uint64_t queens = board.pieces[us][QUEEN];
        while (queens) {
            int sq = std::countr_zero(queens);
            queens &= queens - 1;
            uint64_t targets = queenAttacks(sq, board.allOccupancy) & ~board.occupancy[us];
            addMoves(sq, targets, moves, board);
        }
    }

    // ─── Legal move filtering ─────────────────────────────────────────────────────

    std::vector<Move> legalMoves(Board& board) {
        std::vector<Move> pseudo, legal;
        pseudo.reserve(64);
        generateMoves(board, pseudo);

        for (Move m : pseudo) {
            Board after = applyMove(board, m);
            // After the move, it's the opponent's turn.
            // Check if OUR king is in check (i.e. check from opponent's perspective)
            after.sideToMove = board.sideToMove; // temporarily flip back to check our king
            if (!inCheck(after))
                legal.push_back(m);
            after.sideToMove = Color(1 - board.sideToMove); // restore
        }

        return legal;
    }

} // namespace MoveGen