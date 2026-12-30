# Working on BonobOS

Someone may be using the device you test on, in their kitchen. How to build and install is in [README.md](README.md), and
how things work is in `docs`. This file is what cost time to find out.

## Say what you are doing on the screen

An unexplained freeze looks like a broken device. Before you use it:

| You want to | Use |
|---|---|
| Install what you built | `tools/bonobos.py install`. Shows progress, sends only what changed, can be undone |
| Run a test that takes over the screen or restarts it | `tools/bonobos.py say "Running tests"` beforehand; it ends when the tool does. After a restart, say it again |
| Report steps from a Python script | `device.show(title, text, percent)`, then `device.close("Done")`, from `tools/bonobos.py` |
| Repair a device that won't start, or do the first install | `tools/bonobos.py flash`, with `--files` to rewrite the app flash too |

- **Don't run `idf.py flash` or `esptool` directly.** They stop the firmware without a word.
  `bonobos.py flash` puts up a notice first, which stays on the screen. It can't show progress.
- **Tell the person too**, and say when the device is theirs again. Say it before tests that restart it
  or press buttons by themselves.
- The notice is refused while an app is busy, such as one that runs water, because it would hide Stop. Wait; don't work around it.
- New code that takes over the screen or stops the firmware needs a notice as well:
  `components/host_link/notice.hpp`.

## The serial port

- Opening it normally restarts the device. Keep DTR and RTS both on and turn off `HUPCL`, as `Cable` in
  `tools/bonobos.py` does.
- `tools/bonobos.py log` shows the log over Wi-Fi as well, from before you connected. Prefer it: it needs no cable.
- The log is at 2,000,000 baud. It contains NUL bytes: use `tr -d '\000' | grep -a`.
- macOS refuses to change settings of a port that is already at 2,000,000 baud: open at 115,200 and change that last.
- The log is silent while a computer uses the link, so nothing in it then doesn't mean a crash.
- Only one program can use the port. `bonobos.py` uses Wi-Fi instead when given `--address`.
- If the port is there but `esptool` gets no answer, unplug the cable and plug it in again. With the
  USB-C plug turned the other way, there is no serial port at all.

## What crashes it

- **A stack that is nearly full.** In a "Stack protection fault", don't believe the bounds. If its address is the start of `_interrupt_handler`, the
  task that is named ran out of stack, though the bounds shown are those of the interrupt stack: ESP-IDF switches them
  before it reports. The bytes "never used" are also too hopeful, as a frame may be larger than what was written in it.
- **Flash writes from a stack in PSRAM.** Anything that touches `/flash`, NVS or OTA needs a task with
  its stack in internal RAM: the main task, the LVGL task, or `flash_files::run`. The memory card's
  worker has its stack in PSRAM, so don't use `/flash` there.
- **Running code from the PSRAM heap.** It is locked as data. Loaded apps need their pages mapped a second
  time: `docs/apps.md`, "What was learned while building this".
- **Tests that crash again after every restart.** After 20 seconds the build is kept, so it doesn't roll
  back. Delete the file that starts the test before running it.
- **Renaming what isn't ours.** Names such as `gpio_knob_cw` come from the board definition in `managed_components`. A wrong one
  builds fine and stops the start.
- **Sockets before Wi-Fi.** `socket()` aborts until `wifi_service_init` has run, so start network tasks after it in `main.cpp`.
- **LVGL without its lock.** From any other task, hold `board_display_lock(-1)`. Don't hold it while
  waiting for something or reading files: the screen stops.
- **Objects on top swallow touches.** The status bar is on the system layer, above the top layer, and LVGL objects
  take touches unless `LV_OBJ_FLAG_CLICKABLE` is cleared. Try a gesture on the home screen and in an app.
- **Guessing at LVGL objects.** Other code puts objects on the system and top layers. Check an object's
  class before reading it as a label.
- **Callbacks after a page closed.** Work that ends later must check that the page is still there. See
  the `weak_ptr` in `LicensesPage.cpp`.
- **Fonts.** A damaged font file can crash the renderer, so `app_fonts` checks them. A crash within
  10 seconds of starting also switches a picked font back to the built-in one. Any crash does that, so
  **a crashing test build loses the person's font**. Note it first and put it back.

## Wake words

- `wake_word` runs microWakeWord models with TensorFlow Lite Micro, on the voice task. It needs a 12 KB stack: the fast
  kernels for this chip use far more than the usual ones.
- The sound goes to one program at a time. The voice task only listens for a word while nobody else has it, so there is
  no wake word while Bluetooth or USB sound plays.
- Words in use are in `/flash/data/.wakewords`. If the device crashes within 10 seconds of loading them, the next start
  deletes them.
- The numbers in `Features` are those the models were trained with. Changing any of them makes every model deaf.

## Assistants

- Home Assistant keeps which assistant answers, in a `select` entity on this device. `voice/assistant_choice.cpp` asks for it
  with a template and changes it there. Nothing about it is stored here.
- There is such a select for each wake word, but Home Assistant only uses another one than the first when the request says which
  word was heard. `ha_link` doesn't send that yet, so Settings > Home Assistant > Voice offers the first one only.

## Apps

- The home screen is one ordered list (`AppLauncher::_order`); `arrange()` places every icon from it. Don't put an
  icon on a page yourself. The order is saved under `home` in `/flash/config.json`.
- They run on the LVGL task, from `apps/<id>`. `bonobos.h` is all they get besides LVGL and some of the C and C++ libraries.
  Never change or remove what is in it: add, and raise `BOS_API`.
- "uses what BonobOS doesn't offer to apps" in the build: add the function to `firmware/components/app_host/exports.txt` if
  every later firmware can keep offering it.
- `sdk/` becomes `firmware/build/sdk` in a build. `make_sdk.py` asks the compiler which headers apps need, so there is no
  list to maintain. The firmware build and stores both build apps with `sdk/store.py`.
- `sdk/arxenal` is a copy: `sdk/take_arxenal.sh` replaces all of it. Change the kit in its own repository. If it then needs a function
  that isn't offered, the build of `apps/arxenal-gallery` says which. `store.py` links it as a library, or what no app uses would stay in it.
- `bos_stay` keeps an app running after it is closed and after a restart. `data/<id>/stays` becomes `starting` for the first
  20 seconds after a restart, so an app that crashes isn't started again.
- `bos_ha_ask` has Home Assistant render a template. Its templates are strict: a missing attribute is an error, so use
  `s.attributes.get('x', '')`, and `response['items']` instead of `response.items`.
- `entity_picture` contains a secret that changes. Follow the attribute, and keep it out of the log.
- `bos_menu` gives an app its own page in the pull-down panel. What it fills in is deleted before the app leaves memory.
- That page is also deleted when someone goes on to the device's own panel, not only when the panel closes. Delete what
  belongs to it at its `LV_EVENT_DELETE`. Calling `bos_menu` while it is there closes the panel.
- What counts as a tap or a swipe with two fingers is in `two_fingers/include/two_fingers.hpp`, with a test. LVGL gets one finger or none,
  never two. The touch driver is ours (`esp_lcd_touch_cst9217`), as the published one reads one finger.
- What counts as a pull from the top edge is in `control_panel/pull.hpp`, with a test. Try changes there on the device too:
  swipe sideways and down in an app, close below the edge.
- The glass behind the panel is one blurred picture taken when the pull starts (0.1 s). Don't blur per frame.
- Leaving an app with Home only pauses it; Back closes it. Three run at once, then the oldest is closed.
- PSRAM in use after loading pictures is given back about two minutes later, so wait before calling it a leak.
- An LVGL update can change its structures, which breaks installed apps. Raise the API and rebuild them.
- Constructors of globals run before the app can use the device. Read settings in `start`.
- To look up a crash at `0x4a......`: subtract the address in "Loaded at", and use `dist/apps/<id>/app.full.so` of exactly
  that build with `addr2line`.

## xlinx

- `firmware/components/xlinx_core` and a board's `xlinx.json` are copies. Change them in xlinx (`sdks/esp-idf/xlinx`) and
  run `sync-to-bonobos.sh` there, which also updates the app's copy in the marketplace. `VERSION` says what they came from.
- `xlinx_link` is ours: settings, the MQTT client and its tasks. Nothing of it runs until the device is set up.
- Nothing in the firmware or the app may be about one website. What a website offers comes in the state it is sent.
- An app that hides the microphone's edge (`bos_hide_microphone`) has no panel, so no `bos_menu` either.

## What fails quietly

- **Wake word arbitration** (`voice/neighbors.cpp`) uses broadcasts, which don't leave a network. Without a "listens for wake
  words too" in the log, no other device was heard, and this one answers right away.
- **Flash above 16 MB can't be mapped.** Both firmware slots must end below `0x1000000`, or every update
  is refused. Files above it are read into memory.
- **Updates roll back by themselves.** New firmware is kept after 20 seconds with Wi-Fi, or 3 minutes
  without. A restart before that goes back to the old one. If your change seems to be missing, look
  for `updater: Running <version> from <slot>` in the log. Wait for "keeping it" before restarting.
- **Serial input that arrives before the driver starts** fills the hardware's buffer, which then never
  reports more. Call `uart_flush_input` after installing the driver.
- **`idf.py build` keeps the old version name** after a commit. Run `idf.py reconfigure` first.
- **LVGL symbols** such as `LV_SYMBOL_OK` are only in the built-in font: `app_fonts::built_in(size)`.
- **Wi-Fi loses packets in bursts**, though pings look perfect. lwIP kept only 4 out-of-order packets, so
  the rest were resent one at a time and transfers stalled for over 20 seconds. Keep the two settings
  explained in `sdkconfig.defaults`, and don't send more at once than the Wi-Fi buffers hold. On a Mac,
  `getsockopt(6, 0x106, 200)` shows the resends.
- **Wi-Fi has good and bad spells.** In a bad one a 75 KB picture stalled for up to 18 seconds, an hour later
  400 in a row took under 2. Changing the TCP window made no difference. Compare settings by alternating them
  in one run, not in two, and give up on a stalled transfer instead of waiting (`pictures.cpp`).
- **A weak signal looks like a bug elsewhere**: choppy speech, lost connections, slow installs. Look for `dBm` in the log
  first. Below about -75 it hardly works. Three feet and another USB port once made 20 dB of difference.
- It looks for a stronger access point when below -67 dBm and idle (`wifi_service.c`): more often, and for less gain, below
  -75. The log lists every one it heard. Changing takes about 5 s, and Home Assistant comes back some seconds later. The
  radio only has 2.4 GHz. While Settings > WLAN > Diagnostics is open it looks every 6 s: walk around with that page open to
  see it change.
- **Wi-Fi power saving can't be turned off** while Bluetooth is on, so answers take up to 200 ms.
- **One good run proves little over Wi-Fi.** The stall came in about one of four. Repeat it.

## "Store access fault" before `app_main`

In `prvInitialiseNewTask`, at a good address near `0x4ff5a7c0`, mostly at the first start after an update, which then gets
undone ("The device went back to"). It is a fault of the chip that a setting of ESP-IDF 6.1 brings out, and depends on how the
code happens to lie. `avoid_cache_livelock` in `main.cpp` changes the setting back:
https://github.com/espressif/esp-idf/issues/19369. Without it, 2 of 3 first starts after an update failed, and 1 of 32 plain
restarts. With it, none of 10 after an update. So test the start after an update, not just restarts. Remove it once ESP-IDF has a fix.

## Finding a crash

The log begins with the end of what was logged before the last restart ("Before this start"), 8 KB of it, also after a hang
(`host_link/last_words.hpp`). It lies in the chip's low-power memory, which loses it only without power. So read
`tools/bonobos.py log` first. It holds one start: read it before the next restart.

"Not a planned restart: hung (7)" is the hardware's watchdog: the cores couldn't even answer its first warning, so there is no
"Guru Meditation". The ROM then prints where each core stood ("Saved PC"), but only over the cable, at once after the restart.

1. Save the log from "Guru Meditation" on, and the `.elf` of exactly that build.
2. Run `riscv32-esp-elf-addr2line -pfiaCe build/bonobos.elf <addresses>` on `MEPC`, `RA` and the
   `0x48…` and `0x4ff…` values in the stack dump.
3. Check whether it is your test code before changing the firmware.

## Versions and CI

- CI (`.github/workflows/ci.yaml`) runs the tests that need no device and builds everything. It can't test screens.
- Start commits with `fix:`, `feat:` or `feat!:`. release-please makes the version and changelog from them.
- Keep the firmware's signing key out of CI: whoever can change a workflow could sign firmware for people's devices. CI builds
  with a throwaway key, so its firmware can't be installed as an update.

## Testing

- Message format, Home Assistant and voice logic have tests that run on a computer:
  `firmware/components/*/test/run.sh`. Prefer those. `apps/arxenal-gallery/test/run.sh` runs the app with a stand-in for the device.
  `tools/sim` has the display, the finger and the clock that tests of screens use.
- For screens, a temporary `main/uitest.cpp` can press buttons and print `lv_snapshot_take` pictures to
  the log. Remove it before committing, and install the clean build afterwards.
- Apps may control real things, such as a faucet. Ask before a test does.

## Never

- Burn eFuses, or turn on secure boot or flash encryption, without a clear yes. It can't be undone.
- Commit or share `firmware/update_signing_key.pem`, or a copy of the flash: that has the Wi-Fi password.
- Copy code from ESPHome's C++, which is GPL. `ha_link` is our own.
- Add a library or font without its license. See Licenses in the README.
