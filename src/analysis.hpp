#pragma once

#include "chess.hpp"
#include "engine.hpp"

#include <atomic>
#include <string>
#include <vector>

namespace chessforge {

enum class Grade { Best, Good, Ok, Inaccuracy, Mistake, Blunder };

[[nodiscard]] const char* gradeName(Grade grade);
// Score clipped to +-1000 cp so mates and huge swings do not dominate the statistics.
[[nodiscard]] int clippedScore(const Evaluation& evaluation);
[[nodiscard]] int centipawnLoss(const Evaluation& before, const Evaluation& after, bool whiteMoved);
[[nodiscard]] Grade gradeMove(int loss, bool playedBest);

struct SideSummary {
    int counts[6] = {0, 0, 0, 0, 0, 0};
    int moves = 0;
    int averageLoss = 0;
};

// positions[i] is the position before ply i; positions.size() == plies + 1.
// Fills out[i] for each position; `done` counts finished positions (published with release semantics).
void analyseGame(const ComputerPlayer& engine, const std::vector<Board>& positions, int millisecondsEach,
                 std::vector<Evaluation>& out, std::atomic<int>& done, const std::atomic<bool>& cancel);

[[nodiscard]] SideSummary summarise(const std::vector<Board>& positions, const std::vector<Move>& moves,
                                    const std::vector<Evaluation>& evaluations, int finished, bool white);

[[nodiscard]] std::string toPgn(const Board& start, const std::vector<Move>& moves);

}  // namespace chessforge
