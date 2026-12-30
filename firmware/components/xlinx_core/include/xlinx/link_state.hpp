// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/link_state.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "xlinx/dials.hpp"
#include "xlinx/input.hpp"
#include "xlinx/protocol.hpp"
#include "xlinx/trouble.hpp"

namespace xlinx {

struct Outgoing {
    std::string topic;
    std::string payload;
    bool retain = false;
    int qos = 0;
};

struct LinkConfig {
    std::string prefix = "xlinx";
    std::string device_id;
    std::string boot;
    Capabilities caps;
    bool offers = false;                // Others may change something of the board: see LinkState::offers
};

// The device side of the protocol, without a network: the caller moves the bytes
class LinkState {
public:
    static constexpr size_t MAX_MESSAGE = 32 * 1024;    // A longer one isn't read
    struct View {
        bool connected = false;
        DeviceState state;
        int shown = -1;                     // The selection to draw, or -1 without one
        double value = 0;                   // The value to draw, in a value scene or in the entry that is being changed
        uint32_t menu_input = 0;            // The last gesture on another component than the screen; see Menu::ack
        uint32_t version = 0;
        // Why it isn't connected, or, while it is, what the broker keeps from it. Null while all is well, and before
        // the first try has ended.
        const Trouble *trouble = nullptr;
        // Only for a board without a screen or with `means`: every engine it has heard of is gone. What they left on
        // the broker is stale.
        bool engine_gone = false;
        // The controls with `means` while no engine is known to understand them. Nothing is sent from these: an older
        // engine would give them another job.
        std::vector<std::string> held_back;
        // What the controls with the hint `adjust` change, by their id. One that isn't here has nothing to do.
        std::map<std::string, Dial> dials;
        // Where those of them are that have a place of their own
        std::map<std::string, Fader> faders;
        // The buttons with a name on them, by their id. One that isn't here has nothing to do, and its press isn't sent.
        std::map<std::string, NamedButton> buttons;
        // For a board that is a sign. None: nobody knows, which isn't the same as dark, so show it in a way that is
        // no answer, such as a slow pulse.
        std::optional<Sign> sign;
        // The scene as the engine sent it, or null: for a program that reads it by itself, such as an app that is newer than
        // the firmware. What is shown ahead of the engine isn't in it: `shown`, `value`, and a panel's `editing`.
        std::shared_ptr<const std::string> said;

        // For a screen that shows one picture at a time: the id to give gesture() as `item`. Empty unless a tap can
        // change that picture's mark.
        std::string marked_item() const;
    };

    explicit LinkState(LinkConfig config);

    Outgoing will() const;
    std::vector<Outgoing> on_connected();
    std::vector<std::string> subscriptions() const;
    void on_disconnected();
    // A key of protocol/troubles.json, when a connection doesn't come about or the broker doesn't allow a topic
    void on_trouble(const char *key);
    // For a message above MAX_MESSAGE only its length matters: data may be null
    // retained: it was lying on the broker. Nothing is ever done because of such a message.
    bool on_message(const std::string &topic, const char *data, size_t len, bool retained = false);

    // The main dial, which is called "dial"
    void turn(int steps, uint32_t now_ms);
    // Any other turned control, by its id. It moves nothing in the scene. One with the hint `adjust` does nothing while
    // it has nothing to change.
    void turn(const std::string &control, int steps, uint32_t now_ms);
    // A control of the kind `absolute`, such as a fader, is now there: a share of its way, from 0 to 1. Tell it all the
    // time, also while it has nothing to change: it holds a value only from where it reaches or passes it.
    void move(const std::string &control, double share, uint32_t now_ms);
    // target: the entry it was made on, or empty
    void gesture(const char *name, const std::string &target, uint32_t now_ms);
    // On another component than the screen, such as the device's menu
    // item and hit: see Touched. A board whose gallery says `marks` gives the item with every tap on a picture, or
    // nothing comes of it.
    void gesture(const char *component, const char *name, const std::string &target, uint32_t now_ms,
                 const std::string &item = {}, const std::string &hit = {});
    // A finger puts a range that the screen draws somewhere: `affordance` of the value scene or of the entry's range, and a share of
    // its way from 0 to 1. A value scene shows it at once. For a screen whose gesture `drag` says `adjust`. Tell it with each move. view: State::view as it was drawn
    // when the finger went down, whatever has come since. Without a scene that the engine named, nothing is sent.
    void drag(const std::string &range, double share, const std::string &view, uint32_t now_ms);
    // A button. held: it was a long press
    void press(const char *component, bool held, uint32_t now_ms);
    // What the program that draws the scenes can draw, beyond what the board's description says: see with_program(). Empty: only
    // that, such as when it is gone. False if it can't be so, and then nothing changes.
    bool draws(const std::string &json);
    // All of a panel's title and text is there to be read, with nothing cut. view: State::view as it was drawn, or empty.
    // Without this, the engine refuses a press on an entry that is `read_first`. It ends by itself when the panel says
    // something else.
    void shows_all_of(const std::string &view) { _read = view; }
    // What the board measures now, all of it. Other devices can show it. It is sent if it reads differently than before,
    // twice a second at most. Nothing is measured until this is called.
    void readings(std::vector<Reading> readings);
    // What others may change, all of it, and how each is now. Of a board that offers anything, `offers` in its LinkConfig
    // has to be true. Say it again whenever it is another way, and before done(). What isn't done within two seconds has
    // failed: the page waits for it, and has to go out.
    void offers(std::vector<Offer> offers);
    // What is to be done now: by the caller, who then says that it is
    struct Asked {
        std::string offer;
        bool on = false;                // Of a switch: what it is to be
        double value = 0;               // Of a number: what it is to be, within its limits
        std::string correlation;        // For done()
        std::string option{};           // Of a choice: the id of what it is to be
    };
    // Each one has to come back to done(): until then the page isn't said again
    std::vector<Asked> asked();
    void done(const Asked &asked, bool ok = true);
    // Instead of done(): it isn't done, and why, in words for the person
    void refuse(const Asked &asked, const std::string &why);
    // The values of others that the board hears now, by the ids in `follows` of its metadata. One that isn't here is one that nobody
    // knows, and so is each of them while there is no connection, or while the engine that said it is gone.
    std::map<std::string, Heard> heard() const;
    // The same, only if anything has come since `seen`, which begins as 0 and is the caller's to keep
    std::optional<std::map<std::string, Heard>> heard(uint32_t &seen) const;
    // Of those that happen, such as a doorbell: all of it since the start of the board. What is new is the difference to the last time
    std::map<std::string, Happened> happened() const { return _tally.all(); }
    std::vector<Outgoing> tick(uint32_t now_ms);
    View view(uint32_t now_ms);
    // The number view() would carry, without copying the state; read it every frame
    uint32_t version(uint32_t now_ms);

private:
    void changed() { ++_version; }
    struct Engine {
        std::optional<bool> online;         // None: not heard of
        bool knows_means = false;
    };

    Outgoing dial(int steps);
    Outgoing beside(const std::string &control, int steps);
    Outgoing adjust(const Dials::Input &input);
    void adjust(const std::vector<Dials::Input> &inputs, uint32_t now_ms, std::vector<Outgoing> &out);
    Outgoing page();
    void operate(const Operation &operation);
    const char *take(const Operation &operation);
    void finish(const Asked &asked, const char *error_key, const std::string &text = {});
    void look_ahead();
    void answer(const std::string &correlation, const char *error_key, const std::string &text = {});
    void give_up(uint32_t now_ms);
    void look_at_page();
    bool hears_engines() const { return _config.caps.blind || _config.caps.sign || _config.caps.follows || !_config.caps.means.empty(); }
    bool on_engine(const std::string &topic, const char *data, size_t len);
    void on_state(const char *data, size_t len);
    bool holds_back(const std::string &control) const;
    bool has_nothing(const std::string &button) const;
    bool hears_dials() const { return _dials.any() || !_config.caps.named.empty(); }
    bool means_understood() const;
    void send_waiting();
    void put_drags(std::optional<uint32_t> now_ms, std::vector<Outgoing> &out);
    Mark act(uint32_t now_ms);
    int shown(uint32_t now_ms);
    double value(uint32_t now_ms);
    double from(const Range &range) const;  // Where the turns begin that the engine hasn't heard of
    void go_ahead(int index, uint32_t n, uint32_t now_ms);
    void end_change(uint32_t n, uint32_t now_ms);
    void stay_ahead();
    void take_back();

    LinkConfig _config;
    Capabilities _board;                    // As its description says
    std::shared_ptr<const std::string> _said;
    Topics _topics;
    InputCounter _counter;
    StepMerger _merger;
    Drags _drags;
    // Where a finger has put ranges in the rows of a panel. Selection::placed is the same for a value scene
    struct Place {
        std::string range, subject;
        double to;
        uint32_t n, at_ms;                  // UNSENT: it hasn't gone out
    };
    std::vector<Place> _places;
    const Place *place_of(const Range &range) const;
    void place(const Range &range, double to, uint32_t now_ms);
    std::map<std::string, StepMerger> _beside;  // Of the turned controls beside the main dial
    Dials _dials;                               // Of those with the hint `adjust`
    std::map<std::string, NamedButton> _buttons;    // Those with a name on them that have something to do
    Pace _pace;
    Stops _stops;
    Selection _selection;
    std::vector<Outgoing> _ready;           // In the order they were made, numbered
    uint32_t _last_gesture = 0;
    // An entry was used that is changed in its row. The dial changes it from now on, or no longer, and the scene that says
    // so is on its way.
    struct Ahead {
        uint32_t n = 0;                     // The input that did it
        uint32_t at_ms = 0;
        std::string entry;
        bool editing = false;
        Panel said;                         // By the engine, for if it says nothing more
    };
    std::optional<Ahead> _ahead;
    uint32_t _menu_input = 0;
    uint32_t _acknowledged = 0;             // By the last scene, of this boot's inputs
    DeviceState _state;
    std::string _view;  // Of the scene that is there: goes with every input
    std::string _read;  // The one that was drawn with all of its text
    bool has_read() const;
    std::map<std::string, Engine> _engines;     // By id
    std::optional<Follows> _follows;            // None: nothing has come since this connection
    uint32_t _heard = 1;                        // Another one whenever what heard() says may be another
    Tally _tally;
    const Follows *known() const;
    void heard_anew();
    bool _connected = false;
    const Trouble *_trouble = nullptr;
    bool _old = false;                      // The scene is from before a break, so a tap on it may mean something else
                                            // Subscribing again on every connect brings the retained one, which ends this
    std::vector<Reading> _readings;
    std::vector<Offer> _offers;             // With what was asked for since, for the next one
    std::vector<Offer> _said_offers;        // As the caller said them last
    Applied _applied;
    std::vector<Asked> _asked;
    struct InHand {
        std::string correlation;
        std::optional<uint32_t> since;      // None until the next tick
    };
    std::vector<InHand> _in_hand;           // Asked for, and not done yet
    std::vector<std::pair<std::string, std::string>> _answered;     // The last ones and what was said, as a message may come twice
    bool _page_soon = false;                // Somebody is waiting to see what came of it
    std::string _page;                      // As it reads, for telling whether that has changed
    bool _page_due = false;
    std::optional<uint32_t> _page_at;       // None: since this connection only what came with it
    uint32_t _page_seq = 0;
    uint32_t _version = 1;
    int _last_shown = -1;
    double _last_value = 0;
};

} // namespace xlinx
