# Apps

To write one, start from [the marketplace template](https://github.com/xlinx-net/bonobos-marketplace-template), which
needs no ESP-IDF. This page is about how apps work.

## What an app is

Native code, usually C++, in one file (`app.so`) that the firmware reads into memory and starts with Espressif's
`elf_loader`. It draws with LVGL, which the firmware shares. Everything else goes through one C header,
[`bonobos.h`](../sdk/bonobos.h). C, because C++ interfaces break when either side is built differently.

Most apps are 10 to 100 KB and open in about 0.1 s, most of which is checking the signature. An app leaves memory
once it was closed and no longer says it is busy, unless it asked to stay.

`api` in `app.json` is the version of `bonobos.h` the app needs. Functions are only ever added, and raise it. An app
that needs newer firmware says so instead of starting.

The SDK also has [Arxenal](../sdk/arxenal/README.md), a kit of components in several skins, which work by touch and with a dial:
`#include "arxenal/arxenal.hpp"`. What an app uses of it is compiled into the app: 40 KB for an empty page, and 180 KB with a
fader, a dial, a hand of cards and a reading. The kit's own README says how each component is made. On this device:

- **The app needs API 14.** Older firmware lacks functions that the kit calls, and says "This app needs newer firmware" instead of starting it.
- `Fonts` are `bos_font(20)`, `bos_font(26)`, `bos_font(34)` and `bos_font(44)`.
- The dial turns and can't be pressed: set `dial_turns_only` in the `Metrics`, and a tap beside a component is the press.
- The status bar is over the top 52 pixels: `inset_top = 52`.
- `turn()` comes from the dial's own task, which has little stack. Note the steps there, and hand them to the stage in `tick()`.
- `arxenal/a2ui.hpp` shows what an agent describes. An app that doesn't include it has nothing of it. With it, all components are in
  the app: more than 1 MB.

`apps/arxenal-gallery` shows all components, and is an example of all this. The kit has a repository of its own, and
`sdk/take_arxenal.sh <its folder>` takes a newer one from there. The kit that was here before, `kit/kit.hpp`, is gone: Arxenal began as it,
and has the same components in the namespace `arx`.

For sound, an app can buzz (`bos_buzz`), ring the alarm (`bos_chime`) or, since API 5, play up to 16 notes of its own
(`bos_tones`). Both sounds use the speaker at the device's volume, and neither plays while someone talks to the device.

Since API 6 an app can show what [xlinx](xlinx.md) sends to the device, and send touches and turns back (`bos_xlinx_*`).
Since API 7 it can also say why there is no connection (`bos_xlinx_trouble`).

Since API 8 an app has the pictures of [Phosphor Icons](https://phosphoricons.com), by name (`bos_icon`, `bos_font_icons`).
Since API 9 it can draw which pictures of a gallery are picked or set aside (`bos_xlinx_item_mark`).
Since API 10 it can open a message that an app has for the person (`bos_xlinx_waiting`, `bos_xlinx_notice_opens`).
Since API 11 it can take a tap or a swipe with two fingers (`bos_two_fingers`). Widgets get nothing of those.
Since API 12 it can show who plays a song, and what a tap does (`bos_xlinx_value_more`).
Since API 13 it can tell what is only to be read, and what is only believed to be so (`bos_xlinx_entry_more`, `bos_xlinx_value_assumed`),
and say that a question was there to be read (`bos_xlinx_shows_all_of`).
Since API 14 it can use Arxenal without bringing functions of its own for it, such as turned letters, triangles and more of the
C library's mathematics, and ask how much memory there is and how much of LVGL's stack was never used (`bos_memory`).
Since API 15 it can read all that xlinx sent, as JSON (`bos_xlinx_state`, `bos_xlinx_ahead`), say what else of xlinx it can draw
(`bos_xlinx_draws`), and say where a finger puts a value (`bos_xlinx_drag`). The firmware has cJSON for it.
Since API 16 it can show where a finger has put a value in a row of xlinx (`bos_xlinx_ahead_of`).

An app says in `app.json` which API it needs, and one built for 16 runs on no firmware before it. So install the firmware first.

## Folders

The app flash (15 MB) has:

```
apps/
  timers/                    one folder per app, named by its id
    app.json                 what it is
    app.so                   the program
    icon.png                 112 x 112
    assets/  fonts/          read-only files of the app
    licenses/<type>/<name>.txt
    signature                who made the files above, and that they are unchanged
data/
  timers/                    what the app saves
fonts/  licenses/            of the system
config.json  stores.json     settings, and the stores allowed on this device
```

```json
{
  "id": "timers",
  "name": "Timers",
  "version": "1.2.0",
  "api": 3,
  "description": "Several timers at once"
}
```

- An id is lowercase letters, digits and hyphens. It never changes, even if the app is renamed.
- An app never writes to its own folder. Updating replaces it, and `data/<id>` stays.
- Installing is all or nothing. Files arrive in `apps/.new-<id>`, are checked, and only then take the old folder's place.

## Trust

**Native code is not walled off.** An app can do whatever the firmware can, such as read the Wi-Fi password or use Home
Assistant. So the question is who made it, not what it asks for.

| Signed by | What happens |
|---|---|
| The firmware's key | Installs. These come with BonobOS |
| The official marketplace | Installs |
| A store this device doesn't know | The screen shows its name and a code of its key, and asks |
| A store you allowed | Installs |
| Another store than the installed app with this id | Refused. Remove the other one first |
| Nobody, or the files don't match | Refused |

The store gives its own name, so the name proves nothing. The code does: compare it with what `store.py key` shows the
store's owner. Only someone at the device can allow a store, not a computer. The signature is checked when installing and
before every start.

`signature` is a list (`bonobos app 1`, then lines of `<sha256> <path>`) signed with RSA-3072 by `espsecure`, in the
format of signed firmware. Files that aren't in it are removed.

## Stores

A store is a Git repository with any number of apps and one key. Its CI builds and signs them, and puts them on the
branch `store` the way devices read them:

```
index.json                   name, key and a list of the apps
apps/<id>/...                each package, not packed
```

The index only says what there is. What gets installed is decided by the signature.

## What was learned while building this

On 2026-12-19 a 7.5 KB C++ app, sent to the app flash, was loaded, drew with LVGL, closed and unloaded
101 times. It used virtual functions, globals with destructors, `std::map`, `std::function`, a timer and
custom drawing. It loaded in 3 to 6 ms, every object was destroyed, and no memory was lost.

- `elf_loader` 2.1.0 is Apache-2.0. Add it to `software_licenses.cmake`.
- **The PSRAM heap can't run code.** ESP-IDF locks it as data until the next restart, and the loader's own
  allocation crashes with "Instruction access fault". Don't turn that protection off: it also keeps the
  firmware's code read-only. Instead take whole 64 KB pages from the heap and map them a second time with
  `esp_mmu_map` (`EXEC | READ | 32BIT`, `PADDR_SHARED`). The second address can run. Write the heap's
  address out of the cache first, and use only the second one. `--wrap=esp_elf_malloc` does this without
  changing the loader.
- An app's pages are writable and runnable, because the loader keeps code and data in one block.
- Link apps with `-Bsymbolic`, and give them `__dso_handle`, `__cxa_atexit` and a destructor that runs
  what was registered. The loader does not.
- **The loader does not notice most damage.** Files cut short were all refused, but of 500 files with four
  flipped bits it accepted 228. Only the signature finds those, so check it before every load.
- A function the firmware lacks is refused with `-ENOSYS`, not a crash.
- Exceptions were off in the app and are untested. Without them an app that runs out of memory aborts.
- The compiler's math helpers (libgcc) can't be linked into an app, so the firmware offers them.
- Not tested: many apps loaded at once.

