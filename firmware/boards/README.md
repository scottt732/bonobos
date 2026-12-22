# Boards

A board is a folder here, picked with `idf.py -DBOARD=<folder> build`. It has:

- `sdkconfig.board`: flash, PSRAM, console, the wireless chip and its pins
- `board_app`: the component that starts the screen, touch and sound. Others use it through `board_app.h`
- `dial`: the component that reports turns of the dial through `dial_service.h`. A board without a dial needs an empty one
- `xlinx.json`: what the board tells [xlinx](../../docs/xlinx.md) about its dial, screen and gestures. It is a copy, see AGENTS.md

What still assumes the first board: the layout of the home screen and `round_ui` (a round screen, 466 pixels wide), and
`app_services`, which looks for a battery, a vibration motor and a memory card and goes on without the first two.
