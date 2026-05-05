#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

namespace Zobrist {
    extern uint64_t pieceKeys[2][6][64];
    extern uint64_t sideKey;
    extern uint64_t castlingKeys[16];
    extern uint64_t enPassantKeys[8];

    void init();
}

enum Color { WHITE = 0, BLACK = 1 };

enum PieceType {
    PAWN = 0,
    KNIGHT = 1,
    BISHOP = 2,
    ROOK = 3,
    QUEEN = 4,
    KING = 5,
    NONE = 6
};

struct Move {
    uint16_t data = 0;

    Move() = default;
    Move(int from, int to, int flags = 0) {
        data = (uint16_t)((from & 0x3F) | ((to & 0x3F) << 6) | ((flags & 0xF) << 12));
    }

    int from()  const { return data & 0x3F; }
    int to()    const { return (data >> 6) & 0x3F; }
    int flags() const { return (data >> 12) & 0xF; }

    bool isCapture()   const { return flags() & 0x4; }
    bool isPromotion() const { return flags() & 0x8; }
    bool isNull()      const { return data == 0; }
};

struct Board {
    uint64_t pieces[2][6] = {};

    uint64_t occupancy[2] = {};
    uint64_t allOccupancy = 0;

    Color   sideToMove = WHITE;
    int     enPassantSq = -1;
    uint8_t castlingRights = 0b1111;

    int halfMoveClock = 0;
    int fullMoveNumber = 1;

    uint64_t hash = 0;

    void computeHash();

    static bool isThreefoldRepetition(const std::vector<uint64_t>& history, uint64_t hash);

    void loadFEN(const std::string& fen =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    void      updateOccupancy();
    PieceType pieceAt(int sq) const;
    Color     colorAt(int sq) const;

    bool isEmpty(int sq) const { return !((allOccupancy >> sq) & 1); }

    static void setBit(uint64_t& bb, int sq) { bb |= (1ULL << sq); }
    static void clearBit(uint64_t& bb, int sq) { bb &= ~(1ULL << sq); }
    static bool testBit(uint64_t  bb, int sq) { return (bb >> sq) & 1; }

    static int  sqFrom(int file, int rank) { return rank * 8 + file; }
    static int  fileOf(int sq) { return sq % 8; }
    static int  rankOf(int sq) { return sq / 8; }
    static std::string sqName(int sq);
};