// Arxenal, the component kit, on the device, one component after the other: 155 in 195 pages. The examples are the kit's own: specimens.hpp is a copy of
// its test/specimens.hpp, where only the marquee has another clock, and pages.hpp has four of its test/pages.hpp. They control nothing.
//
// The dial of this device can't be pressed, so:
//   looking   turning goes to the next component, a tap uses the one that is there, back closes the app
//   using     the dial is the component's. A tap beside it is a press, as Metrics::dial_turns_only says. "Done" at the bottom goes back to looking at once,
//             whatever is open or held. Back, a swipe from the edge, lets go or closes one thing, and then goes back to looking. The page is made anew
//             for a smaller round screen that ends above the button, so that it covers nothing.
//             Where nothing takes the dial there is no using: a dial that does nothing looks like a device that hangs
// The menu, pulled down from the top, has the skins, the groups, and a run through all pages that uses each a bit.
//
// Nothing outside can see the screen, so the log says how each page went, in one line that a program can read:
//   PAGE <name> n=<number>/<of> build_ms=<made in> draw_ms=<the first frame> there_ms=<until that was drawn> free_kb=<memory>
//     inside_kb=<of that in the chip itself> stack=<bytes of LVGL's stack that were never used>
// It also says what it is about to do, so that the last line tells where a screen stood still. The device keeps the last 8 KB of its log over a
// restart, so these are short: that is some two dozen pages. By their number:
//   TURN      the dial's own task has LVGL's lock and gives a step to the app. c: LVGL's clock, t: how often LVGL has called the app. If neither
//             has moved since the last one, LVGL waits or its clock stands. A "dial: Dial" without a TURN: LVGL has kept its lock
//   LEAVE     the old page is taken away now
//   MAKE      it is gone, and the new one is made
//   MADE      it is there. Then the device saves the settings
//   DRAW      its first frame begins. PAGE comes once all of it was drawn
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>
#include "bonobos.h"
#include "pages.hpp"

namespace {

constexpr const char *KIT = "7026b01";      // The commit in sdk/arxenal/VERSION: ../test/run.sh compares them
constexpr int STATUS_BAR = 52;              // What the device draws at the top
constexpr int IN_USE = 380;                 // While a page is used it ends here, and what is below belongs to the button that leaves it
constexpr int MARK = 8;                     // Around what has the dial, and over the end of the page
constexpr int MOST_OPEN = 20;               // Over each other, more than any page has
constexpr uint32_t TICK_MS = 20;
constexpr int TALL = 400;                   // Examples from this height on don't fit between the edges, so they can be scrolled

constexpr const char *FIRST[] = {           // Those that matter most on a device with a dial
    "button", "list", "slider", "dial", "switch", "wheel", "time_picker", "dialog", "toast", "now_playing", "color_picker", "ipv4_field",
    "text_field_keys", "hold_to_confirm", "slide_to_confirm", "compass", "attitude", "battery", "cell_grid", "fader",
};

struct Frames {
    int count = 0;
    uint32_t sum = 0, slowest = 0;
};

class Gallery {
public:
    explicit Gallery(lv_obj_t *screen) : _screen(screen), _fonts(bos_font(20), bos_font(26), bos_font(34), bos_font(44)), _fonts_in_use(bos_font(18), bos_font(22), bos_font(28), bos_font(36))
    {
        _all = specimens();
        add_pages(_all);
        auto to = _all.begin();
        for (const char *name : FIRST) {
            const auto one = std::find_if(to, _all.end(), [&](const Specimen &each) { return strcmp(each.name, name) == 0; });
            if (one == _all.end()) {
                bos_log(bos_self, "The kit has no example %s", name);
                continue;
            }
            std::rotate(to, one, one + 1);
            ++to;
        }
        _skin = std::clamp(bos_get_int(bos_self, "skin", 0), 0, Skins::COUNT - 1);
        _wanted = std::clamp(bos_get_int(bos_self, "page", 0), 0, count() - 1);
        _broken = bos_get_int(bos_self, "running", -1);
        if (_broken >= 0 && _broken < count()) {        // Only a run that ended badly leaves it
            bos_log(bos_self, "The last run ended without a word at %s. The next one leaves it out", _all[static_cast<size_t>(_broken)].name);
        }
        _cover = lv_obj_create(screen);
        lv_obj_remove_style_all(_cover);
        lv_obj_set_size(_cover, lv_pct(100), lv_pct(100));
        lv_obj_add_flag(_cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(_cover, [](lv_event_t *event) { static_cast<Gallery *>(lv_event_get_user_data(event))->tapped(); }, LV_EVENT_CLICKED, this);
        _title = lv_label_create(_cover);
        lv_obj_set_style_text_font(_title, bos_font(20), 0);
        lv_obj_set_style_text_color(_title, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_align(_title, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_bg_color(_title, lv_color_hex(0x202430), 0);
        lv_obj_set_style_bg_opa(_title, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(_title, 20, 0);
        lv_obj_set_style_pad_hor(_title, 18, 0);
        lv_obj_set_style_pad_ver(_title, 6, 0);
        lv_obj_align(_title, LV_ALIGN_BOTTOM_MID, 0, -20);
        _after_frame = lv_timer_create([](lv_timer_t *timer) { static_cast<Gallery *>(lv_timer_get_user_data(timer))->drawn(); }, 1, this);
        lv_timer_pause(_after_frame);
        bos_log(bos_self, "%d pages, of Arxenal %s", count(), KIT);
    }

    ~Gallery()
    {
        lv_timer_delete(_after_frame);
        if (_root) {
            say_frames();
            lv_obj_delete(_root);
        }
        bos_set_int(bos_self, "running", -1);
    }

    Gallery(const Gallery &) = delete;
    Gallery &operator=(const Gallery &) = delete;

    // Pages are made here and not while the dial is turned: turned fast, it passes over some
    void tick()
    {
        _ticks++;
        take_turns();
        if (_run) {
            run();
        }
        if ((_wanted != _shown || _anew) && !_run) {
            look();
            build();
        }
    }

    // The dial's own task calls this, with LVGL's lock and a stack of 3 KB. A turn of the longer fields takes most of that, so what comes of it is done in LVGL's task
    void turn(int steps)
    {
        bos_log(bos_self, "TURN %+d at %d%s c%u t%u", steps, _wanted + 1, _using ? " used" : "", static_cast<unsigned>(lv_tick_get()), static_cast<unsigned>(_ticks));
        _turns.push_back(steps);
    }

    bool back()
    {
        take_turns();
        if (_run) {
            stop_run("Back");
            return true;
        }
        if (!_using) {
            return false;
        }
        const bool left = _stage->back();
        say_dial(left ? "back" : "back, to looking");
        if (!left) {
            _has_left = true;
            look();
        }
        return true;
    }

    void fill_menu(lv_obj_t *page)
    {
        lv_obj_t *in = bos_ui_column(page);
        _menu = in;
        lv_obj_add_event_cb(in, [](lv_event_t *event) { static_cast<Gallery *>(lv_event_get_user_data(event))->_menu = nullptr; }, LV_EVENT_DELETE, this);
        bos_ui_row(in, "Skin", Skins::at(_skin).name, [](lv_event_t *event) { self(event).next_skin(); }, this);
        bos_ui_row(in, "Try every page", "Touches nothing else", [](lv_event_t *event) { self(event).start_run(); }, this);
        const char *group = nullptr;
        for (size_t i = std::size(FIRST); i < _all.size(); i++) {
            if (group && strcmp(group, _all[i].group) == 0) {
                continue;
            }
            group = _all[i].group;
            lv_obj_t *row = bos_ui_row(in, group, nullptr, [](lv_event_t *event) {
                self(event).go_to(static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(event)))));
            }, this);
            lv_obj_set_user_data(row, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        }
    }

    void turn_menu(int steps)
    {
        if (_menu) {
            bos_ui_scroll(_menu, steps);
        }
    }

private:
    // In the order in which hands did it: also before a tap or back
    void take_turns()
    {
        for (const int steps : std::exchange(_turns, {})) {
            turned(steps);
        }
    }

    void turned(int steps)
    {
        if (_using && !_run && !has_place()) {
            say_dial("nothing is left for the dial");       // Such as after a dialog was closed
            look();
        }
        if (_run) {
            stop_run("The dial was turned");
        } else if (_using) {
            _stage->turn(steps);
            say_dial("turn");
        } else {
            _wanted = ((_wanted + steps) % count() + count()) % count();
        }
    }

    static Gallery &self(lv_event_t *event) { return *static_cast<Gallery *>(lv_event_get_user_data(event)); }
    int count() const { return static_cast<int>(_all.size()); }
    const char *name() const { return _shown < 0 ? "nothing" : _all[static_cast<size_t>(_shown)].name; }

    void go_to(int index)
    {
        _wanted = index;
        look();
        bos_menu_close(bos_self);
    }

    void next_skin()
    {
        _skin = (_skin + 1) % Skins::COUNT;
        bos_set_int(bos_self, "skin", _skin);
        if (_stage) {
            const uint32_t start = lv_tick_get();
            _stage->set_skin(Skins::at(_skin));
            if (_strip) {
                lv_obj_delete(std::exchange(_strip, nullptr));      // The menu has called, and not its button
                make_strip();
            }
            bos_log(bos_self, "Skin %s on %s: %u ms", Skins::at(_skin).name, name(), static_cast<unsigned>(lv_tick_elaps(start)));
        }
        bos_menu_close(bos_self);
    }

    void tapped()
    {
        take_turns();
        if (_run) {
            stop_run("Tapped");
        } else if (!_stage || _first || _shown != _wanted) {
            bos_log(bos_self, "%s: not used. The tap was for the page before it", name());     // Nobody has seen this one yet
        } else if (!has_place()) {
            bos_log(bos_self, "%s: not used. It has nothing for the dial", name());
        } else {
            _using = true;
            lv_obj_add_flag(_cover, LV_OBJ_FLAG_HIDDEN);
            build();                    // For the shorter screen
            make_strip();
            has_place();
            say_dial("use");
        }
    }

    Skin strip_skin() const
    {
        Skin skin = Skins::at(_skin);
        skin.density = 100;                             // What a finger needs, however tight or wide the skin is
        return skin;
    }

    // Under the page while a component has the dial, and never over it: the way out, and until somebody has left once, that there is another
    void make_strip()
    {
        _strip = lv_obj_create(_screen);
        lv_obj_remove_style_all(_strip);
        lv_obj_set_size(_strip, BOS_SCREEN, BOS_SCREEN - IN_USE);
        lv_obj_align(_strip, LV_ALIGN_BOTTOM_MID, 0, 0);
        _strip_stage = Stage::create(_strip, {strip_skin(), Metrics::of(BOS_SCREEN, BOS_SCREEN, true), _fonts, {}});
        // A finger that misses the button by a bit means it as well: there is nothing else here
        lv_obj_add_flag(_strip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(_strip, [](lv_event_t *event) { self(event).done(); }, LV_EVENT_CLICKED, this);
        lv_obj_t *row = plain(_strip);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 8, 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 0);
        button(row, {.label = "Done", .icon = &icons::check, .size = Size::Small, .on_press = [this] { done(); }});
        if (!_has_left) {
            lv_obj_t *hint = lv_label_create(row);
            lv_obj_set_style_text_font(hint, bos_font(16), 0);
            lv_obj_set_style_text_color(hint, lv_color_hex(strip_skin().colors.background.on), 0);
            lv_label_set_text(hint, "or swipe\nfrom a side");
        }
    }

    // Of the page. In use it is a smaller round screen at the top of this one, and the kit makes everything fit that
    Theme theme() const
    {
        Metrics metrics = Metrics::of(BOS_SCREEN, _using ? IN_USE : BOS_SCREEN, true);
        metrics.dial_turns_only = true;
        metrics.inset_top = STATUS_BAR;
        return {Skins::at(_skin), metrics, _using ? _fonts_in_use : _fonts, {}};
    }

    // Whether there is something for the dial. If there is, the dial is on it, and shows where
    bool has_place()
    {
        const auto there = [&] { return _stage->focused() && _stage->usable(*_stage->focused()); };
        if (!there()) {
            _stage->aim();
        }
        if (!there()) {
            return false;
        }
        if (!_stage->shows_focus()) {
            _stage->turn_to(_stage->focused(), _stage->focused_stop());
        }
        return true;
    }

    // The button. Whatever the page is in the middle of ends, as if a person had gone back until nothing was left to go back from
    void done()
    {
        take_turns();
        if (!_using) {
            return;
        }
        bool open = true;
        for (int i = 0; i < MOST_OPEN && open; i++) {
            open = _stage->back();
        }
        lv_obj_add_flag(_root, LV_OBJ_FLAG_HIDDEN);     // What another finger is on, or a dial holds, lets go once it can't be seen
        _stage->changed();
        lv_obj_remove_flag(_root, LV_OBJ_FLAG_HIDDEN);
        say_dial("done, to looking");
        _has_left = true;
        look();
        _anew = _anew || open;                          // Something is there that can't be left
    }

    // The page gets the whole screen again, and keeps what was set on it. If nothing on it can be used any more, such as after its dialog was closed, it is
    // made anew
    void look()
    {
        if (!std::exchange(_using, false)) {
            return;
        }
        if (_strip) {
            lv_obj_delete_async(_strip);                // Its button may be what called this
            lv_obj_add_flag(_strip, LV_OBJ_FLAG_HIDDEN);
            _strip = nullptr;
        }
        lv_obj_remove_flag(_cover, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(_root, BOS_SCREEN, BOS_SCREEN);
        _stage->set_theme(theme());
        place_column();
        _anew = !has_place();
        _stage->let_go();                               // A list holds the dial as soon as that is on it
    }

    // On the shorter screen it goes to the middle between the status bar and the button, or as far down as there is room for all of it
    void place_column()
    {
        if (_column) {
            lv_obj_set_y(_column, 0);
            lv_obj_update_layout(_column);
            lv_obj_set_y(_column, _using ? LV_CLAMP(0, IN_USE - MARK - 1 - lowest(_column), STATUS_BAR / 2) : 0);
        }
    }

    // The last row of the screen that it or something in it reaches. The parts of some components hang out of them a bit
    static int lowest(lv_obj_t *obj)
    {
        lv_area_t area;
        lv_obj_get_coords(obj, &area);
        int row = area.y2;
        for (uint32_t i = 0; !lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) && i < lv_obj_get_child_count(obj); i++) {
            row = LV_MAX(row, lowest(lv_obj_get_child(obj, static_cast<int32_t>(i))));
        }
        return row;
    }

    void build()
    {
        if (_root) {
            say_frames();
            bos_log(bos_self, "LEAVE %d", _shown + 1);
            lv_obj_delete(_root);
            _stage = {};
        }
        if (_shown != _wanted) {
            _shown = _wanted;
            bos_set_int(bos_self, "page", _shown);
        }
        _anew = false;
        _frames = {};
        _first = true;
        _in_frame = false;                              // A frame of the old page may still wait to be counted. It isn't the first of this one
        lv_timer_pause(_after_frame);
        bos_log(bos_self, "MAKE %d", _shown + 1);
        _building = lv_tick_get();
        _root = lv_obj_create(_screen);
        lv_obj_remove_style_all(_root);
        lv_obj_set_size(_root, BOS_SCREEN, _using ? IN_USE : BOS_SCREEN);
        lv_obj_move_to_index(_root, 0);                 // Below the cover
        lv_obj_add_event_cb(_root, [](lv_event_t *event) { self(event).begins_frame(); }, LV_EVENT_DRAW_MAIN_BEGIN, this);
        _stage = Stage::create(_root, theme());
        const Specimen &one = _all[static_cast<size_t>(_shown)];
        if (one.in_column && one.height >= TALL) {
            one.fill(page(_root)->content(), *_stage);
        } else {
            one.show(_root, *_stage);
        }
        _column = one.in_column && one.height < TALL ? lv_obj_get_child(_root, 0) : nullptr;
        place_column();
        _built = lv_tick_get();
        lv_label_set_text_fmt(_title, "%s\n%d / %d", one.name, _shown + 1, count());
        bos_log(bos_self, "MADE %d", _shown + 1);
    }

    // The screen is drawn in parts, and the first of them begins the frame
    void begins_frame()
    {
        if (!_in_frame) {
            _in_frame = true;
            _frame = lv_tick_get();
            lv_timer_resume(_after_frame);
            lv_timer_ready(_after_frame);
            if (_first) {
                bos_log(bos_self, "DRAW %d", _shown + 1);
            }
        }
    }

    // LVGL draws all of a frame before it comes to the next timer
    void drawn()
    {
        lv_timer_pause(_after_frame);
        _in_frame = false;
        const uint32_t took = lv_tick_elaps(_frame);
        if (!_first) {
            _frames.count++;
            _frames.sum += took;
            _frames.slowest = LV_MAX(_frames.slowest, took);
            return;
        }
        _first = false;
        const uint32_t there = lv_tick_elaps(_building);
        bos_memory_t memory;
        bos_memory(&memory);
        bos_log(bos_self, "PAGE %s n=%d/%d build_ms=%u draw_ms=%u there_ms=%u free_kb=%u inside_kb=%u stack=%u", name(), _shown + 1, count(),
                static_cast<unsigned>(_built - _building), static_cast<unsigned>(took), static_cast<unsigned>(there),
                static_cast<unsigned>(memory.free / 1024), static_cast<unsigned>(memory.free_inside / 1024), static_cast<unsigned>(memory.stack_never_used));
    }

    void say_frames()
    {
        if (_frames.count) {
            bos_log(bos_self, "%d: %d more frames, %u ms, at most %u", _shown + 1, _frames.count,
                    static_cast<unsigned>(_frames.sum / static_cast<uint32_t>(_frames.count)), static_cast<unsigned>(_frames.slowest));
        }
    }

    void say_dial(const char *what)
    {
        const Component *on = _stage->focused();
        bos_log(bos_self, "%s: %s. The dial is on %s %d%s%s", name(), what, on ? on->id().c_str() : "nothing", _stage->focused_stop(),
                _stage->shows_focus() ? ", shown" : "", _stage->held() ? ", held" : "");
    }

    // The run: shows each page, waits until it was drawn, and does what a hand would do. Every step is a tick of its own
    void start_run()
    {
        bos_menu_close(bos_self);
        look();
        _run = true;
        _step = 0;
        _wanted = 0;
        _run_began = lv_tick_get();
        bos_log(bos_self, "A run through %d pages in %s", count(), Skins::at(_skin).name);
    }

    void stop_run(const char *why)
    {
        _run = false;
        _wanted = LV_MAX(_shown, 0);
        bos_set_int(bos_self, "running", -1);
        bos_log(bos_self, "%s ended the run at %s", why, name());
    }

    void run()
    {
        switch (_step++) {
        case 0:
            if (_wanted == _broken) {
                _wanted++, _broken = -1;
            }
            if (_wanted >= count()) {
                _wanted = 0;
                _shown = count() - 1;
                _run = false;
                bos_set_int(bos_self, "running", -1);
                bos_memory_t memory;
                bos_memory(&memory);
                bos_log(bos_self, "The run is over: %u s. %u KB are free", static_cast<unsigned>(lv_tick_elaps(_run_began) / 1000), static_cast<unsigned>(memory.free / 1024));
                return;
            }
            bos_set_int(bos_self, "running", _wanted);          // Saved after this tick, before the page is made
            return;
        case 1: look(); build(); return;
        case 2:
            if (_first) {
                _step = 2;                  // Not drawn yet. It never is while something else is in front, so the run waits
            }
            return;
        case 3: _stage->turn(1); say_dial("turn"); return;
        case 4: _stage->press(); say_dial("press"); return;
        case 5: _stage->turn(1); say_dial("turn"); return;
        case 6:
            _stage->back();
            say_dial("back");
            return;
        default:
            _wanted++;
            _step = 0;
        }
    }

    lv_obj_t *_screen, *_cover, *_title, *_strip = nullptr, *_root = nullptr, *_menu = nullptr;
    lv_obj_t *_column = nullptr;                // Of the example that is shown, if it is in one and doesn't scroll
    lv_timer_t *_after_frame;
    const Fonts _fonts, _fonts_in_use;
    std::vector<Specimen> _all;
    std::vector<int> _turns;                    // Not looked at yet
    Ref<Stage> _stage, _strip_stage;
    int _skin, _wanted, _shown = -1, _broken, _step = 0;
    bool _using = false, _run = false, _first = false, _in_frame = false;
    bool _anew = false;                         // The page that is shown is to be made again
    bool _has_left = false;                     // Somebody knows a way out of using
    uint32_t _ticks = 0, _building = 0, _built = 0, _frame = 0, _run_began = 0;
    Frames _frames;
};

std::unique_ptr<Gallery> s_gallery;

void open(lv_obj_t *screen)
{
    s_gallery = std::make_unique<Gallery>(screen);
    bos_menu(bos_self, [](lv_obj_t *page) {
        if (s_gallery) {
            s_gallery->fill_menu(page);
        }
    }, [](int steps) {
        if (s_gallery) {
            s_gallery->turn_menu(steps);
        }
    });
}

void close() { s_gallery.reset(); }
bool back() { return s_gallery && s_gallery->back(); }

void turn(int steps)
{
    if (s_gallery) {
        s_gallery->turn(steps);
    }
}

void tick()
{
    if (s_gallery) {
        s_gallery->tick();
    }
}

} // namespace

extern "C" const bos_app_t bos_app = {
    .start = nullptr, .open = open, .close = close, .pause = nullptr, .resume = nullptr,
    .back = back, .turn = turn, .tick_ms = TICK_MS, .tick = tick, .busy = nullptr,
};
