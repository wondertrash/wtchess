#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "gui.h"
#include "eval.h"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <string>
#include <iostream>
#include <cmath>
#include <format>

static const char* PIECE_CHARS[2] = { "w", "b" };
static const char* PIECE_NAMES[6] = { "P", "N", "B", "R", "Q", "K" };

// ─── Init / Shutdown ──────────────────────────────────────────────────────────

bool GUI::init() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    if (!TTF_Init()) {
        SDL_Log("TTF_Init failed: %s", SDL_GetError());
        return false;
    }

    window = SDL_CreateWindow("Chess", WINDOW_W, WINDOW_H, 0);
    if (!window) { SDL_Log("Window failed: %s", SDL_GetError()); return false; }

    renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) { SDL_Log("Renderer failed: %s", SDL_GetError()); return false; }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_ShowWindow(window);

    if (!loadFont()) {
        std::cerr << "Warning: Could not load font, text won't render\n";
    }
    if (!loadPieceTextures()) {
        std::cerr << "Warning: Could not load piece textures\n";
    }

    return true;
}

bool GUI::loadFont() {
    // Try common Windows font paths
    const char* fontPaths[] = {
        "C:/Windows/Fonts/terminal.ttf",
        "C:/Windows/Fonts/timesnewroman.ttf",
        "C:/Windows/Fonts/calibri.ttf",
        nullptr
    };
    for (int i = 0; fontPaths[i]; i++) {
        font = TTF_OpenFont(fontPaths[i], 16);
        fontLarge = TTF_OpenFont(fontPaths[i], 26);
        if (font && fontLarge) return true;
    }
    return false;
}

bool GUI::loadPieceTextures() {
    const char* basePath = SDL_GetBasePath();
    std::string base = basePath ? basePath : "";

    bool allLoaded = true;
    for (int c = 0; c < 2; c++) {
        for (int pt = 0; pt < 6; pt++) {
            std::string path = base + "assets\\pieces\\";
            path += PIECE_CHARS[c];
            path += PIECE_NAMES[pt];
            path += ".png";

            int w, h, channels;
            unsigned char* data = stbi_load(path.c_str(), &w, &h, &channels, 4);
            if (!data) {
                allLoaded = false;
                pieceTextures[c][pt] = nullptr;
                continue;
            }
            SDL_Surface* surf = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, data, w * 4);
            pieceTextures[c][pt] = SDL_CreateTextureFromSurface(renderer, surf);
            SDL_DestroySurface(surf);
            stbi_image_free(data);
        }
    }
    return allLoaded;
}

void GUI::shutdown() {
    // Always stop and join the analysis thread — even if it just finished,
    // an unjoined joinable thread will abort() in its destructor
    Search::stopSearch.store(true);
    if (analysisThread.joinable()) analysisThread.join();
    Search::stopSearch.store(false);

    for (int c = 0; c < 2; c++)
        for (int pt = 0; pt < 6; pt++)
            if (pieceTextures[c][pt]) SDL_DestroyTexture(pieceTextures[c][pt]);
    if (font)      TTF_CloseFont(font);
    if (fontLarge) TTF_CloseFont(fontLarge);
    if (renderer)  SDL_DestroyRenderer(renderer);
    if (window)    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
}

// ─── Main loop ────────────────────────────────────────────────────────────────

void GUI::run(Board& board) {
    bool running = true;
    boardHistory.push_back(board); // store initial position
    viewIndex = 0;
    updateGameState(board);

    while (running) {
        SDL_Event event;
        SDL_WaitEventTimeout(&event, 16);

        // The board we're viewing (may differ from live board during review)
        Board& liveBoard = boardHistory.back();

        do {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    // Nav buttons always work
                    if (handleNavClick((int)event.button.x, (int)event.button.y))
                        break;

                    // Board clicks — always allowed, branches history if not at end
                    if (awaitingPromotion) {
                        PieceType chosen = pickerClick(
                            (int)event.button.x, (int)event.button.y,
                            boardHistory[viewIndex].sideToMove);
                        if (chosen != NONE) {
                            int promoIdx = (chosen == KNIGHT) ? 0 : (chosen == BISHOP) ? 1 : (chosen == ROOK) ? 2 : 3;
                            Board& cur = boardHistory[viewIndex];
                            bool cap = !cur.isEmpty(promotionTo);
                            int flags = (cap ? 0xC : 0x8) | promoIdx;
                            Move m(promotionFrom, promotionTo, flags);
                            gameHistory.push_back(cur.hash);
                            Board next = MoveGen::applyMove(cur, m);
                            // Truncate future and branch
                            boardHistory.resize(viewIndex + 1);
                            boardHistory.push_back(next);
                            viewIndex = (int)boardHistory.size() - 1;
                            Search::clearTT();
                            updateGameState(boardHistory.back());
                            awaitingPromotion = false;
                        }
                    }
                    else {
                        // Block moves only if at the latest position AND game is over
                        bool atEnd = viewIndex == (int)boardHistory.size() - 1;
                        bool gameOver = atEnd && (isCheckmate || isStalemate || isDraw);
                        if (!gameOver)
                            handleClick(boardHistory[viewIndex], (int)event.button.x, (int)event.button.y);
                    }
                }
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE)
                    running = false;
                else if (event.key.key == SDLK_LEFT || event.key.key == SDLK_COMMA) {
                    viewIndex = std::max(0, viewIndex - 1);
                    selectedSq = -1; legalMovesCache.clear();
                }
                else if (event.key.key == SDLK_RIGHT || event.key.key == SDLK_PERIOD) {
                    viewIndex = std::min((int)boardHistory.size() - 1, viewIndex + 1);
                    selectedSq = -1; legalMovesCache.clear();
                }
                else if (event.key.key == SDLK_EQUALS || event.key.key == SDLK_KP_PLUS)
                    searchDepth = std::min(searchDepth + 1, 10);
                else if (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_MINUS)
                    searchDepth = std::max(searchDepth - 1, 1);
                break;
            }
        } while (SDL_PollEvent(&event));

        // Sync board ref for handleClick (always points to live board)
        board = boardHistory.back();

        render(boardHistory[viewIndex]);
    }
}

void GUI::updateGameState(Board& board) {
    isInCheck = MoveGen::inCheck(board);
    isDraw = Board::isThreefoldRepetition(gameHistory, board.hash);
    auto moves = MoveGen::legalMoves(board);
    isCheckmate = !isDraw && moves.empty() && isInCheck;
    isStalemate = !isDraw && moves.empty() && !isInCheck;
    lastScore = Eval::evaluate(board);
    startAnalysis(board);
}

void GUI::startAnalysis(Board board) { // board copied by value
    // Always join if joinable — don't check analysisRunning,
    // thread can finish (setting it false) before being joined
    Search::stopSearch.store(true);
    if (analysisThread.joinable()) analysisThread.join();
    Search::stopSearch.store(false);

    {
        std::lock_guard<std::mutex> lock(topMovesMutex);
        topMoves.clear();
    }

    int depth = std::max(1, searchDepth - 2);
    analysisRunning.store(true);

    analysisThread = std::thread([this, board, depth]() mutable {
        auto result = Search::findTopMoves(board, depth, 3);
        if (!Search::stopSearch.load()) {
            std::lock_guard<std::mutex> lock(topMovesMutex);
            topMoves = std::move(result);
        }
        analysisRunning.store(false);
        });
}


// ─── Rendering ────────────────────────────────────────────────────────────────

void GUI::render(const Board& board) {
    SDL_SetRenderTarget(renderer, nullptr);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    drawBoard();
    drawHighlights(board);
    drawPieces(board);
    drawSidebar(board);

    if (awaitingPromotion)
        drawPromotionPicker(board.sideToMove);

    SDL_RenderPresent(renderer);
}

void GUI::drawBoard() {
    for (int rank = 0; rank < 8; rank++) {
        for (int file = 0; file < 8; file++) {
            bool light = (rank + file) % 2 == 0;
            SDL_Color col = light ? COLOR_DARK : COLOR_LIGHT;
            SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);
            SDL_FRect rect = squareRect(Board::sqFrom(file, rank));
            SDL_RenderFillRect(renderer, &rect);
        }
    }
}

void GUI::drawHighlights(const Board& board) {
    if (selectedSq < 0) return;

    SDL_SetRenderDrawColor(renderer,
        COLOR_SELECTED.r, COLOR_SELECTED.g, COLOR_SELECTED.b, COLOR_SELECTED.a);
    SDL_FRect selRect = squareRect(selectedSq);
    SDL_RenderFillRect(renderer, &selRect);

    SDL_SetRenderDrawColor(renderer,
        COLOR_MOVE.r, COLOR_MOVE.g, COLOR_MOVE.b, COLOR_MOVE.a);
    for (const Move& m : legalMovesCache) {
        SDL_FRect dst = squareRect(m.to());
        SDL_RenderFillRect(renderer, &dst);
    }
}

void GUI::drawPieces(const Board& board) {
    for (int sq = 0; sq < 64; sq++) {
        if (board.isEmpty(sq)) continue;
        PieceType pt = board.pieceAt(sq);
        Color     col = board.colorAt(sq);
        SDL_Texture* tex = pieceTextures[col][pt];

        if (!tex) {
            SDL_Color c = (col == WHITE)
                ? SDL_Color{ 255, 255, 255, 255 }
            : SDL_Color{ 30,  30,  30,  255 };
            SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
            SDL_FRect r = squareRect(sq);
            r.x += 10; r.y += 10; r.w -= 20; r.h -= 20;
            SDL_RenderFillRect(renderer, &r);
            continue;
        }
        SDL_FRect dst = squareRect(sq);
        SDL_RenderTexture(renderer, tex, nullptr, &dst);
    }
}

void GUI::drawSidebar(const Board& board) {
    // Background
    SDL_SetRenderDrawColor(renderer,
        COLOR_SIDEBAR.r, COLOR_SIDEBAR.g, COLOR_SIDEBAR.b, 255);
    SDL_FRect bg = { (float)BOARD_SIZE, 0, (float)SIDEBAR_W, (float)WINDOW_H };
    SDL_RenderFillRect(renderer, &bg);

    int x = BOARD_SIZE + 10;
    int barX = BOARD_SIZE + 20;
    int barW = SIDEBAR_W - 40;

    // ── Eval bar ──────────────────────────────────────────────────────────────
    // Sigmoid: ratio=1.0 means white winning, 0.0 means black winning
    // At +225cp → ~75% white, at -225cp → ~25% white (matches chess.com)
    float ratio = 1.0f / (1.0f + std::exp(-(float)lastScore / 272.0f));

    int barHeight = 180;
    int barY = 20;

    // Black portion (top)
    int blackH = (int)((1.0f - ratio) * barHeight);
    SDL_SetRenderDrawColor(renderer, 50, 50, 50, 255);
    SDL_FRect blackBar = { (float)barX, (float)barY, (float)barW, (float)blackH };
    SDL_RenderFillRect(renderer, &blackBar);

    // White portion (bottom)
    int whiteH = barHeight - blackH;
    SDL_SetRenderDrawColor(renderer, 230, 230, 230, 255);
    SDL_FRect whiteBar = { (float)barX, (float)(barY + blackH), (float)barW, (float)whiteH };
    SDL_RenderFillRect(renderer, &whiteBar);

    // Bar border
    SDL_SetRenderDrawColor(renderer, 100, 100, 100, 255);
    SDL_FRect barBorder = { (float)barX, (float)barY, (float)barW, (float)barHeight };
    SDL_RenderRect(renderer, &barBorder);

    // ── Score text ────────────────────────────────────────────────────────────
    float pawns = lastScore / 100.0f;
    std::string scoreStr;
    if (lastScore > 0)      scoreStr = std::format("+{:.1f}", pawns);
    else if (lastScore < 0) scoreStr = std::format("{:.1f}", pawns);
    else                    scoreStr = "0.0";

    SDL_Color scoreColor = (lastScore >= 0)
        ? SDL_Color{ 255, 255, 255, 255 }
    : SDL_Color{ 160, 160, 160, 255 };
    drawText(scoreStr, barX, barY + barHeight + 6, scoreColor, fontLarge);

    // ── Whose turn ────────────────────────────────────────────────────────────
    std::string turnStr = (board.sideToMove == WHITE) ? "White to move" : "Black to move";
    drawText(turnStr, x, barY + barHeight + 42, { 180, 180, 180, 255 });

    // ── Depth control ─────────────────────────────────────────────────────────
    drawText("Depth: " + std::to_string(searchDepth), x, barY + barHeight + 62, { 180, 180, 180, 255 });
    drawText("+/-  to adjust", x, barY + barHeight + 80, { 120, 120, 120, 255 });

    // ── Top 3 moves ───────────────────────────────────────────────────────────
    drawText("Best moves:", x, barY + barHeight + 108, { 180, 180, 180, 255 });
    if (analysisRunning.load()) {
        drawText("Analysing...", x, barY + barHeight + 126, { 255, 200, 50, 255 });
    }
    else {
        std::lock_guard<std::mutex> lock(topMovesMutex);
        for (int i = 0; i < (int)topMoves.size(); i++) {
            const auto& rm = topMoves[i];
            float sc = rm.score / 100.0f;
            std::string scStr = (rm.score > 0) ? std::format("+{:.1f}", sc) : std::format("{:.1f}", sc);
            std::string line = std::to_string(i + 1) + ". " + rm.notation + "  " + scStr;
            SDL_Color c = (i == 0) ? SDL_Color{ 255, 220, 80, 255 } : SDL_Color{ 160, 160, 160, 255 };
            drawText(line, x, barY + barHeight + 126 + i * 18, c);
        }
    }

    // ── Status ────────────────────────────────────────────────────────────────
    int statusY = barY + barHeight + 200;
    // ── Check / checkmate / draw indicator ───────────────────────────────────
    if (isDraw) {
        drawText("DRAW", x, statusY, { 100, 200, 255, 255 }, fontLarge);
        drawText("3-fold repetition", x, statusY + 35, { 100, 200, 255, 255 });
    }
    else if (isCheckmate) {
        drawText("CHECKMATE", x, statusY, { 220, 60, 60, 255 }, fontLarge);
    }
    else if (isStalemate) {
        drawText("STALEMATE", x, statusY, { 100, 200, 255, 255 }, fontLarge);
    }
    else if (isInCheck) {
        drawText("CHECK", x, statusY, { 220, 60, 60, 255 }, fontLarge);
    }

    // ── Nav buttons ───────────────────────────────────────────────────────────
    int navY = WINDOW_H - 46;
    int btnW = (SIDEBAR_W - 20) / 4 - 2;
    int btnH = 28;
    int btnStartX = BOARD_SIZE + 10;

    // Move counter — higher up
    std::string moveStr = "Move " + std::to_string(viewIndex) + "/" + std::to_string((int)boardHistory.size() - 1);
    drawText(moveStr, btnStartX, navY - 30, { 120, 120, 120, 255 });

    const char* labels[4] = { "<<", "<", ">", ">>" };
    // x offsets to fine-tune label centering per symbol
    int labelXOffset[4] = { -2, 2, 2, -2 }; // double arrows nudge left, singles nudge right
    int labelYOffset = 5; // all labels up a few pixels

    SDL_FRect* rects[4] = { &btnFirst, &btnPrev, &btnNext, &btnLast };
    bool enabled[4] = {
        viewIndex > 0,
        viewIndex > 0,
        viewIndex < (int)boardHistory.size() - 1,
        viewIndex < (int)boardHistory.size() - 1
    };

    for (int i = 0; i < 4; i++) {
        *rects[i] = { (float)(btnStartX + i * (btnW + 2)), (float)navY, (float)btnW, (float)btnH };
        SDL_SetRenderDrawColor(renderer,
            enabled[i] ? 70 : 40,
            enabled[i] ? 70 : 40,
            enabled[i] ? 70 : 40, 255);
        SDL_RenderFillRect(renderer, rects[i]);
        SDL_SetRenderDrawColor(renderer, 100, 100, 100, 255);
        SDL_RenderRect(renderer, rects[i]);
        SDL_Color tc = enabled[i] ? SDL_Color{ 220,220,220,255 } : SDL_Color{ 80,80,80,255 };
        int lx = (int)rects[i]->x + btnW / 2 - 6 + labelXOffset[i];
        int ly = navY + labelYOffset;
        drawText(labels[i], lx, ly, tc);
    }
}

void GUI::drawText(const std::string& text, int x, int y, SDL_Color color, TTF_Font* f) {
    if (!f) f = font;
    if (!f) return;

    SDL_Surface* surf = TTF_RenderText_Blended(f, text.c_str(), text.size(), color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_DestroySurface(surf);
    if (!tex) return;

    float w, h;
    SDL_GetTextureSize(tex, &w, &h);
    SDL_FRect dst = { (float)x, (float)y, w, h };
    SDL_RenderTexture(renderer, tex, nullptr, &dst);
    SDL_DestroyTexture(tex);
}

// ─── Input ────────────────────────────────────────────────────────────────────

void GUI::handleClick(Board& board, int mouseX, int mouseY) {
    int sq = pixelToSquare(mouseX, mouseY);
    if (sq < 0) {
        selectedSq = -1;
        legalMovesCache.clear();
        return;
    }

    if (selectedSq < 0) {
        if (!board.isEmpty(sq) && board.colorAt(sq) == board.sideToMove) {
            selectedSq = sq;
            auto all = MoveGen::legalMoves(board);
            legalMovesCache.clear();
            for (const Move& m : all)
                if (m.from() == sq)
                    legalMovesCache.push_back(m);
        }
    }
    else {
        Move chosen;
        for (const Move& m : legalMovesCache)
            if (m.to() == sq) { chosen = m; break; }

        if (!chosen.isNull()) {
            if (chosen.isPromotion()) {
                // Don't auto-promote — show picker instead
                awaitingPromotion = true;
                promotionFrom = chosen.from();
                promotionTo = chosen.to();
                selectedSq = -1;
                legalMovesCache.clear();
                return;
            }

            gameHistory.push_back(board.hash);
            Board next = MoveGen::applyMove(board, chosen);
            // Truncate any future history and branch from here
            boardHistory.resize(viewIndex + 1);
            boardHistory.push_back(next);
            viewIndex = (int)boardHistory.size() - 1;
            board = next;
            Search::clearTT();
            updateGameState(board);
            selectedSq = -1;
            legalMovesCache.clear();
        }
        else if (!board.isEmpty(sq) && board.colorAt(sq) == board.sideToMove) {
            selectedSq = sq;
            auto all = MoveGen::legalMoves(board);
            legalMovesCache.clear();
            for (const Move& m : all)
                if (m.from() == sq)
                    legalMovesCache.push_back(m);
        }
        else {
            selectedSq = -1;
            legalMovesCache.clear();
        }
    }
}

// ─── Promotion picker ─────────────────────────────────────────────────────────
// Draws 4 piece options centered on the board

static const PieceType PROMO_PIECES[4] = { QUEEN, ROOK, BISHOP, KNIGHT };

void GUI::drawPromotionPicker(Color side) {
    // Dim the board
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 140);
    SDL_FRect overlay = { 0, 0, (float)BOARD_SIZE, (float)BOARD_SIZE };
    SDL_RenderFillRect(renderer, &overlay);

    // Draw 4 piece boxes centered horizontally
    int totalW = 4 * SQUARE_SIZE;
    int startX = (BOARD_SIZE - totalW) / 2;
    int startY = (BOARD_SIZE - SQUARE_SIZE) / 2;

    for (int i = 0; i < 4; i++) {
        int x = startX + i * SQUARE_SIZE;

        // Box background
        SDL_SetRenderDrawColor(renderer, 240, 230, 200, 255);
        SDL_FRect box = { (float)x, (float)startY, (float)SQUARE_SIZE, (float)SQUARE_SIZE };
        SDL_RenderFillRect(renderer, &box);

        // Border
        SDL_SetRenderDrawColor(renderer, 80, 80, 80, 255);
        SDL_RenderRect(renderer, &box);

        // Piece texture
        PieceType pt = PROMO_PIECES[i];
        SDL_Texture* tex = pieceTextures[side][pt];
        if (tex)
            SDL_RenderTexture(renderer, tex, nullptr, &box);
        else {
            // Fallback text
            const char* names[4] = { "Q", "R", "B", "N" };
            drawText(names[i], x + 28, startY + 25, { 0, 0, 0, 255 }, fontLarge);
        }
    }
}

PieceType GUI::pickerClick(int mouseX, int mouseY, Color side) {
    int totalW = 4 * SQUARE_SIZE;
    int startX = (BOARD_SIZE - totalW) / 2;
    int startY = (BOARD_SIZE - SQUARE_SIZE) / 2;

    if (mouseY < startY || mouseY > startY + SQUARE_SIZE) return NONE;
    if (mouseX < startX || mouseX > startX + totalW) return NONE;

    int i = (mouseX - startX) / SQUARE_SIZE;
    if (i < 0 || i > 3) return NONE;
    return PROMO_PIECES[i];
}

bool GUI::handleNavClick(int mouseX, int mouseY) {
    auto hit = [&](const SDL_FRect& r) {
        return mouseX >= r.x && mouseX <= r.x + r.w &&
            mouseY >= r.y && mouseY <= r.y + r.h;
        };
    bool navigated = false;
    if (hit(btnFirst)) { viewIndex = 0;                                        navigated = true; }
    else if (hit(btnPrev)) { viewIndex = std::max(0, viewIndex - 1);               navigated = true; }
    else if (hit(btnNext)) { viewIndex = std::min((int)boardHistory.size() - 1, viewIndex + 1); navigated = true; }
    else if (hit(btnLast)) { viewIndex = (int)boardHistory.size() - 1;               navigated = true; }

    if (navigated) {
        selectedSq = -1;
        legalMovesCache.clear();
        awaitingPromotion = false;
    }
    return navigated;
}

int GUI::pixelToSquare(int x, int y) const {
    if (x >= BOARD_SIZE) return -1; // clicked sidebar
    int file = x / SQUARE_SIZE;
    int rank = 7 - (y / SQUARE_SIZE);
    if (file < 0 || file > 7 || rank < 0 || rank > 7) return -1;
    return Board::sqFrom(file, rank);
}

SDL_FRect GUI::squareRect(int sq) const {
    int file = Board::fileOf(sq);
    int rank = Board::rankOf(sq);
    return SDL_FRect{
        (float)(file * SQUARE_SIZE),
        (float)((7 - rank) * SQUARE_SIZE),
        (float)SQUARE_SIZE,
        (float)SQUARE_SIZE
    };
}