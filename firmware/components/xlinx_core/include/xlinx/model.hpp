// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/model.hpp
#pragma once

// Plain data shared by the core and the renderer. No JSON, no ESP-IDF.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace xlinx {

// Which input an app has applied: the device's boot id and the input counter
struct Mark {
    std::string boot;
    uint32_t n = 0;
};

// What to show until a picture is there
struct Preview {
    int width = 0, height = 0;      // Only their ratio matters. 0 when not known
    std::string blurhash;           // Or empty
};

// Options of a component of Arxenal that are looks and nothing else: a word, or yes or no
using Looks = std::vector<std::pair<std::string, std::variant<bool, std::string>>>;

// How its app would like it to be drawn, for a surface that names its `components`. What it is and what can be done with it
// stays the same, so it may always be drawn as before.
struct ShownAs {
    std::string component;
    Looks looks;
};

struct GalleryItem {
    std::string id;
    std::string label;
    std::string image;              // A short http:// address on the engine's image proxy ({base}/images/{key}.jpg), or empty
    Preview preview = {};
    std::optional<bool> on = {};    // Only where a tap can change it, such as a picked photo
    std::string state = {};         // How the app reads it, such as "aside" or "failed", or empty
};

// The unit of whoever reads a value: every value of a range, times `times` and plus `plus`
struct OtherUnit {
    std::string unit;
    double times = 1;
    double plus = 0;
    int decimals = 0;

    // Below 2000 million: what is read from a message is. 21.5 as "70.7 °F": as the engine writes it a moment later. Half a last digit goes away from zero, and there is no -0
    std::string words(double value) const
    {
        const double there = value * times + plus;
        const int tens = std::array<int, 5>{1, 10, 100, 1000, 10000}[static_cast<size_t>(std::clamp(decimals, 0, 4))];
        const double size = std::floor(std::fabs(there) * tens + 0.5 + 1e-6);
        const double whole = std::floor(size / tens);
        std::string text = (there < 0 && size > 0 ? "-" : "") + std::to_string(static_cast<int>(whole));
        if (decimals > 0) {
            text += '.' + std::to_string(tens + static_cast<int>(size - whole * tens)).substr(1);
        }
        return text + ' ' + unit;
    }
};

// The value of an entry, for a board whose panel has `values`
struct Range {
    std::string affordance;
    std::string subject;            // Whose value it is, if it acts on a subject
    double value = 0;
    double min = 0;
    double max = 0;
    double step = 1;
    double fast_step = 1;           // Per detent when turned fast; whole steps
    std::string unit;
    std::string says = {};          // The value as the app writes it, with its unit, or empty. In place of both, also ahead of the app
    bool assumed = false;           // What was sent last, and nothing says whether it is so
    std::vector<double> marks = {}; // Where a dial stops. The core does it, so only draw them
    std::optional<OtherUnit> other_unit = {};   // How to write another value than the app's, for a board that is ahead of it
    // Where a finger has put it, until the engine has heard of that: LinkState::view() says so. `value` and `says` are still the app's
    std::optional<double> ahead = {};

    double shown() const { return ahead.value_or(value); }
};

// One that a choice can be at. A tap names its id
struct Option {
    std::string id;
    std::string label;
    bool on = false;                // The choice is at it
};

// Something that can be done here: a line of a panel, or beside another scene
struct PanelEntry {
    std::string id;                 // What a tap on it names
    std::string label;
    std::optional<bool> on;         // Only for something that is on or off
    bool enabled = false;
    std::string icon = "";          // A name of protocol/icons.json, or empty. Of its two states, the one for now
    bool icon_alone = false;        // It says enough without the label, where it can be drawn
    bool read_first = false;        // The panel's whole title and text come before a press: see LinkState::shows_all_of
    bool reads = false;             // Only to be read, such as a temperature: a press does nothing. It isn't dim
    bool assumed = false;           // `on` is what was sent last, and nothing says whether it is so
    std::string says = "";          // What is chosen or measured, to stand beside the label, or empty
    std::optional<Range> range = {};    // To be drawn in this row
    std::optional<ShownAs> shown_as = {};
    std::string together = "";      // The id of one of the panel's `together`, or empty. Then `part` says what it is in it
    std::string part = "";
    // All that this choice can be at, in the app's order, for a surface that names the component of `shown_as`. Empty: a press opens
    // the list, as it does with them
    std::vector<Option> options = {};
};

// Some entries of a panel that are one thing, such as an envelope, for a surface that names its component. Draw it where the
// first of them stands, in place of their rows. What each of them is, and what an input for it does, stays the same.
struct Together {
    std::string id;
    std::string label;
    ShownAs shown_as;
};

// The engine's `gallery` scene. selected_index and window_start are absolute.
struct Gallery {
    std::string affordance;
    std::vector<GalleryItem> items; // items[i] is entry window_start + i
    int selected_index = 0;
    int window_start = 0;
    int total = -1;                 // -1 when the app doesn't know
    bool more = false;
    bool loading = false;           // The page is still opening it
    std::optional<Mark> ack;
    bool app_away = false;
    std::vector<PanelEntry> entries = {};   // The first of its panel, for a board that says it has room. A tap names one

    int last_index() const
    {
        if (total >= 0) {
            return total - 1;
        }
        return window_start + static_cast<int>(items.size()) - 1;
    }
};

struct Row {
    std::string id;
    std::string label;
    std::string state = {};         // As of a picture
    bool enabled = true;            // It can't be chosen now: draw it dim. A press is still sent, and the engine says why
                                    // nothing came of it
    Looks looks = {};               // What it is in the component of the scene's `shown_as`, such as which card
};

// The engine's `list` scene: words to choose from. Indexes are absolute, as in a gallery.
struct Rows {
    std::string affordance;
    std::string prompt;             // What is being chosen, or empty
    std::vector<Row> items;
    std::optional<ShownAs> shown_as = {};   // None: as any list
    int selected_index = 0;
    int window_start = 0;
    int total = -1;
    bool more = false;
    bool loading = false;
    std::optional<Mark> ack;
    bool app_away = false;
    std::vector<PanelEntry> entries = {};   // The first of its panel, for a board that says it has room. A tap names one

    int last_index() const
    {
        return total >= 0 ? total - 1 : window_start + static_cast<int>(items.size()) - 1;
    }
};

// The engine's `panel` scene: more about the subject, and what can be done with it
struct Panel {
    std::string title;
    std::string text;
    std::string image;
    std::vector<PanelEntry> entries;
    std::vector<Together> together = {};
    int selected_index = -1;        // -1: entries are tapped, and none is highlighted
    std::optional<Mark> ack;
    bool app_away = false;
    bool cut = false;               // The engine had to cut the title or the text for this screen
    bool editing = false;           // The dial changes the range at selected_index, and moves no longer through the entries

    // The one that is being changed, or null
    const Range *edited() const
    {
        const bool there = editing && selected_index >= 0 && static_cast<size_t>(selected_index) < entries.size();
        return there && entries[static_cast<size_t>(selected_index)].range ? &*entries[static_cast<size_t>(selected_index)].range : nullptr;
    }
};

// The engine's `value` scene: a number in a range
// What a tap that names nothing does: a small sign, and no button
struct Tap {
    std::string label;
    std::string icon;               // A name of protocol/icons.json, or empty
    std::optional<bool> on;         // Only for something that is on or off
    bool enabled = false;
};

struct Value {
    std::string affordance;
    std::string subject;            // Whose value it is, if it acts on a subject
    std::string title;
    std::string caption;            // The second line of what the title names, or empty
    std::optional<Tap> tap;         // None: a tap does nothing, or an entry says it
    std::string image;
    double value = 0;
    double min = 0;
    double max = 0;
    double step = 1;
    double fast_step = 1;           // Per detent when turned fast; whole steps
    std::string unit;
    std::string says = {};          // The value as the app writes it, with its unit, or empty. In place of both, also ahead of the app
    bool assumed = false;           // What was sent last, and nothing says whether it is so
    std::optional<Mark> ack;
    bool app_away = false;
    std::vector<PanelEntry> entries = {};   // The first of its panel, for a board that says it has room. A tap names one
    std::vector<double> marks = {}; // Where a dial stops. The core does it, so only draw them
    bool unknown = false;           // Nobody knows the value: it is the lowest one then, and `says` is "–"
    std::optional<ShownAs> shown_as = {};
    std::optional<OtherUnit> other_unit = {};   // How to write another value than the app's, for a board that is ahead of it
};

// How a control with a place of its own, such as a fader, takes hold of a value
enum class TakesHold : uint8_t {
    PICKUP,                         // Once it reaches or passes the value
    JUMP,                           // As soon as a hand moves it. The value goes to where it is
    SCALED,                         // As soon as a hand moves it. The value goes by a share of the way that is left
};

// What a control with the hint `adjust` changes, as it is to be shown now, for a display or a ring beside it. It stays the
// same whatever is open.
struct Dial {
    std::string affordance;
    std::string subject;            // Whose value it is, if it acts on a subject
    std::string label;
    double value = 0;               // Ahead of the engine's by what the page hasn't applied yet
    double min = 0;
    double max = 0;
    double step = 1;
    double fast_step = 1;
    std::string unit;
    std::string says = {};          // The value as the app writes it, with its unit, or empty. In place of both, also ahead of the app
    bool assumed = false;           // What was sent last, and nothing says whether it is so
    bool enabled = false;           // It can't be changed now: show it dim
    bool needs_permission = false;  // Only because nobody has allowed the app to change things
    std::vector<double> marks = {}; // Where a dial stops. The core does it, so only draw them
    std::string why = {};           // Why it isn't enabled, in the app's words, or empty
    bool unknown = false;           // Nobody knows the value: it is `min` then, and a fader can set it
    TakesHold takes_hold = TakesHold::PICKUP;   // Of a fader
    std::optional<OtherUnit> other_unit = {};   // How to write another value than the app's, for a board that is ahead of it
};

// What a button with a name on it does (`printed` in its input), for a light in or beside it
struct NamedButton {
    std::string affordance;
    std::string option;             // Of a choice, or empty
    std::optional<bool> on;         // The switch is on, or this option is the one. None for an action, and if nobody knows
    bool enabled = false;
    bool needs_permission = false;  // Only because nobody has allowed the app to change things
    std::string why;                // Why it isn't enabled, in the app's words, or empty
};

// Where a control is that has a place of its own
struct Fader {
    std::optional<double> place;    // A share of its way. None until it was moved
    bool held = false;              // It has the value. If not, and for PICKUP, show the way to go: from `place` to the value
};

// The device's own menu, for a board with a control for it. None: opening it does nothing here.
struct Menu {
    std::string label;              // What it is for, such as "Save", or empty
    bool open = false;              // This scene was opened through it, and is drawn in it
    std::optional<Mark> ack;        // The last time it was opened or put away, as the engine heard it
};

// What a light or a small screen shows that only shows
struct Sign {
    bool lit = false;
    std::optional<uint32_t> color;  // Such as 0xd03020. None: the lamp's own
    std::string text;
    std::string engine;             // That says so
};

// Something to say once, briefly, over any scene
struct Notice {
    std::string id;
    std::string text;
    bool ok = true;
    std::string opens = {};         // The target of a tap on it, for as long as it is there. Empty: a tap on it does nothing.
    bool needs_permission = false;  // Nobody has allowed the app to change things, so the engine sent nothing
};

// Apps have something to tell that nobody has answered: a small sign over any scene
struct Waiting {
    int count = 0;
    bool urgent = false;
    std::string opens;              // The target of a tap on the sign, or empty
};

} // namespace xlinx
