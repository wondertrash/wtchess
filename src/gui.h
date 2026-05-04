#pragma once
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include "board.h"
#include "movegen.h"
#include "search.h"

constexpr int SQUARE_SIZE = 80;
constexpr int BOARD_SIZE = SQUARE_SIZE * 8;
constexpr int SIDEBAR_W = 200;
constexpr int WINDOW_W = BOARD_SIZE + SIDEBAR_W;
constexpr int WINDOW_H = BOARD_SIZE;

constexpr SDL_Color COLOR_LIGHT = { 250, 228, 174, 255 };
constexpr SDL_Color COLOR_DARK = { 209, 136, 21, 255 };
constexpr SDL_Color COLOR_SELECTED = { 100, 200, 100, 180 };
constexpr SDL_Color COLOR_MOVE = { 100, 200, 100, 120 };
constexpr SDL_Color COLOR_SIDEBAR = { 35, 35, 35, 255 };

class GUI {
public:
    bool init();
    void shutdown();
    void run(Board& board);

private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    TTF_Font* font = nullptr;
    TTF_Font* fontLarge = nullptr;

    SDL_Texture* pieceTextures[2][6] = {};

    int               selectedSq = -1;
    std::vector<Move> legalMovesCache;
    int               searchDepth = 4;
    int               lastScore = 0;

    // Promotion picker
    bool              awaitingPromotion = false;
    int               promotionTo = -1; // destination square
    int               promotionFrom = -1; // source square
    void              drawPromotionPicker(Color side);
    PieceType         pickerClick(int mouseX, int mouseY, Color side);

    std::vector<uint64_t> gameHistory;

    // Move history navigation
    std::vector<Board>    boardHistory;
    int                   viewIndex = 0;

    // Sidebar button rects
    SDL_FRect btnFirst, btnPrev, btnNext, btnLast;
    bool handleNavClick(int mouseX, int mouseY);

    // Top moves — computed on background thread
    std::vector<Search::RankedMove> topMoves;
    std::thread          analysisThread;
    std::atomic<bool>    analysisRunning{ false };
    std::mutex           topMovesMutex;
    void startAnalysis(Board board); // takes board by value (copy for thread)

    bool isCheckmate = false;
    bool isStalemate = false;
    bool isDraw = false;
    bool isInCheck = false;
    void updateGameState(Board& board);

    bool      loadPieceTextures();
    bool      loadFont();
    void      render(const Board& board);
    void      drawBoard();
    void      drawPieces(const Board& board);
    void      drawHighlights(const Board& board);
    void      drawSidebar(const Board& board);
    void      drawText(const std::string& text, int x, int y, SDL_Color color, TTF_Font* f = nullptr);
    void      handleClick(Board& board, int mouseX, int mouseY);

    int       pixelToSquare(int x, int y) const;
    SDL_FRect squareRect(int sq) const;
};