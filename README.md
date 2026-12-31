<p align="center"><img src="brand/bonobos.png" width="160" alt="BonobOS"></p>

# BonobOS

A small operating system for ESP32-P4 devices with a touch screen. It has a home screen, settings, a link to Home
Assistant with voice, updates that undo themselves when they fail, and apps that you install without flashing firmware.

It is a hobby project and young: expect rough edges.

## Devices

| Device | |
|---|---|
| [Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75](https://docs.waveshare.com/ESP32-P4-Knob-Touch-AMOLED-1.75) | Works. Round 466 x 466 screen, dial, microphones, speaker |

Waveshare's ESP32-P4-WIFI6-POE-ETH is a candidate for the next one. What differs between devices is in
[`firmware/boards`](firmware/boards/README.md).

## Repositories

| | |
|---|---|
| **bonobos** | The system and the kit for building apps |
| [bonobos-marketplace](https://github.com/xlinx-net/bonobos-marketplace) | The official apps |
| [bonobos-marketplace-template](https://github.com/xlinx-net/bonobos-marketplace-template) | Start here to make your own apps, public or private |

## Install

You need [ESP-IDF 6.1.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32p4/get-started/) and a signing key.
The device only takes updates signed with the key of the firmware it runs, so keep a copy of yours:

    cd firmware
    espsecure generate-signing-key --version 2 --scheme rsa3072 update_signing_key.pem
    idf.py build
    ../tools/bonobos.py flash --files

The first install goes by cable and replaces what is on the device, so [save the original
firmware](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/esptool/basic-commands.html#read-flash-contents-read-flash)
first if you want it back. It doesn't touch eFuses.

After that, send changes with `tools/bonobos.py install`. The screen shows the progress, only what changed is sent, and
settings stay. It uses the cable or Wi-Fi: open Settings > System > Update on the device once and run
`tools/bonobos.py pair <address>` (needs Python's `cryptography`). An update that doesn't get going is undone by the next restart.
Devices can also find updates on the internet by themselves: see [docs/updates.md](docs/updates.md).

`tools/bonobos.py --help` has the rest. [How the link works](docs/computer-link.md).

## Apps

[How apps work, and who can install them](docs/apps.md). **Apps are native code and can do anything the firmware can**,
so a device asks before it accepts a store it doesn't know.

The firmware build makes the app SDK in `firmware/build/sdk`. Stores download it from this repository's releases.

## Websites on the dial

With [xlinx](docs/xlinx.md) running on a computer, the device controls websites: pictures, lists and videos on the screen,
and what can be done with them in the menu that is pulled down from the top. It is off until you set it up.

## Home Assistant

The device shows up in Home Assistant by itself, through its ESPHome integration. For apps that run actions, and to
choose the assistant on the device, allow it under "Allow the device to perform Home Assistant actions". No token or
password is stored on the device.

Settings > Home Assistant on the device says how that stands, and turns it off. It also has the address to type into Home
Assistant if that can't find the device, as when they are in different parts of the network (VLANs): add the ESPHome
integration there by hand. Home Assistant connects to the device, not the other way round, so it has to be able to reach
port 6053.

It tells Home Assistant the name of its Wi-Fi network and the signal strength, under Diagnostic. The signal is only sent when
it changed by 5 dB or more, at most once a minute, and Home Assistant keeps no long-term statistics of it.

**The connection is not encrypted yet**, so use it only in a network you trust.

## Using it

- Swipe down from the top edge, over any app, for volume, brightness, Wi-Fi, Bluetooth and the
  microphone. Below them are the apps that are open: tap one to go to it, or its cross to close it.
- Settings > WLAN > Diagnostics, below the networks, has the signal, access point, channel and addresses, for when the
  network is slow.
- Settings > Appearance has wallpapers and fonts. Add your own on the memory card, in `pictures` (JPEG, PNG) and `fonts`
  (`.ttf`, `.otf`). If the device crashes within 10 seconds of starting with a new font, it goes back to the built-in one.
- Settings > Home Assistant > Voice picks who answers in Home Assistant, and up to three wake words that make the device listen. It finds
  them by itself and sends no sound anywhere until then. [More about talking to it](docs/voice.md).
  Add your own on the memory card, in `wakewords`: a [microWakeWord](https://github.com/kahrendt/microWakeWord) model
  (`.tflite`) and its `.json` with the same name.
  Or send it from a computer: `tools/bonobos.py wakeword <file.tflite>`.
  With [Kiosk Satellite](https://github.com/jxlarrea/kiosk-satellite) kiosks on the same network that have "wake word
  arbitration" on, only the device that heard the word best answers. It needs the same wake word on all of them.
- On the Waveshare board, with the USB-C plug turned the other way, Settings > System > Storage shows the memory card on a computer.

## License

[Apache 2.0](LICENSE). BonobOS started from Waveshare's factory firmware for the board above and uses Espressif's ESP-Brookesia, both
Apache 2.0 as well; see [NOTICE](NOTICE). Settings > About > Licenses on the device lists all software and fonts in it. A new library
has to be added to `firmware/components/flash_files/software_licenses.cmake`.

BonobOS is not connected to Waveshare, Espressif, Home Assistant, or the clothing brand Bonobos.
