#include <cstdio>
#include <cstdlib>
#include <string>

#include "../home_status.hpp"

using namespace esp_brookesia::apps;

static int s_failed;
#define CHECK(what) do { if (!(what)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #what); s_failed++; } } while (0)

static bool has(const std::string &text, const char *part)
{
    return text.find(part) != std::string::npos;
}

int main()
{
    HomeStatus s;
    s.on = false;
    CHECK(home_summary(s) == "Off" && has(home_text(s), "can't find") && !home_waits(s) && !home_needs_help(s));

    s = {};
    CHECK(home_summary(s) == "Not connected" && has(home_text(s), "Wi-Fi") && !home_waits(s));
    s.network = true;
    CHECK(home_summary(s) == "Not connected" && has(home_text(s), "add it") && home_waits(s) && !home_needs_help(s));

    s.connected = true;
    CHECK(home_summary(s) == "Connected" && has(home_text(s), "Asking") && !home_waits(s) && !home_needs_help(s));
    s.answers = false;
    CHECK(home_summary(s) == "Not allowed yet" && has(home_text(s), "Allow the device to perform") && home_needs_help(s));
    // It did once, so it may also be busy: don't claim that it is forbidden
    s.ever_answered = true;
    CHECK(home_summary(s) == "Doesn't answer" && has(home_text(s), "stopped answering") && home_needs_help(s));
    s.answers = true;
    CHECK(home_summary(s) == "Connected" && has(home_text(s), "may do things") && !home_needs_help(s));

    // An answer from before it was turned off says nothing now
    s.on = false;
    CHECK(home_summary(s) == "Off" && !home_needs_help(s));

    printf(s_failed ? "%d checks failed\n" : "all passed\n", s_failed);
    return s_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
