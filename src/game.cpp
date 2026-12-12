#include "game.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace chessforge {

void GameRecord::startStandard() {
    Board board;
    boards_.assign(1, board);
    keys_.assign(1, board.positionKey());
    moves_.clear();
    san_.clear();
    uci_.clear();
    startFen_ = board.fen();
    chess960_ = false;
    index_ = 518;
}

void GameRecord::startChess960(int index) {
    Board board;
    board.setupChess960(index);
    boards_.assign(1, board);
    keys_.assign(1, board.positionKey());
    moves_.clear();
    san_.clear();
    uci_.clear();
    startFen_ = board.fen();
    chess960_ = true;
    index_ = ((index % 960) + 960) % 960;
}

bool GameRecord::startFromFen(const std::string& fen, bool chess960) {
    Board board;
    board.setChess960(chess960);
    if (!board.loadFen(fen)) return false;
    boards_.assign(1, board);
    keys_.assign(1, board.positionKey());
    moves_.clear();
    san_.clear();
    uci_.clear();
    startFen_ = board.fen();
    chess960_ = board.chess960();
    index_ = -1;
    return true;
}

bool GameRecord::play(const Move& move) {
    Board next = boards_.back();
    const auto legal = next.legalMoves();
    const auto found = std::find_if(legal.begin(), legal.end(), [&](const Move& candidate) {
        return candidate.from == move.from && candidate.to == move.to && candidate.promotion == move.promotion && candidate.castle == move.castle;
    });
    if (found == legal.end()) return false;
    san_.push_back(next.san(*found));
    uci_.push_back(next.uci(*found));
    moves_.push_back(*found);
    next = next.applied(*found);
    keys_.push_back(next.positionKey());
    boards_.push_back(next);
    return true;
}

bool GameRecord::undo() {
    if (moves_.empty()) return false;
    boards_.pop_back();
    keys_.pop_back();
    moves_.pop_back();
    san_.pop_back();
    uci_.pop_back();
    return true;
}

void GameRecord::truncate(std::size_t plies) {
    while (moves_.size() > plies) undo();
}

GameState GameRecord::state() const {
    const GameState base = boards_.back().gameState();
    if (base != GameState::Playing) return base;
    const std::string& current = keys_.back();
    const auto repeats = std::count(keys_.begin(), keys_.end(), current);
    return repeats >= 3 ? GameState::DrawRepetition : GameState::Playing;
}

std::string GameRecord::resultText() const {
    switch (state()) {
        case GameState::WhiteWon: return "1-0";
        case GameState::BlackWon: return "0-1";
        case GameState::DrawStalemate:
        case GameState::DrawFiftyMove:
        case GameState::DrawInsufficient:
        case GameState::DrawRepetition: return "1/2-1/2";
        case GameState::Playing: break;
    }
    return "*";
}

std::string GameRecord::numberedSan(std::size_t ply) const {
    if (ply >= san_.size()) return {};
    const Board& before = boards_[ply];
    const int number = before.fullmoveNumber();
    return std::to_string(number) + (before.sideToMove() == Color::White ? ". " : "... ") + san_[ply];
}

std::string GameRecord::pgn(const std::string& white, const std::string& black) const {
    std::ostringstream out;
    out << "[Event \"ChessForge game\"]\n";
    out << "[Site \"ChessForge 3D\"]\n";
    out << "[White \"" << white << "\"]\n";
    out << "[Black \"" << black << "\"]\n";
    out << "[Result \"" << resultText() << "\"]\n";
    if (chess960_) out << "[Variant \"Chess960\"]\n";
    Board standard;
    if (startFen_ != standard.fen()) out << "[SetUp \"1\"]\n[FEN \"" << startFen_ << "\"]\n";
    out << '\n';
    std::string line;
    for (std::size_t ply = 0; ply < san_.size(); ++ply) {
        std::string token;
        const Board& before = boards_[ply];
        if (before.sideToMove() == Color::White) token = std::to_string(before.fullmoveNumber()) + ". ";
        else if (ply == 0) token = std::to_string(before.fullmoveNumber()) + "... ";
        token += san_[ply];
        if (line.size() + token.size() + 1 > 78) {
            out << line << '\n';
            line.clear();
        }
        line += (line.empty() ? "" : " ") + token;
    }
    if (!line.empty()) line += ' ';
    out << line << resultText() << '\n';
    return out.str();
}

std::string GameRecord::serialize() const {
    std::ostringstream out;
    out << "ChessForge-Game 1\n";
    out << "chess960 " << (chess960_ ? 1 : 0) << '\n';
    out << "index " << index_ << '\n';
    out << "fen " << startFen_ << '\n';
    out << "moves";
    for (const std::string& move : uci_) out << ' ' << move;
    out << '\n';
    return out.str();
}

std::optional<GameRecord> GameRecord::parse(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("ChessForge-Game", 0) != 0) return std::nullopt;
    bool chess960 = false;
    int index = -1;
    std::string fen;
    std::string moves;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("chess960 ", 0) == 0) chess960 = line.substr(9) == "1";
        else if (line.rfind("index ", 0) == 0) index = std::atoi(line.c_str() + 6);
        else if (line.rfind("fen ", 0) == 0) fen = line.substr(4);
        else if (line.rfind("moves", 0) == 0) moves = line.size() > 5 ? line.substr(6) : std::string();
    }
    GameRecord record;
    if (!record.startFromFen(fen, chess960)) return std::nullopt;
    record.index_ = index;
    std::istringstream stream(moves);
    std::string token;
    while (stream >> token) {
        const auto move = record.board().parseUci(token);
        if (!move || !record.play(*move)) return std::nullopt;
    }
    return record;
}

// ---------------------------------------------------------------------------------------------

std::vector<std::filesystem::path> listSavedGames(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (entry.is_regular_file(error) && entry.path().extension() == ".game") files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) { return left.filename().string() > right.filename().string(); });
    return files;
}

bool saveGame(const GameRecord& record, const std::filesystem::path& folder, std::size_t keepAtMost) {
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const auto stamp = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string name = "game-" + std::to_string(stamp);
    std::filesystem::path path = folder / (name + ".game");
    for (int suffix = 2; std::filesystem::exists(path, error); ++suffix) path = folder / (name + "-" + std::to_string(suffix) + ".game");
    {
        std::ofstream output(path, std::ios::trunc);
        output << record.serialize();
        if (!output) return false;
    }
    std::ofstream(path.replace_extension(".pgn"), std::ios::trunc) << record.pgn("White", "Black");
    const auto files = listSavedGames(folder);
    for (std::size_t index = keepAtMost; index < files.size(); ++index) {
        std::filesystem::remove(files[index], error);
        std::filesystem::path pgn = files[index];
        std::filesystem::remove(pgn.replace_extension(".pgn"), error);
    }
    return true;
}

std::optional<GameRecord> loadGame(const std::filesystem::path& file) {
    std::ifstream input(file);
    if (!input) return std::nullopt;
    std::ostringstream text;
    text << input.rdbuf();
    return GameRecord::parse(text.str());
}

}  // namespace chessforge
