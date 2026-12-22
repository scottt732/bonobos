# Component kit

Skinnable controls for LVGL 9, in plain C++17. They work by touch and with a dial that turns and presses, fit round
screens, and can tell another device what they offer. BonobOS apps get them with the SDK, and any other LVGL project
can use this directory as it is.

![A page of settings in six skins](pictures/row.png)

```cpp
#include "kit/kit.hpp"
using namespace kit;

static Ref<Stage> stage;

static void open_app(lv_obj_t *screen)
{
    const Fonts fonts(bos_font(20), bos_font(26), bos_font(34), bos_font(44));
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
- **`on_change` is for what a person did.** Setting a value from code doesn't call it.
- **A callback may delete anything**, also the component that calls it, or the whole screen.

The dial follows one rule everywhere:

- Turning moves the focus, which only shows once the dial was used. A press uses what has it.
- Pressing something with a value holds it. Then turning changes the value until the next press, a tap beside it,
  `back()`, or 8 seconds without a turn. If it is the only control on the screen, it is always held.
- A tap on a control is the same as moving the focus there and pressing. While the focus shows, a tap beside all
  controls is a press too, for dials that can't be pressed. If yours can, call `stage->press()`.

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

Text always has a contrast of at least 4.5: if two colours are too close, it is moved toward black or white. Test
`hard_to_read(mine)`, which names the first pair that needed it. `Ink` has one bit per pixel and no motion, for small
OLEDs and electronic paper:

![Six screens of 128 x 64](pictures/tiny.png)

## Semantics

Components describe themselves as plain data, and can be used through it. This is what lets a remote control, a voice or
a test use an app that knows nothing about them:

```cpp
Registry &all = stage->registry();
for (const Affordance &one : all.list()) { log(one.id, one.label); }
all.operate("brightness", {.op = Op::Nudge, .delta = 2});
all.operate("theme", {.op = Op::Invoke, .option = "sand"});
all.on_change([] { send(to_json(stage->registry(), {.app = "lamp"})); });
```

| Component | Is |
| --- | --- |
| Button, transport, a dialog's buttons | an action |
| Switch, checkbox, chip, accordion, row with a switch | a toggle |
| Slider, dial, number, rating | a range. Range slider, time and colour picker are two |
| Segmented control, radio group, tabs, list, wheel, carousel, keypad, calendar | a list |
| Select, menu | an action with `choose_from`, the list its option comes from |

- Ids come from labels, or are given. They stay the same as long as the component exists.
- What a dialog covers isn't offered. `back` closes it.
- `json.hpp` writes the registry as one of xlinx's affordance documents. Nothing else in the kit needs it. It can also
  mark which items are chosen (`JsonOptions::chosen`), which is off until xlinx's schema describes that.

## Size

The kit is compiled with the app, and only what the app uses stays in it. A stage with an empty page adds 25.5 KB.
The number at each component below is what the first one adds to that. All of them together with that page are
172.1 KB.

## Without BonobOS

Nothing here needs BonobOS or ESP-IDF. Copy this directory, called `kit`, into `components/` of an ESP-IDF project, or
`add_subdirectory()` it where a target called `lvgl` exists. It needs LVGL 9 and C++17 (the examples use C++20's
designated initializers), not exceptions or RTTI.

```cpp
const Fonts fonts(&lv_font_montserrat_20, &lv_font_montserrat_26, &lv_font_montserrat_34);
stage = Stage::create(lv_screen_active(), {ink(), Metrics::of(128, 64, false), fonts, {}});
```

`Metrics` has everything about the hardware, and can be changed before use: `input = Input::DialOnly` makes controls as
small as is readable, and `animate = false` stops all motion. Call `stage->turn()` and `stage->press()` from the
encoder. Like LVGL, the kit is for one thread.

## Not there

Text runs from left to right only, and LVGL's bidirectional text isn't used. There is no text input beyond the keypad.

## Components

### Buttons and switches

`controls.hpp`

#### Button

5.1 KB. `Variant` Solid, Soft, Outline or Ghost, `Tone` Primary, Neutral, Success, Warning or Danger, `Size` Small, Medium or Large. `set_loading(true)` shows that it is busy and ignores presses.

```cpp
button(in, {.label = "Save", .icon = &icons::check, .on_press = [] { save(); }});
button(in, {.label = "Delete", .variant = Variant::Outline, .tone = Tone::Danger, .size = Size::Small});
```

![Button](pictures/button.png)

#### Icon button

5.5 KB. The label isn't drawn. It is for others: see [Semantics](#semantics).

```cpp
icon_button(in, icons::heart, "Like", [] { like(); });
```

![Icon button](pictures/icon_button.png)

#### Segmented control

8.3 KB. A choice is an id (made from the label if empty), a label and an icon.

```cpp
segmented(in, {.label = "Period", .choices = {{"", "Day"}, {"", "Week"}}, .on_change = [](int i) { show(i); }});
```

![Segmented control](pictures/segmented.png)

#### Switch

4.7 KB

```cpp
toggle(in, {.label = "Wi-Fi", .on = true, .width = FILL, .on_change = [](bool on) { set(on); }});
```

![Switch](pictures/switch.png)

#### Checkbox

5.7 KB

```cpp
checkbox(in, {.label = "Remember me"});
```

![Checkbox](pictures/checkbox.png)

#### Radio group

4.8 KB

```cpp
radio(in, {.label = "Units", .choices = {{"", "Metric"}, {"", "Imperial"}}});
```

![Radio group](pictures/radio.png)

#### Chip

5.9 KB

```cpp
chip(in, {.label = "Vegan", .icon = &icons::check});
```

![Chip](pictures/chip.png)

### Values

`values.hpp`

#### Slider

9.0 KB

```cpp
const auto volume = slider(in, {.label = "Volume", .value = 40, .step = 5, .unit = "%"});
volume->set_value(60);         // Doesn't call on_change
```

![Slider](pictures/slider.png)

#### Range slider

6.0 KB. A press holds the lower end, the next one the upper end.

```cpp
range_slider(in, {.label = "Comfort", .low = 19, .high = 23, .min = 10, .max = 30});
```

![Range slider](pictures/range_slider.png)

#### Arc dial

10.3 KB. As large as the screen allows, unless it gets a `size`.

```cpp
dial(in, {.label = "Heating", .value = 21, .min = 5, .max = 30, .step = 0.5, .unit = "\xC2\xB0"});
```

![Arc dial](pictures/dial.png)

#### Number

8.3 KB

```cpp
number(in, {.label = "Servings", .value = 4, .min = 1, .max = 12});
```

![Number](pictures/number.png)

#### Rating

6.1 KB

```cpp
rating(in, {.label = "Your rating", .value = 3});
```

![Rating](pictures/rating.png)

#### Progress bar

4.3 KB

```cpp
progress(in, {.label = "Copying", .value = 0.4});
```

![Progress bar](pictures/progress.png)

#### Progress ring

4.4 KB

```cpp
progress_ring(in, {.value = 0.72, .size = 120});
```

![Progress ring](pictures/progress_ring.png)

#### Gauge

4.2 KB

```cpp
gauge(in, {.label = "Humidity", .value = 48, .unit = "%", .bands = {{30, Tone::Warning}, {60, Tone::Success}, {100, Tone::Danger}}});
```

![Gauge](pictures/gauge.png)

#### Spinner

4.3 KB

```cpp
spinner(in);
```

![Spinner](pictures/spinner.png)

#### Skeleton

1.6 KB. Holds the place of what is still loading.

```cpp
skeleton(in, SkeletonShape::Line);
```

![Skeleton](pictures/skeleton.png)

#### Stat

4.1 KB

```cpp
stat(in, {.label = "Steps", .value = "8,412", .change = "+4%"});
```

![Stat](pictures/stat.png)

#### Sparkline

2.0 KB. `.bars = true` draws bars.

```cpp
sparkline(in, {.values = {3, 5, 4, 8, 6, 9}});
```

![Sparkline](pictures/sparkline.png)

### Showing things

`display.hpp`

#### Badge

1.9 KB

```cpp
badge(in, {.text = "New", .tone = Tone::Success});
```

![Badge](pictures/badge.png)

#### Avatar

4.2 KB. Initials, an icon or a picture.

```cpp
avatar(in, {.name = "Ada Byron", .dot = true});
```

![Avatar](pictures/avatar.png)

#### Card

5.8 KB

```cpp
const auto box = card(in, {.title = "Living room"});
toggle(box->content(), {.label = "Lights", .width = FILL});
```

![Card](pictures/card.png)

#### Row

9.8 KB. `section(in, "Network")` puts a header over some of them.

```cpp
row(in, {.label = "Wi-Fi", .detail = "Connected", .icon = &icons::wifi, .trailing = Trailing::Chevron, .on_press = [] { open(); }});
row(in, {.label = "Night light", .trailing = Trailing::Switch, .on_change = [](bool on) { set(on); }});
```

![Row](pictures/row.png)

#### Divider

1.3 KB

```cpp
divider(in, "or");
```

![Divider](pictures/divider.png)

#### Text

2.3 KB

```cpp
text(in, {.text = "It will rain from four.", .muted = true});
```

![Text](pictures/text.png)

#### Alert

6.2 KB

```cpp
alert(in, {.title = "Battery low", .text = "10% left.", .tone = Tone::Warning, .can_close = true});
```

![Alert](pictures/alert.png)

#### Empty state

5.3 KB

```cpp
empty(in, {.icon = &icons::music, .title = "Nothing here yet", .text = "Songs you like show up here."});
```

![Empty state](pictures/empty.png)

#### Timeline

2.2 KB

```cpp
timeline(in, {{.title = "Ordered", .time = "9:12"}, {.title = "On its way", .done = false}});
```

![Timeline](pictures/timeline.png)

#### Steps

4.2 KB

```cpp
steps(in, {"Account", "Address", "Pay"}, 1);
```

![Steps](pictures/steps.png)

#### Breadcrumb

6.2 KB

```cpp
breadcrumb(in, "Where", {{"", "Home"}, {"", "Music"}, {"", "Jazz"}}, [](int i) { show(i); });
```

![Breadcrumb](pictures/breadcrumb.png)

#### Table

4.1 KB

```cpp
table(in, {.head = {"Day", "High"}, .rows = {{"Mon", "21"}, {"Tue", "19"}}, .align = {Align::Left, Align::Right}});
```

![Table](pictures/table.png)

### Choosing and moving

`choose.hpp`

#### Tabs

8.3 KB. Scrolls when there are more than fit.

```cpp
tabs(in, {.label = "Room", .choices = {{"", "Lights"}, {"", "Heat"}}, .on_change = [](int i) { show(i); }});
```

![Tabs](pictures/tabs.png)

#### Page dots

1.4 KB

```cpp
dots(in, 5, 2);
```

![Page dots](pictures/dots.png)

#### Carousel

4.5 KB. With its own dots.

```cpp
const auto rooms = carousel(in, {.label = "Rooms", .height = 240});
stat(rooms->add_page("Kitchen"), {.label = "Kitchen", .value = "21"});
```

![Carousel](pictures/carousel.png)

#### List

9.1 KB. Fills the screen. Only asks for the items it draws, so they can be thousands.

```cpp
list(screen, {.title = "Songs", .count = 5000, .item = [](int i) { return ListItem{.label = title(i)}; }, .on_pick = [](int i) { show(i); }});
```

![List](pictures/list.png)

#### Wheel

6.4 KB

```cpp
wheel(in, {.label = "Size", .items = {"Small", "Medium", "Large"}, .chosen = 1});
```

![Wheel](pictures/wheel.png)

#### Select

22.6 KB. Opens a list.

```cpp
select(in, {.label = "Theme", .choices = {{"", "Slate"}, {"", "Sand"}}, .on_change = [](int i) { show(i); }});
```

![Select](pictures/select.png)

#### Menu

22.0 KB. `.radial = true` opens up to eight items in a circle.

```cpp
menu(in, {.label = "More", .items = {{.label = "Share", .icon = &icons::share, .on_press = [] { share(); }}}});
```

![Menu](pictures/menu.png)

#### Radial menu

8.2 KB. The dial goes around it.

```cpp
radial(screen, {.label = "Mode", .items = {{.label = "Heat", .icon = &icons::flame}, {.label = "Cool", .icon = &icons::snow}}});
```

![Radial menu](pictures/radial.png)

#### Accordion

8.3 KB. Or put components into its `content()`.

```cpp
accordion(in, {.label = "How long does it last?", .text = "About two days."});
```

![Accordion](pictures/accordion.png)

### Over other things

`overlay.hpp`

#### Dialog

20.8 KB. The dial starts on the last button, or on the first if the last is dangerous.

```cpp
dialog(*stage, {.title = "Delete it?", .buttons = {{.label = "Keep"}, {.label = "Delete", .tone = Tone::Danger, .on_press = [] { remove(); }}}});
```

![Dialog](pictures/dialog.png)

#### Sheet

4.3 KB

```cpp
slider(sheet(*stage, {.title = "Lamp"})->content(), {.label = "Brightness"});
```

![Sheet](pictures/sheet.png)

#### Popover

12.5 KB. Beside what it is about.

```cpp
slider(popover(*volume)->content(), {.label = "Kitchen"});
```

![Popover](pictures/popover.png)

#### Toast

8.2 KB. Goes away by itself. A new one takes the place of the last.

```cpp
toast(*stage, {.text = "Archived", .action = "Undo", .on_action = [] { undo(); }});
```

![Toast](pictures/toast.png)

#### Hint

8.3 KB

```cpp
hint(*volume, "Only on this device");
```

![Hint](pictures/hint.png)

### Codes, times, colours, days

`pickers.hpp`

#### Keypad

8.2 KB. `wrong()` shakes it. Others get its keys, never what was entered.

```cpp
keypad(in, {.label = "Enter the code", .on_done = [](const std::string &code) { check(code); }});
```

![Keypad](pictures/keypad.png)

#### Time picker

8.2 KB. A press sets the hours, the next one the minutes.

```cpp
time_picker(in, {.label = "Wake up", .hour = 6, .minute = 45, .step = 5});
```

![Time picker](pictures/time_picker.png)

#### Colour picker

8.2 KB. The hue on the ring, how light it is on the arc in it.

```cpp
color_picker(in, {.label = "Lamp", .hue = 200, .on_change = [](uint32_t rgb) { lamp(rgb); }});
```

![Colour picker](pictures/color_picker.png)

#### Calendar

8.5 KB. Swipe, or turn past the end, for the next month.

```cpp
calendar(in, {.date = {2026, 12, 22}, .on_change = [](const Date &day) { show(day.day); }});
```

![Calendar](pictures/calendar.png)

### Music

`media.hpp`

#### Transport

5.5 KB. Leaves out buttons that do nothing.

```cpp
transport(in, {.playing = true, .on_next = [] { next(); }, .on_play = [](bool on) { play(on); }});
```

![Transport](pictures/transport.png)

#### Now playing

12.9 KB. A whole screen. Turning seeks.

```cpp
now_playing(screen, {.title = "Night Drive", .artist = "The Lanterns", .seconds = 230, .on_seek = [](float at) { seek(at); }});
```

![Now playing](pictures/now_playing.png)
