#pragma once

#include "engine.hpp"
#include "game.hpp"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace chessforge {

enum class MoveQuality : int { Best, Good, Inaccuracy, Mistake, Blunder, Count };

// What the engine thinks of one position (before any move is played from it).
struct PositionEval {
    Score score;                // for the side to move
    std::string bestUci;        // the engine's choice
    std::string bestSan;
    int whiteCp = 0;            // clamped, from White's point of view (for the evaluation graph)
};

struct MoveReview {
    MoveQuality quality = MoveQuality::Best;
    int lossCp = 0;             // how much the move cost compared with the best one
    bool wasBest = false;
};

struct GameReview {
    std::vector<PositionEval> positions;   // one per position reached, i.e. plies + 1 entries when complete
    std::vector<MoveReview> moves;         // one per ply that has both neighbours evaluated
    std::array<double, 2> accuracy{{0.0, 0.0}};  // percent, [0] = White, [1] = Black
    std::array<std::array<int, static_cast<std::size_t>(MoveQuality::Count)>, 2> counts{};
    bool complete = false;
};

// Turns raw position evaluations into move ratings and accuracy. Pure function (used by the tests).
[[nodiscard]] GameReview buildReview(const GameRecord& record, const std::vector<PositionEval>& positions);

// Evaluates every position of a game on a worker thread. Destroying the job cancels it.
class AnalysisJob {
public:
    AnalysisJob(const ComputerPlayer& engine, GameRecord record, int millisecondsPerPosition);
    ~AnalysisJob();
    AnalysisJob(const AnalysisJob&) = delete;
    AnalysisJob& operator=(const AnalysisJob&) = delete;

    [[nodiscard]] int done() const { return done_; }
    [[nodiscard]] int total() const { return total_; }
    [[nodiscard]] bool finished() const { return finished_; }
    // Copy of everything computed so far.
    [[nodiscard]] GameReview snapshot() const;

private:
    const ComputerPlayer& engine_;
    GameRecord record_;
    int milliseconds_;
    int total_;
    std::atomic<int> done_{0};
    std::atomic<bool> cancel_{false};
    std::atomic<bool> finished_{false};
    mutable std::mutex lock_;
    std::vector<PositionEval> positions_;
    std::thread worker_;

    void run();
};

}  // namespace chessforge
