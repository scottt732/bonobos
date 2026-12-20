#include <cstdio>
#include <cstdlib>
#include <random>
#include "speech_end.hpp"

static int s_failed = 0;
#define CHECK(cond) do { if (!(cond)) { s_failed++; printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

// A room with a person in it. Speech is syllables: loud about two thirds of the time.
struct Room {
    std::mt19937 rng;
    float tv;           // Loudness of the TV's voices, or of a quiet room
    float swing;
    voice::SpeechEnd end;
    int ms = 0;
    int ended_at = -1;

    Room(unsigned seed, float tv_db, float swing_db) : rng(seed), tv(tv_db), swing(swing_db) {}

    void run(int duration_ms, float person = 0)
    {
        std::normal_distribution<float> noise(0, 1.5f);
        for (int t = 0; t < duration_ms; t += 20, ms += 20) {
            float db = tv + ((ms / 160) % 3 == 0 ? -swing : swing / 2) + noise(rng);
            if (person > 0 && (t / 120) % 3 != 2) {
                db = std::max(db, person + noise(rng));
            }
            if (end.add(db) && ended_at < 0) {
                ended_at = ms;
            }
        }
    }
};

static bool ended_between(const Room &r, int from, int to)
{
    if (r.ended_at < from || r.ended_at > to) {
        printf("  ended at %d ms, wanted %d to %d\n", r.ended_at, from, to);
        return false;
    }
    return true;
}

static void test_request(float tv, float swing, float person)
{
    for (unsigned seed = 0; seed < 200; seed++) {
        Room r(seed, tv, swing);
        r.run(800);
        r.run(1200, person);
        r.run(400);             // A breath in the middle is not the end
        r.run(1200, person);
        CHECK(r.ended_at < 0 && r.end.heard());
        r.run(5000);
        CHECK(ended_between(r, 4300, 5800));
    }
}

static void test_talking_right_away()
{
    for (unsigned seed = 0; seed < 200; seed++) {
        Room r(seed, 45, 5);
        r.run(1200, 65);
        r.run(300);
        r.run(1200, 65);
        r.run(5000);
        CHECK(ended_between(r, 3300, 4800));
    }
}

static void test_only_the_tv_never_ends_it()
{
    for (unsigned seed = 0; seed < 200; seed++) {
        Room r(seed, 55, 4);
        r.run(15000);
        CHECK(r.ended_at < 0);
    }
}

int main()
{
    test_request(30, 1, 65);    // Quiet room
    test_request(50, 4, 68);    // TV across the room
    test_request(55, 5, 68);    // Louder TV
    test_talking_right_away();
    test_only_the_tv_never_ends_it();
    printf(s_failed ? "%d checks failed\n" : "all passed\n", s_failed);
    return s_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
