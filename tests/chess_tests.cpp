#include "analysis.hpp"
#include "chess.hpp"
#include "engine.hpp"
#include "lessons.hpp"

#include <cassert>
#include <iostream>
#include <set>

using chessforge::Board;
using chessforge::GameState;
using chessforge::PieceType;

static long perft(const Board& board, int depth) {
    if (depth == 0) return 1;
    long nodes = 0;
    for (const auto& move : board.legalMoves()) {
        Board next = board;
        next.playUnchecked(move);
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

int main() {
    Board board;
    assert(board.legalMoves().size() == 20);

    assert(board.loadFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
    assert(board.findLegalMove(Board::fromAlgebraic("e1"), Board::fromAlgebraic("g1")));
    assert(board.findLegalMove(Board::fromAlgebraic("e1"), Board::fromAlgebraic("c1")));

    assert(board.loadFen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"));
    const auto enPassant = board.findLegalMove(Board::fromAlgebraic("e5"), Board::fromAlgebraic("d6"));
    assert(enPassant && enPassant->enPassant);

    assert(board.loadFen("8/P3k3/8/8/8/8/8/4K3 w - - 0 1"));
    const auto promotion = board.findLegalMove(Board::fromAlgebraic("a7"), Board::fromAlgebraic("a8"), PieceType::Knight);
    assert(promotion && promotion->promotion == PieceType::Knight);

    assert(board.loadFen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1"));
    assert(board.gameState() == GameState::WhiteWon);

    assert(board.loadFen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    assert(board.insufficientMaterial() && board.gameState() == GameState::DrawMaterial);
    assert(board.loadFen("4k3/8/8/8/8/8/8/3NK3 w - - 0 1"));
    assert(board.insufficientMaterial());
    assert(board.loadFen("4k3/8/8/8/8/8/P7/4K3 w - - 0 1"));
    assert(!board.insufficientMaterial() && board.gameState() == GameState::Playing);

    Board start;
    Board other;
    assert(other.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 5 9"));
    assert(start.positionKey() == other.positionKey());

    // Perft against published node counts (standard chess and Chess960).
    assert(perft(start, 3) == 8902);
    assert(board.loadFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    assert(perft(board, 3) == 97862);
    assert(board.loadFen("bqnb1rkr/pp3ppp/3ppn2/2p5/5P2/P2P4/NPP1P1PP/BQ1BNRKR w HFhf - 2 9"));
    assert(board.isChess960() && perft(board, 1) == 21 && perft(board, 2) == 528 && perft(board, 3) == 12189);
    assert(board.loadFen("2nnrbkr/p1qppppp/8/1ppb4/6PP/3PP3/PPP2P2/BQNNRBKR w HEhe - 1 9"));
    assert(perft(board, 2) == 807 && perft(board, 3) == 18002);
    assert(board.loadFen("b1q1rrkb/pppppppp/3nn3/8/P7/1PPP4/4PPPP/BQNNRKRB w GE - 1 9"));
    assert(perft(board, 3) == 10471);

    // Chess960 start positions: all 960 distinct, bishops on opposite colours, king between the rooks.
    std::set<std::string> seen;
    for (int index = 0; index < 960; ++index) {
        Board b;
        b.resetChess960(index);
        seen.insert(b.positionKey());
        int bishopColour[2] = {0, 0};
        int king = -1, rookLow = -1, rookHigh = -1;
        for (int file = 0; file < 8; ++file) {
            const auto piece = b.at(Board::square(file, 0));
            if (piece.type == PieceType::Bishop) ++bishopColour[file % 2];
            if (piece.type == PieceType::King) king = file;
            if (piece.type == PieceType::Rook) { if (rookLow < 0) rookLow = file; else rookHigh = file; }
        }
        assert(bishopColour[0] == 1 && bishopColour[1] == 1 && rookLow < king && king < rookHigh);
        Board reloaded;
        assert(reloaded.loadFen(b.fen()) && reloaded.fen() == b.fen());
    }
    assert(seen.size() == 960);
    Board standard960;
    standard960.resetChess960(518);
    assert(standard960.fen() == Board().fen());

    // Chess960 castling by "king takes own rook" and by destination square.
    assert(board.loadFen("4k3/8/8/8/8/8/8/1R2K1R1 w BG - 0 1"));
    const auto castleK = board.findLegalMove(Board::fromAlgebraic("e1"), Board::fromAlgebraic("g1"));
    assert(castleK && castleK->castle && board.san(*castleK) == "O-O");
    assert(board.moveFromSan("O-O-O"));
    Board afterCastle = board;
    afterCastle.makeMove(*castleK);
    assert(afterCastle.fen().rfind("4k3/8/8/8/8/8/8/1R3RK1 b", 0) == 0);

    // SAN / UCI round trip along a game with disambiguation, promotion, check and mate.
    Board game;
    for (const char* san : {"e4", "e5", "Nf3", "Nc6", "Bb5", "a6", "Bxc6", "dxc6", "O-O", "Bg4", "h3", "Bh5", "Nc3", "Nf6", "Nxe5", "Bxd1"}) {
        const auto move = game.moveFromSan(san);
        assert(move);
        assert(game.san(*move) == san);
        const auto again = game.moveFromUci(game.uci(*move));
        assert(again && again->from == move->from && again->to == move->to);
        game.makeMove(*move);
    }
    assert(board.loadFen("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1"));
    assert(board.loadFen("4k3/8/8/8/8/8/R6R/4K3 w - - 0 1"));
    assert(board.moveFromSan("Rae2") && board.moveFromSan("Rhe2"));

    // Every lesson must be playable move by move, and the puzzles must end in mate.
    for (const auto& lesson : chessforge::allLessons()) {
        Board b;
        if (lesson.startFen) assert(b.loadFen(lesson.startFen));
        for (const auto& step : lesson.steps) {
            const auto move = b.moveFromSan(step.san);
            if (!move) std::cerr << "lesson " << lesson.name << ": illegal " << step.san << " in " << b.fen() << "\n";
            assert(move);
            assert(b.makeMove(*move));
        }
        const std::string cat = lesson.category;
        if (cat == "MATE") assert(b.gameState() == GameState::WhiteWon);
        const std::string last = lesson.steps.back().san;
        if (last.back() == '#') assert(b.gameState() != GameState::Playing);
    }

    // Built-in bot and analysis work without Stockfish.
    chessforge::ComputerPlayer bot("does-not-exist/stockfish");
    for (const int elo : {400, 1000, 2000}) {
        const auto move = bot.chooseMove(start, elo, 100);
        assert(move && start.findLegalMove(move->from, move->to, move->promotion));
    }
    assert(board.loadFen("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"));
    const auto mate = bot.chooseMove(board, 2000, 100);
    assert(mate && mate->to == Board::fromAlgebraic("a8"));

    std::vector<Board> positions{Board()};
    std::vector<chessforge::Move> moves;
    for (const char* san : {"f3", "e5", "g4", "Qh4#"}) {
        const auto move = positions.back().moveFromSan(san);
        assert(move);
        moves.push_back(*move);
        Board next = positions.back();
        next.makeMove(*move);
        positions.push_back(next);
    }
    std::vector<chessforge::Evaluation> evaluations;
    std::atomic<int> done{0};
    std::atomic<bool> cancel{false};
    chessforge::analyseGame(bot, positions, 50, evaluations, done, cancel);
    assert(done.load() == 5);
    assert(evaluations.back().cp == -10000);
    const auto black = chessforge::summarise(positions, moves, evaluations, done.load(), false);
    const auto white = chessforge::summarise(positions, moves, evaluations, done.load(), true);
    assert(black.moves == 2 && white.moves == 2);
    assert(white.counts[static_cast<int>(chessforge::Grade::Blunder)] + white.counts[static_cast<int>(chessforge::Grade::Mistake)] >= 1);
    const std::string pgn = chessforge::toPgn(Board(), moves);
    assert(pgn.find("1. f3 e5 2. g4 Qh4# 0-1") != std::string::npos);
    Board c960;
    c960.resetChess960(0);
    assert(chessforge::toPgn(c960, {}).find("[Variant \"Chess960\"]") != std::string::npos);

    std::cout << "All tests passed\n";
}
