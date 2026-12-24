#include "assistant_choice.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <utility>

using namespace voice;
using Interest = AssistantChoice::Interest;

static int s_failed = 0;
#define CHECK(cond) do { if (!(cond)) { s_failed++; printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

static std::string select(const std::string &entity, const std::string &name, const std::string &chosen,
                          const std::vector<std::string> &options)
{
    std::string text = "\n=select." + entity + "\n~" + name + "\n@" + chosen;
    for (const std::string &option : options) {
        text += "\n-" + option;
    }
    return text;
}

static const std::string OTHERS = select("knob_wake_word", "Knob Wake word", "Okay Nabu", {"no_wake_word", "Okay Nabu"}) +
                                  select("knob_end", "Knob End", "default", {"default", "relaxed", "aggressive"});

struct Pretend: Home {
    bool is_connected = true, allows = true, slow = false, refuses = false, lost = false;
    bool answered = false;
    std::vector<std::string> options = {"preferred", "Home", "Küche 🏠", "ホーム"};
    std::string chosen = "Home";
    std::string instead;                                // Of a proper answer
    std::vector<std::string> log;                       // "ask" and what was chosen
    std::map<uint32_t, std::pair<Reply, std::string>> calls;
    uint32_t last = 0;

    bool connected() override { return is_connected; }
    std::string mac() override { return "AA:BB:CC:A1:B2:C3"; }
    bool ever_answered() override { return answered; }
    uint32_t ask(const std::string &question) override
    {
        CHECK(has(question, "'aa:bb:cc:a1:b2:c3'"));
        log.push_back("ask");
        return add([this] {
            return instead.empty() ? "voice" + select("knob_assistant", "Knob Assistant", chosen, options) + OTHERS + "\nend"
                                   : instead;
        }());
    }
    uint32_t choose(const std::string &entity, const std::string &option) override
    {
        CHECK(entity == "select.knob_assistant");
        log.push_back(option);
        const bool known = std::find(options.begin(), options.end(), option) != options.end();
        const uint32_t id = add("");
        if (allows && !slow) {
            if (refuses || !known) {
                calls[id].first = Reply::Failed;
            } else {
                chosen = option;
            }
        }
        return id;
    }
    uint32_t add(const std::string &answer)
    {
        calls[++last] = {allows && !slow ? Reply::Done : Reply::Waiting, answer};
        answered = answered || (allows && !slow);
        return last;
    }
    Reply reply(uint32_t call, std::string &answer) override
    {
        answer = calls[call].second;
        return calls[call].first;
    }
    std::string sent()
    {
        std::string all;
        for (const std::string &one : std::exchange(log, {})) {
            all += (all.empty() ? "" : ", ") + one;
        }
        return all;
    }
};

struct Knob {
    Pretend home;
    AssistantChoice choice{home};
    uint32_t now = UINT32_MAX - 3000;                   // It wraps around in every test

    void run(uint32_t ms, Interest interest = Interest::All)
    {
        for (uint32_t i = 0; i < ms; i += 200) {
            choice.tick(now += 200, interest);
        }
    }
    AssistantView view() { return choice.view(); }
};

static void test_question()
{
    const std::string question = assistant_question("AA:BB:CC:A1:B2:C3");
    CHECK(has(question, "'aa:bb:cc:a1:b2:c3' in device_attr"));
    CHECK(has(question, "s.attributes.get('options', [])"));
}

static void test_reading()
{
    const std::vector<std::string> two = {"preferred", "Home"};
    const std::string first = select("knob_assistant", "Knob Assistant", "Home", two);
    const std::string second = select("knob_assistant_2", "Knob Assistant 2", "preferred", two);
    auto read = read_assistants("voice" + OTHERS + second + first + "\nend");
    CHECK(read && read->entity == "select.knob_assistant" && read->chosen == "Home" && read->options == two);
    // With a second device of the same name, the numbers in the ids say nothing
    read = read_assistants("voice" + select("knob_assistant_2_2", "Knob Assistant 2", "Home", two) +
                           select("knob_assistant_3", "Knob Assistant", "Home", two) + "\nend");
    CHECK(read && read->entity == "select.knob_assistant_3");
    // Renamed there
    read = read_assistants("voice" + select("knob_assistant_2", "For the kids", "Home", two) +
                           select("knob_assistant", "Küche", "Home", two) + "\nend");
    CHECK(read && read->entity == "select.knob_assistant");
    // Only the second one is on. Changing that would do nothing.
    read = read_assistants("voice" + OTHERS + second + "\nend");
    CHECK(read && read->entity.empty() && read->options.empty());
    read = read_assistants("voice\nend");
    CHECK(read && read->entity.empty());
    // Not chosen yet, and two with the same name
    read = read_assistants("voice" + select("a", "A", "unavailable", {"preferred", "Home", "Home"}) + "\nend");
    CHECK(read && read->chosen.empty() && read->options == two);
    // Names that look like something else
    read = read_assistants("voice" + select("a", "A", "end", {"preferred", "end", "-x", "=y", "", "42"}) + "\nend");
    CHECK(read && read->chosen == "end" && read->options.size() == 6 && read->options[2] == "-x");
    for (const char *bad : {"", "voice", "voice\n", "end", "[]", "None", "voice\n=select.a\n@b\n-preferred", "\n\n\n"}) {
        CHECK(!read_assistants(bad));
    }
    CHECK(read_assistants("voice\n-lost\n@lost\n~lost\n?\nend"));
}

static void test_choosing()
{
    Knob k;
    CHECK(k.view().name.empty() && has(k.view().note, "Not connected"));
    k.run(200);
    CHECK(k.view().name.empty() && has(k.view().note, "Asking") && !k.view().changeable);
    k.run(400);
    CHECK(k.home.sent() == "ask");
    AssistantView v = k.view();
    CHECK(v.name == "Home" && v.chosen == "Home" && v.note.empty() && v.error.empty() && v.changeable && !v.changing);
    CHECK(v.options.size() == 4 && v.options[0].name == "Preferred" && !v.options[0].about.empty());
    CHECK(v.options[2].name == "Küche 🏠" && v.options[3].name == "ホーム" && v.options[3].about.empty());

    k.choice.choose("Küche 🏠");
    CHECK(k.view().name == "Küche 🏠" && k.view().changing);       // At once
    k.run(1000);
    CHECK(k.home.sent() == "Küche 🏠, ask");                       // Home Assistant has the last word
    CHECK(k.view().name == "Küche 🏠" && !k.view().changing && k.home.chosen == "Küche 🏠");
    k.choice.choose("Küche 🏠");
    k.run(400);
    CHECK(k.home.sent() == "" && !k.view().changing);
    k.choice.choose("preferred");
    k.run(400);
    CHECK(k.view().name == "Preferred" && k.home.chosen == "preferred");
}

static void test_two_quick_choices()
{
    Knob k;
    k.run(600);
    k.home.sent();
    k.home.slow = true;
    k.choice.choose("ホーム");
    k.run(400);
    k.choice.choose("preferred");
    k.choice.choose("Küche 🏠");
    k.run(400);
    CHECK(k.home.sent() == "ホーム" && k.view().name == "Küche 🏠");
    k.home.slow = false;
    k.home.chosen = "ホーム";
    k.home.calls[k.home.last].first = Reply::Done;
    k.run(1000);
    CHECK(k.home.sent() == "Küche 🏠, ask" && k.view().name == "Küche 🏠" && k.view().error.empty());

    // There and back again before the first is done
    k.home.slow = true;
    k.choice.choose("Home");
    k.run(200);
    k.choice.choose("Küche 🏠");
    k.home.slow = false;
    k.home.chosen = "Home";
    k.home.calls[k.home.last].first = Reply::Done;
    k.run(1000);
    CHECK(k.home.chosen == "Küche 🏠" && k.view().name == "Küche 🏠" && !k.view().changing);

    // The first is refused, and nobody cares any more
    k.home.sent();
    k.home.slow = true;
    k.choice.choose("Home");
    k.run(200);
    k.choice.choose("ホーム");
    k.home.slow = false;
    k.home.calls[k.home.last].first = Reply::Failed;
    k.run(1000);
    CHECK(k.view().error.empty() && k.view().name == "ホーム" && k.home.sent() == "Home, ホーム, ask");
}

static void test_changes_there()
{
    Knob k;
    k.run(600);
    k.home.sent();
    // Renamed there. Choosing the old name is refused, and the new one shows.
    k.home.options = {"preferred", "Haus", "Küche 🏠"};
    k.home.chosen = "preferred";
    k.choice.choose("ホーム");
    k.run(200);
    k.run(600);
    AssistantView v = k.view();
    CHECK(has(v.error, "didn't take") && v.name == "Preferred" && v.options.size() == 3 && !v.changing && v.changeable);
    k.choice.choose("ホーム");
    CHECK(has(k.view().error, "isn't there") && k.view().name == "Preferred");
    k.choice.choose("Haus");
    CHECK(k.view().error.empty() && k.view().name == "Haus");
    k.run(1000);
    CHECK(k.view().name == "Haus");
    // Chosen there while the page is open
    k.home.chosen = "Küche 🏠";
    k.run(AssistantChoice::REFRESH_MS + 400);
    CHECK(k.view().name == "Küche 🏠");
    // Errors don't wait for the next visit
    k.home.refuses = true;
    k.choice.choose("Haus");
    k.run(1000);
    CHECK(!k.view().error.empty() && k.view().name == "Küche 🏠");
    k.choice.opened();
    CHECK(k.view().error.empty());
}

static void test_trouble()
{
    Knob k;
    CHECK(!k.view().answers);               // Not known yet
    k.home.allows = false;
    k.run(AssistantChoice::ANSWER_MS + 600);
    CHECK(k.view().answers == false);
    CHECK(has(k.view().note, "allow it to perform actions") && !k.view().changeable && k.view().name.empty());
    CHECK(!has(k.view().note, "select."));
    k.home.allows = true;                   // It shows by itself, once they allowed it
    k.run(AssistantChoice::ANSWER_MS + 600);
    CHECK(k.view().note.empty() && k.view().name == "Home");
    CHECK(k.view().answers == true);

    k.home.slow = true;
    k.run(AssistantChoice::REFRESH_MS + AssistantChoice::ANSWER_MS + 600);
    CHECK(has(k.view().note, "doesn't answer") && k.view().name == "Home" && k.view().changeable);
    k.choice.choose("ホーム");
    k.run(AssistantChoice::ANSWER_MS - 400);
    CHECK(k.view().name == "ホーム");
    k.home.slow = false;
    k.run(1000);
    CHECK(has(k.view().error, "didn't answer") && k.view().name == "Home" && k.view().note.empty());

    k.home.instead = "voice" + OTHERS + "\nend";
    k.run(AssistantChoice::REFRESH_MS + 400);
    CHECK(has(k.view().note, "no choice") && !k.view().changeable && k.view().name.empty());
    k.home.instead = "voice" + select("knob_assistant", "Knob Assistant", "preferred", {"preferred"}) + "\nend";
    k.run(AssistantChoice::REFRESH_MS + 400);
    CHECK(has(k.view().note, "no assistant yet") && !k.view().changeable);
    k.home.instead = "[1, 2]";
    k.run(AssistantChoice::REFRESH_MS + 400);
    CHECK(has(k.view().note, "doesn't understand"));
}

static void test_reconnecting()
{
    Knob k;
    k.run(600);
    k.home.sent();
    k.home.slow = true;
    k.choice.choose("ホーム");
    k.run(400);
    CHECK(k.home.sent() == "ホーム");
    k.choice.choose("Küche 🏠");
    k.home.is_connected = false;
    k.run(1000);
    AssistantView v = k.view();
    CHECK(!v.answers);
    CHECK(has(v.note, "Not connected") && has(v.error, "connection was lost") && v.name == "Home" && !v.changeable);
    k.choice.choose("Küche 🏠");
    CHECK(k.view().name == "Home" && !k.view().changing);
    // The change got there after all, and what was still waiting isn't sent
    k.home.slow = false;
    k.home.chosen = "ホーム";
    k.home.is_connected = true;
    k.run(1000);
    CHECK(k.home.sent() == "ask" && k.view().name == "ホーム" && k.view().note.empty());

    // An old error isn't about the connection
    k.home.refuses = true;
    k.choice.choose("Home");
    k.run(400);
    CHECK(!k.view().error.empty());
    k.home.refuses = false;
    k.home.is_connected = false;
    k.run(400);
    CHECK(k.view().error.empty() && has(k.view().note, "Not connected"));
    k.home.is_connected = true;
    k.run(1000);

    // Too quick to notice, except by what was asked
    k.choice.choose("Home");
    k.home.slow = true;
    k.run(200);
    k.home.slow = false;
    k.home.calls[k.home.last].first = Reply::Lost;
    k.run(1000);
    CHECK(!k.view().error.empty() && k.view().name == "ホーム" && !k.view().changing);
}

static void test_only_the_name()
{
    Knob k;
    k.run(2000, Interest::None);
    CHECK(k.home.sent() == "");
    k.run(60000, Interest::Name);
    CHECK(k.home.sent() == "ask" && k.view().name == "Home");
    k.home.is_connected = false;
    k.run(400, Interest::Name);
    k.home.is_connected = true;
    k.run(60000, Interest::Name);
    CHECK(k.home.sent() == "ask");
    // A page closed right after a choice, with the answer still to come
    k.choice.choose("ホーム");
    k.run(1000, Interest::None);
    CHECK(k.home.sent() == "ホーム" && k.home.chosen == "ホーム" && k.view().name == "ホーム");
    // It doesn't bother one that doesn't answer
    Knob other;
    other.home.allows = false;
    other.run(120000, Interest::Name);
    CHECK(other.home.sent() == "ask" && other.view().name.empty());
    // Right after its start, Home Assistant may not have it yet
    Knob early;
    early.home.instead = "voice\nend";
    early.run(1000, Interest::Name);
    early.home.instead = "";
    early.run(AssistantChoice::LOOK_AGAIN_MS + 1000, Interest::Name);
    CHECK(early.home.sent() == "ask, ask" && early.view().name == "Home");
}

int main()
{
    test_question();
    test_reading();
    test_choosing();
    test_two_quick_choices();
    test_changes_there();
    test_trouble();
    test_reconnecting();
    test_only_the_name();
    printf(s_failed ? "%d checks failed\n" : "all passed\n", s_failed);
    return s_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
