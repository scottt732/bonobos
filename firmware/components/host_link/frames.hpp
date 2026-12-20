#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Messages between the device and a computer, in a stream that may also contain log text
namespace host_link {

struct Frame {
    uint8_t type = 0;
    uint8_t flags = 0;
    uint32_t number = 0;
    std::string payload;
};

/** Makes the tag of a message: a checksum, or a signature once the two share a key */
using Tagger = std::function<std::string(const std::string &message)>;

std::string encode(const Frame &frame, const Tagger &tagger);

class Parser {
public:
    static constexpr size_t MAX_PAYLOAD = 16 * 1024;

    Parser(Tagger tagger, size_t tag_size): _tagger(std::move(tagger)), _tag_size(tag_size) {}

    void feed(const char *data, size_t size)
    {
        _buffer.append(data, size);
    }
    enum class Result { Nothing, Message, Damaged };
    /** Call until Nothing. Damaged means that a message was lost. */
    Result next(Frame &frame);
    /** For what comes after the last message taken */
    void set_tagger(Tagger tagger, size_t tag_size)
    {
        _tagger = std::move(tagger);
        _tag_size = tag_size;
    }
    void clear()
    {
        _buffer.clear();
    }

private:
    Tagger _tagger;
    size_t _tag_size;
    std::string _buffer;
};

/** Whether a computer may change this file, given relative to the app flash */
bool allowed_path(const std::string &path);

} // namespace host_link
