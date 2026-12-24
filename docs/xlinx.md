# xlinx

xlinx runs on a computer and lets devices control websites and other apps. This one shows what xlinx sends it, such as
pictures or a list, and sends back turns of the dial and touches. The firmware keeps the connection; the app `xlinx` in the
marketplace draws. It comes to the front by itself when there is something to control and leaves when that ends. If you
leave it by hand, it stays away until the next thing.

## Setting it up

With the xlinx app on a Mac and its own engine, there is nothing to type: Engine > Let them connect to this Mac, then *Add a device* with the
cable connected. The device then trusts the certificate of that Mac and no other, finds the Mac by its `.local` name, and loads its
pictures encrypted. It leaves the broker it had. If the Mac gets another name, add the device again.

Otherwise the device and xlinx meet at an MQTT broker. Connect the cable, and use the variables that xlinx itself uses:

    export XLINX_MQTT__HOST=broker.example XLINX_MQTT__USERNAME=...
    tools/bonobos.py xlinx

It asks for the password, unless `XLINX_MQTT__PASSWORD` is set. There is no option for it, because other programs can see
a command line. Nothing else has to be set: `PRE_COMMIT_ALLOW_NO_CONFIG`, for one, is only for commits in the xlinx
repository.

| | |
|---|---|
| `XLINX_MQTT__PORT` | 1883 unless set |
| `XLINX_MQTT__USE_TLS=true` | An encrypted connection. The broker's certificate must be from a public authority |
| `--uri mqtts://broker.example:8883` | Instead of host, port and TLS |
| `--anonymous` | The broker has no accounts |
| `--prefix` | What the topics start with, `xlinx` unless set |
| `--off` | Stop. The account stays stored but isn't used |

The device restarts with the new settings. **A password from a computer needs the cable**: Wi-Fi would show it to others, so the tool and the
device refuse that. Settings without one may go over Wi-Fi. The device never gives them back to a computer, but keeps them
in `config.json`, which every app can read. On an `mqtt://` connection the device itself sends the password to the broker
unencrypted.

Without a computer, type the address, user name and password under Settings > Advanced > xlinx on the device. The address is
that of the broker, such as `10.0.0.5` or `broker.local:1883`, or `mqtts://broker.example` for an encrypted connection. The device
can't find a broker by itself yet, so the address is always needed. A changed address keeps the user name and password, and
the new broker gets them.

Then install the app `xlinx`. While there is nothing to control, it shows a QR code of https://xlinx.net/start, which says
what else is needed.

## When it doesn't connect

The app `xlinx` says why, such as "The broker refused the sign-in", and what to do about it. `tools/bonobos.py log` has the
same in short: `xlinx: login.refused`. So does Settings > Advanced > xlinx. The device tries again every few seconds, but after a refused sign-in only every half
minute or when you touch it, because some brokers shut out an account after too many wrong ones. New settings restart it, so they count at once.

It has no date to compare a certificate with, so it doesn't notice one that ran out.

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
- **Allow computers again** for Wi-Fi: Settings > System > Update on the device, then `tools/bonobos.py pair <address>`.
- **Install the apps again.** Old ones are signed for the other firmware and don't show up. What they saved in `data` stays,
  and an app with the same id finds it.
- **The top edge** belongs to the menu now. A swipe down that starts inside the picture does what it did.

To go back, run `tools/knob.py flash` from the older firmware with the cable connected, and install its apps with
`tools/knob.py install`. The settings are still there.
