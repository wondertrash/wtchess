#pragma once
#include "board.h"
#include <vector>
#include <array>

namespace MoveGen {

	// Precomputed attack tables
	extern std::array<uint64_t, 64> KNIGHT_ATTACKS;
	extern std::array<uint64_t, 64> KING_ATTACKS;

	// Call once at startup to initialize attack tables
	void init();

	// Generate all pseudo-legal moves for the side to move
	// (pseudo-legal = correct movement rules, but may leave king in check)
	void generateMoves(const Board& board, std::vector<Move>& moves);

	// Generate only legal moves (filters out moves leaving king in check)
	std::vector<Move> legalMoves(Board& board);

	// Apply a move to a board, returns a board with the move made
	// (we'll expand this as we add more piece types)
	Board applyMove(const Board& board, Move move);

	// Check if a square is attacked by the given color
	bool isAttacked(const Board& board, int sq, Color by);

	// Check if the side to move's king is in check
	bool inCheck(const Board& board);

} // namespace MoveGen