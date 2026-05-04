#include "board.h"
#include <sstream>
#include <stdexcept>
#include <bit>

void Board::updateOccupancy() {
    occupancy[WHITE] = occupancy[BLACK] = 0;
    for (int pt = PAWN; pt <= KING; pt++) {
        occupancy[WHITE] |= pieces[WHITE][pt];
        occupancy[BLACK] |= pieces[BLACK][pt];
    }
    allOccupancy = occupancy[WHITE] | occupancy[BLACK];
}

PieceType Board::pieceAt(int sq) const {
    uint64_t bit = 1ULL << sq;
    for (int pt = PAWN; pt <= KING; pt++) {
        if ((pieces[WHITE][pt] | pieces[BLACK][pt]) & bit)
            return static_cast<PieceType>(pt);
    }
    return NONE;
}

Color Board::colorAt(int sq) const {
    return (occupancy[WHITE] >> sq) & 1 ? WHITE : BLACK;
}

std::string Board::sqName(int sq) {
    std::string s;
    s += (char)('a' + fileOf(sq));
    s += (char)('1' + rankOf(sq));
    return s;
}

void Board::loadFEN(const std::string& fen) {
    // Clear everything
    for (int c = 0; c < 2; c++)
        for (int pt = 0; pt < 6; pt++)
            pieces[c][pt] = 0;
    enPassantSq = -1;
    castlingRights = 0;
    halfMoveClock = 0;
    fullMoveNumber = 1;

    std::istringstream ss(fen);
    std::string piecePart, side, castling, ep;
    ss >> piecePart >> side >> castling >> ep >> halfMoveClock >> fullMoveNumber;

    // Parse piece placement (FEN goes rank 8 down to rank 1)
    int sq = 56; // start at a8
    for (char c : piecePart) {
        if (c == '/') {
            sq -= 16; // move down two ranks (we incremented past end of rank)
        }
        else if (c >= '1' && c <= '8') {
            sq += (c - '0');
        }
        else {
            Color    col = isupper(c) ? WHITE : BLACK;
            PieceType pt;
            switch (tolower(c)) {
            case 'p': pt = PAWN;   break;
            case 'n': pt = KNIGHT; break;
            case 'b': pt = BISHOP; break;
            case 'r': pt = ROOK;   break;
            case 'q': pt = QUEEN;  break;
            case 'k': pt = KING;   break;
            default: throw std::runtime_error("Invalid FEN piece char");
            }
            setBit(pieces[col][pt], sq);
            sq++;
        }
    }

    sideToMove = (side == "w") ? WHITE : BLACK;

    for (char c : castling) {
        switch (c) {
        case 'K': castlingRights |= 0b1000; break;
        case 'Q': castlingRights |= 0b0100; break;
        case 'k': castlingRights |= 0b0010; break;
        case 'q': castlingRights |= 0b0001; break;
        }
    }

    if (ep != "-") {
        int file = ep[0] - 'a';
        int rank = ep[1] - '1';
        enPassantSq = sqFrom(file, rank);
    }

    updateOccupancy();
}

// ─── Zobrist ──────────────────────────────────────────────────────────────────

namespace Zobrist {
    uint64_t pieceKeys[2][6][64];
    uint64_t sideKey;
    uint64_t castlingKeys[16];
    uint64_t enPassantKeys[8];

    void init() {
        // Simple LCG random number generator — reproducible, no <random> needed
        uint64_t seed = 0x123456789ABCDEF0ULL;
        auto rand64 = [&]() -> uint64_t {
            seed ^= seed >> 12;
            seed ^= seed << 25;
            seed ^= seed >> 27;
            return seed * 0x2545F4914F6CDD1DULL;
            };

        for (int c = 0; c < 2; c++)
            for (int pt = 0; pt < 6; pt++)
                for (int sq = 0; sq < 64; sq++)
                    pieceKeys[c][pt][sq] = rand64();

        sideKey = rand64();

        for (int i = 0; i < 16; i++)
            castlingKeys[i] = rand64();

        for (int f = 0; f < 8; f++)
            enPassantKeys[f] = rand64();
    }
}

void Board::computeHash() {
    hash = 0;
    for (int c = 0; c < 2; c++)
        for (int pt = 0; pt < 6; pt++) {
            uint64_t bb = pieces[c][pt];
            while (bb) {
                int sq = std::countr_zero(bb);
                bb &= bb - 1;
                hash ^= Zobrist::pieceKeys[c][pt][sq];
            }
        }
    if (sideToMove == BLACK)
        hash ^= Zobrist::sideKey;
    hash ^= Zobrist::castlingKeys[castlingRights & 0xF];
    if (enPassantSq >= 0)
        hash ^= Zobrist::enPassantKeys[fileOf(enPassantSq)];
}

bool Board::isThreefoldRepetition(const std::vector<uint64_t>& history, uint64_t hash) {
    int count = 0;
    for (uint64_t h : history)
        if (h == hash && ++count >= 2) return true;
    return false;
}