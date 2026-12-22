# xlinx

xlinx runs on a computer and lets devices control websites and other apps. This one shows what xlinx sends it, such as
pictures or a list, and sends back turns of the dial and touches. The firmware keeps the connection; the app `xlinx` in the
marketplace draws. It comes to the front by itself when there is something to control and leaves when that ends. If you
leave it by hand, it stays away until the next thing.

## Setting it up

The device and xlinx meet at an MQTT broker. With the broker's settings in the variables that xlinx itself uses:

    export XLINX_MQTT__HOST=broker.example XLINX_MQTT__USERNAME=... XLINX_MQTT__PASSWORD=...
    tools/bonobos.py xlinx

| | |
|---|---|
| `XLINX_MQTT__PORT` | 1883 unless set |
| `XLINX_MQTT__USE_TLS=true` | An encrypted connection. The broker's certificate must be from a public authority |
| `--uri mqtts://broker.example:8883` | Instead of host, port and TLS |
| `--anonymous` | The broker has no accounts |
| `--prefix` | What the topics start with, `xlinx` unless set |
| `--off` | Stop. The account stays stored but isn't used |

The device restarts with the new settings. **Use the cable, or a network you trust**: over Wi-Fi the password is sent
unencrypted, and so is everything on an `mqtt://` connection. They are kept in `config.json` on the device, which every
app can read.

Then install the app `xlinx`. Until something is sent to it, it shows the device's name, such as `knob-3f2a`, by which
xlinx knows it.

## Touch and dial

| | |
|---|---|
| Turn | To the next picture, entry or second |
| Tap, hold, swipe | What xlinx says it does there |
| Pull down from the top edge | What can be done with what is shown, such as saving it |
| "Device" at the top of that menu | The device's own Wi-Fi, volume and brightness |
| Swipe up, or drag the grip | Close the menu, without choosing |

When there is nothing to do, the top edge gives the device's own panel straight away. If the menu says "The page didn't
answer", xlinx or the website is gone or busy.

`firmware/boards/<board>/xlinx.json` describes the dial, screen and gestures to xlinx. The menu is a component of its own
there: `menu`, with the gestures `open` and `close`. A website opens something in it in xlinx's settings, not here.

## Coming from the older knob firmware

BonobOS grew out of a firmware for the same knob that had `tools/knob.py`. The partitions are the same, and settings are in
the same file with the same names, so Wi-Fi, the xlinx broker and the knob's name in xlinx stay. **Nothing has to be typed
again.** What does change:

- **The first install needs the cable**: `tools/bonobos.py flash`. Don't add `--files` unless something is broken. The two
  computer links don't understand each other, so `knob.py` can't install BonobOS and `bonobos.py` can't send to a knob.
- **Allow computers again** for Wi-Fi: Settings > Update on the device, then `tools/bonobos.py pair <address>`.
- **Install the apps again.** Old ones are signed for the other firmware and don't show up. What they saved in `data` stays,
  and an app with the same id finds it.
- **The top edge** belongs to the menu now. A swipe down that starts inside the picture does what it did.

To go back, run `tools/knob.py flash` from the older firmware with the cable connected, and install its apps with
`tools/knob.py install`. The settings are still there.
