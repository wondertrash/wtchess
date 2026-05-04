#pragma once
#include "board.h"

namespace Eval {

	// Returns score in centipawns from WHITE's perspective
	// Positive = white is better, negative = black is better
	int evaluate(const Board& board);

} // namespace Eval