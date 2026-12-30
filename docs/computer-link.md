# Using the device from a computer

The device never freezes without saying why. While a computer works on it, a full-screen notice says
what is happening. `tools/bonobos.py` is the computer's side; `components/host_link` is the device's.

## What the device shows

| Notice | When | Buttons |
|---|---|---|
| Working, with a ring | The computer sends files, firmware or a status of its own | Cancel, until firmware is ready to start |
| Being serviced | Before a full install by cable, which stops the firmware. The screen keeps this picture. | None |
| Done | For 2.5 seconds | None |
| Problem | What went wrong and that nothing is half installed | Close |
| Question | A computer wants to be allowed, or brings an app of a store that isn't allowed yet | Don't, Allow |

It covers everything and takes touch and the dial. It is refused while an app says it is busy, because it
would cover Stop. After 10 seconds without a word from the computer (20 over Wi-Fi), it says the connection was lost.

A question stays until it is answered, however long that takes. It only goes away by itself when nobody waits for the answer
any more: the connection ended, or the computer went on with something else. That is not a No, and it asks again the next time.

## The link

The same messages go over the cable (the log's serial port, 2 Mbaud) and Wi-Fi (TCP 8032, where the
computer connects to the device). The device's log is silent while a computer uses the cable.

    "BOS\3"  type(1)  flags(1)  length(2)  number(4)  payload  tag

- `R` and `r`: a request and its reply, in JSON, with the same number. A repeated request gets the
  same reply again without being done twice.
- `D`: a piece of a file; the number is where it goes. `a`: how much has arrived, and with flag 1,
  "send again from there".
- `x`: the user pressed Cancel.
- `w`: the request with this number still waits for the person's answer. The computer repeats such a request every two seconds,
  which tells the device that somebody still waits.
- `N`: an IP packet, in either direction, while the computer shares its network.

The tag is a CRC-32 on the cable. Requests: `hello`, `ping`, `show`, `list`, `put`, `firmware`,
`commit`, `remove`, `restart`, `service`, `done`, `pair`, `config`, `log`, `tether`, `xlinx`.

`config` stores one of the four `xlinx.` settings and refuses all others ([xlinx](xlinx.md)). It takes a password only over the
cable. A new address also forgets the certificate that `xlinx` left.

`xlinx` stores a whole login at once, over the cable only: `uri` (`mqtts://` and no other), `username`, `password`, `prefix`, `trust` (the one certificate
that counts from then on, in PEM) and `key` (its name, 16 hex digits). All of it is stored or nothing, so a new password never goes to an old broker.
The xlinx app on a Mac uses it to bring a device to its own engine. It counts after `restart`.

No request gives a login back. Over the cable, `hello` says in `xlinx` what the device is called there and which broker it uses.

A file is received into memory, written beside the old one, and then takes its place. Computers can
change only `fonts/` and `licenses/`; apps come with the app loader. Firmware must be signed.

## Tethering: the computer's network over the cable

    tools/bonobos.py tether

The device then reaches whatever the computer does, also through its VPN: for where there is no Wi-Fi, or where a
broker at home can only be reached through the computer. It goes before Wi-Fi until Ctrl-C, and comes back by itself
after a restart of the device or a pulled cable. `--log` shows the device's log meanwhile.

- The device's side is a network interface, 192.0.2.2, whose packets are messages (`tether.cpp`). Names are
  looked up through the connection in use, hence `CONFIG_ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF`.
- The computer's side ends TCP and UDP and opens connections of its own (`tools/tether.py`), so it needs no
  administrator, no Internet Sharing and no routes. Names are looked up by the system, also those that end in `.local`,
  for which the device asks everyone on its network.
- Nothing can reach the device from outside, so Home Assistant connects to it over Wi-Fi only. IPv6 is not passed on,
  nor are other protocols such as ping.
- **Every app on the device can then reach what the computer reaches, its VPN included.** Of the computer itself it is
  only port 8000, where the xlinx engine is, unless `--own-port` names others: the computer's firewall wouldn't stop
  these connections, as they are its own.
  With an MQTT broker on this computer: `--own-port 8000 --own-port 1883`.
- A connection that is silent both ways for 15 minutes is ended.
- *Install* in Settings > System > Update says that the device is busy, as the computer is using it. Use `tools/bonobos.py install`.
- The xlinx app on a Mac has a switch for it, with this `tether.py` (`apps/mac/cable` there), and lets a device reach only its broker and
  the engine unless told otherwise. It lets go of the cable while `tools/bonobos.py` runs, which says so in `~/.config/bonobos/cable-wanted`.
- xlinx moves over to it two seconds after it is there, if the broker answers over it. Else it asks again every 15 seconds. Other connections that are open stay on Wi-Fi until they are opened again.
- When it ends, connections that were open through it only end by their own timeouts.
- A 6 MB download ran at 188 KB/s, with the broker connected all the while. No other program can use the cable at the same time, and the device tells other computers to wait.

Test: `python3 -m unittest discover tools`.

## Who may use it

The cable needs no permission: whoever holds it can rewrite the device anyway. Over Wi-Fi, a computer
has to be allowed on the device once, while Settings > System > Update is open. They agree on a key then (ECDH
P-256), and from then on every message carries an HMAC made from it and fresh random numbers.
The contents are not secret, only protected from change. Someone able to alter the traffic during
that first pairing could take the computer's place.
