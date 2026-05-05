#pragma once
#include "board.h"
#include <vector>
#include <array>

namespace MoveGen {

	extern std::array<uint64_t, 64> KNIGHT_ATTACKS;
	extern std::array<uint64_t, 64> KING_ATTACKS;

	void init();

	void generateMoves(const Board& board, std::vector<Move>& moves);

	std::vector<Move> legalMoves(Board& board);

	Board applyMove(const Board& board, Move move);

	bool isAttacked(const Board& board, int sq, Color by);

	bool inCheck(const Board& board);

}