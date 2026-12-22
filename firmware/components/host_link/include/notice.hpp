#pragma once

#include <string>

// The screen that covers everything while a computer uses the device. Takes the LVGL lock itself.
namespace host_link::notice {

enum class Kind {
    Working,
    Service,        // The firmware is about to stop, and this stays on the screen
    Done,           // Goes away by itself
    Problem,
    Question,
};

struct View {
    Kind kind = Kind::Working;
    std::string title;
    std::string text;
    int percent = -1;           // -1 when there is no telling
    bool can_stop = false;
};

void show(const View &view);
void hide();

enum class Answer { None, Yes, No };
/** What was tapped since the last show() of another kind. Cancel is a No. */
Answer answer();

} // namespace host_link::notice
