#pragma once

#include <string>
#include <vector>

namespace chessforge {

enum class LessonKind { Gambit, Trap };
enum class LessonEnding { None, Mate, WinsMaterial };  // what the last move of the line achieves (checked by the tests)

struct LessonStep {
    const char* san;  // the move, in standard algebraic notation
    const char* en;   // comment shown after the move (may be empty)
    const char* ru;
};

// A short opening line with commentary. The learner plays one side; the moves of the other side are played by the
// program. Texts use only characters of the built-in font (Latin, Cyrillic, digits and basic punctuation).
struct Lesson {
    const char* id;
    LessonKind kind;
    const char* nameEn;
    const char* nameRu;
    bool learnerIsWhite;
    const char* introEn;
    const char* introRu;
    std::vector<LessonStep> steps;
    const char* outroEn;
    const char* outroRu;
    LessonEnding ending;
};

[[nodiscard]] const std::vector<Lesson>& allLessons();

// Text of a lesson in the interface language (Russian where available, otherwise English).
// Translation of an English lesson text, or nullptr (lesson_texts.cpp).
[[nodiscard]] const char* translatedLessonText(const char* en, int languageIndex);

[[nodiscard]] std::string lessonText(const char* en, const char* ru, int languageIndex);

}  // namespace chessforge
