#include "analysis.hpp"

#include <algorithm>
#include <cmath>

namespace chessforge {
namespace {

constexpr int ClampCp = 1000;

int clampCp(int value) { return std::clamp(value, -ClampCp, ClampCp); }

// Lichess' mapping from centipawns to a winning chance in percent.
double winPercent(int cp) {
    return 50.0 + 50.0 * (2.0 / (1.0 + std::exp(-0.00368208 * static_cast<double>(cp))) - 1.0);
}

MoveQuality classify(int loss, bool best) {
    if (best || loss <= 10) return MoveQuality::Best;
    if (loss <= 40) return MoveQuality::Good;
    if (loss <= 100) return MoveQuality::Inaccuracy;
    if (loss <= 250) return MoveQuality::Mistake;
    return MoveQuality::Blunder;
}

}  // namespace

GameReview buildReview(const GameRecord& record, const std::vector<PositionEval>& positions) {
    GameReview review;
    review.positions = positions;
    std::array<double, 2> accuracySum{{0.0, 0.0}};
    std::array<int, 2> accuracyCount{{0, 0}};
    const std::size_t reviewable = std::min(record.plies(), positions.empty() ? std::size_t{0} : positions.size() - 1);
    for (std::size_t ply = 0; ply < reviewable; ++ply) {
        const PositionEval& before = positions[ply];
        const PositionEval& after = positions[ply + 1];
        const Board& board = record.boardAt(ply);
        const bool white = board.sideToMove() == Color::White;
        // Value for the mover: after the move the *opponent* is to move, so its score is negated.
        const int bestForMover = clampCp(before.score.centipawns());
        const int gotForMover = clampCp(-after.score.centipawns());
        MoveReview move;
        move.wasBest = !before.bestUci.empty() && before.bestUci == board.uci(record.moves()[ply]);
        move.lossCp = move.wasBest ? 0 : std::max(0, bestForMover - gotForMover);
        move.quality = classify(move.lossCp, move.wasBest);
        review.moves.push_back(move);

        const std::size_t side = white ? 0U : 1U;
        ++review.counts[side][static_cast<std::size_t>(move.quality)];
        const double drop = std::max(0.0, winPercent(bestForMover) - winPercent(gotForMover));
        const double accuracy = move.wasBest ? 100.0 : std::clamp(103.1668 * std::exp(-0.04354 * drop) - 3.1669, 0.0, 100.0);
        accuracySum[side] += accuracy;
        ++accuracyCount[side];
    }
    for (std::size_t side = 0; side < 2; ++side) {
        review.accuracy[side] = accuracyCount[side] > 0 ? accuracySum[side] / accuracyCount[side] : 0.0;
    }
    review.complete = positions.size() == record.plies() + 1;
    return review;
}

AnalysisJob::AnalysisJob(const ComputerPlayer& engine, GameRecord record, int millisecondsPerPosition)
    : engine_(engine),
      record_(std::move(record)),
      milliseconds_(millisecondsPerPosition),
      total_(static_cast<int>(record_.plies()) + 1) {
    worker_ = std::thread([this] { run(); });
}

AnalysisJob::~AnalysisJob() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

void AnalysisJob::run() {
    for (std::size_t ply = 0; ply < record_.plies() + 1 && !cancel_; ++ply) {
        const Board& board = record_.boardAt(ply);
        PositionEval eval;
        if (const auto result = engine_.analyse(board, milliseconds_)) {
            eval.score = result->score;
            if (result->best) {
                eval.bestUci = board.uci(*result->best);
                eval.bestSan = board.san(*result->best);
            }
        }
        // Mate scores are shown as a large but finite bar.
        const int value = clampCp(eval.score.centipawns());
        eval.whiteCp = board.sideToMove() == Color::White ? value : -value;
        {
            std::lock_guard<std::mutex> guard(lock_);
            positions_.push_back(eval);
        }
        ++done_;
    }
    finished_ = true;
}

GameReview AnalysisJob::snapshot() const {
    std::vector<PositionEval> copy;
    {
        std::lock_guard<std::mutex> guard(lock_);
        copy = positions_;
    }
    return buildReview(record_, copy);
}

}  // namespace chessforge
