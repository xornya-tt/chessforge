#pragma once

#include <vector>

namespace chessforge {

struct LessonStep {
    const char* san;   // move in SAN, for both sides, in game order
    const char* note;  // explanation shown after the move is played
};

struct Lesson {
    const char* category;  // GAMBIT, TRAP, MATE or CHESS960
    const char* name;
    const char* idea;      // short intro shown before the first move
    const char* startFen;  // nullptr = standard start position
    bool studentWhite;
    std::vector<LessonStep> steps;
};

[[nodiscard]] const std::vector<Lesson>& allLessons();

}  // namespace chessforge
