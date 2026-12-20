#include <cstdio>
#include "closest.hpp"

using namespace voice;

static int s_failed = 0;
#define CHECK(cond) do { if (!(cond)) { s_failed++; printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static int word_in_room(float room, float word, int frames_before = 200)
{
    Loudness loudness;
    for (int i = 0; i < frames_before; i++) {
        loudness.add(room);
    }
    for (int i = 0; i < 30; i++) {
        loudness.add(word);
    }
    return loudness.tenths().value_or(-1);
}

static void test_loudness()
{
    CHECK(word_in_room(40, 65) == 250);
    CHECK(word_in_room(50, 75) == 250);             // A more sensitive microphone gains nothing
    CHECK(word_in_room(40, 65, 1000) == 250);
    CHECK(word_in_room(0, 65) == 497);              // Digital silence is not a better room
    Loudness loudness;
    CHECK(!loudness.tenths());
    for (int i = 0; i < 30; i++) {
        loudness.add(70);
    }
    for (int i = 0; i < 100; i++) {
        loudness.add(40);                           // Something loud before the word doesn't count
    }
    CHECK(loudness.tenths() == 0);
    loudness.clear();
    CHECK(!loudness.tenths());
}

static Claim made(const char *device, int tenths, int64_t at, const char *word = "hey rosie", int64_t number = 1)
{
    return {.device = device, .number = number, .word = word, .tenths = tenths, .address = device, .at_ms = at};
}

static void test_claims()
{
    const Claim mine = made("m", 200, 10000);
    Claims claims;
    CHECK(!claims.better(mine) && claims.rivals(mine) == 0);
    claims.add(made("a", 199, 10010));
    claims.add(made("b", 300, 10010, "okay nabu"));
    claims.add(made("c", 300, 9500));               // An earlier time it was said
    CHECK(!claims.better(mine) && claims.rivals(mine) == 1);
    claims.add(made("d", 210, 9600));
    claims.add(made("e", 250, 10400));
    claims.add(made("e", 250, 10440));              // Sent twice, came in time once
    CHECK(claims.better(mine) && claims.better(mine)->device == "e");
    CHECK(claims.rivals(mine) == 3 && !claims.better_late(mine));
}

static void test_tie()
{
    // Both have to come to the same answer
    const Claim a = made("a", 200, 10000), b = made("b", 200, 10050);
    Claims at_a, at_b;
    at_a.add(b);
    at_b.add(a);
    CHECK(!at_a.better(a) && at_b.better(b));
}

static void test_late()
{
    const Claim mine = made("m", 200, 10000);
    Claims claims;
    claims.add(made("a", 190, 10500));
    claims.add(made("b", 300, 10801));
    CHECK(!claims.better(mine) && !claims.better_late(mine));
    claims.add(made("c", 201, 10800));
    CHECK(!claims.better(mine) && claims.better_late(mine) && claims.better_late(mine)->device == "c");
}

static void test_words()
{
    CHECK(plain_word("  Hey \t Rosie ") == "hey rosie");
    CHECK(plain_word("") == "" && plain_word("  ") == "");
}

int main()
{
    test_loudness();
    test_claims();
    test_tie();
    test_late();
    test_words();
    printf(s_failed ? "%d checks failed\n" : "All closest checks passed\n", s_failed);
    return s_failed != 0;
}
