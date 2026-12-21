# Combination lock

An app that opens like a school locker: turn the dial to three numbers, changing
direction between them. It is for fun, not security. Once it works well it can
become the lock screen, which needs a design of its own.

## Dialing

The dial face has the numbers 0 to 39. Each detent of the dial moves it one
number: clockwise counts up, counterclockwise counts down, and it wraps around.
Opening the app starts it at 0.

Two styles open the lock. Each can be turned on or off in the settings, and
either one opens it when both are on. If both are off, Simplified is used.

- **Simplified.** Turn clockwise to the first number, counterclockwise to the
  second, then clockwise to the third. Turning counterclockwise after turning
  clockwise locks in the first number, and turning clockwise again locks in the
  second. If those two are right, it opens as soon as the dial reaches the third.
  Counterclockwise turns before the first clockwise one only move the dial.
- **Authentic.** Turn clockwise at least two full turns and stop on the first
  number. Turn counterclockwise, passing the first number once, and stop on the
  second. Turn clockwise straight to the third. It opens as soon as the dial
  reaches the third number.

A wrong number locked in, or in Authentic too few turns or passing the first
number more than once, ends the try: the dial shakes and the lock starts over
from where the dial is. Nothing counts tries or slows them down. When both
styles are on, the try ends only when both have failed.

**Training**, a setting, gives a short buzz of the vibration motor whenever the
dial is on the number the current step needs.

## Screen

- A round dial face with the numbers and tick marks, turning under a fixed
  marker at the top.
- Below it, the numbers locked in so far: `12 · 34 · __`.
- When it opens, the shackle pops up, a short rising jingle plays and "Open"
  shows. Any turn after that starts a new try.

The jingle is our own: a few rising notes, in the spirit of finding a secret,
not a copy of any game's music.

## Settings

On the app's pull-down shelf (`bos_menu`):

- **Combination**: three boxes, `## - ## - ##`. Turning the dial changes the
  selected box from 0 to 39, tapping a box selects it, and Done saves.
- **Simplified**, **Authentic** and **Training** switches.

Settings are kept with `bos_setting_*` in the app's own data. Until a
combination is set, it is 0-0-0.

## Sound for apps

Apps can buzz (`bos_buzz`) but can only play the alarm chime. A new function
lets them play a few notes:

```c
typedef struct { uint16_t hz; uint16_t ms; } bos_tone_t;  /* hz 0 is a rest */
/* Plays a few notes, up to 16 and 3 seconds. Not while someone is talking to the device. */
void bos_tones(const bos_tone_t *tones, size_t count);
```

It goes into `bonobos.h` and `exports.txt`, and `BOS_API` rises to 5. Nothing
already there changes. It uses the same speaker path as `bos_chime`, at the
volume set for the device.

## Code

- `lock.hpp/.cpp`: the lock, in plain C++ with no LVGL, so it is tested on a
  computer. It takes steps, a combination and the styles, and reports the dial
  position, the numbers locked in, whether to hint, and when it opens or fails.
- `main.cpp`: the screen and the shelf, which feed the dial into the lock and
  show what it reports.
- The app lives in the public store, `bonobos-marketplace/apps/lock`, and needs
  API 5.

## Tests

- On a computer, `test/run.sh`: both styles, overshooting, passing the first
  number too often or not at all, wrong numbers, both styles on at once,
  wrapping past 0 and 39, and training hints.
- On the knob, by hand: the dial, the settings shelf, the buzz and the jingle.

## Later

Making it the lock screen: when it locks, what still works while it is locked
(voice, the faucet's Stop), and a way back in if the combination is forgotten.
