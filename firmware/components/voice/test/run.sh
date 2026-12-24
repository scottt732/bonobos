#!/bin/sh
# Runs on the Mac; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I.. \
    test_speech_end.cpp ../speech_end.cpp -o "$out/test"
"$out/test"
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -I.. \
    test_closest.cpp ../closest.cpp -o "$out/closest"
"$out/closest"
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -I.. -I../include \
    test_assistant_choice.cpp ../assistant_choice.cpp -o "$out/assistant"
"$out/assistant"
