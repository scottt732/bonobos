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

It covers everything and takes touch and the dial. It is refused while an app says it is busy, because it
would cover Stop. After 10 seconds without a word from the computer (20 over Wi-Fi), it says the connection was lost.

## The link

The same messages go over the cable (the log's serial port, 2 Mbaud) and Wi-Fi (TCP 8032, where the
computer connects to the device). The device's log is silent while a computer uses the cable.

    "BOS\3"  type(1)  flags(1)  length(2)  number(4)  payload  tag

- `R` and `r`: a request and its reply, in JSON, with the same number. A repeated request gets the
  same reply again without being done twice.
- `D`: a piece of a file; the number is where it goes. `a`: how much has arrived, and with flag 1,
  "send again from there".
- `x`: the user pressed Cancel.

The tag is a CRC-32 on the cable. Requests: `hello`, `ping`, `show`, `list`, `put`, `firmware`,
`commit`, `remove`, `restart`, `service`, `done`, `pair`, `config`.

`config` stores one of the four `xlinx.` settings and refuses all others ([xlinx](xlinx.md)). It takes a password only over the
cable. No request gives settings back.

A file is received into memory, written beside the old one, and then takes its place. Computers can
change only `fonts/` and `licenses/`; apps come with the app loader. Firmware must be signed.

## Who may use it

The cable needs no permission: whoever holds it can rewrite the device anyway. Over Wi-Fi, a computer
has to be allowed on the device once, while Settings > Update is open. They agree on a key then (ECDH
P-256), and from then on every message carries an HMAC made from it and fresh random numbers.
The contents are not secret, only protected from change. Someone able to alter the traffic during
that first pairing could take the computer's place.
