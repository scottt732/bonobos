# Updates from the internet

Settings > Update looks once a day for newer firmware, and with *Check now*. It installs after a tap on *Install*. The
screen shows the progress, and *Cancel* until the last moment. Nothing on the device changes before all of it has
arrived and is right. New firmware that doesn't get going is undone by the next restart, as with updates from a computer.

## Where they come from

`CONFIG_BONOBOS_UPDATES`, under *BonobOS updates* in `idf.py menuconfig`. One of:

- `owner/name`, a repository on GitHub. Its branch `firmware` has the files. A private one works for people who signed in
  to GitHub in Market.
- An address, such as `https://example.com/bonobos`, of a place with the same files.
- Empty, for updates from a computer only.

There is a folder for each board, by its name in `boards/`:

    waveshare_esp32_p4_knob/
        index.json      What a device reads first: version, size, notes for people
        signature       Signed list of the files below with their SHA-256, starting with the board's name
        bonobos.bin     The firmware, which is signed as well
        files/          fonts, licenses and wakewords, as they go on the device

## What a device takes

- Only firmware signed with the key of the one it runs. The key in the index is only for a clear message.
- Only for its own board. The list and the image both say which one that is.
- Only a higher version, such as `v0.3.0` or `v0.2.0-31-g1234567` after `v0.2.0-27-gabcdef0`. The image's own version
  counts, not the index's.

It downloads only the files that differ, then saves the firmware, then the files. Fonts and licenses that a release
doesn't have go away. Wake words stay, as somebody may have added one. Settings and apps are left alone.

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
