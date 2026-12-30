# Arxenal for LVGL

Skinnable controls for LVGL 9, in plain C++17. They work by touch and with a dial that turns and presses, fit round
screens, and can tell another device what they offer. They run where LVGL does: on microcontrollers, Linux, macOS and
Windows. See [Adding it to a project](#adding-it-to-a-project). To look at all of them on a computer, build the
[gallery](desktop/README.md).

```cpp
#include "arxenal/arxenal.hpp"
using namespace arx;

static Ref<Stage> stage;

static void open_app(lv_obj_t *screen)
{
    const Fonts fonts(&lv_font_montserrat_20, &lv_font_montserrat_26, &lv_font_montserrat_34, &lv_font_montserrat_44);
    stage = Stage::create(screen, {graphite(), Metrics::of(466, 466, true), fonts, {}});

    lv_obj_t *in = page(screen, {.title = "Lamp"})->content();
    toggle(in, {.label = "On", .width = FILL, .on_change = [](bool on) { set(on); }});
    slider(in, {.label = "Brightness", .value = 60, .unit = "%"});
}

static void turn(int steps) { stage->turn(steps); }     // The dial
static bool back() { return stage->back(); }
```

The pictures show the skins Graphite, Paper, Hairline, Bubble, Ink and Console. `./test/run.sh pictures` draws them.

## How it works

- **A stage is one screen.** It has a theme, the dial's focus, and the registry of what is on it. It goes away with its
  LVGL object, and so do components. Every function that makes one returns a `Ref`, which notices:
  `if (volume) volume->set_value(3);`.
- **Layout is LVGL's.** `page()` is a scrolling column that knows how wide a round screen is. `in_a_row()` and
  `in_a_column()` are plain flex containers. A component's `obj()` is an ordinary `lv_obj_t`.
- **`on_change` is for what a person did.** Setting a value from code doesn't call it, also inside of a callback: [An app that says no](#an-app-that-says-no).
- **A callback may do anything**: delete the component that calls it or the whole screen, open or close something, disable, hide, or put another callback in its own place. What the kit was in the middle of ends there: if a dial or a finger was on its way to a control, and that is gone, covered or
  disabled once the control before it has let go, nothing is done to it. A `Ref` that a function returns may be empty for the same reason, after `dialog()` or `sheet()` too. Functions that only answer (`item`, `validate`, `says`, `marked`, `clock`) must only answer.
- **What isn't a number isn't taken.** `set_value(NAN)` changes nothing, and what only shows something says that it isn't known.

The dial follows one rule everywhere:

- Turning moves the focus, which only shows once the dial was used. A press uses what has it.
- **With nothing in focus, a press only shows where the dial is.** It uses nothing and holds nothing.
- Pressing something with a value holds it. Then turning changes the value until the next press, a tap beside it or
  `back()`. It also lets go when it is disabled or hidden, and when something opens over it. If it is the only control on the screen, the first turn takes
  hold of it, and `back()` doesn't let go: there is nothing to go to.
- A press that takes hold of something with two values, such as a range slider, begins with the first one.
- A button that is loading keeps the dial. A press on it does nothing, and the next turn goes on from there.
- **A mark** on a slider, a fader, a dial or a number holds the dial: one more step in the same direction goes on. See [Marks and scales](#marks-and-scales).
- What is sprung goes back when it is let go of, and never after a while: [Springs, and faders without a motor](#springs-and-faders-without-a-motor).
- A key of a piano sounds as long as the dial is down on it: [Keys](#keys).
- A lit pad that is held down gets the turning, by the dial, a key or a finger, and is switched by a press that had none: [Lit pad](#lit-pad).
- What can't be undone asks for more than a press: a button that is held down, for as long as `press_down()` and `press_up()` are apart. See [For what can't be undone](#for-what-cant-be-undone).
- A list is held like a value, and a press picks. `back()` lets go of it when there is something else, such as a search field, so
  the dial can go there. Then a press takes it again.
- A tap on a control is the same as moving the focus there and pressing. A tap beside all controls only lets go.
- **A part that is smaller than a finger gets what is beside it as well**, up to the size of a small button, and of two the nearer one. What another control has stays with that one. Nothing is drawn larger, and a tiny screen has none of it.
- **A finger is as good as the dial**: what it holds or drags ends when it is disabled, hidden or covered, and has to be begun anew. The rest of that touch is for nobody. A value stays what it was then; a slide goes back to its start.
- **Where a finger lets go says what is meant, and never how fast it went.** A wheel, a list and the wheels of a time or a date come to rest on the nearest row. A page that is scrolled, and the pages of a carousel, go on by themselves.
- **A finger is ahead of an app that answers late.** What the app says of a value that a finger has waits until that is up, and only the last of it counts, unless the app was told of a newer one since. It is so for everything that can be dragged, and no time is in it. What the dial holds is as the app says, at once.
- **What can't be used has nothing open**: the list of a select, the keyboard of a field and the picker of a colour well close when what opened them is disabled, hidden or gone. For an overlay of your own component, `opened_by()` says so.

**A dial that can't be pressed**, such as a watch's crown or a knob without a switch, has to be told to the stage. Then a tap
beside all controls presses what has the focus, while its mark shows. For a lit pad such a tap is only one end of a press: the first one takes it, turning changes its amount, and the next one lets go, which switches it if nothing was turned. It is off unless you say it:

```cpp
Metrics metrics = Metrics::of(466, 466, true);
metrics.dial_turns_only = true;
stage = Stage::create(screen, {graphite(), metrics, fonts, {}});
```

**Without anything to turn**, as on a phone or with a mouse alone, say `without_dial()`. A finger leaves no mark then, and nothing waits for a dial. Keys can still be sent to `turn()` and `press()`: the first one shows where they are. LVGL can't tell a mouse from a finger, so with a dial and a mouse say which pointer that is, and what it drags gets no mark:

```cpp
stage = Stage::create(screen, {graphite(), Metrics::of(390, 844, false).without_dial(), fonts, {}});
other->mouse(lv_sdl_mouse_create());
```

**One control on a stage of its own in a page of something else** has the sizes of the screen, whatever room it gets. A stage that is lower than 128 would be a tiny screen otherwise:

```cpp
Stage::create(place, {graphite(), Metrics::of(390, 844, false).part(390, 80), fonts, {}});
```

**A component in a scene of your own**, where the scene has the dial and other things take fingers, too:

```cpp
const auto mix = dial(place, {.label = "Mix", .size = 200, .lets_through = true});      // The middle of the ring is the scene's
const auto amp = envelope(place, {.label = "Amp"});
amp->set_marked_part("sustain", true);                  // The dial of the scene is on this part, and holds it
```

- `lets_through`, of a dial, a radial menu and a hand of cards: a finger that comes down where nothing of it is goes to what LVGL finds behind it.
- `set_marked_part()`, or the options `marked_part` and `marked_part_held`, for all that have `disabled_parts`, and by the same names. The mark is only drawn, on any stage: the focus stays, nothing is held, and nobody is told. `""` takes it away.
- `set_part_names()`, or the option `part_names`, for the same: what the app calls the parts, `{{"sustain", "Halten"}}`. With an empty name nothing is written, for who writes it beside the component, and others hear the kit's word. The third is the letter where only that has room, as on the switches of a strip: `{"mute", "Stumm", "M"}`.
- `.empty_middle = true` of a colour picker writes nothing in its ring. Without it a name is there as a whole or not at all, as a small ring has room for a few letters.
- `.tempo_unit = "BPM"` of a transport and `.level_unit = "dBFS"` of a mixer strip are written as they are given, in place of bpm and dB.
- `CATALOGUE_VERSION` is the round of the catalogue that this kit is of, and `CardHand::MOST` how many items a hand is made for. `List`, `Radial`, `Breadcrumb`, `Swatches` and `LogView` have one, too, and so have the five for a choice: `Segmented`, `Radio`, `Tabs`, `Wheel` and `BottomBar`. Tell others these, and don't copy them.

**Two old things still go by time.** Nothing new gets them, and other platforms don't have them:

- *Letting go after 8 seconds without a turn:* slider, range slider, arc dial, number, rating, wheel, carousel, time picker,
  calendar, now playing, and the colour picker if it only sets hue and light, as for a lamp. All other components are held until a press, a tap
  beside or `back()`, also those that are made of these: the wheels of a date picker and a scale of notes, and the knob of a channel strip. For one of your own, `lets_go_by_itself()` says which it is.
- *Several steps at once when the dial turns fast:* slider, arc dial and number, if they have more than 40 steps.

A test goes through all examples and holds the kit to this list.

### An app that says no

A component shows what a hand chose, and then tells the app. If the app doesn't want that, it says what is so, with the same method that it uses at any other time. **Nothing goes back by itself**: without a word from the app what the hand chose stays.

```cpp
Ref<Segmented> mode;
mode = segmented(in, {.label = "Mode", .choices = modes, .on_change = [&](int to) {
    if (!engine.set_mode(to)) {
        mode->choose(engine.mode());            // Right here, or whenever the engine answers
    }
}});
```

What the kit promises, for every component and every callback that reports a change:

- **A setter may be called inside of the component's own callback.** It tells nobody a second time, and what is drawn after that, and what others are offered, is what was set.
- **At once or later is the same.** The app may say the old value or one that neither had said. Until it says something, what the hand chose is so.
- **While a finger is down, its value shows**, also after a no. Once it is up, what the app said last counts, unless it was told of something newer since: so say no to each `on_change` that you don't want. A dial, a press, a key and others have no such time. With them it is so at once.
- **What the app answers is its own.** `on_done` isn't called for it when the focus goes elsewhere, nor after a whole value that others gave. Enter does call it, as somebody means what is there. Where one act has two callbacks, as a time with seconds has, the second one has what the hand chose, too.
- **Others that asked for it get `Result::Done`**, as the app was told. What came of it they see in the value.
- What comes back is the one that it was: a stop of a gradient has its old id, and a note its place among the selected ones.

| To say it with | |
| --- | --- |
| `choose()` | What has choices, and a wheel. -1 is none |
| `set_value()`, `set_on()`, `set()` | A value, a switch, and what has several numbers. `set_unknown()` if nobody knows it |
| `hold_value()` | A field. It also takes back a text that won't do, which `set_value()` refuses. `clear()` for none |
| `show()`, `set_open()`, `select()`, `pick()` | A page or a point, a row of a tree, notes, cards |
| `set_mark()`, `set_tempo()`, `set_fader()` and the like | One part of several: see the component |

An app that sends all of its state after each change does this without a thought. One that sends it only when something is another in its own state has to say it here, as nothing is another there. A drawer is gone once somebody went somewhere, so there is nothing to say no with.

`test/says_no.hpp` tries it: every component that a hand can change, by all that a hand, a dial, a keyboard and others can do, with an app that says no at once, one that says it later, and one that says something else.

### Pages

When the app shows another page in the same stage, it says so before it builds it:

```cpp
lv_obj_clean(screen);
stage->new_page();              // What was meant for the old page doesn't reach the new one
build_network_page(screen);
```

Each page, and each dialog or sheet over it, has a key: `stage->registry().key()`, and in the document. An operation can say which
one it was made for, and is refused with `Result::StaleContext` if another one is offered by now:
`all.operate("delete", {.key = seen})`. A stage that is never told gives a new key once nothing of the old page is left.

## Skins and themes

A theme has three parts that don't know each other, and text rules:

| | |
| --- | --- |
| `Skin` | Colours by role, corners, strokes, how boxes, tracks and states are drawn, density, motion |
| `Metrics` | The size and shape of the screen, touch or not, animation or not, and the room the system needs for itself |
| `Fonts` | Four sizes of yours: small, text, title and large numbers |

`stage->set_skin(paper())` changes everything on the screen, without building it again. To write a skin, copy one and
change it:

```cpp
Skin mine = graphite();
mine.name = "Mine";
mine.colors.primary = {0xFF6B00, 0x000000};      // A colour, and what is written on it
mine.surface = Surface::Hairline;
mine.control_round = 40;                         // Percent of a pill
stage->set_skin(mine);
```

Or write a few lines of JSON, and let the kit work out the rest, at run time too:

```cpp
#include "arxenal/seed.hpp"
const LoadedSkins mine = load_skins(text);       // A seed, or what arxenal-skin made of one. It has the skin's name, so keep it
if (mine) { stage->set_skin(mine.for_dark(true)->skin()); }
```

`desktop/skin` has `arxenal-skin`, which makes skins for the kit on all platforms and says what can't be read:
[its README](desktop/skin/README.md).

Text always has a contrast of at least 4.5: if two colours are too close, it is moved toward black or white. Test
`hard_to_read(mine)`, which names the first pair that needed it. `Ink` has one bit per pixel and no motion, for small
OLEDs and electronic paper:

## Semantics

Components describe themselves as plain data, and can be used through it. This is what lets a remote control, a voice or
a test use an app that knows nothing about them:

```cpp
Registry &all = stage->registry();
for (const Affordance &one : all.list()) { log(one.id, one.label); }
all.operate("brightness", {.op = Op::Nudge, .delta = 2});
all.operate("theme", {.op = Op::Invoke, .option = "sand"});
all.operate("lights", {.op = Op::Flip, .on = true});       // A flip always says which way
all.on_change([] { send(to_json(stage->registry(), {.app = "lamp"})); });
```

| Component | Is |
| --- | --- |
| Button, previous and next, a dialog's buttons | an action |
| Switch, checkbox, chip, accordion, row with a switch, play | a toggle |
| Slider, fader, dial, number, rating | a range. Range slider, time and colour picker are two, or more |
| Lit pad, and each of a grid | a toggle that says whether it is held, and a range |
| Segmented control, radio group, tabs, bottom bar, drawer, wheel | a choice: all there are, up to 256, and which one is set. A wheel with more is a list |
| List, carousel, breadcrumb, keypad, keyboard, calendar, swatches | a list |
| Fields for [addresses](#addresses-and-networks), [colours](#colour) and [text](#text-and-codes), colour well | an action with what is in them in its label, which also takes a text. A password only says whether there is one |
| Select, menu, combo box | an action with `choose_from`, the list its option comes from |
| Charts, log | a list of what they show. Going to an item goes there |
| Tree | a list of what can be picked, and a toggle for each that opens |
| Transfer list | two lists. Selecting an item moves it to the other |
| Hold, slide, read first | an action that only `Op::Confirm` does |
| What [sensors](#what-sensors-say) say | nothing, but for what they can be told: a button such as `<id>-zero`, or the pressure at sea level as a range |
| Reading | a reading: a number, a text or nothing, and a unit. Nobody can do anything with it |
| Weekdays | a toggle for each day |
| Date on wheels | an action with the date in its label, which also takes one, and a choice for each wheel, or a list where there are more than 256 |
| Pad | two ranges |
| List in an order | a list, and two actions that move the item in `option` |
| Envelope, waveform | a range for each stage, or for each mark |
| Keys | a range for the octave, and nothing else: notes aren't played this way |
| Step sequencer | a toggle for each step, a range if it has an amount, and one for how many are played |
| Piano roll | a list of the notes, three ranges for each, and two actions, one to add and one to remove. With `tools` actions that name notes in place of the ranges |
| Clips | a toggle for each clip, on while it plays, records or waits for that, and an action for each scene |
| Channel strip | two ranges and three toggles, each with an id of its own |
| Transport | actions, toggles, and ranges for the tempo and the ends of the loop |
| Scale of notes | an action that takes both at once, and two choices |
| Notes that fall on keys | nothing |
| Keys that bend | a range for the octave, and nothing else |
| Puck for two things | two ranges, and for each axis an action with the list it takes its option from |
| Surface | a choice for its mode. A list of its pads and which are lit, or a range for each fader. Nobody else can touch it |
| Playing card, pile | an action, if it can be pressed |
| Hand of cards | a list. With `picks` also an action that puts one back |

- Ids come from labels, or are given. They stay the same as long as the component exists. No two on a stage are the same: the second
  `go` is `go-2`, also if the first is what a component adds for its parts. Rows and choices with the same label are `intro` and `intro-2`.
  `back` is taken: a button called Back is `back-2`.
- A component is the same one while its words change, and keeps its id: `set_label()`, or another title for an alert. One that is made anew is another one. If it says something to agree to, give it another text with `set_text()`, or make another
  `read_first`: both give its context another key, so what was meant for the old text is stale.
- What a dialog covers isn't offered. `back` closes what is open, also while a value in it is held, and answers `Done` only if something was left. It isn't offered for a dialog with
  `.can_leave = false`, and refused.
- What can't be done now, such as pressing a button that is disabled or loading, gets `Result::NoEffect`. `.disabled = true, .why_disabled = "The lid is open"` says why, and
  `Affordance::why_disabled` has it. Without a reason of its own it has that of what it is in.
- **One part of what is several controls together can be disabled** while the others can be used: `.disabled_parts = {{"tempo", "Follows the clock"}}`, or `set_disabled_parts()`. It is drawn dim, the dial passes it by, and others see why. The app can still change it. Which names a component has is in the catalogue, in `shown_as.json`; an envelope also has `attack-level` and `attack-curve`, and an `xy_field` the ids of its targets.

- **What is in something disabled is disabled with it**, such as all of a card, and for the same reason if it has none of its own. Once the card can be used again so can what is in it, but for what is disabled by itself. `enabled()` and `why_disabled()` say what is so in the end. A reading stays as it is: it is as true in there.
- **What makes no sense is refused and changes nothing**: a number that isn't one, `"false"` for a switch, a choice that isn't there, a flip without `on`. This is where data from outside comes in, so
  `Operation::delta` and `index` can be made from any number, and know whether it was a whole one.
- **An id has at most 64 letters.** One that is made of several and would be longer keeps its first 55, and ends with eight digits for all of it, so that two stay two: `fitted_id()`.
- **What has no label is called by what it is**: Button, Switch, Value or Choices, in the app's language. Better give it one, with `name()` if nothing is to be drawn.
- **What belongs together says so**: `Affordance::together` is the id of the component that has several, such as the stages of one envelope or the pads of a grid. It isn't `group`, which is a section of a page.
- **A page has sections** only in the document, and only the app knows them: `JsonOptions::groups`. The document has `groups` then, and each control its `group` and its bare name, as a device looks at one section at a time. In the registry and on the page it is "Filter, Cutoff" as before. A section of which nothing is there is left out, and what is in none belongs to all.

```cpp
to_json(stage->registry(), {.app = "synth", .groups = {{"filter", "Filter", {{"cutoff", "Cutoff"}, {"filter-envelope-attack", "Attack"}}}}});
```

- **What it is put back to**: `.reset_to = true` for a switch, a checkbox and a chip, or the id of a choice, and `default_value` for a range. `reset()` does it, and others get it as `default`. `.passing = true` says that a value is of the moment, such as how far a song is.
- A list stays with its row when others come or go: call `set_count()`. If the row is gone, its context gets another key. The same goes for the choices of a segmented control,
  a radio group, tabs and a select (`set_choices()`), a wheel and a radial menu (`set_items()`) and swatches (`set_colors()`). What is chosen stays as well, and isn't any more if it is gone.
- `operate()` gives an `Answer`: a `Result`, and after a nudge or a set also where that led. `answer.at` is the step of a range with a scale, and `answer.mark` the mark that it is on.
- `select` without an option takes what is focused, and is `Result::UnknownOption` if nothing is. A nudge that changes nothing is `Result::NoEffect`, also one all the way around.
- `json.hpp` writes the registry as one of xlinx's affordance documents. Nothing else in the kit needs it. It can also
  mark which items are chosen (`JsonOptions::chosen`), and say why something is disabled and what fields say about themselves (`JsonOptions::more`). Both are off until xlinx's schema describes them.

### Forms

Everything with a value, not only fields, can say what a form knows about it: `.changed = true` puts a dot at it, not sent yet, and `.now = "55%"` says what it is elsewhere by now.
`set_changed()` and `set_now()` change them. The kit doesn't find out by itself, and others get both.

### Who has only a click

A screen reader, a voice and a switch say that something was clicked, and not for how long. `stage->click(component, stop)` is for them. For most it is what a tap is. [Hold](#hold-to-confirm) and [slide to confirm](#slide-to-confirm) ask: a button below says "Confirm: Erase" and has the focus, and a click on that is the yes. No
time takes it away. Going elsewhere does, and so does whatever covers or disables it.

### Waiting to be assigned

Everything that can be used can wait for a control somewhere else, such as a dial that sends MIDI: `.learning = true`, or `set_learning(true)`. It has a frame of short lines then, others see it, and it can be used as before. The app hears what the person moved, and says so: `cutoff->assign("CC 74")` ends it. No time does.

### Other languages

All words that the kit says itself are in `words.cpp`, in English, and `set_words()` gives others. Say it before anything is made. `count` is there for words with a number, as some languages have several plurals:

```cpp
set_words([](const std::string &id, const std::string &count) -> std::string {
    if (id == "addresses") { return count == "1" ? "{n} Adresse" : "{n} Adressen"; }
    return id == "back" ? "Zur\u00fcck" : "";                       // Empty: the English ones
});
```

`all_words()` has all of them, with where each is said, and so has `../catalogue/cases/words.json`. No id is made from them, so an app is used in the same way in any language. Why a value won't
do has words of its own: `set_reason_words()`, [below](#addresses-and-networks).

### A component of your own

What isn't in the kit can be made from `Component`, which has nothing that only the kit may use. Then the dial goes through it, a finger finds its places, others have it, and it can be disabled, hidden and in a form as all can. [`test/own_component.hpp`](test/own_component.hpp) is one in 90 lines: the steps of a pattern. This is what it has
to do:

| | |
| --- | --- |
| **Be made** by `make<T>()`, or by `make_with<T>()` if its options have `disabled`, `why_disabled` and `hidden`, and maybe `changed` and `now`. Never by `new` | The constructor hands an id (or none) and a label to `Component`, and calls `set_touchable(true)` if it wants fingers |
| `stops()`, `stop_box()`, `activate()` | How many places the dial has on it, where each is, and what a press there does. A tap comes to `activate()` as well |
| `holds()`, `turned()`, `next_part()` | Only if a press keeps the dial on it. `lets_go_by_itself()` should be false: new things don't go by time |
| `can_use()`, `off()`, `parts_changed()`, `paint_part()` | Only if it has parts that can be disabled one by one: `disabled_parts` in its options is taken care of. Whether anything at a stop can be changed, and how one that can't is drawn |
| `part_is_off()`, `part_mark()` | The same: whether a part that a finger has can't be changed any more, by its number for `finger_has()`, and where the mark of a part lies, for `marked_part` |
| `heard_name()`, `written_name()`, `letter_for()`, `parts_renamed()` | Only if its parts have names, with `part_names` in its options: what others hear for one, what is written, and the letter that stands for it. The last is called when these, or its label, are others |
| `come_to()`, `gone_from()`, `enter_key()` | Only if it says when a person is done with it. `Begun` remembers what was there when they came |
| `is_drawn()` | Only if there is room in it that isn't its own: with `let_through(true)` a finger there is for what is behind |
| `finger_has()`, `waits()`, `outdated()` | Only if a finger drags a value: say that it has a part before each value that it sets, ask whether what the app says of it has to wait, and say `outdated()` before the app is told |
| `held_down()`, `pushed()`, `turns_while_down()` | Only if it matters that the dial is down |
| `describe()`, `perform()` | What it is to others: start with `about(kind)`. And what they can do: a `Result` for each operation, where what makes no sense is `BadArguments` and changes nothing. The registry has checked before that it is there, enabled, and that numbers are numbers |
| `id_endings()` | What it adds to its id for its parts, so that nobody else gets these ids |
| `measure()`, `paint()` | How large it is for a width, and what it looks like, by `theme()`, `behind()` and the looks in `paint.hpp`. Draw no focus mark: the stage does |
| `invalidate()`, `resize()`, `changed()`, `call()` | After a value changed, in this order: draw it, measure it anew if it needs that, tell the registry, and call back. `call()` comes last, as it may delete anything, this too. What is gone tells nobody, and can still be asked: its `obj()` is nullptr |
| `take_dial()`, `has_dial()` | For a finger: brings the dial to one of its places, and says whether it is there. If not, do nothing: what let go before may have covered, disabled or deleted this |
| `touch()` | Gets `Cancel` when a drag ends without having been finished, also because something covered it: go back to how it was |
| `relabeled()` | `set_label()` was called: for one that keeps its label in a place of its own, or draws it only if it was made with one |
| `reads()` | What it says to who doesn't see it, if it only shows something |

If places can come and go, call `stage()->rearranged()`, so that the dial stays on what it was on. What the kit on other platforms has to offer for the same is in [the catalogue](../catalogue/README.md#a-component-of-an-apps-own).

## An agent's surfaces

An agent can describe a screen as data, in messages of [A2UI](https://a2ui.org) 1.0, and `a2ui.hpp` shows it with the kit's components. **What is done with a message is in [`../catalogue/a2ui/README.md`](../catalogue/a2ui/README.md)**, and is the same on every platform; here is only what is so in C++. `arxenal.hpp` leaves it out, so an app that doesn't include it has nothing of it.

There is no network in it. The app hands in what came, and sends what it is given, both as JSON:

```cpp
#include "arxenal/a2ui.hpp"

static std::unique_ptr<a2ui::Renderer> agent;
static std::unique_ptr<a2ui::View> view;

static void open_agent(lv_obj_t *screen, const Theme &theme)
{
    a2ui::App app;
    app.send = [](const std::string &message, const std::string &data) { socket_send(message, data); };   // `data` goes beside it, or is empty
    app.now = [] { return utc_milliseconds(); };                    // Only for the timestamp of an action
    app.open_url = [](const std::string &address) { show_as_qr_code(address); };
    agent = std::make_unique<a2ui::Renderer>(std::move(app));
    view = std::make_unique<a2ui::View>(*agent, "main", screen, theme);
}
static void came(const std::string &message) { agent->receive(message); }       // In LVGL's thread
static void turn(int steps) { if (Stage *stage = view->stage()) { stage->turn(steps); } }
```

- **`Renderer`** keeps the surfaces of one agent. Tell the agent `Renderer::capabilities()`. A second agent gets a second one, so that neither's data goes along to the other.
- **`View`** draws one surface, by its id, on a stage of its own that is as large as the theme says, inside of any object. Until the agent makes that surface there is nothing, and `stage()` is nullptr. One that is deleted and made again is another stage, so ask for it each time. It goes with the object that it is in, or when the app deletes it.
- **A small screen has room for one.** The renderer keeps them all, and only what has a view costs components. `on_change()` says that something changed and `surfaces()` which there are. The app says which one is there, and **whose it is, outside of it**: an agent can write whatever it likes on its own.
- **Pictures**: `allows_picture` says which addresses may be loaded. Without it none is but those in a message, as an address can have in it what somebody typed. `picture` gives the LVGL image for one, also for `data:image/png;base64,…`, as the kit decodes nothing itself. While it gives nullptr the initials are there; `pictures_changed()` once it has it.
- A component stays the same one while its options change: the caret, the place in a list and the focus stay. What a component can't change without being made anew is made anew in its place, and the dial stays on it. A dialog whose words change is another dialog, with another key.
- `shown()` is what is on a surface as JSON, for a log or a test.

The [gallery](desktop/README.md) has a page that shows the messages in a file.

**An agent may mean harm, and may never stop.** So everything has an end, `a2ui::Limits`. These are lower than what the contract has for a browser, and an app can say others:

| | Here | Contract | Why |
| --- | --- | --- | --- |
| `surfaces` | 4 | 16 | One is on the screen. The others are for going back to |
| `components`, `drawn` | 200 | 1000 | One that is drawn takes about 2 KB with its LVGL object, and each change goes through all of them |
| `depth` | 10 | 50 | Of components in each other, and of calls. Each takes about 0.7 KB of stack to work out, and as much to draw |
| `items` | 200 | 1000 | Of a list, a chart or a log. Each is asked for its id |
| `text` | 2000 | 10000 | Letters of one text. The kit measures all of them |
| `values` | 4000 | 20000 | In the data of a surface. Each takes 64 bytes on a chip, and what is longer than 15 letters more |
| `message_depth`, `message_values` | 24, 8000 | 100, 100000 | Looked at before anything is made of a message |
| `index` | 1000 | 10000 | A place far down a list makes all those before it |
| `errors` | 10 | 20 | |
| `matched` | 1000 | 4096 | Letters that a pattern is looked for in. `pattern` is 256, as there |
| `patterns_work` | 2 million | 2 million | For all patterns together. The 5000 steps and the million of one are as there, too, and no option |
| `message_bytes`, `surface_bytes` | 64 KB, 192 KB | none | **Only here**: 4000 values say nothing about how long each is. The words for these two aren't in the contract either: "A message can't have more than 65536 bytes." |

What is remembered for as long as a surface is there has an end, too: with more than 64 places that a secret was in, or that somebody typed into, all of the data counts as that, and the numbers of lists that are forgotten are never given again.

**What it takes.** A surface with 13 components and a message of 2 KB takes 31 KB on a 64-bit computer, and there another 22 KB for the components that are drawn. On a chip the same data is about three quarters of that, by the sizes of what it is made of: this wasn't measured on one. In flash the renderer takes 178 KB, 57 KB of which are the names of all components and options. **With a view every component of the kit is in the program**, as an agent can name any: 1186 KB all together, against 28 KB for a stage with an empty page (GCC 15 for the ESP32-P4, optimized for size, without LVGL and the C++ library). Give the task that LVGL runs in 20 KB of stack.

**What is otherwise here** than on the web, and why:

- **English only** for dates, numbers and plurals, as there is no system that knows others. `words.cpp` can say the kit's own words in any language, but not those of `renderer.json`.
- An id may have letters of any alphabet, without looking up whether each may begin or go on with a name.
- A message that isn't JSON, or that has a name in it twice, is `not_an_object`.
- A picker for a colour that the agent gave no `saturation` or `alpha` keeps to hue and light after somebody used it. By the cases it gets two more ranges then.
- What a secret was isn't overwritten in memory once it is in the data of a surface: that is ordinary text there.

**Three files are written, and not by hand**: `src/a2ui_table.cpp`, `a2ui_words.hpp` and `a2ui_making.cpp` come out of `components.json`, `renderer.json` and the headers, by `./test/run.sh a2ui`. Run it after every change of a component: `run.sh check` fails otherwise. So a new option is there for an agent as well, and what can change without making a component anew goes by its `set_…()`.

## Size

The kit is compiled with the app, and only what the app uses stays in it. A stage with an empty page adds 25.5 KB.
The number at each component below is what the first one adds to that. All of them together with that page are
172.1 KB. That total is from before the components for addresses, colours and text were added, and doesn't count them. None of the numbers was measured again since the stage got its new rules and fields their reasons, so all are somewhat more now. The
numbers are for a RISC-V chip (ESP32-P4), optimized for size.

## Adding it to a project

It needs LVGL 9 (it is tested with 9.5.0, and `core.cpp` includes `lvgl_private.h` for the times of inputs) and C++17, not exceptions or RTTI. The examples use C++20's designated initializers. An
app includes `arxenal/arxenal.hpp`, whatever this directory is called. `net.hpp`,
`colour_math.hpp`, `decks.hpp`, `fingers.hpp`, `music.hpp`, `letters.hpp`, `dates.hpp`, `clocks.hpp`, `series.hpp`, `units.hpp`, `ranges.hpp`, `air.hpp`, `motion.hpp`, `places.hpp`, `qr.hpp`, `reasons.hpp`, `numbers.hpp` and `words.hpp`, each with its file in `src`, need nothing but the standard library. `gradient.hpp` also needs `colour_math.hpp`, `measures.hpp` needs `units.hpp`, `ranges.hpp` needs that and `series.hpp`, and `waves.hpp` needs `ranges.hpp`.

**ESP-IDF.** Copy this directory into `components/` of the project, and call it `arxenal`: a component called `lvgl` would take
the place of LVGL itself. LVGL comes from the component registry (`idf.py add-dependency "lvgl/lvgl==9.5.0"`). A component
that uses it has `REQUIRES arxenal`.

**CMake, on a computer or for another board.** The project needs a target called `lvgl`. LVGL's own `CMakeLists.txt` makes one:

```cmake
add_subdirectory(lvgl)                  # LVGL, with your lv_conf.h
add_subdirectory(kit/lvgl arxenal)      # This directory
target_link_libraries(app PRIVATE arxenal)
```

`desktop/` is a whole program made this way, with a window from SDL. `cmake/lvgl.cmake` has how it and the tests fetch LVGL.

```cpp
const Fonts fonts(&lv_font_montserrat_20, &lv_font_montserrat_26, &lv_font_montserrat_34);
stage = Stage::create(lv_screen_active(), {ink(), Metrics::of(128, 64, false), fonts, {}});
```

`Metrics` has everything about the hardware, and can be changed before use: `input = Input::DialOnly` makes controls as
small as is readable, and `animate = false` stops all motion. Call `stage->turn()` and `stage->press()` from the
encoder. Like LVGL, the kit is for one thread.

### What the kit needs of its platform

**Stack.** On a Mac, built for size, the deepest is 8.7 KB: LVGL's own renderer, drawing a row with an icon and a switch. Making a component takes up to 7.9 KB (`mixer_strip`), a turn or a press up to 4.1 KB, and writing the document up to 5.7 KB; callbacks of the app come on top of that. An app on an ESP32-P4 measured about 9.5 KB at
its deepest. So give the task that LVGL runs in 16 KB. Reading a skin or a seed takes less than 4 KB of its own whatever is in the file: more than 32 things within each other are refused, with words. A [surface of an agent](#an-agents-surfaces) goes deeper: 20 KB. `./test/run.sh stack` measures it, and is a hint only, as each compiler makes other frames. Words, reasons, icons and the tables of the kit are constants in the memory of the program, and nothing of them is built when it is first used: `test/stack` holds it to that.

These are all functions that it calls and that aren't its own or LVGL's. `./test/run.sh needs` writes this from the built library, compiled with Clang for a Mac. Another compiler puts a few others in their place, such as what `std::string` is made of in its own library, and a small C++ runtime has to
export them. New code of the kit adds none without a reason: no `std::unordered_map`, and nothing that throws. Nothing is printed with a format that small C libraries leave out, such as `%lld`.

<!-- needs: run.sh needs -->
- **Mathematics:** `acos`, `asinf`, `atan2`, `atan2f`, `cos`, `cosf`, `fmodf`, `hypot`, `hypotf`, `log`, `log10`, `log10f`, `pow`, `sin`, `sinf`
- **The C library:** `abort`, `atoi`, `memchr`, `memcmp`, `memcpy`, `memmove`, `memset`, `snprintf`, `strlen`, `strtod`, `strtof`, `wmemchr`
- **The C++ library:** `operator delete(void*)`, `operator new(unsigned long)`, `operator new(unsigned long, std::nothrow_t const&)`, `std::__libcpp_verbose_abort`, `std::__shared_weak_count::__get_deleter`, `std::__shared_weak_count::__release_weak`, `std::__shared_weak_count::~__shared_weak_count`, `std::nothrow`, `std::operator+(char const*, std::string const&)`, `std::stoi`, `std::stoul`, `std::string::append`, `std::string::assign`, `std::string::basic_string`, `std::string::compare`, `std::string::erase`, `std::string::find`, `std::string::insert`, `std::string::operator=(std::string const&)`, `std::string::push_back`, `std::string::replace`, `std::string::reserve`, `std::string::resize`, `std::string::~basic_string`, `std::to_string`
- **What a C++ compiler brings itself:** `__cxa_atexit`, `__cxa_guard_acquire`, `__cxa_guard_release`, `__cxa_pure_virtual`, `__dso_handle`, `__stack_chk_fail`, `__stack_chk_guard`
<!-- /needs -->

LVGL, and the font of the tests and pictures, have licences of their own: [THIRD_PARTY.md](THIRD_PARTY.md).

## Tests

`./test/run.sh` builds LVGL and the kit for this computer with sanitizers, and uses the components on a pretend device: a
display, a finger, a dial and a clock that only moves when told. It needs a C++20 compiler, CMake and Ninja. The first run
downloads LVGL. `LVGL=/some/path ./test/run.sh` uses a copy that is there. The head of the script says what else it does.

`./test/run.sh catalogue` writes what `../catalogue` has from this code: sizes, icons, colours, pages, and the cases that the kit on other
platforms is held to. While there is a `../catalogue/next`, it writes the next round there. `./test/run.sh check` writes nothing, and fails if what is there is something else.

All [examples](test/specimens.hpp) are whole on a round screen of 466 pixels, and a test holds them to that.

`test/fuzz.cpp` is all examples with callbacks that do what an app may do at any moment, by a seed: open a dialog, close what is open, clear or delete the screen, put another callback in their own place, disable, hide or remove what calls them. Hands turn, press, tap, drag and type meanwhile, and others send nonsense. The tests have a few thousand
steps of that under the sanitizers, and `./test/run.sh fuzz 1000` as many as you like. `test/test_secrets.cpp` looks through every piece of memory that is given back for a password that is still in it.

`test/test_a2ui.cpp` holds [an agent's surfaces](#an-agents-surfaces) to all of `../catalogue/a2ui/cases`, says every page of the catalogue as an agent would, and sends messages that nobody would write. After each of them a view that followed all along has to offer the same as a new one. So does each component after every option of it was taken away and put back, each list emptied, each number, switch and choice set to another, also those that nobody had said, and everything done that others can do. There every pixel has to be the same, too. That and [an app that says no](#an-app-that-says-no) take long, so `run.sh` has up to eight do them at once: `test_a2ui <font> <catalogue> --set [<part> <parts>]`. `ARXENAL_A2UI_SET=slider` does one component alone, `ARXENAL_A2UI_TRY` one of its tries, and with `ARXENAL_A2UI_LOOK=<directory>` both pictures are written there when they differ. `ARXENAL_A2UI_SEEDS=5000` sends more, and `ARXENAL_A2UI_CASES` names another file of cases. `test_a2ui <font> --record <file>` writes what comes of the steps in a file, for a person to read before it is a case.

Everything is built twice, with `-ffp-contract=on` and `off`: whether a compiler joins a multiplication and an addition mustn't change what the kit says.

## Not there

Everything runs from left to right, on every platform: rows, sliders, addresses, times and charts are never mirrored. Only words follow their script, where the platform can, and LVGL's bidirectional text isn't used. The keyboard has the letters, numbers and signs of ASCII: an é or an
emoji can be in a text, and be deleted, but not typed. Nothing is marked or copied, and a text has one line. A chart has one series of values. **LVGL has one finger and no pressure**, so one finger plays one key here, and nothing is ever pressed harder: see [below](#several-fingers-and-how-hard). Text doesn't move by itself to show what is too long for
its place: it is cut, or goes on in another line.

## Components

### Buttons and switches

`controls.hpp`

#### Button

5.1 KB. `Variant` Solid, Soft, Outline or Ghost, `Tone` Primary, Neutral, Success, Warning or Danger, `Size` Small, Medium or Large. `.loading = true` or `set_loading(true)` shows that it is busy. Then a press does nothing, however it comes, and the dial stays on it.

```cpp
button(in, {.label = "Save", .icon = &icons::check, .on_press = [] { save(); }});
button(in, {.label = "Delete", .variant = Variant::Outline, .tone = Tone::Danger, .size = Size::Small});
```

#### Icon button

5.5 KB. The label isn't drawn. It is for others: see [Semantics](#semantics).

```cpp
icon_button(in, icons::heart, "Like", [] { like(); });
```

#### Segmented control

8.3 KB. A choice is an id (made from the label if empty), a label and an icon.

```cpp
segmented(in, {.label = "Period", .choices = {{"", "Day"}, {"", "Week"}}, .on_change = [](int i) { show(i); }});
```

**Will it fit?** Ask before you make one. It is asked with the theme of the stage, goes by what the control itself is laid out by, and makes nothing:

```cpp
const SegmentedOptions options = {.label = "Period", .choices = choices};
const int count = static_cast<int>(choices.size());
if (count <= Segmented::MOST && Segmented::fits(options, stage->theme(), 354)) {       // 0 is as wide as a column
    segmented(in, options);
} else {
    row(in, {.label = "Period", .value = choices[now].label, .on_press = [] { open(); }});      // All of it can be read, and a press opens the choices
}
```

`Radio`, `Tabs`, `Wheel` and `BottomBar` have the same. For a radio, `height` can be given as well, for one that has to be seen as a whole. Tabs that don't fit move sideways, and are whole all the same. A wheel takes any number, and only a name that is wider than all of it doesn't fit. `MOST` is 7 for a segmented control and a bottom bar: of so many each is still as wide as a finger needs on a round screen of 240 pixels.

#### Switch

4.7 KB

```cpp
toggle(in, {.label = "Wi-Fi", .on = true, .width = FILL, .on_change = [](bool on) { set(on); }});
```

#### Checkbox

5.7 KB

```cpp
checkbox(in, {.label = "Remember me"});
```

#### Radio group

4.8 KB

```cpp
radio(in, {.label = "Units", .choices = {{"", "Metric"}, {"", "Imperial"}}});
```

#### Chip

5.9 KB

```cpp
chip(in, {.label = "Vegan", .icon = &icons::check});
```

### Values

`values.hpp`

#### Slider

9.0 KB

```cpp
const auto volume = slider(in, {.label = "Volume", .value = 40, .step = 5, .unit = "%"});
volume->set_value(60);         // Doesn't call on_change
```

#### Fader

A slider that stands, for a row of levels. `length` is that of its way, and `ruler` puts numbers beside it. What is lit begins at the lowest value, so silence isn't.

```cpp
lv_obj_t *mixer = in_a_row(in);
fader(mixer, {.label = "Volume", .value = -12, .unit = "dB", .ruler = true, .on_change = [](float db) { gain(db); },
              .marks = {{0, "0 dB"}}, .scale = {{0, -60}, {0.2, -30}, {0.55, -10}, {0.8, 0}, {1, 6}}});
fader(mixer, {.label = "Pan", .min = -50, .max = 50, .fill = FillFrom::None, .marks = {{0, "Mid"}}});
```

#### Marks and scales

Slider, fader, dial and number have these. `ranges.hpp` has the arithmetic, which needs no LVGL.

- **`marks`** are values that matter, with a word if you like. They are drawn, others get them, and the dial stops on them: one more step in the same direction goes on. No time is in that. What others send goes over them, and their answer says when it ended on one.
- **`scale`** is for what even steps don't fit: `ScaleKind::Log` for a frequency or a length of time, or points for a level. Then there are `steps`, 200 if you don't say it, and `at()` is the one that it is on. Its value is that of this step, in Hz and not in percent. A value that somebody sets or sends is taken as it is, also between two steps: `at()` is the nearest one then, and a turn goes on from there. A step with a mark has the very value of that. What is written is as exact as it takes to tell it from the next step: 20.7 Hz, but 8148 Hz. `../catalogue/cases/scales.json` has
  which step is which value, and [the catalogue's README](../catalogue/README.md#ranges-with-a-scale-and-casesscalesjson) says how other programs use it.
- **`says`** writes words in place of the number, as data or by a function. With **`only_says`** the number means nothing to a person, as it is only a place, and nothing is written for a value that has no words yet. What has several numbers has words for each, and those are always so: `time_says` and `level_says` of a stage of an envelope, `low_says` and `high_says`, `says` of a target, `level_says`, `pan_says`, `tempo_says` and `amount_says`. There is a `set_…()` for each, and it doesn't matter whether the value or its words come first.
- **`fill`** and `fill_from` say where what is lit begins, on all but the number.
- **`default_value`** is what `reset()` brings back, and others see it.

```cpp
slider(in, {.label = "Cutoff", .value = 1000, .min = 20, .max = 20000, .unit = "Hz", .marks = {{1000, "1k"}}, .scale = ScaleKind::Log, .default_value = 1000});
dial(in, {.label = "Shape", .max = 2, .says = {{0, "Sine"}, {1, "Saw"}, {2, "Square"}}});
```

#### Springs, and faders without a motor

Fader and dial have both. `.sprung = true` goes back to `default_value`, or else to 0, when a hand lets go of it: a pitch wheel. That is a finger that lifts, a press, `back()`, or that it can't be used any more. What others set stays, as nobody hears when their hand lets go.

It goes back to exactly that, also where no step is.

`pickup` is for a control in the hand that can't be moved for it, after other values were recalled. Tell it where that stands each time it moves, with `control_at()`. **`takes_hold` says from when on the value follows it**, and `on_change` is called:

| | |
| --- | --- |
| `TakesHold::Pickup` | Once it reaches the value or goes past it. Until then it is drawn hollow, with an arrow to where it has to go, and moving it changes nothing. This is what you get if you say nothing |
| `TakesHold::Jump` | At once, and the value goes to where it is |
| `TakesHold::Scaled` | At once, and the value doesn't jump: it goes by a share of the way that is left on that side. Once the control was at an end the two are together |

At once means that a hand has moved it 0.02 of its way from where it was when it last held nothing. The first place that you say may be what the hardware says by itself, and a control at rest trembles. While it has to reach the value that place goes along with it, so another `set_takes_hold()` counts from then on. No time is in any of this. What is disabled, hidden or covered, by itself or with what it is in, isn't changed, and
the control has to take hold again after that. A value between two steps counts as its nearest one: a control that comes to that has the value, leaves it as it is, and calls nobody. A channel strip has the same for its level. `ranges.hpp` has it as `Pickup`, without LVGL.

A finger drags the hollow cap, and `on_control` says where it left that if it let go too early. Where there is no hollow cap a finger drags the value. Which of the two it is is settled when it comes down, and stays so until it lifts. `set_value(value, control)` is for both at once: the control begins there, and didn't go past the value.

```cpp
fader(in, {.label = "Bend", .min = -2, .max = 2, .step = 0.01f, .fill = FillFrom::Zero, .sprung = true, .on_change = [](float by) { bend(by); }});
const auto volume = fader(in, {.label = "Volume", .value = 70, .on_change = [](float value) { level(value); }});
volume->control_at(25);        // Too low: move it up. At 70 it takes over
volume->set_takes_hold(TakesHold::Scaled);
volume->control_at(50);        // 80: a third of the way that was left to it, and of the way that was left to the value
```

**`.must_reach = true` says that a jump would do harm**, as with a heater. Then a control has to reach the value whatever `takes_hold` says, and others get it as `takes_hold: "pickup"`, so an engine asks the same of the controls that it knows. A slider, a dial, a number, a stepper and a channel strip have it, too. There is no word for less care.

**A value that nobody knows** is none: `.value = {}` or `set_unknown()`, for a fader, a dial, a slider, a number, a stepper and the level of a channel strip, and `.on = {}` for a switch. It shows as `--`, without a cap and with nothing lit, and `known()` is false. It can be set, by a finger, by others and by `reset()`, but not turned, as nothing says what one step more would be. For the same reason a plus and a minus do nothing, nor does a press on such a switch: a flip that says which way does. A control in the hand takes hold at once then, whatever `takes_hold` says, as there is nothing to reach.

#### Range slider

6.0 KB. A press holds the lower end, the next one the upper end.

```cpp
range_slider(in, {.label = "Comfort", .low = 19, .high = 23, .min = 10, .max = 30});
```

An app that knows only places says the words for each end, and either can be disabled for itself, as a part of all that has several:

```cpp
range_slider(in, {.label = "Band", .low = 40, .high = 120, .max = 200, .low_says = {{40, "80 Hz"}}, .high_says = {{120, "3.6 kHz"}}, .disabled_parts = {{"low", "Fixed"}}});
```

#### Arc dial

10.3 KB. As large as the screen allows, unless it gets a `size`.

```cpp
dial(in, {.label = "Heating", .value = 21, .min = 5, .max = 30, .step = 0.5, .unit = "\xC2\xB0"});
```

`.endless = true` makes it a knob in a ring. The ring shows the value, whoever changes it, and the knob only turns with the hand: `place()`. A finger that is put on it changes nothing, and turns it from there.

```cpp
dial(in, {.label = "Drive", .value = 35, .size = 160, .endless = true, .on_change = [](float value) { drive(value); }});
```

#### Number

8.3 KB

```cpp
number(in, {.label = "Servings", .value = 4, .min = 1, .max = 12});
```

#### Rating

6.1 KB

```cpp
rating(in, {.label = "Your rating", .value = 3, .on_change = [](int stars) { rate(stars); }});
```

#### Lit pad

`cells.hpp`, as the next. Off or on, and an amount from 0 to 1, or from -1 with `two_sided`. A press switches it, and it keeps its amount. Hold it down and turn, by the dial or with a finger on it, and the amount changes; then letting go doesn't switch it. The stage has to hear both ends of a press for that: `press_down()` and `press_up()`. A dial
that has none can only switch it. For a dial of its own there is `nudge()`, and `held` for a button that holds for one hand.

```cpp
cell(in, {.label = "Kick", .on = true, .amount = 0.8f, .on_change = [](bool on) { play(on); }, .on_amount = [](float amount) { level(amount); }});
```

It has a `width` and a `height` of its own, and its amount has `amount_marks`, `amount_reset_to` and, with `amount_ending`, an id that ends as the app wants. With `.momentary = true` it is only held: `on_press` comes when it is let go of, unless `use_hold()` said meanwhile that the hold was for something else, such as a fader that was moved.

#### Grid of lit pads

Each is known by its row and its column. While somebody is on one, its name and its amount stand above. Give rows and columns short ids: that of a pad has all three, such as `matrix-lfo-cutoff`, and 64 letters are the most.

```cpp
cell_grid(in, {.label = "Matrix", .rows = {{"", "LFO"}, {"", "Env"}}, .columns = {{"", "Pitch"}, {"", "Cutoff"}}, .cells = {{"lfo", "pitch", true, 0.15f}}, .two_sided = true,
               .on_amount = [](const std::string &from, const std::string &to, float amount) { route(from, to, amount); }});
```

#### Progress bar

4.3 KB

```cpp
progress(in, {.label = "Copying", .value = 0.4});
```

#### Progress ring

4.4 KB

```cpp
progress_ring(in, {.value = 0.72, .size = 120});
```

#### Gauge

4.2 KB

```cpp
gauge(in, {.label = "Humidity", .value = 48, .unit = "%", .bands = {{30, Tone::Warning}, {60, Tone::Success}, {100, Tone::Danger}}});
```

#### Spinner

4.3 KB

```cpp
spinner(in);
```

#### Skeleton

1.6 KB. Holds the place of what is still loading.

```cpp
skeleton(in, SkeletonShape::Line);
```

#### Stat

4.1 KB

```cpp
stat(in, {.label = "Steps", .value = "8,412", .change = "4%", .trend = Trend::Up});     // The arrow says it without colour
```

#### Sparkline

`.bars = true` draws bars. `marked` says which value has the mark, if it isn't the last. `NAN` is a hole: nobody knew the value then. No line goes through one, and a value alone between two is a dot.

**It fills its height**, so a room that goes from 21.0 to 21.1 looks as wild as one from 15 to 25. Say the smallest step that the values have, `.least_step = 0.1f`, and it never spans less than ten of those: then the first is nearly flat. A line chart, each of its lines and a reading have it, too. The kit doesn't guess it.

```cpp
sparkline(in, {.values = {3, 5, 4, 8, 6, 9}});
sparkline(in, {.values = {21, 21.1f, NAN, 21, 21.1f}, .least_step = 0.1f});
```

#### Reading

A value that somebody else says, with its name, and maybe with how it came there. A number, `.text` in its place, or neither, which shows as `--`. To others it is a reading, and nobody can set it. Of its `past` the newest values that fit are drawn, beside the words or below them. Others don't get it.

```cpp
const auto room = reading(in, {.label = "Room", .value = 21.5f, .step = 0.5f, .unit = "°C", .past = {19, 19.5f, NAN, 21, 21.5f}, .least_step = 0.5f});
room->set({});                 // Nobody knows it any more
```

**When to take which:** a reading for a value in a list of them, and wherever others are to get it. A component of [what sensors say](#what-sensors-say) if there is one for the quantity: it knows its units, its zones and its picture. A [stat](#stat) for one large number, a [gauge](#gauge) for one on a scale.

### Charts

`charts.hpp`, and `series.hpp` for the arithmetic, which needs no LVGL.

A chart has a place for the dial: a press holds it, and turning goes from point to point. It is on the last one until somebody goes elsewhere, and then stays on that one by its id while others come (`set_points()`). To
others it is a list of its points with their values. A value that is `NAN` is a hole: it is a point as any other, says that it isn't known, and no line goes through it. `reads()` says in words what a chart or a meter shows, for who doesn't see it: "Outside: 7 points, from 3° to 14°, last 13°". So it does for a stat, a sparkline and everything else that only shows something.

#### Line chart

`.filled = true` colours what is below it. `min` and `max` give the ends of the scale; otherwise they are round numbers around the values.

```cpp
line_chart(in, {.label = "Outside", .points = {{"Mon", 3}, {"Tue", 7.5f}, {"Wed", 12}}, .step = 0.5f, .unit = "\xC2\xB0", .filled = true});
```

**Several lines** are `series`: each has a name and its values, one for each point, and the points then only say what they stand for. Below the chart stands what each line is, and its value at the point that the chart is on. They differ in colour, in how they are drawn and in their dots, so the first four can be told apart without the colours. They share a scale, unless `.own_scales = true`.
Then no numbers stand beside them, as they would be true for one only.

```cpp
line_chart(in, {.label = "Heat", .points = {{"Mon"}, {"Tue"}, {"Wed"}}, .series = {{.label = "Inside", .values = {20, 21, 21}}, {.label = "Outside", .values = {3, NAN, 12}}}, .unit = "\xC2\xB0"});
```

#### Bar chart

0 is always on its scale, unless you give the ends.

```cpp
bar_chart(in, {.label = "Rain", .points = {{"Mon", 4}, {"Tue", 1}, {"Wed", 12}}, .unit = "mm"});
```

#### Level meter

How much there is and how much there was at most. What the peak means is for the app to say, as the meter remembers nothing. Without one none is drawn.

```cpp
const auto left = level_meter(in, {.label = "Left", .bands = {{70, Tone::Success}, {90, Tone::Warning}, {100, Tone::Danger}}});
left->set(62, 84);              // Now, and the peak
```

#### Range bar

Where a value lies: within what is usual, or beside it.

```cpp
range_bar(in, {.label = "Humidity", .value = 48, .low = 40, .high = 60, .unit = "%"});
```

#### Donut

`shares.hpp`, as the next. The legend says what each part is, in their order, so that nobody has to know them by their colour.

```cpp
donut(in, {.label = "This week", .shares = {{"Sun", 42}, {"Wind", 27}, {"Bought", 11}}, .unit = "kWh"});
```

#### What is used

With `total` the rest stays empty.

```cpp
usage_bar(in, {.label = "Disk", .shares = {{"Photos", 118}, {"Music", 64}}, .total = 512, .unit = "GB"});
```

### Showing things

`display.hpp`

#### Badge

1.9 KB

```cpp
badge(in, {.text = "New", .tone = Tone::Success});
```

#### Avatar

4.2 KB. Initials, an icon or a picture.

```cpp
avatar(in, {.name = "Ada Byron", .dot = true});
```

#### Card

5.8 KB

```cpp
const auto box = card(in, {.title = "Living room"});
toggle(box->content(), {.label = "Lights", .width = FILL});
```

#### Row

9.8 KB. `section(in, "Network")` puts a header over some of them.

```cpp
row(in, {.label = "Wi-Fi", .detail = "Connected", .icon = &icons::wifi, .trailing = Trailing::Chevron, .on_press = [] { open(); }});
row(in, {.label = "Night light", .trailing = Trailing::Switch, .on_change = [](bool on) { set(on); }});
```

The name gives way to the value. If the two don't fit beside each other, the value goes below the name, in as many lines as it needs, and the name may have two. So an address is never cut.

#### Divider

1.3 KB

```cpp
divider(in, "or");
```

#### Text

2.3 KB

```cpp
text(in, {.text = "It will rain from four.", .muted = true});
```

#### Marquee

`marquee.hpp`. One line of words. If they are too long for their place they go by, and rest for two seconds each time they are back. If they fit they stand still, and also with `.moves = false`, without `Metrics::animate`, and in a skin without motion, such as `ink`: then they are cut. `reads()` has all of them in any case. Nothing follows from where they are: it calls nobody.
It asks LVGL's clock, or the one that you give it.

```cpp
marquee(in, {.text = "Night Drive, live from the harbour on the last evening of the year", .title = true});
```

#### Alert

6.2 KB

```cpp
const auto low = alert(in, {.title = "Battery low", .text = "10% left.", .tone = Tone::Warning, .can_close = true});
low->set("Battery low", "5% left.");        // Shows again if a person closed it, as it says something else
```

#### Empty state

5.3 KB

```cpp
empty(in, {.icon = &icons::music, .title = "Nothing here yet", .text = "Songs you like show up here.", .action = "Find some", .on_action = [] { find(); }});
```

#### Timeline

2.2 KB

```cpp
timeline(in, {{.title = "Ordered", .time = "9:12"}, {.title = "On its way", .done = false}});
```

#### Steps

4.2 KB

```cpp
steps(in, {"Account", "Address", "Pay"}, 1);
```

#### Breadcrumb

6.2 KB

```cpp
breadcrumb(in, "Where", {{"", "Home"}, {"", "Music"}, {"", "Jazz"}}, [](int i) { show(i); });
```

#### Table

4.1 KB

```cpp
table(in, {.head = {"Day", "High"}, .rows = {{"Mon", "21"}, {"Tue", "19"}}, .align = {Align::Left, Align::Right}});
```

### More to show

`showing.hpp`, and `qr.hpp` for the codes, which needs no LVGL.

#### QR code

Dark on light in every skin, as many readers need it so. Up to 271 bytes of anything. It never tells others what is in it, as that may be a password. `qr::encode()` makes versions 1 to 10 in byte mode with all four levels. Left out: larger ones, and the modes that pack digits, capitals and Kanji closer.

```cpp
qr_code(in, {.label = "Pair a phone", .text = "https://example.org/pair?code=1234"});
```

#### Log

The newest line is in view until somebody scrolls up. Then what is in view stays, and it says how many are new. It keeps 500 lines, or `most`.

```cpp
const auto log = log_view(in, {.label = "Engine", .rows = 6});
log->add("10:40 Fan on");
```

#### Names and values

A value without room beside its name goes below it.

```cpp
key_values(in, {.title = "This boat", .rows = {{"Name", "Aurora"}, {"Built", "1987"}}})->set_value("built", "1988");
```

#### Block of code

Letters that are all equally wide. Give it a font for that, `fonts.mono = Face(&lv_font_unscii_16)`, or it puts those of the small one in equal room. With `rows` it scrolls.

```cpp
code_block(in, {.text = source, .rows = 8, .numbers = true});
```

#### Badges

In as many rows as they need. `.most = 3` shows three and how many more there are.

```cpp
badge_row(in, {.badges = {{.text = "New", .tone = Tone::Success}, {.text = "Beta", .variant = Variant::Soft}}});
```

#### Progress with steps

```cpp
const auto setup = step_progress(in, {.steps = {"Account", "Address", "Pay"}});
setup->set(1, 0.4f);            // The second one, 40 percent of it
```

#### Dot with a word

`shares.hpp`

```cpp
status_dot(in, {.text = "Low on ink", .tone = Tone::Warning});
```

### Choosing and moving

`choose.hpp`

#### Tabs

8.3 KB. Scrolls when there are more than fit.

```cpp
tabs(in, {.label = "Room", .choices = {{"", "Lights"}, {"", "Heat"}}, .on_change = [](int i) { show(i); }});
```

#### Page dots

1.4 KB

```cpp
dots(in, 5, 2);
```

#### Carousel

4.5 KB. With its own dots. `.chosen = 1` starts with the second page. The ids of its pages come from their labels.

```cpp
const auto rooms = carousel(in, {.label = "Rooms", .height = 240});
stat(rooms->add_page("Kitchen"), {.label = "Kitchen", .value = "21"});
```

#### List

9.1 KB. Fills the screen. Only asks for the items it draws, so they can be thousands. If another program wants to know them, those around the focus are
asked for, and all of them once if they have no ids of their own: give long lists ids. `on_focus` tells where a person went, and `set_count()` that items changed.

```cpp
list(screen, {.title = "Songs", .count = 5000, .item = [](int i) { return ListItem{.label = title(i)}; }, .on_pick = [](int i) { show(i); }});
```

#### Wheel

6.4 KB

```cpp
wheel(in, {.label = "Size", .items = {"Small", "Medium", "Large"}, .chosen = 1});
```

#### Select

22.6 KB. Opens a list.

```cpp
select(in, {.label = "Theme", .choices = {{"", "Slate"}, {"", "Sand"}}, .on_change = [](int i) { show(i); }});
```

#### Menu

22.0 KB. `.radial = true` opens up to eight items in a circle.

```cpp
menu(in, {.label = "More", .items = {{.label = "Share", .icon = &icons::share, .on_press = [] { share(); }}}});
```

#### Radial menu

8.2 KB. The dial goes around it.

```cpp
radial(screen, {.label = "Mode", .items = {{.label = "Heat", .icon = &icons::flame}, {.label = "Cool", .icon = &icons::snow}}});
```

#### Accordion

8.3 KB. Or put components into its `content()`.

```cpp
accordion(in, {.label = "How long does it last?", .text = "About two days."});
```

#### Pages

`moves.hpp`, as the next.

```cpp
pager(in, {.page = 1, .count = 9, .on_change = [](int page) { show(page); }});
```

#### Bottom bar

As tabs, with an icon over each name. The app puts it at the bottom. A round screen has little room there: a drawer or a list does more.

```cpp
bottom_bar(in, {.choices = {{"", "Home", &icons::home}, {"", "Light", &icons::bulb}}, .on_change = [](int place) { go(place); }});
```

### More to choose with

`picking.hpp`, and `units.hpp`, which converts and needs no LVGL.

#### Tree

A flat list in which each names its `parent`. A press opens or closes one with others in it, and picks one without. To others each that opens is a toggle, `folders-open-music`, which has to say which way.

```cpp
tree(in, {.label = "Folders", .nodes = {{"", "Music"}, {"", "Jazz", "music"}, {"", "Notes"}}, .open = {"music"}, .on_change = [](const std::string &id) { show(id); }});
```

#### Transfer list

A press moves an item to the other list, and the dial goes with it: another press takes it back.

```cpp
transfer_list(in, {.label = "Playlist", .items = songs, .chosen = {"comet"}, .most = 3, .on_change = [](const std::vector<std::string> &ids) { save(ids); }});
```

#### Tags

A press on one takes it away, and one on the last place opens the keyboard. It is a field like the others: `required`, `why_not()`, `refused()` and a paste that is taken whole or not at all.

```cpp
tag_field(in, {.label = "Genres", .tags = {"Jazz", "Dub"}, .most = 6});
```

#### Combo box

A select for many choices: a field over its list narrows it. When one is left, being done with the text picks it.

```cpp
combo_box(in, {.label = "Country", .choices = countries, .on_change = [](int index) { set(index); }});
```

#### Stepper

A number and its unit. The value is always in the first unit, whichever is shown, so changing the unit changes nothing else.

```cpp
stepper(in, {.label = "Heat", .value = 20, .min = 5, .max = 30,
             .units = {{.label = "\xC2\xB0" "C"}, {.label = "\xC2\xB0" "F", .factor = 5 / 9.0f, .offset = -160 / 9.0f}}});
```

#### PIN

A keypad that tells others neither its keys nor what was entered, nor how much. With `tries` it counts, and is locked until the app says `unlock()`: no time does that.

```cpp
const auto door = pin_pad(screen, {.label = "Front door", .tries = 3});
door->on_done([door](const std::string &code) { code == right ? door->right() : door->wrong(); });
```

#### Pad

`moves.hpp`, as the next. Two values at once. With one dial a press holds x and the next one y. For two dials there is `nudge(x, y)`.

```cpp
pad(in, {.label = "Camera", .x = 35, .y = 20, .on_change = [](float x, float y) { aim(x, y); }});
```

#### List in an order

A press takes an item, turning moves it, and the next press leaves it there. A finger drags it by its handle.

```cpp
reorder_list(in, {.label = "Sources", .items = {{"", "Radio"}, {"", "Phone"}}, .on_change = [](const std::vector<std::string> &ids) { keep(ids); }});
```

### Over other things

`overlay.hpp`

#### Dialog

20.8 KB. The dial starts on the last button, or on the first if the last is dangerous.

```cpp
dialog(*stage, {.title = "Delete it?", .buttons = {{.label = "Keep"}, {.label = "Delete", .tone = Tone::Danger, .on_press = [] { remove(); }}}});
```

#### Sheet

4.3 KB

```cpp
slider(sheet(*stage, {.title = "Lamp"})->content(), {.label = "Brightness"});
```

#### Popover

12.5 KB. Beside what it is about.

```cpp
slider(popover(*volume)->content(), {.label = "Kitchen"});
```

#### Toast

8.2 KB. Goes away by itself. A new one takes the place of the last. One with something to press stays while it has the focus or a finger is on it, and a new one then waits until it was used or left. With the `id` of the one that is there it is no new one: that one says something else, as after `set()`.

```cpp
toast(*stage, {.text = "Archived", .action = "Undo", .on_action = [] { undo(); }});
```

#### Hint

8.3 KB

```cpp
hint(*volume, "Only on this device");
```

#### Drawer

`moves.hpp`. The places of an app from the side. On a round or a tiny screen it has all of the screen.

```cpp
drawer(*stage, {.title = "House", .choices = rooms, .chosen = 1, .on_change = [](int room) { go(room); }});
```

### Codes, times, colours, days

`pickers.hpp`

#### Keypad

8.2 KB. `wrong()` shakes it. Others get its keys, never what was entered.

```cpp
keypad(in, {.label = "Enter the code", .on_done = [](const std::string &code) { check(code); }});
```

#### Time picker

8.2 KB. A press sets the hours, the next one the minutes, and one more the seconds if there are some.

```cpp
time_picker(in, {.label = "Wake up", .hour = 6, .minute = 45, .step = 5});
time_picker(in, {.label = "Start", .hour = 6, .minute = 45, .second = 30, .on_time = [](int hour, int minute, int second) { start(hour, minute, second); }});       // With a third wheel
```

A minute that is no step, such as 57, stays and is told as you gave it until a person sets another one.

With `second` there is a third wheel, and `on_time` is told all three. Without it the time has no seconds, and nobody is told of any: `on_change` has the hours and the minutes.

#### Colour picker

20.6 KB, however it is laid out. The hue on the ring, how light it is on the arc in it: what a lamp needs, and what it does if nothing
else is asked for. `on_change` gets a `PickedColor`, with hue, saturation, light and alpha, which is also just the colour.

```cpp
color_picker(in, {.label = "Lamp", .hue = 200, .on_change = [](const PickedColor &now) { lamp(now.hue, now.light); }});
```

It can also set a saturation and an alpha channel, each on an arc of its own, and be laid out as a square or as sliders. Those always ask
for the saturation. `on_rgba` gets the alpha channel too, as 0xRRGGBBAA.

```cpp
color_picker(in, {.label = "Accent", .hue = 200, .saturation = 70, .alpha = 80, .on_rgba = [](uint32_t rgba) { paint(rgba); }});
color_picker(in, {.label = "Accent", .layout = ColorLayout::Square});       // Or Sliders
```

**With a dial**, a press holds the hue, and each press goes on to the next: hue, saturation, how light it is, alpha, without those that
it doesn't ask for. The one after the last lets go. That is what the ring always did with its two. What is held has a ring around
its handle, and its name and number are written there. On the square, a line shows which way it goes.

The lamp's picker lets go by itself after 8 seconds, as before. With a saturation, an alpha channel or another layout it doesn't.

The square is that of HSV, so to others it has a value where the rest have how light it is. `hue()`, `saturation()` and
`light()` are of HSL everywhere. A colour set with `set_rgba()` comes back exactly until a person changes it.

#### Calendar

8.5 KB. Swipe, or turn past the end, for the next month.

```cpp
calendar(in, {.date = {2026, 12, 22}, .on_change = [](const Date &day) { show(day.day); }});
```

### Dates and lengths of time

`when.hpp`, and `dates.hpp` for the arithmetic, which needs no LVGL. The fields work as those for [addresses](#addresses-and-networks), in all of it. **None of this knows what time it is**: a field is told what day it is with `today`, and a
countdown is given a clock.

#### Date

`order` says how it is shown and typed; the value is always `2026-12-28`. From 31 January over February to March is 31 March again. `.week = true` says the number of the week, too, by ISO 8601 if weeks begin with Monday.

```cpp
date_field(in, {.label = "Departure", .value = "2026-12-28", .first = "2026-01-01", .on_change = [](const std::string &day, bool valid) { if (valid) save(day); }});
```

#### Dates from and until

Neither moves the other. If it ends before it begins it says so.

```cpp
date_range(in, {.label = "Away", .value = "2026-12-24/2027-01-02"});
```

#### Duration

In seconds. `.days = true` has a part for days, and `.seconds = false` none for seconds.

```cpp
duration_field(in, {.label = "Nap", .value = 5400, .seconds = false, .max = 7200});
```

#### Time of a day

Not measured. `06:45`, or `06:45:30`: a value with seconds has a part for them and keeps it, and one without has none. While there is no value `.step` says it, 60 without and 1 with. `.first` and `.last` are of the same day: with the first after the last nothing will do, so a night is two fields. `.twelve = true` has AM or PM as a part of its own, in the words of `set_words()`, and gives back `18:45` all the same. [Time picker](#time-picker) has the same as wheels.

```cpp
time_field(in, {.label = "Wake", .value = "06:45", .last = "10:00", .on_done = [](const std::string &time) { set_alarm(time); }});
```

#### Countdown

It only shows: buttons are the app's, and call `start()`, `stop()` and `reset()`.

```cpp
countdown(in, {.label = "Tea", .length = 240000, .clock = [] { return static_cast<int64_t>(lv_tick_get()); }, .on_done = [] { ring(); }});
```

#### Stopwatch

The same, upwards.

```cpp
stopwatch(in, {.label = "Lap", .running = false, .clock = clock, .tenths = true});
```

#### Clock

`days.hpp`, as the next two. With hands or with digits. It shows the time that it is given and stands still until it gets another one: `set("10:10")`.

```cpp
clock(in, {.label = "Home", .time = "10:09:36"});
clock(in, {.label = "New York", .time = "4:09", .digits = true, .twelve = true});
```

#### Days of the week

Each day is a toggle. `on_change` has all that are on, from Monday, by names that are the same in every language.

```cpp
weekdays(in, {.label = "Alarm", .days = {"monday", "friday"}, .on_change = [](const std::vector<std::string> &days) { set(days); }});
```

#### Date on wheels

Three wheels that can only say a date that there is. To others the whole is an action, which takes a date at once and says what is new about it, and each wheel a list. The 31st comes back after a shorter month. If a name of a month in the app's language has no room, all are numbers.

```cpp
date_picker(in, {.label = "Departure", .value = "2026-12-28", .on_change = [](const std::string &date) { set(date); }});
```

### What sensors say

`orient.hpp`, `weather.hpp`, `power.hpp` and `near.hpp`. The kit reads no sensor, no clock and no radio: an app hands in what it knows.

- **What isn't known is left out**, and drawn as two hyphens, never as 0: `one->set({})`. `NAN`, as many drivers give it, isn't known either. That a distance is out of range, or a pulse isn't on a finger, is something else and says so.
- **Values come in the first unit** of `measures.hpp` (°C, hPa, metres, m/s, grams), and `.unit` says which one to show. `stepper` takes the same units: `.units = measures::units_of(Quantity::Temperature)`.
- **What is good or bad is data**: `.zones` is a list of `{from, to, word, tone}`. A word is the id of one of the kit's, or the app's own. Where there is a default, it follows somebody who is named below, and is only that: others draw the lines
  elsewhere. A temperature, a tank and a pulse have none.
- **What a sensor can be told** is a button of the component if the app gives the callback: `.on_zero`, `.on_tare`, `.on_calibrate`, `.on_reset`. What can't be undone has to be held. The component remembers nothing of it, so the app hands in other values afterwards.
- `.age` is how many seconds old the value is. It is written below, and nothing else follows from it.

`air.hpp`, `motion.hpp` and `places.hpp` have the arithmetic, each formula with its source and the range that it is for, and `test/sensing` holds them to published values:

```cpp
air::altitude(954.6f, 1021);                    // 563.6 m. Nothing, not 0, outside of what the formula is for
air::heat_index(32, 70);                        // 40.4 °C, by the whole rule of the U.S. weather service
air::dew_point(21, 72);                         // 15.8 °C
motion::heading(gravity, field);                // Degrees from magnetic north, however it is tilted
```

### Motion and orientation

`orient.hpp`

#### Spirit level

For one axis, or a round one for two. Up to `within` degrees count as level. A display of a larger tilt is the same with another `range`.

```cpp
const auto table = level(in, {.label = "Table", .two_axes = true, .on_zero = [] { zero(); }});
const auto tilt = motion::tilt_of(gravity);
table->set(-tilt->roll, tilt->pitch);
```

#### Artificial horizon

```cpp
attitude(in, {.label = "Boat", .pitch = 8, .roll = 14});
```

#### Compass

The rose turns and up is where it points, or with `.fixed` north stays up and a needle turns. With a target it says how far to turn, the shorter way.

```cpp
compass(in, {.label = "Course", .heading = 271, .target = 300});
```

#### Three axes

For an accelerometer, a gyroscope or a magnetometer: `.kind`.

```cpp
axes(in, {.label = "Movement", .x = -3.2f, .y = 1.1f, .z = 9.4f, .on_zero = [] { zero(); }});
```

### Air and weather

`weather.hpp`

#### Thermometer

`.feels` is how it feels, if the app says it: `air::heat_index()` and `air::wind_chill()`. Zones go by the value as it is written, in the unit that is shown.

```cpp
thermometer(in, {.label = "Outside", .value = 21.4f});
```

#### Hygrometer

With a temperature it says the dew point. The limits of its zones follow the U.S. Environmental Protection Agency on mould in homes: below 60 percent, and best from 30 to 50. The words are the kit's.

```cpp
hygrometer(in, {.label = "Bathroom", .value = 72, .temperature = 21});
```

#### Barometer

With three hours of samples it says how the pressure changes, in the words and by the limits of the British marine forecasts. Those give no number for "steady": here it is less than 0.1 hPa. The mark beside the needle is where that was.

```cpp
barometer(in, {.label = "Pressure", .value = 1018, .samples = {{0, 1015.8f}, {5400, 1016.9f}, {10800, 1018}}});
```

#### Altimeter

The height follows from the pressure where it is and that at sea level, by the standard atmosphere. With `.on_reference` a person can set the second one.

```cpp
altimeter(in, {.label = "Height", .pressure = 954.6f, .reference = 1021, .on_reference = [](float hpa) { keep(hpa); }});
```

#### Air quality

Carbon dioxide by the guide values of the German environment agency (2008), particles up to 2.5 µm by the guideline of the World Health Organization (2021), which is for the mean of 24 hours, and Sensirion's VOC index by its average. None of them is the air quality index of a country.

```cpp
air_quality(in, {.value = 1240});
air_quality(in, {.kind = AirKind::Particles, .label = "Fine dust", .value = 88});
```

#### Light

Lux on a logarithmic scale, with the rough ranges that Microsoft gives for light sensors, or the UV index with the categories of the World Health Organization.

```cpp
light_level(in, {.label = "Desk", .value = 420});
light_level(in, {.kind = LightKind::Uv, .value = 7});
```

#### Wind

The arrow comes from where the wind does. The words are the Beaufort scale, as WMO-No. 8 has it in chapter 5, for the wind 10 m above the ground.

```cpp
wind(in, {.label = "Pier", .speed = 9.2f, .from = 240, .gust = 14.1f});
```

### Power and place

`power.hpp`

#### Battery

`.left` is until it is empty, or full while it is charging.

```cpp
battery(in, {.label = "Phone", .level = 34, .charging = true, .left = 3900});
```

#### Power meter

The power isn't worked out from the other two, as with alternating current it is another number.

```cpp
power_meter(in, {.label = "Sun", .voltage = 13.42f, .current = 4.1f, .power = 55});
```

#### Position

Coordinates as decimals, minutes or seconds. They show only with a fix.

```cpp
position(in, {.label = "Aurora", .fix = Fix::Three, .satellites = 9, .latitude = 54.31872, .longitude = 10.14033, .form = PlaceForm::Minutes});
```

### Near and far

`near.hpp`

#### Distance

```cpp
distance(in, {.label = "Bumper", .value = 0.42f, .near_at = 0.8f, .unit = LengthUnit::Cm});
```

#### Presence

```cpp
presence(in, {.label = "Office", .there = true, .since = "14:05"});
```

#### Tank

```cpp
tank(in, {.label = "Water", .level = 63, .capacity = 120, .marks = {{25, "low"}, {90, "full"}}});
```

#### Scale

A weight that still changes is paler, and says so.

```cpp
const auto flour = scale(in, {.label = "Flour", .on_tare = [] { tare(); }});
flour->set(482, true);
```

### Body

`near.hpp`

#### Pulse

Beats, and oxygen if the sensor has it. It shows what a sensor says and isn't for a diagnosis, so it has no zones of its own.

```cpp
pulse(in, {.label = "Pulse", .rate = 64, .oxygen = 98});
```

### Addresses and networks

`network.hpp`

A field is a label and a box with parts in it. Turning goes from part to part and on to the next component. A press holds
a part, and turning then changes it: after 255 comes 0. The next press, a tap beside it or `back()` lets go. In a group of an
IPv6 address, each press goes on to the next digit first. Nothing here lets go by itself after 8 seconds: someone may be
reading the address off a box. By touch, a tap holds a part, and dragging
up and down turns it. A host opens the keyboard instead.

- **`set_value()` says whether the text is valid**, and changes nothing if it isn't. `on_change` is only for what a person
  did.
- **`hold_value()` is for an app that keeps the value**: what it says is in the field, also if that isn't valid, and then the field says why. Only what its parts can't show is left out, such as
  half an address.
- **A keyboard that is really there** goes to `enter()`, letter by letter, `erase()` for Backspace and `paste()`. What is pasted is taken whole or not at all, and `refused()` says why it wasn't. Typing goes from part to part when one is full, or by its dot, colon or slash. This is for all fields. For Enter ask `stage->enter()` first: in a field with `on_done` it says that a person is done. If it says no, Enter is a press.
- **`on_done`** of the fields for an address, a port, a host, a colour, a date and a length of time is told when a person is done: with Enter, or when the focus goes elsewhere and the value is another than when it came. Only with a value that will do, and never by time. `on_change` is told each step as before. A device that sends an address somewhere waits for `on_done`, as each digit on the way makes another one.
- **A held part is filled and has a thick mark**, one with the focus only the mark. What isn't valid has a thick border, a
  warning sign and the reason. None of it needs colour.
- **The arithmetic needs no LVGL**: `net::parse_v6()`, `net::mask_of()`, `net::last_host_text()` and the others are plain
  functions in `net.hpp`. `../catalogue/cases` has what they and the fields must give, for the kit on other platforms.
  `./test/run.sh network_cases` writes it.

- **None, and what nobody knows.** Every field takes `.allow_empty = true`: then there may be none, and a place at the end of the box says so at once, for the dial and for a finger. None is the empty text. For a port, a prefix, a length of time and a note it is `FieldNumber::none()`, which is what
  `value()` and the callbacks have then; an app that never allows it goes on with a plain `int`. `.value = std::nullopt` and `set_unknown()` say that nobody knows it: that shows as `--`, isn't valid, and isn't turned from. `is_empty()`, `known()`, `clear()` and `set_allow_empty()` are in every field. A text could always be empty: without a word about it it is as before.

```cpp
port_field(in, {.label = "Port", .value = saved ? FieldNumber(*saved) : FieldNumber::none(), .allow_empty = true, .on_done = [](FieldNumber port) { port.is_empty() ? forget_port() : save_port(port); }});
```

- **Forms** need the same from every field, also from those for colours and text. `.required = true` lets it start empty, and then it isn't valid. `.changed = true` puts a dot
  beside the label: not sent yet. `.now = "8080"` says what it is elsewhere by now. `why_not()` gives the reason why it won't do, with an id and words, and
  `why_not(text)` why a text wouldn't. What is only missing isn't red.
- **The words of all reasons are in one place**, `reasons.cpp`, in English. `set_reason_words()` gives others:

```cpp
set_reason_words([](const std::string &id) { return id == "required" ? "Fehlt" : ""; });       // Empty: the English ones
```

| Component | Is, to others |
| --- | --- |
| IPv4 address, IPv4 network | an action with the whole text in its label, and a range for each number |
| IPv6 address, MAC address, host | an action with the whole text in its label. An IPv6 network has a range for its prefix too |
| Prefix, mask, port | a range. That of a mask is the length of its prefix |
| Signal | nothing: it is a reading |
| Network row | an action |

A remote control has a dial and no keyboard, so it gets the parts it can turn. Hex digits would show there as decimal
numbers, so those fields have none. A voice, a test or another program has the whole text, and shouldn't have to put it
together from parts, passing through addresses that nobody meant. So the whole can be set at once as well:

```cpp
all.operate("address", {.op = Op::Set, .option = "192.168.1.20"});       // Or Op::Invoke
all.operate("address-part-4", {.op = Op::Nudge, .delta = 1});
```

What isn't valid gets `Result::BadArguments` and changes nothing. A range takes a text as `option` too, such as `/24`.
Invoking the action without a text moves the focus to the field. To say that there is none, set `.none = true` beside an empty `option`: an operation that only has no text is refused, as nobody meant anything by it.

The fields share most of their code: the first one adds what is written below, and all ten components together 65.5 KB. Most of that comes with the first of them, and the keyboard with the host.

#### IPv4 address

16.6 KB. `Ipv4Kind` Any, Host or Private. A host's isn't its network's first or last address, if `prefix` says which network it is
in. While someone turns it, it can be one of the wrong kind: `on_change` says so.

```cpp
ipv4_field(in, {.label = "Address", .value = "192.168.1.10", .kind = Ipv4Kind::Host, .prefix = 24, .on_change = [](const std::string &text, bool valid) { if (valid) save(text); }});
ipv4_field(in, {.label = "DNS", .allow_empty = true});
```

#### IPv6 address

17.5 KB. Shortened as RFC 5952 says until a group is held, then all eight show. Turning changes one digit of the group. A press goes
on to the next one, and lets go after the fourth. With `.by_digit = false` turning goes through all 65536 values of the group, and the
next press lets go.

```cpp
ipv6_field(in, {.label = "Address", .value = "2001:db8::1", .on_change = [](const std::string &text) { save(text); }});
```

#### Prefix

16.4 KB. With the mask that it stands for. `.family = net::Family::V6` goes up to 128.

```cpp
prefix_field(in, {.label = "Prefix", .value = 24, .on_change = [](int prefix) { save(prefix); }});
```

#### Subnet mask

16.4 KB. Turning goes through the 33 there are, and `set_value()` refuses everything else.

```cpp
mask_field(in, {.label = "Subnet mask", .value = "255.255.255.0"});
```

#### Network

20.6 KB. An address of either family with its prefix. It also has `network()`, `broadcast()` and `prefix()`. Groups of
IPv6 go digit by digit, as above, unless `.by_digit = false`.

```cpp
const auto lan = cidr_field(in, {.label = "Network", .value = "192.168.1.0/24"});
log(lan->first_host(), lan->last_host(), lan->hosts());        // 192.168.1.1, 192.168.1.254, 254
```

#### Port

16.6 KB. Each digit is a part, and turns through those that give a valid port. `.names = true` shows what a well-known one is for.

```cpp
port_field(in, {.label = "Broker", .value = 1883, .names = true, .on_change = [](int port) { save(port); }});
```

#### MAC address

14.2 KB. Reads `:`, `-` or nothing between the bytes, and writes the `separator`. Says if a program made it up (`is_local()`), and if it is for
several devices (`is_multicast()`).

```cpp
mac_field(in, {.label = "Printer", .value = "00:1a:2b:3c:4d:5e", .separator = '-'});
```

#### Host

41.9 KB, as it brings the keyboard. A name or an address. `kind()` says which. With a dial each letter is a part, with a wheel of a to z, 0 to 9, `-`, `.` and `:`. The free
place at the end adds one, and turning the last one to nothing takes it away. A tap opens the keyboard of a [text field](#text-field) at the letter that
was tapped, with its numbers first for an IPv4 address. Done closes it once it is a host.

```cpp
host_field(in, {.label = "Server", .value = "nas.home.arpa", .on_change = [](const std::string &text, bool valid) { if (valid) save(text); }});
```

#### Signal

1.8 KB. From dBm or a share from 0 to 1. What isn't reached is only a line.

```cpp
signal(in, {.dbm = -58})->set_dbm(-71);
signal(in, {.dbm = -112, .shows_dbm = true, .none_at = -120, .best_at = -40});     // Another radio than Wi-Fi
signal(in, {.known = false});
```

#### Network row

5.0 KB. For a list of Wi-Fi networks, in a card.

```cpp
network_row(in, {.name = "Attic", .dbm = -48, .secured = true, .in_use = true, .on_press = [] { open(); }});
```

### Colour

`colour.hpp`

A colour as text is `#rgb`, `#rgba`, `#rrggbb` or `#rrggbbaa`. The `#` can be left out, and capitals are fine. Spaces, names and anything else are not. What is
written has small letters and a `#`, and six digits or, with an alpha channel, eight. A text with an alpha channel is refused where
none is wanted, rather than losing it.

- **`set_value()` says whether the text is a colour**, and changes nothing if it isn't. `on_change` is only for what a person did.
- **What is held stays held**: a press, a tap beside or `back()` lets go, and time doesn't.
- **Chequers show what lets something through.** With one bit per pixel nothing has a colour: a swatch has its text instead, and
  something white covers the chequers as far as the colour does.
- **The arithmetic needs no LVGL**: `colour::parse()`, `colour::text()`, `colour::to_hsv()`, `colour::from_hsl()`, `colour::over()` and
  `colour::ink_on()` are plain functions in `colour_math.hpp`. All 16.7 million colours survive the way to HSV or HSL and back. `../catalogue/cases` has what they and the
  components must give, and `./test/run.sh colour_cases` writes it.

| Component | Is, to others |
| --- | --- |
| Colour field | an action with the colour in its label |
| Alpha slider | a range |
| Channels, colour picker | a range for each part. A colour as `option`, with its `#`, sets all of it at once |
| Swatches | a list |
| Colour well | an action with the colour in its label. It opens the picker, or takes a colour as `option` |

```cpp
all.operate("accent", {.op = Op::Set, .option = "#3d9bff"});
```

All six together, with the picker, are 57.9 KB.

#### Colour field

17.4 KB. Each hex digit is a part, as in the [fields for addresses](#addresses-and-networks).

```cpp
color_field(in, {.label = "Accent", .value = "#3d9bff", .on_change = [](const std::string &text, uint32_t rgba) { save(text); }});
color_field(in, {.label = "Shade", .value = "#00000080", .alpha = true});
```

#### Alpha slider

9.9 KB. From clear to the colour, 0 to 100. `set_color()` follows another component.

```cpp
alpha_slider(in, {.label = "Tint", .color = 0x3D9BFF, .value = 40, .on_change = [](int percent) { tint(percent); }});
```

#### Channels

13.6 KB. `ColorSpace` Rgb, Hsv or Hsl. The focus goes from track to track, and a press holds one. A step of the dial is 5 of 255, 4 degrees or 2 percent, unless `step`
says otherwise. Each track has the colours that it would give.

```cpp
channels(in, {.label = "Accent", .value = "#3d9bff", .space = ColorSpace::Hsl, .alpha = true});
```

#### Swatches

10.5 KB. `remember` keeps the last colours that `use()` was given, in a row of their own. They are gone with the component: to keep them, save
`remembered()`.

```cpp
const auto paint = swatches(in, {.label = "Paint", .colors = {{"#ff6f73", "Coral"}, {"#3d9bff", "Sky"}}, .remember = 4});
paint->use("#ff8800");          // From a picker
```

#### Colour well

32.8 KB, with the picker and the sheet. For a page of settings, in a card. What is set in the sheet counts at once.

```cpp
color_well(in, {.label = "Accent", .value = "#3d9bff", .on_change = [](const std::string &text, uint32_t) { save(text); }});
```

#### Gradient

From 2 to 8 colours along a line. A press holds one, turning moves it as far as its neighbours, and the next press opens a picker for it. The plus adds one. `gradient.hpp` has the arithmetic without LVGL. To others each colour keeps its name, `sky-color-2`, while others come and go.

```cpp
gradient_field(in, {.label = "Sky", .value = "#17181e 0%, #ff6f73 60%, #ffc93c 100%", .on_change = [](const std::string &text) { save(text); }});
```

### Text and codes

`entry.hpp`

**By touch**, a tap on a field opens the keyboard in a sheet, with the text above it. A tap in that text moves the caret. What is typed is in the field
at once, and `on_change` is told each letter. The check mark closes the keyboard and calls `on_done`, but only if the text is valid: otherwise it says
why, and stays. `back()` or closing it any other way keeps what was typed, without calling `on_done`.

**With a dial** no keyboard is needed. Each letter is a part, and so is the free place after the last one. A press holds one, and turning goes through a
wheel of letters. The last letter and the free place can also have nothing in them: that is how a text gets longer and shorter. To say that it is done,
hold the free place and press again without putting anything there. It is slow. Better fill a text in from somewhere else, and let people correct
it here.

- **Nothing goes by time.** What is held stays held, shift is pressed once for one letter, twice for all and a third time for none, and a code is
  done with its last digit. Only the caret blinks, and not where `animate` is off.
- **A letter is one code point**, for counting, moving and deleting. An é is one, and so is an emoji. An e with a separate accent after it is two.
- **`set_value()` says whether the text is valid**, and changes nothing if it isn't. Control characters, line breaks and what isn't UTF-8 never are.
- **What needs no screen is in `letters.hpp`**: letters, the wheel, the keys of each layout and bytes in hex. `../catalogue/cases` has what they and the
  components must give, and `./test/run.sh entry_cases` writes it.

| Component | Is, to others |
| --- | --- |
| Keyboard | a list of its keys. Any letter it has can be chosen, also from another page |
| Text field, search field, code, bytes | an action with the whole text in its label, or "not set". With a text as `option` it sets all of it at once, and then it is done |
| Secret field | an action that says "set" or "not set". Setting it is `Result::Unsupported` |
| Text that is kept elsewhere | an action that says "Entered" or "not set". The same |

```cpp
all.operate("room", {.op = Op::Set, .option = "Zo\xC3\xAB's attic"});
```

While the keyboard is open, others get the text as `room-text`, the keys as `room-keyboard`, and `back`.

All six together are 55.2 KB. Most of that is the keyboard, its sheet and what the fields share.

#### Keyboard

14.1 KB by itself. `KeyLayout` Text, Email, Url, Number, Hex or Digits. The first three have a page each for letters, numbers and signs, and the key at the bottom left goes to
the next. A round screen has seven keys beside each other in the order of the alphabet, in four rows and a shorter one below. Others have ten, as on a typewriter, and very small ones
thirteen. The fields open it by themselves.

```cpp
keyboard(in, {.layout = KeyLayout::Email, .on_key = [](const std::string &key) { type(key); }, .on_done = [] { send(); }});       // A letter, or "delete"
```

#### Text field

41.5 KB with its keyboard. `kind` is the keyboard's layout. What is valid is for `validate` to say, with a few words about why not. `type()` opens the keyboard from code.

```cpp
text_field(in, {.label = "Room", .placeholder = "What is it called?", .max_length = 20, .on_done = [](const std::string &text) { save(text); }});
text_field(in, {.label = "Mail", .kind = KeyLayout::Email, .validate = [](const std::string &text) {
    return Verdict{text.find('@') != std::string::npos, "Not complete"};     // Or with an id of its own, to translate it
}});
```

#### Secret field

41.5 KB with its keyboard. Dots, and an eye that shows the text, which is a place for the dial too. A letter that the dial holds is shown, as nobody could choose it otherwise.

**Others never get it.** The registry says that there is one, not what it is or how long. It can't be set through it, and while it is typed neither the
text nor the keys are offered. Nor can the letters be counted: with the first one the document changes, and after that only if `validate` says something else of it. `now` isn't written either, only that it is another one. The kit logs nothing. `value()` and the callbacks give it to the app, which has to be as careful.

**What the eye shows is for now**: it ends when the app says something else, when the keyboard closes, when the dial goes elsewhere, and when the field is disabled or hidden.

**It is overwritten in memory** before that is freed, and so is each version of it while it is typed, what callbacks got, and the code of a keypad. What the kit can't overwrite: the options that you made it with and what you keep of it yourself, what is left on the stack, and while it is shown, or a letter of it is held, what
LVGL makes of it to draw it, and the pixels.

```cpp
secret_field(in, {.label = "Wi-Fi password", .on_done = [](const std::string &text) { join(text); }});
```

#### Text that is kept elsewhere

Not measured. For a value that never comes to this screen: the app says that there is one with `entered`, and gives a `mark` that is another each time that it is set. The box says "Entered". What is typed takes its place as a whole, and can be read meanwhile. `on_done` has it together with the mark of the one that was there when somebody began, so the app can refuse what was meant for another one, and it stays in the field until `was_taken()`. If the mark changes while somebody types, "There is another one by now" stands below. Others hear neither what is typed nor the mark.

```cpp
Ref<UnseenField> search;
search = unseen_field(in, {.label = "Search", .entered = true, .mark = engine.mark(), .allow_empty = true, .on_done = [&](const std::string &text, const std::string &from, bool) {
    if (engine.set_search(text, from)) {        // Empty: there is to be none
        text.empty() ? search->clear() : search->was_taken(engine.mark());
    }
}});
```

#### Search field

42.0 KB with its keyboard. A list that it is given shows only what has every word of the text in its label or detail, and `on_pick` still gets the item's own number. Without a list, `on_change`
gets the text. For the list this is `show_only()`, which asks for every item.

```cpp
const auto places = list(screen, "Rooms", rooms, [](int i) { open(i); });
search_field(screen, {.id = "search", .list = places, .width = 270});
```

#### Code

37.2 KB with its keyboard. Up to 12 boxes, also for letters. `on_change` tells each box, so that an app can keep half a code: "12", or "1-3" with an empty one between them. `hold_value()` takes that back. With a dial, a press goes on to the next box, and the one on the last box is the end if all are full. By touch, the last digit is. `wrong()`
empties it and says so. For a PIN that nobody should see, use the [keypad](#keypad): a code here can be read by others.

```cpp
const auto code = code_field(in, {.label = "Pairing code"});
code_field(in, {.label = "Seat", .digits = 4, .letters = true, .on_done = [](const std::string &code) { find(code); }});
code->wrong();                  // After it was refused
```

#### Bytes in hex

37.6 KB with its keyboard. Always the same number, up to 32. Reads `:`, `-`, a space or nothing between bytes, at equal distances, and writes the `separator` after each `group`. With a dial it goes digit by digit, as an
IPv6 address does. By touch, the keyboard writes over what is there, and nothing counts before all digits are there and the check mark is pressed.

```cpp
hex_field(in, {.label = "Key", .bytes = 16, .separator = ' ', .group = 2, .on_change = [](const std::string &text) { save(text); }});
```

### For what can't be undone

`confirm.hpp`. None of these is done by one press. The sizes of what is new since here weren't measured.

- **By dial** a button is held by holding the dial down. So the stage has to hear both ends of a press: call `press_down()` and `press_up()` in place of `press()`. For all other components that is the same, as they are
  pressed when the dial goes down. A dial that can't be pressed can't hold anything: use the slider there, which only needs to be turned.
- **Letting go early does nothing and says so**, where the label is, until something else happens. `refused()` has the reason.
- **Another program confirms.** `invoke` is refused. `Op::Confirm` does it, and has to have the `key` of what a person saw: `BadArguments` without one, and `StaleContext` if something else is there by now.

```cpp
Operation yes{Op::Confirm};
yes.key = "main#4";                             // As it was in the document
all.operate("delete-the-log", yes);
```

#### Hold to confirm

How long it has to be held is `ms`, 1.5 seconds if nothing is said. That is the subject here, and the only place where the kit's new components go by time. A finger that goes elsewhere ends it, and so does a turn, and whatever covers, hides or disables it.

**It goes by when the press began and when it ended**, and never by when your loop came round. Say so if you know it, by LVGL's clock: `press_down(at)` and `press_up(at)`. Of a finger LVGL's driver says it, in `data->timestamp`. If nobody says it, a while in which nothing ran counts as 50 ms, as nobody knows what the hand did: a short tap never confirms because
something else took two seconds, and who really held it has to hold it a little longer.

```cpp
hold_to_confirm(in, {.label = "Delete the log", .icon = &icons::trash, .on_confirm = [] { erase(); }});
```

#### Slide to confirm

**Its end is the yes**, for a finger and for every dial: no press is needed there, and letting go before it does nothing. By dial a press takes the handle, and ten steps bring it across. With a dial that only turns a tap beside all controls takes it, and turning to the end
confirms. `back()` never does. Where it is all there is for the dial, one turning confirms once: it has to be turned back, or pressed, before the next.

```cpp
slide_to_confirm(in, {.label = "Power off", .icon = &icons::power, .on_confirm = [] { off(); }});
```

#### Read first

The button does nothing before the end of the text was in view. A press holds the text, and turning goes through its lines. With `set_text()` it has to be read again. Others get all of the text as `read_first`.

```cpp
read_first(in, {.title = "Before you sail", .text = terms, .button = "I agree", .on_confirm = [] { agree(); }});
```

### Shaping sound

`shaping.hpp`, and `waves.hpp` for the arithmetic, which needs no LVGL.

This is one screen of 1096 x 900 pixels. `synth_panel()` in [`test/sheets.cpp`](test/sheets.cpp) is all it takes, and the page `synth` of the catalogue has the same for a round one.

#### Envelope

A shape with something to take hold of at each stage. A press holds a stage, and turning changes its time; a sustain has a level instead. A finger drags its end: to the side for the time, up and down for the level. Ten times as long is as far everywhere, from `shortest` to `longest`.

```cpp
envelope(in, {.label = "Filter", .stages = envelopes::adsr(40, 400, 0.6f, 900), .on_change = [](const std::string &stage, const std::string &part, float value) { set(stage, part, value); }});
```

The stages are data, so there can be others: `envelopes::ad()`, `ahdsr()`, or a list of your own. One without a `time` lasts as long as the note, one without a `level` goes to that of the next that has one, and `fixed` is for a level that can't be set. `curve` bends a stage, and with `.curves = true` a person can.

**Where nobody knows the milliseconds** a stage has a `place` in place of its `time`, a share of its way with `steps` of its own, and the app's words for that. `level_steps` is the same for its level. `on_change` says `place` then.

```cpp
envelope(in, {.label = "Amp", .stages = {{.id = "attack", .level = 1, .place = 0.445f, .steps = 200, .time_says = {{0.445f, "120 ms"}}}, {.id = "release", .level = 0, .fixed = true, .place = 0.6f}}});
```

#### Waveform

All that is in a buffer: the lowest and the highest of each column, so no peak is lost. `start`, `end`, `loop_from` and `loop_to` are there if you give them, and none goes past the next. `zoom` and `view` show a part, and what is held stays in view. `playhead` is where the app says that it is.

```cpp
waveform(in, {.label = "Sample", .samples = samples, .length = 2.4f, .step = 0.01f, .unit = "s", .start = 0, .end = 2.4f, .on_change = [](const std::string &mark, float at) { cut(mark, at); }});
```

With a `shape` it is an oscillator or an LFO, and needs no samples:

```cpp
waveform(in, {.label = "LFO", .shape = WaveShape::Triangle, .turns = 2, .playhead = 30});
```

#### Scope

What it is handed is what shows, and it keeps nothing. With `trigger` it begins where the signal rises through that, so the picture stands still.

```cpp
scope(in, {.label = "Out", .trigger = 0})->set(samples);
```

#### Spectrum

`levels` in dB, and `peaks` for as long as the app holds them. `.even = true` is for the values of a Fourier transform, which are as many Hz from each other.

```cpp
spectrum(in, {.label = "Out", .low = 20, .high = 20000})->set(levels, peaks);
```

### Playing

`playing.hpp`, and `music.hpp` for notes, scales, levels, tempo and MIDI's values, which needs no LVGL. **What is played goes straight to the app**, when a key goes down and when it comes up, and never through the registry. None of these keeps time: a playhead is where the app says.

#### Keys

A finger plays, and slides from one to the next. Every note that began ends once, as the note that it was, also if the octave changes meanwhile or the keys are disabled. If they are deleted, `on_note` is called in LVGL's next round, when they are gone. By dial the octave comes first, and then each key. `held` shows what is played elsewhere, and `highlight` the notes of a scale.

```cpp
keys(in, {.label = "Keys", .from = 48, .to = 72, .by_place = true, .on_note = [](int note, int velocity, bool on) { play(note, velocity, on); }});
```

Names come from the words, so they can be Do and Re. `middle_c` says whether note 60 is C3 or C4: makers differ.

#### Step sequencer

One row for each sound. With `.amounts = true` each step is a [lit pad](#lit-pad). `gap` is what is between two, and `row_gap` between two rows, if that is to be something else. What has no room beside each other goes on below.

```cpp
const auto beat = step_sequencer(in, {.label = "Beat", .rows = {{"", "Kick"}, {"", "Snare"}}, .on = {{"kick", 1}, {"kick", 9}, {"snare", 5}}, .on_change = [](const std::string &row, int step, bool on) { set(row, step, on); }});
beat->set_playhead(5);
```

#### Piano roll

A press takes a note and moves it, the next one changes its pitch, and the next its length. **One that is shortened to nothing is gone when it is let go of.** The plus adds one after the last. A finger drags a note or either end, and a tap beside all notes adds one.

```cpp
piano_roll(in, {.label = "Bass", .notes = {{"", 48, 0, 1}, {"", 55, 1.5f, 0.5f}}, .length = 8, .on_change = [](const std::vector<RollNote> &notes) { save(notes); }});
```

**An editor for many notes** has a lane for how hard each is played (`velocities`), and buttons to select, split, remove and come closer (`tools`). What a hand does until it lets go is one `on_edit`, to however many notes, with what was before: that is all an undo needs. A loop shows with `loop_from` and `loop_to`, and `snap` can be a triplet. It says how far a hand goes, and nothing about the notes: one that is shorter stays as it is. Notes are known
by their ids, so others say "note-1 note-4: at +0.5, velocity 90", and it is done to all of them or to none.

```cpp
piano_roll(in, {.label = "Lead", .notes = notes, .length = 8, .zoom = 2, .velocities = true, .tools = true, .on_edit = [](const RollEdit &edit) { undo.push_back(edit.before); }});
```

#### Clips

A press asks, and what shows is what the app says: from the press to the next bar a clip is `Queued`. Each state has an icon, too.

```cpp
const auto set = clip_grid(in, {.tracks = {{"", "Drums"}, {"", "Bass"}}, .scenes = {{"", "Intro"}, {"", "Drop"}}, .clips = clips, .on_clip = [](const std::string &track, const std::string &scene, bool on) { ask(track, scene, on); }});
set->set_state("drums", "intro", ClipState::Playing);
```

#### Scale of notes

Not to be taken for [Scale](#scale), which weighs. `notes()` is what `highlight` of the keys and of a roll takes.

```cpp
scale_chooser(in, {.label = "Scale", .root = 2, .mode = "dorian", .on_change = [](int root, const std::string &mode) { board->set_highlight(musical::notes_of(root, *musical::mode_named(mode))); }});
```

### Surfaces

`surfaces.hpp`. What is played on them goes straight to the app. None of it goes through the registry, and none of them keeps time.

#### Several fingers, and how hard

**LVGL has one finger, and no pressure.** So on a display that LVGL reads, one finger plays one note here, bends and slides it, and `pressure` is empty: nobody knows it, and that isn't 0. The components can do more. `finger_down()`, `finger_move()` and `finger_up()` take a `Finger` from any driver, each with its own number, its place from 0 to 1, and its
pressure if the hardware has one. The tests and the pictures here play them that way. No hardware with several fingers or with pressure was tried.

#### Notes that fall on keys

A lane for each key, and what is played now at the lower edge. **It lines up with [keys](#keys) because both get the same `from`, `to` and `octave`, and the same width.** Which are due and which were hit the app says, as it hears what is played.

```cpp
const int from = 48, to = 72;
const auto lanes = note_lanes(in, {.label = "Aurora", .notes = {{"", 48, 1, 1, LaneHand::Left}, {"", 64, 1.5f, 0.5f, LaneHand::Right}}, .from = from, .to = to});
keys(in, {.from = from, .to = to, .least_octave = 0, .most_octave = 0, .on_note = play});
lanes->set_time(1.2f);          // Whenever the song goes on
```

#### Keys that bend

One surface with the shapes of keys. Each finger is a note of its own that bends to the side, slides up and down, and is pressed. Where it comes down the bend is 0, and from three semitones on the middle of a key is exactly that note. By dial a key sounds while the dial is down on it, and turning bends it. `musical::mpe` in `music.hpp` has MPE without LVGL: zones, the bytes, and
which channel each note gets, which `on_start` already says.

```cpp
using namespace musical;
send(mpe::configuration(mpe::Zone::Lower, 15));
mpe_keys(in, {.label = "Keybed", .on_start = [](const MpeNote &one) { send(mpe::note_on(one.channel, one.note, one.velocity)); },
              .on_move = [](const MpeNote &one) { send(mpe::bend(one.channel, one.bend, mpe::BEND)); },
              .on_end = [](const MpeNote &one) { send(mpe::note_off(one.channel, one.note, one.lift)); }});
```

#### Puck for two things

What x and y are for is chosen below it, or by the app. **The value is the truth:** with another target the puck goes to where that one is, and nothing is changed by it. For two plain numbers of one kind there is the [pad](#pad).

```cpp
xy_field(in, {.label = "Timbre", .targets = {{.label = "Cutoff", .value = 1200, .min = 20, .max = 20000, .unit = "Hz", .scale = ScaleKind::Log}, {.label = "Pan", .min = -50, .max = 50}, {.label = "Drive"}},
              .on_change = [](const std::string &target, float value) { set(target, value); }});
```

#### Surface

Pads, faders, a drum kit, or nothing drawn. Under each finger is a mark that grows with its pressure, or a ring where nobody knows that. **This is also the grid of pads for notes:** give each pad its `note`.

```cpp
xyz_surface(in, {.label = "Pads", .pads = {{.lit = true, .note = 48}, {.note = 49}}, .columns = 2, .rows = 1, .on_start = [](const SurfaceTouch &one) { play(one.note, one.pressure.value_or(0.8f)); },
                 .on_end = [](const SurfaceTouch &one) { stop(one.note); }});
```

### Mixing

`mixing.hpp`

#### Channel strip

Several in a row are a mixer. Pan, mute, solo and arm are there if you give their callbacks, and the meter if you say how loud it is.

```cpp
lv_obj_t *mixer = in_a_row(in);
const auto drums = mixer_strip(mixer, {.label = "Drums", .level = -6, .left = -60, .right = -60, .on_level = level, .on_pan = pan, .on_mute = mute, .on_solo = solo});
drums->set_meter(-9, -12, -4, -7);     // Now, and the peaks
```

With `level_steps` the level is a place and no dB, and the pan can have other ends, another step and another middle: `pan_min`, `pan_max`, `pan_step`, `pan_middle`.

#### Meter for both sides

Peaks and the marks for too loud stay for as long as the app says. With `on_clear` a press asks to put those out.

```cpp
stereo_meter(in, {.label = "Out", .correlation = 0.7f, .on_clear = [] { clear(); }})->set(left, right, peak_left, peak_right);
stereo_meter(in, {.label = "Compressor", .left = -7, .min = -24, .max = 0, .hangs = true, .upright = true});       // How much is taken away, from the top
```

### Notes and messages

`midi.hpp`

#### Note

`C#3` and `61` are the same value, and both can be typed, pasted and sent. It is a field like the [others](#addresses-and-networks).

```cpp
note_field(in, {.label = "Root", .value = 61, .on_change = [](int note, bool valid) { if (valid) save(note); }});
```

#### MIDI monitor

A [log](#log) that is handed messages.

```cpp
midi_monitor(in, {.label = "MIDI in"})->add({MidiKind::NoteOn, 1, 61, 100});
```

A chooser for banks and programs isn't a component: it is a [tree](#tree) with the banks as branches, or a [combo box](#combo-box).

### Music

`media.hpp`

#### Transport

5.5 KB. Leaves out the buttons for previous and next if they do nothing. To others play is a toggle, on while it plays, so a pause that comes late never starts anything.

```cpp
transport(in, {.playing = true, .on_next = [] { next(); }, .on_play = [](bool on) { play(on); }});
```

For a sequencer it can have more, each only if you give it: stop, record, loop, metronome, a tempo, the position as bars, beats and ticks and as time, and the ends of the loop. It keeps no time: call `set_position()`. With a `clock` there is a button to tap the tempo, or call `tap()` with the moment of each tap.

```cpp
const auto song = transport(in, {.on_play = play, .on_stop = [] { stop(); }, .on_record = record, .tempo = 124, .on_tempo = [](float bpm) { tempo(bpm); }, .clock = [] { return static_cast<int64_t>(lv_tick_get()); }, .position = 0});
song->set_position(4440);       // Ticks, 480 in a quarter: 3.2.120
```

#### Now playing

12.9 KB. A whole screen. A press on the position holds it, and turning seeks. The dial comes to the position first, and to the buttons after it.

```cpp
now_playing(screen, {.title = "Night Drive", .artist = "The Lanterns", .seconds = 230, .on_seek = [](float at) { seek(at); }});
```

### Cards

`cards.hpp`, and `decks.hpp` without LVGL: which cards there are, and `decks::shuffle(deck, seed)`, which is the same for the same seed on every platform. **None of them moves a card.** A press asks, and what lies where is what the app says next. The rules of a game are the app's. A table is a page with these on it.

#### Playing card

Drawn from shapes, so it needs no pictures. A suit is told by its shape, also in one colour. What lies face down is never told to others.

```cpp
playing_card(in, {.card = "QH", .on_press = [] { play(); }});
```

#### Hand of cards

A fan, or a row. The dial raises a card, and a press plays it, or picks it with `picks`. Give the cards ids that don't say which they are: others see those also while a card lies face down. **And give new ones after a shuffle**, or whoever saw them before knows where each went. Those that the kit makes do both.

```cpp
const auto hand = card_hand(in, {.label = "Hand", .cards = {{"a", "3S"}, {"b", "7H"}, {"c", "JD"}}});
card_hand(in, {.label = "Give away", .cards = cards, .fan = false, .picks = true, .most = 3, .on_pick = [](const std::vector<std::string> &ids) { chosen = ids; }});
```

One that lies face down needs no code: `{"c", "", false}` has a back.

#### Pile of cards

```cpp
card_pile(in, {.label = "Stock", .count = 23, .on_press = [] { draw(); }});
```

