#include "analysis.hpp"
#include "chess.hpp"
#include "engine.hpp"
#include "font.hpp"
#include "game.hpp"
#include "lessons.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <set>
#include <string>
#include <thread>

using namespace chessforge;

namespace {
int failures = 0;
void check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

int material(const Board& board, Color color) {
    int total = 0;
    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.at(square);
        if (piece.color == color && piece.type != PieceType::King) total += materialValue(piece.type);
    }
    return total;
}

void checkGlyphs(const std::string& text, const std::string& where) {
    for (const char32_t c : decodeUtf8(text)) {
        Glyph glyph;
        check(glyphFor(c, glyph), where + ": no glyph for U+" + std::to_string(static_cast<unsigned>(c)) + " in \"" + text + "\"");
    }
}

// Every English lesson text must be translated into the other six languages and use only glyphs of the font.
void checkTranslations(const char* en, const std::string& where) {
    if (en[0] == '\0') return;
    for (int language = 2; language < 8; ++language) {
        const std::string text = lessonText(en, "", language);
        check(text != en, where + ": not translated (language " + std::to_string(language) + "): " + en);
        checkGlyphs(text, where + " lang " + std::to_string(language));
    }
}
}  // namespace

int main(int argc, char** argv) {
    // ------------------------------------------------------------------ lessons
    std::set<std::string> ids;
    int gambits = 0;
    int traps = 0;
    for (const Lesson& lesson : allLessons()) {
        check(ids.insert(lesson.id).second, std::string("unique lesson id ") + lesson.id);
        (lesson.kind == LessonKind::Gambit ? gambits : traps) += 1;
        for (const char* text : {lesson.nameEn, lesson.nameRu, lesson.introEn, lesson.introRu, lesson.outroEn, lesson.outroRu}) {
            check(text != nullptr && text[0] != '\0', std::string(lesson.id) + ": empty text");
            checkGlyphs(text, lesson.id);
        }
        for (const char* text : {lesson.nameEn, lesson.introEn, lesson.outroEn}) checkTranslations(text, lesson.id);
        Board board;
        bool legal = true;
        std::string lastSan;
        for (const LessonStep& step : lesson.steps) {
            checkGlyphs(step.en, lesson.id);
            checkGlyphs(step.ru, lesson.id);
            checkTranslations(step.en, lesson.id);
            check((step.en[0] == '\0') == (step.ru[0] == '\0'), std::string(lesson.id) + ": comment missing in one language at " + step.san);
            const auto move = board.parseSan(step.san);
            if (!move) {
                check(false, std::string(lesson.id) + ": illegal or ambiguous move " + step.san + " in " + board.fen());
                legal = false;
                break;
            }
            lastSan = board.san(*move);
            check(lastSan == step.san || lastSan.rfind(step.san, 0) == 0, std::string(lesson.id) + ": " + step.san + " is written " + lastSan);
            board.makeMove(*move);
        }
        if (!legal) continue;
        check(lesson.steps.size() >= 4, std::string(lesson.id) + ": too short");
        // The learner must have at least one move to make, and the line must end on the learner's move or the opponent's.
        const bool endsWithMate = board.gameState() == GameState::WhiteWon || board.gameState() == GameState::BlackWon;
        if (lesson.ending == LessonEnding::Mate) {
            check(endsWithMate, std::string(lesson.id) + ": the line is supposed to end with checkmate");
            const Color winner = board.gameState() == GameState::WhiteWon ? Color::White : Color::Black;
            check((winner == Color::White) == lesson.learnerIsWhite, std::string(lesson.id) + ": the learner should be the one who mates");
        } else {
            check(!endsWithMate, std::string(lesson.id) + ": unexpected checkmate");
        }
        if (lesson.ending == LessonEnding::WinsMaterial) {
            const Color learner = lesson.learnerIsWhite ? Color::White : Color::Black;
            const int gain = material(board, learner) - material(board, Board::opposite(learner));
            check(gain >= 2, std::string(lesson.id) + ": the learner should be up material, difference " + std::to_string(gain));
        }
    }
    check(gambits >= 5, "at least five gambits");
    check(traps >= 5, "at least five traps");

    // ------------------------------------------------------------------ game record
    GameRecord game;
    for (const char* san : {"e4", "e5", "Nf3", "Nc6", "Bb5", "a6"}) {
        const auto move = game.board().parseSan(san);
        check(move && game.play(*move), std::string("play ") + san);
    }
    check(game.plies() == 6 && game.numberedSan(0) == "1. e4" && game.numberedSan(1) == "1... e5" && game.numberedSan(4) == "3. Bb5", "numbered SAN");
    const std::string pgn = game.pgn("A", "B");
    check(pgn.find("1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 *") != std::string::npos, "PGN movetext: " + pgn);
    const auto restored = GameRecord::parse(game.serialize());
    check(restored && restored->plies() == 6 && restored->board().fen() == game.board().fen(), "save / load round trip");
    game.undo();
    check(game.plies() == 5, "undo");

    // Threefold repetition and insufficient material.
    GameRecord repeat;
    for (int round = 0; round < 2; ++round) {
        for (const char* uci : {"g1f3", "g8f6", "f3g1", "f6g8"}) repeat.play(*repeat.board().parseUci(uci));
    }
    check(repeat.state() == GameState::DrawRepetition, "threefold repetition is a draw");

    // Chess960 game: start, castle, save, load.
    GameRecord fischer;
    fischer.startChess960(0);  // BBQNNRKR
    check(fischer.chess960() && fischer.chess960Index() == 0 && fischer.board().legalMoves().size() > 0, "Chess960 start");
    const auto restored960 = GameRecord::parse(fischer.serialize());
    check(restored960 && restored960->chess960() && restored960->startFen() == fischer.startFen(), "Chess960 game round trip");
    // Play out castling on position 518 style set-ups through the record.
    GameRecord castle;
    check(castle.startFromFen("4k3/8/8/8/8/8/8/1R1K3R w HB - 0 1", true), "castling position");
    const auto o_o_o = castle.board().findLegalMove(Board::fromAlgebraic("d1"), Board::fromAlgebraic("b1"));
    check(o_o_o && castle.play(*o_o_o) && castle.san().back() == "O-O-O", "castling is recorded as O-O-O");
    const auto reload = GameRecord::parse(castle.serialize());
    check(reload && reload->board().fen() == castle.board().fen(), "castling survives save / load");

    const std::filesystem::path folder = "feature_test_games";
    std::filesystem::remove_all(folder);
    check(saveGame(game, folder) && saveGame(castle, folder) && listSavedGames(folder).size() == 2, "archive of games");
    check(loadGame(listSavedGames(folder).front()).has_value(), "archived game loads");
    std::filesystem::remove_all(folder);

    // ------------------------------------------------------------------ engine and analysis (built-in engine only)
    const ComputerPlayer engine("no-such-stockfish");
    check(!engine.hasStockfish(), "no Stockfish in the test");
    Board mateInOne;
    mateInOne.loadFen("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1");
    const auto found = builtinSearch(mateInOne, 3, 2000);
    check(found.best && mateInOne.san(*found.best) == "Ra8#" && found.score.isMate && found.score.mateIn == 1, "built-in engine finds mate in one");
    Board hanging;
    hanging.loadFen("4k3/8/8/3q4/8/8/8/3QK3 w - - 0 1");
    const auto winQueen = builtinSearch(hanging, 3, 2000);
    check(winQueen.best && hanging.san(*winQueen.best) == "Qxd5", "built-in engine takes the free queen");
    const auto weak = engine.chooseMove(Board(), 400, 100);
    check(weak.has_value(), "weak bot moves");

    GameRecord scholar;
    for (const char* san : {"e4", "e5", "Bc4", "Nc6", "Qh5", "Nf6", "Qxf7#"}) scholar.play(*scholar.board().parseSan(san));
    check(scholar.state() == GameState::WhiteWon, "scholar's mate ends the game");
    AnalysisJob job(engine, scholar, 200);
    for (int wait = 0; wait < 600 && !job.finished(); ++wait) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    check(job.finished(), "analysis finishes");
    const GameReview review = job.snapshot();
    check(review.complete && review.moves.size() == 7 && review.positions.size() == 8, "analysis covers every ply");
    if (review.moves.size() == 7) {
        check(review.moves[5].quality == MoveQuality::Blunder, "3...Nf6 allowing mate is a blunder");
        check(review.moves[6].quality == MoveQuality::Best, "the mating move is the best move");
        check(review.accuracy[1] < review.accuracy[0], "Black played worse than White");
    }

    // ------------------------------------------------------------------ Stockfish session (talks to tests/fake_uci)
    if (argc > 1) {
        const std::filesystem::path log = "fake_uci_starts.log";
        std::filesystem::remove(log);
        setenv("FAKE_UCI_LOG", log.string().c_str(), 1);
        {
            const ComputerPlayer fish(argv[1]);
            check(fish.hasStockfish(), "fake engine is found");
            const auto first = fish.chooseMove(Board(), 2000, 300);
            check(first.has_value() && Board().findLegalMove(first->from, first->to).has_value(), "engine move is legal");
            const auto second = fish.chooseMove(mateInOne, 2500, 300);
            check(second && mateInOne.san(*second) == "Ra8#", "engine move in a second position");
            const auto analysis = fish.analyse(mateInOne, 300);
            check(analysis && analysis->stockfish && analysis->score.isMate && analysis->score.mateIn == 1, "analysis parses 'score mate'");
            check(analysis && analysis->best && mateInOne.san(*analysis->best) == "Ra8#", "analysis best move");
            const auto hanging2 = fish.analyse(hanging, 300);
            check(hanging2 && !hanging2->score.isMate && hanging2->score.cp > 300, "analysis parses 'score cp' and ignores bounds");
            // Chess960: the engine answers with king-takes-rook and the app must understand it.
            Board castling;
            castling.loadFen("4k3/8/8/8/8/8/8/1R1K3R w HB - 0 1");
            const auto move960 = fish.chooseMove(castling, 2000, 300);
            check(move960.has_value(), "Chess960 position gets a move");
            // Playing strength below Stockfish's minimum is handled by the built-in bot.
            const auto beginner = fish.chooseMove(Board(), 600, 100);
            check(beginner.has_value(), "beginner level moves");
        }
        std::ifstream starts(log);
        int launches = 0;
        std::string text;
        while (std::getline(starts, text)) ++launches;
        check(launches == 1, "the engine process is started once and reused (launches: " + std::to_string(launches) + ")");
        std::filesystem::remove(log);
        // A binary that is not an engine must not hang the game.
        {
            const ComputerPlayer broken("/bin/true");
            const auto fallback = broken.chooseMove(Board(), 2000, 200);
            check(fallback.has_value(), "a broken engine falls back to the built-in bot");
        }
    }

    if (failures == 0) std::cout << "Feature tests passed\n";
    return failures == 0 ? 0 : 1;
}
