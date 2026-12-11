#include "analysis.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace chessforge {

const char* gradeName(Grade grade) {
    switch (grade) {
        case Grade::Best: return "BEST";
        case Grade::Good: return "GOOD";
        case Grade::Ok: return "OK";
        case Grade::Inaccuracy: return "INACCURACY";
        case Grade::Mistake: return "MISTAKE";
        case Grade::Blunder: return "BLUNDER";
    }
    return "";
}

int clippedScore(const Evaluation& evaluation) {
    if (evaluation.mate != 0) return evaluation.mate > 0 ? 1000 : -1000;
    return std::clamp(evaluation.cp, -1000, 1000);
}

int centipawnLoss(const Evaluation& before, const Evaluation& after, bool whiteMoved) {
    const int delta = clippedScore(before) - clippedScore(after);
    return std::max(0, whiteMoved ? delta : -delta);
}

Grade gradeMove(int loss, bool playedBest) {
    if (playedBest) return Grade::Best;
    if (loss <= 20) return Grade::Good;
    if (loss <= 50) return Grade::Ok;
    if (loss <= 100) return Grade::Inaccuracy;
    if (loss <= 200) return Grade::Mistake;
    return Grade::Blunder;
}

void analyseGame(const ComputerPlayer& engine, const std::vector<Board>& positions, int millisecondsEach,
                 std::vector<Evaluation>& out, std::atomic<int>& done, const std::atomic<bool>& cancel) {
    out.assign(positions.size(), Evaluation{});
    done.store(0, std::memory_order_release);
    for (std::size_t i = 0; i < positions.size(); ++i) {
        if (cancel.load()) return;
        out[i] = engine.analyse(positions[i], millisecondsEach);
        done.store(static_cast<int>(i) + 1, std::memory_order_release);
    }
}

SideSummary summarise(const std::vector<Board>& positions, const std::vector<Move>& moves,
                      const std::vector<Evaluation>& evaluations, int finished, bool white) {
    SideSummary summary;
    long totalLoss = 0;
    for (std::size_t ply = 0; ply < moves.size(); ++ply) {
        if (static_cast<int>(ply) + 2 > finished) break;
        const bool whiteMoved = positions[ply].sideToMove() == Color::White;
        if (whiteMoved != white) continue;
        const int loss = centipawnLoss(evaluations[ply], evaluations[ply + 1], whiteMoved);
        const bool best = !evaluations[ply].best.empty() && evaluations[ply].best == positions[ply].uci(moves[ply]);
        ++summary.counts[static_cast<int>(gradeMove(loss, best))];
        ++summary.moves;
        totalLoss += loss;
    }
    if (summary.moves > 0) summary.averageLoss = static_cast<int>(totalLoss / summary.moves);
    return summary;
}

std::string toPgn(const Board& start, const std::vector<Move>& moves) {
    std::ostringstream out;
    Board board = start;
    for (const Move& move : moves) board.playUnchecked(move);
    const GameState state = board.gameState();
    const char* result = state == GameState::WhiteWon ? "1-0" : state == GameState::BlackWon ? "0-1" :
                         state == GameState::Playing ? "*" : "1/2-1/2";
    Board standard;
    const bool custom = start.fen() != standard.fen();
    out << "[Event \"ChessForge 3D game\"]\n[Site \"RG35XX Plus\"]\n[Date \"????.??.??\"]\n[Round \"-\"]\n"
        << "[White \"?\"]\n[Black \"?\"]\n[Result \"" << result << "\"]\n";
    if (start.isChess960()) out << "[Variant \"Chess960\"]\n";
    if (custom) out << "[SetUp \"1\"]\n[FEN \"" << start.fen() << "\"]\n";
    out << "\n";
    board = start;
    int number = start.fullmoveNumber();
    bool first = true;
    for (const Move& move : moves) {
        const bool white = board.sideToMove() == Color::White;
        if (white) out << number << ". ";
        else if (first) out << number << "... ";
        out << board.san(move) << ' ';
        board.playUnchecked(move);
        if (!white) ++number;
        first = false;
    }
    out << result << "\n";
    return out.str();
}

}  // namespace chessforge
