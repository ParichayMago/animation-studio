Animation studio: a desktop program for hand-drawn animation, one shot at a time.

Written in C with GTK 3 and cairo. Everything the build makes goes in `build/`
at the top of the project; delete that folder to start clean.

## Building

You need CMake 3.16 or newer, a C compiler, pkg-config and the GTK 3
development files (`libgtk-3-dev` on Debian and Ubuntu).

    cmake -S . -B build        # or: cmake --preset default
    cmake --build build
    ctest --test-dir build     # optional: run the tests
    ./build/animation-studio            # start a new shot
    ./build/animation-studio ball.shot  # open ball.shot, or start it if it doesn't exist

## Using it

| Do this                          | To                                      |
| -------------------------------- | --------------------------------------- |
| Drag with the left mouse button  | Draw in pencil on the sheet             |
| Click **Add Drawing**            | Add a blank drawing after this one      |
| `←` or `,`                       | Go to the previous drawing              |
| `→` or `.`                       | Go to the next drawing                  |
| `Home` / `End`                   | Go to the first / last drawing          |
| Click a picture in the left strip | Go to that drawing                     |
| `O`                              | Switch the light box off or back on     |
| **File** menu, or `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | New, Open, Save, Save As |
| `Ctrl+Q`                         | Quit                                    |
| `Delete`, or **Edit** → **Delete Drawing** | Delete the drawing you are on |
| **Edit** menu, or `Ctrl+Z`       | Undo the last stroke, added or deleted drawing |
| `Ctrl+Shift+Z` or `Ctrl+Y`       | Redo what you just undid                |

The light box starts on: the drawings either side of the one you are on show
faintly through the paper, the one before in red and the one after in green,
so you can place a new drawing or an inbetween against them. The title bar
shows which drawing you are on, and says when the light box is off.

The strip down the left of the window has a small numbered picture of every
drawing, with the one you are on framed in orange. It scrolls to keep that
drawing in view.

Deleting a drawing takes you to the one after it, or the one before if it was
the last. A shot always keeps at least one drawing, so the only one left can't
be deleted.

Undo and redo take you to the drawing they change, so you can see what went
away or came back. Undo goes back as far as when the shot was opened; drawing
something new after undoing clears what you could redo.

A shot is saved as one `.shot` file wherever you choose. The title shows the
file's name, with a `*` in front while there are unsaved changes; if you start
a new shot, open another or quit with unsaved changes, you are asked whether
to save first. The file is plain text, described at the top of
`src/shot_file.h`.

## Layout

- `src/shot.c` – the drawings in a shot and the pencil strokes on each one
- `src/shot_file.c` – saving a shot to a file and reading it back
- `src/strip.c` – where each picture sits in the strip down the left
- `src/render.c` – fitting the 4:3 sheet into the window and drawing it with cairo
- `src/main.c` – the GTK window, mouse and keyboard handling
- `tests/` – tests for everything outside `main.c`, run by CTest
