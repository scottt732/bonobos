# Combination lock Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A locker-style combination lock app for BonobOS, with a new API for apps to play notes.

**Architecture:** The firmware gains `bos_tones` (API 5), played by the task that already plays the
chime. The app's lock is plain C++, tested on a computer; its screen and settings shelf are LVGL on top.

**Tech Stack:** ESP-IDF 6.1.1, LVGL 9, C++17 (apps), C++20 (firmware), the store's `./store` tool.

**Spec:** `docs/specs/2026-12-20-combination-lock-design.md`

## Global Constraints

- Never change what is in `bonobos.h`: add, and raise `BOS_API` (to 5).
- Apps get only `bonobos.h`, LVGL and some of the C and C++ libraries; new firmware functions go in
  `firmware/components/app_host/exports.txt`.
- The dial face has the numbers 0 to 39; one detent is one number; clockwise counts up.
- The jingle is our own: no game's melody.
- Commits start with `feat:` or `fix:`; leave `version` in `app.json` alone after it is created.
- Install with `tools/bonobos.py install` / `app`, never `idf.py flash` or `esptool`. Wait for
  "keeping it" before restarting.
- Commit messages end with the session's Co-Authored-By and Claude-Session lines.

---

### Task 1: `bos_tones` in the firmware

**Files:**
- Modify: `sdk/bonobos.h` (after `bos_chime`), `BOS_API` 4 → 5
- Modify: `firmware/components/app_host/chime.cpp`
- Modify: `firmware/components/app_host/exports.txt` (add `bos_tones`, sorted)
- Modify: `docs/apps.md` (one line under sound)

**Interfaces:**
- Produces: `typedef struct { uint16_t hz; uint16_t ms; } bos_tone_t;` and
  `void bos_tones(const bos_tone_t *tones, size_t count);` (hz 0 is a rest; at most 16 notes and 3 s;
  not while someone talks to the device; no buzz).

- [ ] **Step 1: Declare it in `bonobos.h`**

```c
/* A note for bos_tones(). hz 0 is a rest. */
typedef struct {
    uint16_t hz;
    uint16_t ms;
} bos_tone_t;
/* Plays a few notes, up to 16 and 3 seconds in all, on the speaker. Not while someone is talking to the
 * device. A call while notes play replaces them. */
void bos_tones(const bos_tone_t *tones, size_t count);
```

- [ ] **Step 2: Play it from the chime's task.** In `chime.cpp`, make the task play whatever
  `s_sound` holds: a sample function and a length. `bos_chime` sets the bell; `bos_tones` copies the
  notes into a static array and sets a function that plays each note as a soft bell
  (`min(t*400,1) * expf(-4*t) * (sin + 0.3*sin(2.76…))`, like `bell`), notes back to back.

```cpp
struct Sound { float (*sample)(float seconds); size_t length; };
static Sound s_sound;
static bos_tone_t s_tones[16];
static size_t s_tone_count;
static float s_tone_starts[17];

static float tones(float seconds)
{
    size_t i = 0;
    while (i < s_tone_count && seconds >= s_tone_starts[i + 1]) {
        i++;
    }
    if (i == s_tone_count || s_tones[i].hz == 0) {
        return 0;
    }
    const float t = seconds - s_tone_starts[i];
    const float turn = 2 * static_cast<float>(M_PI) * s_tones[i].hz * t;
    return std::clamp(std::min(t * 400, 1.0f) * expf(-4 * t) * (sinf(turn) + 0.3f * sinf(2.76f * turn)) * 0.7f,
                      -1.0f, 1.0f);
}

void bos_tones(const bos_tone_t *notes, size_t count)
{
    if (!notes || !nobody_talks(nullptr)) {
        return;
    }
    s_tone_count = std::min(count, std::size(s_tones));
    float at = 0;
    for (size_t i = 0; i < s_tone_count; i++) {
        s_tones[i] = notes[i];
        s_tone_starts[i] = at;
        at = std::min(at + notes[i].ms / 1000.0f, 3.0f);
    }
    s_tone_starts[s_tone_count] = at;
    play({tones, static_cast<size_t>(at * RATE)});
}
```

  `play(Sound)` stores the sound and starts or notifies the task (what `bos_chime` does now); the task
  reads `s_sound` when notified. `bos_chime` becomes `haptic_play(...)` then `play({bell, RATE * 12 / 10})`.
  The arrays are only written on the LVGL task and read by the chime task after the notify; a call while
  playing may garble the end of the old notes, which is acceptable.

- [ ] **Step 3: Export it.** Add `bos_tones` to `exports.txt` between `bos_stay` and `bos_ui_button`.

- [ ] **Step 4: Build.** `cd firmware && . ~/esp/v6.1.1/esp-idf/export.sh && idf.py reconfigure && ninja -C build`
  Expected: builds; `build/sdk/bonobos.h` has `BOS_API 5`.

- [ ] **Step 5: Commit** `feat: let apps play a few notes`

### Task 2: The lock, tested on a computer

**Files (in `~/elevenrose/bonobos-marketplace`):**
- Create: `apps/lock/src/lock.hpp`, `apps/lock/src/lock.cpp`
- Test: `apps/lock/test/test_lock.cpp`, `apps/lock/test/run.sh`

**Interfaces:**
- Produces:

```cpp
namespace lock {
constexpr int NUMBERS = 40;
struct Styles { bool simplified = true; bool authentic = false; };
enum class Event { None, Locked, Opened, Failed };
class Lock {
public:
    Lock(std::array<int, 3> combination, Styles styles);
    Event turn(int steps);              // + clockwise; one detent at a time. Returns the most important
                                        // event of the turn: Opened, then Failed, then Locked, then None
    int dial() const;                   // 0..39
    int locked_count() const;           // 0..3, of the try furthest along
    std::array<int, 3> locked() const;  // the numbers locked in so far
    bool on_target() const;             // the dial is on the number a live try needs next
    bool is_open() const;
};
}
```

Rules (from the spec): each style is a separate try; both off means Simplified. Either opening opens
the lock; `Failed` only when every active try has failed, and then all start over from where the dial
is, with the failing step counted as the first step of the new try. A turn after opening starts a new
try the same way.

- Simplified: counterclockwise before the first clockwise step only moves. Clockwise then
  counterclockwise locks in the number the dial was on before that step (must be the first);
  counterclockwise then clockwise locks in the second; then it opens on the step that reaches the third.
  A counterclockwise step while dialing the third fails.
- Authentic: clockwise travel must reach 80 steps, and the first counterclockwise step locks in the
  dial's number (must be the first, after ≥ 80 steps). Counterclockwise, count the steps that land on
  the first number; the first clockwise step locks in the second, which needs that count to be exactly 1.
  Then it opens on the step that reaches the third; a counterclockwise step fails.
- `on_target`: Simplified needs the first until it is locked in, then the second, then the third.
  Authentic needs the first only once travel ≥ 80, the second only once the count is 1, then the third.

- [ ] **Step 1: Write the failing tests** (`test_lock.cpp`, plain asserts like Timers' tests)

```cpp
#include "lock.hpp"
#include <cassert>
#include <cstdio>
using lock::Event; using lock::Lock; using lock::Styles;

static Event turns(Lock &l, std::initializer_list<int> moves) { Event e = Event::None; for (int m : moves) e = l.turn(m); return e; }

int main()
{
    // Simplified: right to 12, left to 34, right to 7
    { Lock l({12, 34, 7}, {}); assert(turns(l, {12}) == Event::None); assert(l.dial() == 12);
      assert(l.turn(-18) == Event::Locked); assert(l.locked_count() == 1);
      assert(l.dial() == 34); assert(l.turn(13) == Event::Opened); assert(l.is_open()); }
    // Wrapping: 38 down through 0 counts as counterclockwise; 0 - 1 is 39
    { Lock l({38, 2, 39}, {}); turns(l, {38}); assert(turns(l, {-36}) == Event::Locked); assert(l.dial() == 2);
      assert(turns(l, {37}) == Event::Opened); }
    // Wrong first number fails at the change of direction
    { Lock l({12, 34, 7}, {}); turns(l, {11}); assert(l.turn(-1) == Event::Failed); assert(!l.is_open()); }
    // Counterclockwise before the first clockwise turn only moves
    { Lock l({12, 34, 7}, {}); turns(l, {-5, 17}); assert(l.dial() == 12); assert(l.turn(-18) == Event::Locked); }
    // Opens on reaching the third: no overshoot needed
    { Lock l({5, 1, 3}, {}); turns(l, {5, -4}); assert(l.turn(1) == Event::Locked); assert(l.turn(1) == Event::Opened); }
    // Counterclockwise while dialing the third fails
    { Lock l({5, 1, 30}, {}); turns(l, {5, -4, 3}); assert(l.turn(-1) == Event::Failed); }
    // A turn after opening starts a new try
    { Lock l({5, 1, 3}, {}); turns(l, {5, -4, 2}); assert(l.is_open()); l.turn(1); assert(!l.is_open()); assert(l.locked_count() == 0); }
    // Authentic needs the pass: 12 → 34 counterclockwise without landing on 12 again is wrong
    { Lock l({12, 34, 7}, {false, true}); turns(l, {92}); assert(l.turn(-18) == Event::Locked);
      assert(l.turn(1) == Event::Failed); }
    // Authentic, done right: 92 right, a full turn plus 18 left (lands on 12 once), 13 right
    { Lock l({12, 34, 7}, {false, true}); turns(l, {92, -58}); assert(l.dial() == 34); assert(turns(l, {13}) == Event::Opened); }
    // Authentic: too few turns fails at the first change of direction
    { Lock l({12, 34, 7}, {false, true}); turns(l, {52}); assert(l.turn(-1) == Event::Failed); }
    // Both: Simplified's way opens even with Authentic on, and a fail needs both
    { Lock l({12, 34, 7}, {true, true}); turns(l, {12, -18}); assert(turns(l, {13}) == Event::Opened); }
    { Lock l({12, 34, 7}, {true, true}); turns(l, {92}); assert(l.turn(-58) != Event::Failed); assert(turns(l, {13}) == Event::Opened); }
    // Both off means Simplified
    { Lock l({12, 34, 7}, {false, false}); assert(turns(l, {12, -18, 13}) == Event::Opened); }
    // Training hints
    { Lock l({12, 34, 7}, {}); turns(l, {11}); assert(!l.on_target()); l.turn(1); assert(l.on_target());
      l.turn(-18); assert(l.on_target()); }
    { Lock l({12, 34, 7}, {false, true}); turns(l, {12}); assert(!l.on_target()); turns(l, {80}); assert(l.on_target()); }
    puts("lock: all passed");
}
```

  `run.sh` is Timers' with `test_lock.cpp ../src/lock.cpp`.

- [ ] **Step 2: Run** `sh apps/lock/test/run.sh` — Expected: fails to compile (no `lock.hpp`).

- [ ] **Step 3: Implement `lock.hpp/.cpp`** with one `Try` per style: `{style, phase, travel, passes,
  last_direction, failed}` and a `step(int direction)` that applies one detent to the dial and to each live
  try, following the rules above. `Lock::turn` loops `abs(steps)` times over `step(sign)`.

- [ ] **Step 4: Run** `sh apps/lock/test/run.sh` — Expected: `lock: all passed`.

- [ ] **Step 5: Commit** `feat: a locker's combination lock`

### Task 3: The screen and the shelf

**Files:**
- Create: `apps/lock/src/app.cpp`, `apps/lock/app.json`, `apps/lock/icon.png` (made by a
  `make_icon.py` like Timers': a dial with a shackle)

**Interfaces:**
- Consumes: `lock::Lock` from Task 2; `bos_tones`, `bos_buzz`, `bos_menu`, `bos_get_int`,
  `bos_set_int`, `bos_ui_*` from the SDK.

- [ ] **Step 1: `app.json`** `{"id": "lock", "name": "Lock", "version": "0.1.0", "api": 5,
  "description": "Open it like a locker: right, left, right"}`

- [ ] **Step 2: The screen.** In `open`: a dial face (an `lv_obj` circle, 40 tick marks via
  `lv_line`, numbers every 5) rotated with `lv_obj_set_style_transform_rotation` by `-dial * 90`
  tenths of a degree (3600 / 40); a fixed triangle marker at the top; a label below with the numbers
  locked in (`12 · 34 · __`); a shackle (an arc) above the dial. `turn(steps)` feeds the lock and:
  - `Locked`: refresh the label.
  - `Opened`: animate the shackle up 30 px over 250 ms, show "Open", play the jingle:
    `{{523,110},{659,110},{784,110},{1047,160},{0,60},{1319,420}}`.
  - `Failed`: shake the dial ±12 px three times over 300 ms, clear the label.
  - Training on and `on_target()` after the turn: `bos_buzz({30}, 1)`.

- [ ] **Step 3: Settings.** In `start`, read `first`, `second`, `third` (0), `simplified` (1),
  `authentic` (0), `training` (0) with `bos_get_int`. `open` calls `bos_menu(self, fill_menu, menu_turn)`.
  `fill_menu`: `bos_ui_column`; a row of three boxes (`bos_ui_button` with `"%02d"`), the tapped one
  selected (outlined); `menu_turn` changes the selected box, wrapping 0–39; three rows with `lv_switch`
  for Simplified, Authentic and Training; a **Done** button that saves with `bos_set_int`, rebuilds the
  `Lock` and calls `bos_menu_close`. Forget the boxes at `LV_EVENT_DELETE` of the page.

- [ ] **Step 4: Build** `BONOBOS_SDK=~/elevenrose/bonobos/firmware/build/sdk ./store build --test-key`
  Expected: `dist/` has the lock package.

- [ ] **Step 5: Commit** `feat: a combination lock app`

### Task 4: On the knob

- [ ] **Step 1:** Note the picked font (Settings → Font). `tools/bonobos.py say "Installing a test build"`,
  then `python tools/bonobos.py install` from `firmware`, and wait for "keeping it".
- [ ] **Step 2:** `python tools/bonobos.py app ~/elevenrose/bonobos-marketplace/dist` to install the app.
- [ ] **Step 3:** By hand: set 12-34-07 on the shelf, open it both ways, fail it, turn Training on and
  feel the buzz, hear the jingle. Check the log for crashes:
  `python tools/bonobos.py log | tr -d '\000' | grep -a -i 'guru\|lock'`.
- [ ] **Step 4:** Push `bonobos` (`main`) and the store branch. The store's CI needs an SDK release with
  API 5: that comes from merging BonobOS's release PR, then `./store sdk vX.Y.Z` — ask first.
