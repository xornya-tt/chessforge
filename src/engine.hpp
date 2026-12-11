#pragma once

#include "chess.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace chessforge {

// Result of analysing one position. Scores are from White's point of view, in centipawns.
struct Evaluation {
    int cp = 0;
    int mate = 0;          // != 0: forced mate in |mate| moves (positive = White mates)
    std::string best;      // best move in UCI notation (empty if none)
    bool valid = false;
};

class ComputerPlayer {
public:
    // Stockfish's UCI_Elo cannot go below this value; weaker levels use the built-in bot.
    static constexpr int MinStockfishElo = 1320;

    explicit ComputerPlayer(std::filesystem::path stockfishPath);
    ~ComputerPlayer();
    ComputerPlayer(const ComputerPlayer&) = delete;
    ComputerPlayer& operator=(const ComputerPlayer&) = delete;

    [[nodiscard]] std::optional<Move> chooseMove(const Board& board, int elo, int milliseconds) const;
    [[nodiscard]] bool hasStockfish() const;
    [[nodiscard]] bool usesStockfish(int elo) const { return elo >= MinStockfishElo && hasStockfish(); }

    // Full-strength analysis: Stockfish if present, otherwise the (weak) built-in search.
    [[nodiscard]] Evaluation analyse(const Board& board, int milliseconds) const;

private:
    std::filesystem::path stockfishPath_;
    // A single persistent Stockfish process, reused between moves.
    mutable int pid_ = -1;
    mutable int inFd_ = -1;
    mutable int outFd_ = -1;
    mutable int configuredElo_ = -1;

    [[nodiscard]] bool processAlive() const;
    [[nodiscard]] bool startProcess() const;
    void stopProcess() const;
    [[nodiscard]] std::optional<std::string> readUntil(const std::string& prefix, int timeoutMs) const;
    [[nodiscard]] std::optional<Move> askStockfish(const Board& board, int elo, int milliseconds) const;
    [[nodiscard]] std::optional<Move> fallbackMove(const Board& board, int elo) const;
    [[nodiscard]] bool configure(int elo) const;
    [[nodiscard]] bool stockfishAnalyse(const Board& board, int milliseconds, Evaluation& out) const;
};

}  // namespace chessforge
