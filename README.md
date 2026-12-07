Animation studio: a desktop program for hand-drawn animation, one shot at a time.

Written in C with GTK 3 and cairo. Everything the build makes goes in `build/`
at the top of the project; delete that folder to start clean.

## Building

You need CMake 3.16 or newer, a C compiler, pkg-config and the GTK 3
development files (`libgtk-3-dev` on Debian and Ubuntu).

    cmake -S . -B build        # or: cmake --preset default
    cmake --build build
    ctest --test-dir build     # optional: run the tests
    ./build/animation-studio

## Using it

| Do this                          | To                                      |
| -------------------------------- | --------------------------------------- |
| Drag with the left mouse button  | Draw in pencil on the sheet             |
| Click **Add Drawing**            | Add a blank drawing after this one      |
| `←` or `,`                       | Go to the previous drawing              |
| `→` or `.`                       | Go to the next drawing                  |
| `Home` / `End`                   | Go to the first / last drawing          |
| `O`                              | Switch the light box off or back on     |

The light box starts on: the drawing before the one you are on shows faintly
through the paper, so you can place the next drawing against it. The title bar
shows which drawing you are on, and says when the light box is off. Drawings
are not saved yet.

## Layout

- `src/shot.c` – the drawings in a shot and the pencil strokes on each one
- `src/render.c` – fitting the 4:3 sheet into the window and drawing it with cairo
- `src/main.c` – the GTK window, mouse and keyboard handling
- `tests/test_core.c` – tests for the two above, run by CTest
