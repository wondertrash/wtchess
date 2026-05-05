#include "board.h"
#include "gui.h"
#include "movegen.h"
#include <iostream>

int main() {
    Zobrist::init();
    MoveGen::init();

    Board board;
    board.loadFEN();
    board.computeHash();

    GUI gui;
    if (!gui.init()) {
        std::cerr << "Failed to initialize GUI\n";
        return 1;
    }

    gui.run(board);
    gui.shutdown();
    return 0;
}