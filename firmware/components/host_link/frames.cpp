#include "frames.hpp"

#include <algorithm>

namespace host_link {

static constexpr char MAGIC[] = {'B', 'O', 'S', 3};
static constexpr size_t HEADER = 12;

static void put(std::string &out, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        out += static_cast<char>(value >> (8 * i));
    }
}

static uint32_t get(const std::string &in, size_t at, int bytes)
{
    uint32_t value = 0;
    for (int i = 0; i < bytes; i++) {
        value |= static_cast<uint32_t>(static_cast<uint8_t>(in[at + i])) << (8 * i);
    }
    return value;
}

std::string encode(const Frame &frame, const Tagger &tagger)
{
    std::string out(MAGIC, sizeof(MAGIC));
    out.reserve(HEADER + frame.payload.size() + 16);
    put(out, frame.type, 1);
    put(out, frame.flags, 1);
    put(out, frame.payload.size(), 2);
    put(out, frame.number, 4);
    out += frame.payload;
    return out + tagger(out);
}

Parser::Result Parser::next(Frame &frame)
{
    // Anything before the mark is log text. The end may be the start of a mark.
    const size_t start = _buffer.find(MAGIC, 0, sizeof(MAGIC));
    if (start == std::string::npos) {
        _buffer.erase(0, _buffer.size() - std::min(_buffer.size(), sizeof(MAGIC) - 1));
        return Result::Nothing;
    }
    _buffer.erase(0, start);
    if (_buffer.size() < HEADER) {
        return Result::Nothing;
    }
    const size_t size = get(_buffer, 6, 2);
    if (size > MAX_PAYLOAD) {
        _buffer.erase(0, 1);
        return Result::Damaged;
    }
    if (_buffer.size() < HEADER + size + _tag_size) {
        return Result::Nothing;
    }
    if (_tagger(_buffer.substr(0, HEADER + size)) != _buffer.substr(HEADER + size, _tag_size)) {
        // Its length may be what is damaged, so the next message can start anywhere after the mark
        _buffer.erase(0, 1);
        return Result::Damaged;
    }
    frame.type = get(_buffer, 4, 1);
    frame.flags = get(_buffer, 5, 1);
    frame.number = get(_buffer, 8, 4);
    frame.payload = _buffer.substr(HEADER, size);
    _buffer.erase(0, HEADER + size + _tag_size);
    return Result::Message;
}

bool allowed_path(const std::string &path)
{
    static constexpr size_t MAX_PATH = 200, MAX_NAME = 63;
    // A new version of an app, which only counts once its signature was checked
    static constexpr std::string_view NEW_APP = "apps/.new-";
    size_t checked = 0;
    if (path.starts_with(NEW_APP)) {
        const size_t end = path.find('/');
        checked = path.find('/', end + 1);
        if (checked == std::string::npos || checked == NEW_APP.size()) {
            return false;
        }
        checked++;
    }
    if (path.size() > MAX_PATH || !(checked || path.starts_with("fonts/") || path.starts_with("licenses/") ||
                                                       path.starts_with("wakewords/"))) {
        return false;
    }
    for (size_t start = checked; start <= path.size();) {
        const size_t end = std::min(path.find('/', start), path.size());
        // Also refuses "..", "//" and a "/" at the end
        if (end == start || end - start > MAX_NAME || path[start] == '.') {
            return false;
        }
        start = end + 1;
    }
    return std::none_of(path.begin(), path.end(), [](unsigned char c) {
        return c < ' ' || c == '\\';
    });
}

} // namespace host_link
