#include "last_words.hpp"

static constexpr uint32_t MARK = 0x4c573031;

std::string LastWords::read() const
{
    std::string text;
    if (mark != MARK || end != ~end_inverted) {
        return text;
    }
    const uint32_t size = end < SIZE ? end : SIZE;
    text.reserve(size);
    for (uint32_t at = end - size; at != end; at++) {
        const char c = ring[at % SIZE];
        text += (c >= ' ' && c < 0x7f) || c == '\n' ? c : ' ';
    }
    if (end > SIZE) {                   // The oldest line has lost its beginning
        const size_t line = text.find('\n');
        text.erase(0, line == std::string::npos ? 0 : line + 1);
    }
    return text;
}

void LastWords::clear()
{
    mark = MARK;
    end = 0;
    end_inverted = ~end;
}

void LastWords::add(char c)
{
    ring[end % SIZE] = c;
    end++;
    end_inverted = ~end;
}
