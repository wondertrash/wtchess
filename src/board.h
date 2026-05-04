#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

// ─── Zobrist hashing ──────────────────────────────────────────────────────────
// Call Zobrist::init() once at startup before loading any position
namespace Zobrist {
    extern uint64_t pieceKeys[2][6][64]; // [color][pieceType][square]
    extern uint64_t sideKey;             // XOR when black to move
    extern uint64_t castlingKeys[16];    // one per castling rights bitmask
    extern uint64_t enPassantKeys[8];    // one per file

    void init();
}


// Squares are indexed 0-63: a1=0, b1=1, ..., h1=7, a2=8, ..., h8=63
// Laid out as:
//   rank 1: squares 0-7
//   rank 8: squares 56-63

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

// Encode a move as: [from: 6 bits][to: 6 bits][flags: 4 bits]
// Flags: 0000 = quiet,       0001 = double pawn push
//        0010 = kingside castle, 0011 = queenside castle
//        0100 = capture,     0101 = en passant capture
//        1000 = knight promo, 1001 = bishop promo
//        1010 = rook promo,  1011 = queen promo
//        1100-1111 = promo + capture variants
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
    // pieces[color][pieceType] - one bitboard per piece type per color
    uint64_t pieces[2][6] = {};

    // Aggregated occupancy
    uint64_t occupancy[2] = {};
    uint64_t allOccupancy = 0;

    Color   sideToMove = WHITE;
    int     enPassantSq = -1;         // -1 if no en passant square
    uint8_t castlingRights = 0b1111;  // bits: KQkq

    int halfMoveClock = 0;
    int fullMoveNumber = 1;

    uint64_t hash = 0; // Zobrist hash of this position

    // Compute hash from scratch (call after loadFEN)
    void computeHash();

    // Check for threefold repetition against an external history stack
    // (We don't store history on the board itself — too expensive to copy in search)
    static bool isThreefoldRepetition(const std::vector<uint64_t>& history, uint64_t hash);

    // Load position from a FEN string
    void loadFEN(const std::string& fen =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    void      updateOccupancy();
    PieceType pieceAt(int sq) const;
    Color     colorAt(int sq) const; // Only call if you know a piece is there

    bool isEmpty(int sq) const { return !((allOccupancy >> sq) & 1); }

    static void setBit(uint64_t& bb, int sq) { bb |= (1ULL << sq); }
    static void clearBit(uint64_t& bb, int sq) { bb &= ~(1ULL << sq); }
    static bool testBit(uint64_t  bb, int sq) { return (bb >> sq) & 1; }

    static int  sqFrom(int file, int rank) { return rank * 8 + file; }
    static int  fileOf(int sq) { return sq % 8; }
    static int  rankOf(int sq) { return sq / 8; }
    static std::string sqName(int sq);
};