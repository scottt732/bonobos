#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "core.hpp"

// Surfaces that an agent describes in messages of A2UI 1.0, with Arxenal's components. What is done with a message is in catalogue/a2ui/README.md, and is the same on every platform.
//
// Nothing else in the kit needs this, and arxenal.hpp leaves it out: an app that doesn't include it doesn't have it. There is no network in it. An app hands in what came, and sends what it is given.
//
//     a2ui::Renderer agent({.send = [](const std::string &message, const std::string &data) { my_socket_send(message, data); }});
//     a2ui::View view(agent, "main", lv_screen_active(), theme);
//     agent.receive(text);                     // For each message, in LVGL's thread
//     view.stage() ? view.stage()->turn(1) : void();
namespace arx::a2ui {

class Engine;
class Drawing;

// How far anything goes, whatever an agent sends. A chip has little room, so these are lower than what the contract has for a browser, and an app with more room can say others. Why each: README.md, "An agent's surfaces"
struct Limits {
    int surfaces = 4;
    int components = 200;           // That one surface keeps, also those that aren't shown
    int drawn = 200;                // That one surface shows, with those made from lists
    int depth = 10;                 // Of components in each other, and of calls
    int items = 200;                // Of a list of texts or records
    int text = 2000;                // Letters of a text
    int values = 4000;              // In the data of a surface
    int message_depth = 24;
    int message_values = 8000;
    int index = 1000;               // The highest place in a list of the data
    int errors = 10;                // That go out for one message, and as many for what can't be shown
    int pattern = 256;              // Letters
    int matched = 1000;             // Letters of a text that a pattern is looked for in
    int patterns_work = 2000000;    // For all patterns together each time that a surface is drawn, and as much for what a person does before that: "Patterns" in the README there. What goes by something typed has as much for itself. One pattern has 5000 steps and a million at most
    // Those of this platform alone
    int message_bytes = 64 * 1024;
    int surface_bytes = 192 * 1024; // What the components and the data of one surface may take in memory, about
};

struct App {
    // A message for the agent, as JSON. `data` is what goes along, wherever the transport has a place for that: {"version": "1.0", "surfaces": {...}}, or empty. The app may hand in messages while this is called
    std::function<void(const std::string &message, const std::string &data)> send{};
    std::function<int64_t()> now{};                                         // Milliseconds since 1970 in UTC, for the timestamp of an action and for nothing else. Without it that says 1970
    std::function<bool(const std::string &address)> allows_picture{};       // Without it none is loaded but those in the message itself. An address can have in it what a person typed
    // The picture at an address that is allowed, or in the message itself as data:image/png;base64,... nullptr while there is none: it is drawn without. Once there is one: Renderer::pictures_changed()
    std::function<const lv_image_dsc_t *(const std::string &address)> picture{};
    std::function<void(const std::string &address)> open_url{};             // http and https only, and only because a person did something. Without it nothing is opened
    Limits limits{};
    std::string boot{};                                                     // Makes the keys of contexts differ from those before a restart: Registry::set_boot()
};

// Keeps the surfaces of one agent. With two agents an app has two, so that neither's data goes along to the other
class Renderer {
public:
    explicit Renderer(App app);
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;

    void receive(const std::string &message);               // One message, as JSON. What is wrong with it goes to the agent
    static std::string capabilities();                      // {"1.0": {"supportedCatalogIds": [...]}}, for the agent to be told
    std::vector<std::string> surfaces() const;              // Their ids, in the order in which they were made
    void on_change(std::function<void()> told);             // Another surface, or something on one: for an app that shows one of several. Views follow by themselves
    void pictures_changed();                                // App::picture() has others now
    std::string shown(const std::string &surface) const;    // What is on it, as JSON in the form of the catalogue's pages. For a test or a log. Empty if there is no such surface
    size_t bytes(const std::string &surface) const;         // What it keeps in memory, about, without what is drawn

private:
    friend class View;
    friend struct Probe;                                    // For the tests
    std::shared_ptr<Engine> _engine;
};

// One surface, on a stage of its own that is as large as the theme's metrics say. The app puts it where it wants, and says which one there is if there is room for one. While there is no surface of that name
// nothing is there, and once it is made it shows by itself. It is gone with this, or with the object that it is in
class View {
public:
    View(Renderer &renderer, std::string surface, lv_obj_t *in, const Theme &theme);
    ~View();
    View(const View &) = delete;
    View &operator=(const View &) = delete;
    // For the dial, for others, and to give it another skin. nullptr while there is no such surface. A surface that is deleted and made again has another one, so ask each time
    Stage *stage() const;

private:
    std::unique_ptr<Drawing> _drawing;
};

} // namespace arx::a2ui
