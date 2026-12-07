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
| Click a row of the exposure sheet | Put the sheet on that frame and go to its drawing |
| `↑` / `↓`                        | Move the sheet up or down a frame       |
| Type a number, then `Enter`      | Shoot that drawing on the frame the sheet is on (and the next, on twos), and move down past them |
| **Ones** / **Twos** in the title bar, or `T` | Make each number typed fill one frame, or two |
| Click **+** / **−** on a run's first row of the sheet | Hold that run one frame more / fewer |
| `+` / `-`                        | The same, for the run the sheet is on   |
| `[` / `]`                        | Mark the frame the sheet is on as the first / last frame to play |
| `\`                              | Clear the marks, to play the whole shot again |
| `Delete` / `Insert`              | Take the frame the sheet is on off the sheet, closing the gap / open a frame there |
| **File** menu, or `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | New, Open, Save, Save As |
| `Ctrl+Q`                         | Quit                                    |
| `Ctrl+Delete`, or **Edit** → **Delete Drawing** | Delete the drawing you are on, and its frames |
| **Edit** menu, or `Ctrl+Z`       | Undo the last stroke, added or deleted drawing, or change to the sheet |
| `Ctrl+Shift+Z` or `Ctrl+Y`       | Redo what you just undid                |

The light box starts on: the drawings either side of the one you are on show
faintly through the paper, the one before in red and the one after in green,
so you can place a new drawing or an inbetween against them. The title bar
shows which drawing you are on, and says when the light box is off.

Which drawings those are depends on how you moved. Moving along the strip, with
the arrow keys or by clicking a picture, they are the drawings either side of
it in the strip. Moving along the exposure sheet, by clicking or `↑` `↓` or
typing a number on it, red is the drawing shot on the frames just before the
one the sheet is on and green the one on the frames just after, so a drawing
shot on the way back has the one it follows in red and the one it leads to in
green, whatever their numbers. A drawing held for several frames isn't shown
against itself, but against the different drawings either side of it.

The strip down the left of the window has a small numbered picture of every
drawing, with the one you are on framed in orange. It scrolls to keep that
drawing in view.

The exposure sheet down the right of the window times the shot the way a paper
one does: a row for every frame, numbered from 1, with the number of the drawing
shot on that frame. A drawing's number is written on the first frame of each run
of frames it is shot for, and a line carries it down the rest of the run. Every
drawing you add starts on twos, shot for two frames, after the run the sheet is
on (or at the end, if it is on the blank row).

The blue frame is where the sheet is. Click any frame to put it there, or use
`↑` and `↓`; the drawing shot there becomes the one on screen. To shoot a drawing
on that frame, type its number and press `Enter`: the frame changes, and the
sheet moves down so the next number can follow at once. The **Ones** / **Twos**
switch in the title bar (or `T`) sets how many frames a number fills. On twos,
which it starts on, the number goes on the frame the sheet is on and the one
after it, replacing what was there or adding frames at the end, and the sheet
moves down two; on ones it fills just the one. Either way it is one undo. Drawings can be shot as
often as you like, so after drawing 9, typing 8, 7, 6 down to 1 on the frames
after it plays the ball back the way it came. The blank row after the last frame
adds a frame instead of changing one, and `Backspace` takes back the last digit you
typed, `Esc` all of them. A number that isn't a drawing beeps and changes nothing.

To hold a drawing, give consecutive frames the same number, or use **+** and
**−** on the first row of its run (or the `+` and `-` keys, for the run the sheet
is on). **+** adds a frame to the run, pushing the later frames down, and **−**
takes the last one away, which a run of one frame can't do. `Delete` takes
the frame the sheet is on off the sheet and the frames after it move up to close
the gap, and `Insert` opens a frame there showing the same drawing, pushing the
rest down, ready to type another number onto. Neither touches the drawings
themselves; a drawing can be on no frame at all, and is still in the strip. The sheet marks each 24 frames with a
heavier rule, and the title bar shows the length of the shot in frames. All of
this can be undone like any other edit.

`Space` plays the shot from its first frame at 24 frames a second, one drawing
after another down the sheet, and loops until you press `Space` again (or `Esc`,
or click or edit anything). To loop just a stretch, put the sheet on a frame and
press `[` to mark it as the first frame to play, then on another and press `]`
for the last; marking one end alone plays from there to the start or end of the
shot. The marked frames are boxed in green, the rest fade back, and the title
bar gives their numbers. `\` clears the marks. The marks stay on their frames
as you add and remove frames, can be moved while the shot plays (`[` and `]` mark
the frame being shown), and are not saved with the shot or undone. The light box is off while it plays, the frame on
screen is marked in darker orange on the sheet, and it stops on the frame it was
showing.

Deleting a drawing (`Ctrl+Delete`) takes you to the one after it, or the one before if it was
the last, and takes its frames off the sheet; undo puts them back where they were. A shot always keeps at least one drawing, so the only one left can't
be deleted.

Undo and redo take you to the drawing they change, so you can see what went
away or came back. Undo goes back as far as when the shot was opened; drawing
something new after undoing clears what you could redo.

A shot is saved as one `.shot` file wherever you choose. The title shows the
file's name, with a `*` in front while there are unsaved changes; if you start
a new shot, open another or quit with unsaved changes, you are asked whether
to save first. The file is plain text, described at the top of
`src/shot_file.h`; it also keeps the exposure sheet. Shots saved by earlier
versions open with every drawing on twos, or as long as it was held.

## Layout

- `src/shot.c` – the drawings in a shot and the pencil strokes on each one
- `src/shot_file.c` – saving a shot to a file and reading it back
- `src/strip.c` – where each picture sits in the strip down the left
- `src/xsheet.c` – the rows of the exposure sheet down the right, what a click on it hits, and which frame playback shows when
- `src/render.c` – fitting the 4:3 sheet into the window and drawing it with cairo
- `src/main.c` – the GTK window, mouse and keyboard handling
- `tests/` – tests for everything outside `main.c`, run by CTest
