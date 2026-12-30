# What isn't ours

Arxenal itself is under the Apache License 2.0: see `../LICENSE`. Nothing of the following is part of it. The first is what
it needs, the others are only for its tests and the desktop program.

| What | Where | Licence |
| --- | --- | --- |
| [LVGL](https://github.com/lvgl/lvgl) 9.5.0, © LVGL Kft | Not here. CMake fetches it from GitHub (`cmake/lvgl.cmake`), and an app brings its own | MIT: `LICENCE.txt` in what is fetched. Its `COPYRIGHTS.md` names what LVGL includes from others |
| [Poppins](https://github.com/itfoundry/Poppins) Regular 4.004, © 2020 The Poppins Project Authors | `test/fonts/Poppins.ttf`, unchanged. Also inside the program `arxenal-gallery`, and drawn in `pictures/` | SIL Open Font License 1.1: `test/fonts/OFL.txt` |
| [SDL](https://www.libsdl.org) 2, © Sam Lantinga | Not here. `arxenal-gallery` uses the one that is installed | zlib |

Whoever passes on a built `arxenal-gallery` passes on LVGL and Poppins with it, and SDL if it is linked statically. Their licence
texts have to go along.
