#include <cstdio>
#include <random>
#include <vector>
#include "frames.hpp"

using namespace host_link;

static int s_failed = 0;
#define CHECK(cond) do { if (!(cond)) { s_failed++; printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static std::string tag(const std::string &text)
{
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) {
        hash = (hash ^ c) * 16777619u;
    }
    return std::string(reinterpret_cast<char *>(&hash), 4);
}

static std::vector<Frame> read_all(Parser &parser, const std::string &bytes, size_t piece, int &damaged)
{
    std::vector<Frame> frames;
    for (size_t at = 0; at < bytes.size(); at += piece) {
        parser.feed(bytes.data() + at, std::min(piece, bytes.size() - at));
        Frame frame;
        for (Parser::Result r; (r = parser.next(frame)) != Parser::Result::Nothing;) {
            if (r == Parser::Result::Message) { frames.push_back(frame); } else { damaged++; }
        }
    }
    return frames;
}

static void test_between_log_text()
{
    const std::string bytes = "I (12) wifi: BOS up\r\n" + encode({'R', 0, 7, "{}"}, tag) + "BO" +
                              encode({'D', 1, 4096, std::string("a\0BOS\3z", 7)}, tag) + "more";
    for (size_t piece : {1, 2, 5, 13, 1000}) {
        Parser parser(tag, 4);
        int damaged = 0;
        const auto frames = read_all(parser, bytes, piece, damaged);
        CHECK(frames.size() == 2 && damaged == 0);
        CHECK(frames[0].type == 'R' && frames[0].number == 7 && frames[0].payload == "{}");
        CHECK(frames[1].flags == 1 && frames[1].number == 4096 && frames[1].payload == std::string("a\0BOS\3z", 7));
    }
}

static void test_damage()
{
    // Wherever one byte changes, only that message is lost, and nothing false is read
    const std::string first = encode({'D', 0, 0, std::string(50, 'x')}, tag), second = encode({'R', 0, 2, "ok"}, tag);
    for (size_t at = 0; at < first.size(); at++) {
        std::string bytes = first + second;
        bytes[at] ^= 0x41;
        bytes += std::string(Parser::MAX_PAYLOAD + 100, ' ');       // A longer false length runs out
        Parser parser(tag, 4);
        int damaged = 0;
        const auto frames = read_all(parser, bytes, 64, damaged);
        CHECK(frames.size() == 1 && frames[0].payload == "ok");
        CHECK(damaged > 0 || at < 4);
    }
}

static void test_noise()
{
    std::mt19937 random(1);
    std::string bytes;
    for (int i = 0; i < 200000; i++) {
        bytes += random() % 8 ? static_cast<char>(random()) : "BOS\3"[random() % 4];
    }
    Parser parser(tag, 4);
    int damaged = 0;
    CHECK(read_all(parser, bytes, 333, damaged).empty());
}

static void test_paths()
{
    for (const char *good : {"fonts/Pacifico.ttf", "licenses/software/Mbed TLS.txt", "fonts/a..b.ttf",
                             "apps/.new-faucet/app.so", "apps/.new-faucet/assets/a.png"}) { CHECK(allowed_path(good)); }
    for (const char *bad : {"", "fonts", "fonts/", "config.json", "/fonts/a", "fonts/../config.json", "fonts//a",
                            "fonts/.hidden", "fonts/a/", "fonts/a\nb", "fonts\\a", "data/faucet/x", "apps/faucet/app.so",
                            "apps/.new-/app.so", "apps/.new-faucet", "apps/.new-faucet/", "apps/.new-faucet/../faucet/app.so",
                            "apps/.old/a"}) { CHECK(!allowed_path(bad)); }
    CHECK(!allowed_path("fonts/" + std::string(64, 'a')));
}

int main()
{
    test_between_log_text();
    test_damage();
    test_noise();
    test_paths();
    printf(s_failed ? "%d failed\n" : "All passed\n", s_failed);
    return s_failed != 0;
}
