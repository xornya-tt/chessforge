#pragma once

#include "chess.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace chessforge {

// Value of a position for the side to move.
struct Score {
    int cp = 0;           // centipawns (meaningless when isMate)
    bool isMate = false;
    int mateIn = 0;       // > 0: the side to move mates in that many moves, < 0: gets mated

    // One number on a common scale: mates count as +-MateCp minus the distance.
    static constexpr int MateCp = 10000;
    [[nodiscard]] int centipawns() const {
        if (!isMate) return cp;
        return mateIn > 0 ? MateCp - mateIn : -MateCp - mateIn;
    }
};

struct SearchResult {
    std::optional<Move> best;
    Score score;
    int depth = 0;
    bool stockfish = false;
};

// The computer opponent and the analysis engine. A Stockfish process (bin/stockfish) is started once and
// reused; without it a built-in alpha-beta search is used. All methods are thread safe (they take turns).
class ComputerPlayer {
public:
    explicit ComputerPlayer(std::filesystem::path stockfishPath);
    ~ComputerPlayer();
    ComputerPlayer(const ComputerPlayer&) = delete;
    ComputerPlayer& operator=(const ComputerPlayer&) = delete;

    [[nodiscard]] bool hasStockfish() const;

    // A move of the given playing strength (400..3200). Below 1320 (Stockfish's minimum) the built-in bot plays.
    [[nodiscard]] std::optional<Move> chooseMove(const Board& board, int elo, int milliseconds) const;

    // Full-strength evaluation of a position, used for game analysis.
    [[nodiscard]] std::optional<SearchResult> analyse(const Board& board, int milliseconds) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Built-in engine (also used directly by the tests): iterative deepening to `maxDepth` or until the time is up.
[[nodiscard]] SearchResult builtinSearch(const Board& board, int maxDepth, int milliseconds);

}  // namespace chessforge
