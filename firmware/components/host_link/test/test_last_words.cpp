#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>

#include "last_words.hpp"

static void say(LastWords &words, const std::string &text)
{
    for (const char c : text) {
        words.add(c);
    }
}

int main()
{
    const auto words = std::make_unique<LastWords>();

    // After the power was off: anything at all
    for (const int fill : {0x00, 0xff, 0x5a}) {
        memset(static_cast<void *>(words.get()), fill, sizeof(LastWords));
        assert(words->read().empty());
    }

    words->clear();
    assert(words->read().empty());
    say(*words, "one\ntwo\n");
    assert(words->read() == "one\ntwo\n");

    // Full: the newest stay, from a whole line on, and also without an end of the last one
    words->clear();
    for (int i = 0; i < 3000; i++) {
        say(*words, "line " + std::to_string(i) + "\n");
    }
    say(*words, "cut o");
    const std::string text = words->read();
    assert(text.size() <= LastWords::SIZE && text.size() > LastWords::SIZE - 20);
    assert(text.starts_with("line "));
    assert(text.ends_with("line 2999\ncut o"));

    // A count that was only half written
    words->end += 7;
    assert(words->read().empty());

    // Something else has written over the text
    words->clear();
    say(*words, "good\n");
    words->ring[1] = '\x01';
    assert(words->read() == "g od\n");

    puts("Last words passed");
}
