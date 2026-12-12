#pragma once

#include "chess.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace chessforge {

// A game from its start position to the current one: every position, move and SAN text, so that the game can be
// undone, replayed, analysed, saved and exported as PGN.
class GameRecord {
public:
    GameRecord() { startStandard(); }

    void startStandard();
    void startChess960(int index);  // 0..959
    // A game from any position. `chess960` selects Chess960 castling rules and move notation.
    bool startFromFen(const std::string& fen, bool chess960);

    [[nodiscard]] const Board& board() const { return boards_.back(); }
    [[nodiscard]] const Board& boardAt(std::size_t ply) const { return boards_[ply < boards_.size() ? ply : boards_.size() - 1]; }
    [[nodiscard]] std::size_t plies() const { return moves_.size(); }
    [[nodiscard]] const std::vector<Move>& moves() const { return moves_; }
    [[nodiscard]] const std::vector<std::string>& san() const { return san_; }
    [[nodiscard]] const std::string& startFen() const { return startFen_; }
    [[nodiscard]] bool chess960() const { return chess960_; }
    [[nodiscard]] int chess960Index() const { return index_; }  // -1 when started from an arbitrary position

    bool play(const Move& move);  // false if the move is not legal
    bool undo();
    void truncate(std::size_t plies);

    // Like Board::gameState but also knows about threefold repetition.
    [[nodiscard]] GameState state() const;

    // "1-0", "0-1", "1/2-1/2" or "*".
    [[nodiscard]] std::string resultText() const;
    // Numbered move text of one ply: "12. Nf3" or "12... Nc6".
    [[nodiscard]] std::string numberedSan(std::size_t ply) const;

    [[nodiscard]] std::string pgn(const std::string& white, const std::string& black) const;
    [[nodiscard]] std::string serialize() const;
    [[nodiscard]] static std::optional<GameRecord> parse(const std::string& text);

private:
    std::string startFen_;
    bool chess960_ = false;
    int index_ = 518;
    std::vector<Board> boards_;       // boards_[i] = position after i moves
    std::vector<std::string> keys_;   // positionKey of each board
    std::vector<Move> moves_;
    std::vector<std::string> san_;
    std::vector<std::string> uci_;
};

// Archive of finished games in a folder (saves/games). Newest first.
[[nodiscard]] std::vector<std::filesystem::path> listSavedGames(const std::filesystem::path& folder);
bool saveGame(const GameRecord& record, const std::filesystem::path& folder, std::size_t keepAtMost = 20);
[[nodiscard]] std::optional<GameRecord> loadGame(const std::filesystem::path& file);

}  // namespace chessforge
