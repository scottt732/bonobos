# Updates from the internet

Settings > System > Update looks once a day for newer firmware, and with *Check now*. It installs after a tap on *Install*. The
screen shows the progress, and *Cancel* until the last moment. New firmware that doesn't get going is undone by the next
restart, as with updates from a computer.

## Where they come from

`CONFIG_BONOBOS_UPDATES`, under *BonobOS updates* in `idf.py menuconfig`. One of:

- `owner/name`, a repository on GitHub. Its branch `firmware` has the files. A private one works for people who signed in
  to GitHub in Market.
- An address, such as `https://example.com/bonobos`, of a place with the same files.
- Empty, for updates from a computer only.

There is a folder for each board, by its name in `boards/`:

    waveshare_esp32_p4_knob/
        signature       Signed list of the files below with their SHA-256. Starts with the board, version, size and notes.
        bonobos.bin     The firmware, which is signed as well
        files/          fonts, licenses and wakewords, as they go on the device

## What a device takes

- Only what is signed with the key of the firmware it runs, including the notes that it shows.
- Only for its own board. The list and the image both say which one that is.
- Only a higher version, such as `v0.3.0` or `v0.2.0-31-g1234567` after `v0.2.0-27-gabcdef0`. The image has to
  say the same version. A build from a changed or other branch with as many commits counts as equal, so a device with
  one isn't offered anything until the number is higher.

It downloads only the files that differ and saves those first, then the firmware. What they replace is kept in
`/flash/.update` until the new firmware has shown that it works. If it doesn't, or the update stops half-way, the next start
puts the old files back. After that, fonts and licenses that the release doesn't have go away. Wake words stay, as somebody
may have added one. Settings and apps are left alone.

Each device asks the source once a day, so with the default one that is a request to GitHub, without anything about the
device or its owner.

## Publishing

    . $IDF_PATH/export.sh && (cd firmware && idf.py build)          after committing everything
    tools/release.py pages --notes "What is new"
    tools/release.py commit <clone of the repository>

The last one prints the command that publishes it. The branch has one commit without history, so publishing replaces what
was there, and keeps the folders of other boards. The signing key stays on your computer: don't give it to CI. Without it
devices can't be updated any more, so keep a copy in a safe place.

## Your own firmware

Fork this repository, make a key (see the README), set `CONFIG_BONOBOS_UPDATES` to your own repository, and install the
firmware once by cable. From then on devices take updates from you.

To try it without publishing, run `tools/release.py serve` and build the firmware that is to be updated with your
computer's address as the source.
