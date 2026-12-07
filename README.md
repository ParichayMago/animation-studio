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
| `Space`                          | Play the shot at 24 frames a second, and stop again |
| `+` / `-`                        | Hold the drawing you are on for one frame more / fewer |
| Click a row of the exposure sheet | Go to the drawing shot on that frame   |
| Click **+** / **−** on a drawing's first row of the sheet | Hold that drawing for one frame more / fewer |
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

The exposure sheet down the right of the window times the shot the way a paper
one does: a row for every frame, numbered from 1, with the number of the drawing
shot on that frame. A drawing's number is written on the first frame it is shot
for, and a line carries it down the frames it is held. Every drawing starts on
twos, held for two frames; **−** and **+** (or the `-` and `+` keys, for the
drawing you are on) hold it for one frame fewer or more, from 1 to 99. The sheet
marks each 24 frames with a heavier rule, and the title bar shows the length of
the shot in frames. Changing a hold can be undone like any other edit.

`Space` plays the shot from its first frame at 24 frames a second, holding each
drawing for as long as the sheet says, and loops until you press `Space` again
(or `Esc`, or click or edit anything). The light box is off while it plays, the
frame on screen is marked in darker orange on the sheet, and it stops on the
drawing it was showing.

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
`src/shot_file.h`; it also keeps how long each drawing is held. Shots saved by
earlier versions open with every drawing on twos.

## Layout

- `src/shot.c` – the drawings in a shot and the pencil strokes on each one
- `src/shot_file.c` – saving a shot to a file and reading it back
- `src/strip.c` – where each picture sits in the strip down the left
- `src/xsheet.c` – the rows of the exposure sheet down the right, and what a click on it hits
- `src/render.c` – fitting the 4:3 sheet into the window and drawing it with cairo
- `src/main.c` – the GTK window, mouse and keyboard handling
- `tests/` – tests for everything outside `main.c`, run by CTest
