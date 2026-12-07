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
| Drag with the left mouse button  | Draw in pencil on the sheet, in the colour picked under it, or rub out lines with the eraser |
| **Pencil** / **Eraser** / **Fill** / **Camera** in the title bar, or `E` / `F` / `C` | Switch between drawing, erasing, filling with colour and setting the camera |
| With **Camera**, drag the frame on the paper, or drag one of its corners | Move the camera's field on the frame the sheet is on, or make it larger or smaller (it keeps the paper's shape, and stays on the paper) |
| Click a colour under the paper     | Pick the colour the pencil draws in and fills are poured in |
| Click inside a closed shape with **Fill** | Pour the picked colour into it, under the lines |
| Right-click, or `Shift`+click, with **Fill**; or click **Take colour off** under the paper and then a shape | Take the colour back out of the shape, leaving its lines |
| Click **Add Drawing**            | Add a blank drawing after this one      |
| Click **Add Level**, or **Edit** → **Add Level** | Add a level above this one, with its own drawings and its own column on the sheet |
| Click a level's name above the sheet, or a cell in its column; `Page Up` / `Page Down` | Pick the level above / below to draw on |
| `Ctrl+Page Up` / `Ctrl+Page Down`, or **Edit** → **Move Level Up** / **Move Level Down** | Move the level you are on up or down the stack, in front of or behind its neighbour, with its column on the sheet |
| **Edit** → **Delete Level**      | Delete the level you are on, with its drawings and column |
| Click the eye in a level's header, or `H`, or **Edit** → **Hide or Show Level** | Hide the level you are on (or the one whose eye it is), or show it again |
| `B`                              | Wash the background out to about a third while you draw, and bring it back for checking |
| Click the lock beside a level's eye, or `L`, or **Edit** → **Lock or Unlock Level** | Lock the level you are on (or the one whose lock it is) so nothing on it can be changed, or unlock it |
| **Edit** → **Set Background…**   | Pick a PNG to sit under all the levels, fitted to the paper |
| **Edit** → **Reload Background** / **Remove Background** | Read the picture again after painting over it / take it away |
| **Edit** → **Set Sound…**        | Pick a WAV recording, such as dialogue, and see how loud it is beside the frames in the sheet's **Sound** column |
| **Edit** → **Remove Sound**      | Take the sound away                     |
| Drag down the **Sound** column   | Hear the sound under the pointer, and put the sheet on the frame it is on |
| `N`, or click the speaker under **Sound** in the sheet's header, or **Edit** → **Mute Sound** | Switch all sound off, to watch the frames in silence, and back on; the sound, where it starts and its labels are untouched |
| `S`, or **Edit** → **Start Sound Here** | Begin the sound on the frame the sheet is on, leaving the frames before it as a lead-in, and move its labels along with it |
| `M`, or double-click the **Sound** column, or **Edit** → **Label Sound Frame…** | Leave a short label such as `p` on the frame the sheet is on, beside the sound; leave it empty to take it off |
| `Shift`+`M`, or **Edit** → **Remove Sound Label** | Take the label off the frame the sheet is on |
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
| Click **+** / **−** on a run's first row of the sheet (in the level you are on) | Hold that run one frame more / fewer |
| `+` / `-`                        | The same, for the run the sheet is on   |
| `[` / `]`                        | Mark the frame the sheet is on as the first / last frame to play |
| `\`                              | Clear the marks, to play the whole shot again |
| `Delete` / `Insert`              | Take the frame the sheet is on off the sheet, closing the gap / open a frame there |
| **File** menu, or `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | New, Open, Save, Save As |
| `Ctrl+Q`                         | Quit                                    |
| `Ctrl+Delete`, or **Edit** → **Delete Drawing** | Delete the drawing you are on, and its frames |
| **Edit** menu, or `Ctrl+Z`       | Undo the last stroke, erasing, fill, added or deleted drawing, or change to the sheet |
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
shot on that frame in a column for each level (see the paragraphs on levels, below). A drawing's number is written on the first frame of each run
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

The eraser, once picked with **Eraser** or `E`, shows as a ring on the paper. Drag it
over a line to rub out the part under the ring; a line it cuts through becomes two, and
a line rubbed out entirely is gone. It works only on the drawing you are on, in the level
you are on: other drawings and levels are left alone, and the light box and the
background can't be rubbed out. A hidden or locked level can't be erased on, as with the
pencil, and beeps. One drag is one undo. `E` again goes back to the pencil.

The ten colours under the paper are the palette, and the one picked, black to start with, is
the colour the pencil draws in, so a rough can go down in blue and be cleaned up over it in black.
Each line keeps the colour it was drawn in, whatever is picked afterwards; the eraser keeps the
colour of what it leaves, and the strip's pictures and playback show the colours. The light box
tints the drawings either side red and green whatever colour their lines are, so they can still
be told apart. Lines in shots saved before there were colours keep the slightly lighter grey they
were drawn in. Picking a colour while the eraser is on goes back to the pencil. For colouring in,
switch to **Fill** (or press `F`),
and clicking inside a shape the pencil lines close pours the picked colour into it. Every line
counts as a wall of the shape whatever its colour, so a blue rough inside the shape divides it. The colour
fills the whole shape, to the middle of the lines around it, and sits under the pencil lines, so
the lines stay on top whatever the colour. A line that stops short of another, such as the
walls of a house a few pixels above the ground line, counts as meeting it if the gap is about ten
pixels on the screen or less (the same on screen at any window size, so more paper units when the
paper is shown small). The edge of the paper counts the same way: a ground line that starts or ends a few pixels in
from the edge is taken to reach it, so colour poured under it doesn't get round the end. That is
only for working out the shape: nothing is drawn across the gap.
A wider gap lets the colour out into the rest of the paper, which undo takes back, and the way to
find the gap. Only the free ends of lines are joined this way, so two lines that run side by side
are never joined to each other, and a line's own bends and hooks near its end don't join it up. A shape drawn inside another is left out of the outer one's
colour. Only the lines of the drawing and level you are on count, and the colour goes on that
drawing alone. Clicking on a line itself beeps and does nothing, as it does on a hidden or locked
level. Filling a shape again paints the new colour over the old, one undo each.
To take the colour back out of a shape, right-click it or `Shift`+click it with **Fill**, or
click **Take colour off** under the paper (it turns **Fill** on, and stays on until you pick a
colour or another tool) and then click the shape. That removes the newest colour painted where
you clicked, whole, and leaves the lines; click again to take off the colour under it, if the
shape was poured more than once. It works on shots opened from a file just as on colour poured a
moment ago, it is one undo, and it beeps where there is no colour. Like filling it only touches
the drawing and level you are on, and a locked level refuses it. The eraser rubs
out lines only, so colour stays where it was poured. The strip's pictures and playback show the
colour; the light box shows only lines, so the colour of the drawings either side doesn't get in
the way. The picked colour isn't saved with the shot, but the colours of the lines and fills are.

Undo and redo take you to the drawing they change, so you can see what went
away or came back. Undo goes back as far as when the shot was opened; drawing
something new after undoing clears what you could redo.

A level is like a cel on the pegs: its own drawings, numbered from 1, and its
own column on the exposure sheet saying which of them is shot on each frame.
Every level shows on the paper at once, the later levels over the earlier ones,
and you draw on whichever level you have picked: its name above the sheet is
orange, the strip down the left shows its drawings, and the drawing number
typed on the sheet, **Add Drawing**, `←` `→` and the rest of the keys above all
work on it. A shot starts with one level, and the title bar says which level you
are on once there are more.

A level can be moved up or down the stack, with `Ctrl+Page Up` and `Ctrl+Page Down` or the **Edit**
menu, to put what is on it in front of or behind the other levels: the ball that passes behind a
tree goes in front of it by moving the ball's level up past the tree's. The level keeps its
drawings, its column and the row the sheet is on, stays picked, and its column moves along the
sheet with it. Levels are numbered from the bottom, so the moved level and the one it passed swap
numbers. A hidden or locked level can be moved too, since only its place changes. At the top or
bottom of the stack the move beeps and does nothing. It is one undo, and the order is saved with
the shot.

**Add Level** puts a new level above the one you are on, with one blank drawing
shot on every frame of the sheet so far. That is how to draw a ground line once
and hold it under the whole shot. The light box (red and green) shows only the
neighbouring drawings of the level you are on; the other levels show as they are
shot on the frame the sheet is on, and while the shot plays.

The columns are only as wide as their drawing numbers, to leave the paper its
room, and a level's header is just its number and its eye. The level you are on
is the wide one: it alone shows the **+** and **−** buttons and its name, and the
sheet as a whole keeps the same width whichever level that is, so the paper doesn't
change size as you pick levels. Clicking a narrow column picks that level and
widens it, with the columns after it shifting along.

Each column is edited on its own: **+** and **−**, `+` and `-`, `Delete` and
`Insert`, typing a drawing number, and `Ctrl+Delete` change only the level you
are on, so the ground stays put while the ball is retimed. Click a cell in
another column to move to that level and frame. A column can end before the
shot does (the level then shows nothing on the frames after it); the sheet
always has as many rows as the longest column. Typing a number on a row past the
end of the column you are on holds that column's last drawing on the frames in
between. Marks for playback are rows, and play every level; they move with
the frames of the column you edit.

A level can be hidden with the eye in the corner of its header, or `H` for the level
you are on, and shown again the same way. A hidden level isn't painted on the paper,
whether you are drawing or playing, and its column on the sheet fades. Nothing is
thrown away: its drawings and column are kept and saved with the shot, hidden. Playback
also runs only as long as the levels that aren't hidden, so a long hidden column
doesn't add blank frames at the end (the marks still show on every row, and any
marks past the end of what plays are cut off); if every level is hidden, the whole
sheet plays. You can't draw on a hidden level, since the lines would be invisible;
the pencil beeps, and the title bar says "(hidden)" until you show it.

A level can be locked with the lock beside its eye in its header, or `L` for the level
you are on, once you are done with it. A locked level can't be changed at all: no
lines drawn on it, no drawings added or deleted, no change to its column (typing
numbers, **+** and **−**, `Delete` and `Insert`), and it can't be deleted. Each of
those beeps and does nothing, the buttons on its column are greyed out, and the title
bar says "(locked)". You can still pick a locked level, look at it, play it and
hide it, and the other levels can be changed as usual. The lock is saved with the shot.
Locking and unlocking are edits that can be undone, and undo always takes them back
in order, so it never changes a level that is locked: undoing a stroke on a level you
have locked since first unlocks it.

`Ctrl+Z` undoes adding, deleting, hiding and locking levels like any other edit; undoing a
stroke or other edit to a level goes to that level. Deleting a level takes you to the level that was
above it, or the one below if it was the top one; a shot always keeps at least
one level.

A background is a PNG picture that sits on the paper under every level: **Edit** →
**Set Background…** picks the file. It is shown as large as fits on the paper,
centred, keeping its shape, so a picture that isn't 4:3 leaves bare paper at its
sides or top and bottom; the paper is 1600 by 1200 units, so a 4:3 picture
fits exactly. It shows behind every frame of the shot and while it plays, but
not in the strip's small pictures or the light box. The shot remembers which
file it uses, not the picture itself, so after repainting the file in the other
program, use **Reload Background** to see the change. Setting or removing the
background is an edit like any other and can be undone. If the file has gone
missing when the shot is opened, the title bar says "background not found" and
the shot keeps its path, so putting the file back and choosing **Reload
Background** is enough.

Pencil lines can be hard to see over a busy picture, so `B` washes the background
out to about a third of its strength, blended toward the blank paper, and `B` again
brings it back; the title bar says "background washed out" while it is. This is
only how the paper is shown, like the light box: it changes nothing in the shot,
isn't saved, and can't be undone. Playback always shows the background as it is.

A sound is a WAV recording the shot is timed to: **Edit** → **Set Sound…** picks the
file. It starts on the first frame of the sheet, and the **Sound** column, between the
levels' columns and the camera's, draws how loud it is down the rows: a bar out from
the middle of the column, wider the louder, four to a frame, so the frame a word or a
mouth shape lands on can be read straight across from the drawings. It is drawn
against the loudest moment in the recording, so a quiet one is as easy to read as a
loud one. Uncompressed WAV is read, 8, 16, 24 or 32 bits or floating point, with any
number of channels and any sampling rate. Only the sheet's rows show it, so a recording
longer than the sheet is drawn as far as the sheet goes; the title bar says how many
frames the sound reaches into, to tell how much further the sheet has to go. Setting
or removing it is an edit like any other and
can be undone; as with a background, the shot keeps only the file's path, and the title
bar says "sound not found" if the file is gone when the shot is opened.

To find where a sound starts without playing the whole shot, press the mouse in the
Sound column and drag along it: you hear the eighth of a second of the sound that
begins where the pointer is, again and again as it moves, and the blue frame follows
the pointer down the sheet so the frame it is on can be read off. Drag slowly
over a consonant and the sound begins when the pointer reaches its first frame. Stereo
recordings are heard as one channel. The sound is played through PulseAudio (or
PipeWire, which stands in for it), so building with this needs `libpulse-dev`; without
it the program still builds, draws the sound, and says in the title bar that it can't
play it.

`Space` plays the dialogue along with the frames. Each time round the loop, whether it is
the whole shot or the frames between the marks, the sound starts again from where the
loop's first frame falls against it, so the words land on the same frames every time.
If the loop begins before the sound does (a lead-in, or the sound placed later with `S`),
the lead-in is quiet and the sound comes in when its frame does; if the loop ends before
the sound does, the rest of it is left for the next time round or never heard. The first
frame waits a moment, about a twentieth of a second, for the sound to get going and then
the frames follow the time it is heard at, so they stay together however long it plays.
Hidden levels shorten the loop as they do for playback without sound, and the sound
stops with the frames.

To watch the mouth shapes once in silence, press `N`, click the speaker under **Sound** at the
top of the sheet, or choose **Edit** → **Mute Sound**, at any time, even while the loop is
running: the sound goes quiet. The speaker shows the state whether or not the shot is playing:
it reads "on" with sound waves, or "muted" crossed out on red, the Sound heading turns grey and
the waveform is drawn grey, and the title bar says "sound muted". The loop carries on, so when `N` brings the sound back, which can also be done in
the middle of a loop, it comes in at the place the frames have reached and in step with
them, not from the start. Muting doesn't touch the shot: the sound, the frame it starts on and
its labels stay as they were, and nothing is saved or put on the undo list. It stays muted,
for the next plays, for dragging along the Sound column and for any other shot you open in
the same window, until you press `N` again. The change is heard within about a twentieth of a
second.

Once you have found where a sound starts, label its frame: with the sheet on that frame
(dragging along the Sound column leaves it there), press `M`, or double-click the frame in
the column, and type a short label, up to five characters, such as `p`, `th` or `ee`. The
label shows in the strip at the left of the Sound column, with a line across the top of the
frame, and is saved with the shot, so it is there when the shot is opened again. Typing a
label on a frame that has one replaces it, and leaving it empty (or `Shift`+`M`) takes it
off. Labels are edits like any other and can be undone. They belong to the rows of the
sheet, like the camera's positions, so inserting or deleting frames in a level doesn't move
them; a label on a row past the end of the sheet is kept but not shown until the sheet grows
to it. They are kept whether or not the shot has a sound.

A recording with a lead-in before the speech needn't start on the first frame. Put the sheet
on the frame it should begin on and press `S` (or **Edit** → **Start Sound Here**): the
sound moves to begin there, the rows before it are silent, dragging along the column plays
the right part, and the title bar says "from frame 13". The labels move by the same number
of frames, so each stays against the sound it was put beside, and so does everything after a
reopen, since the shot file keeps where the sound starts. Moving the sound earlier is
refused, with a beep and a message, if a label (such as one left in the lead-in) would be
pushed off the top of the sheet. It can be undone, with the labels, as one edit. Taking the
sound away puts a later one back on the first frame, without moving any labels; choosing a
different recording for the same sound keeps its place.

The camera's field is the part of the paper the camera sees. It starts as the whole
paper on every frame. Pick **Camera** (or press `C`) and a frame appears on the paper with
a handle at each corner; the paper outside it is dimmed. The frame shows the field on the
frame the exposure sheet is on, and moves as you move down the sheet or play the shot.

To move the camera, go to a frame and drag inside the frame to move it, or drag a corner
to make it smaller or larger, with the opposite corner staying where it is. That sets the
camera's position on that frame, and marks the frame with a blue diamond in the camera
column at the right of the exposure sheet. The camera travels between the frames it
has a position on, a blue line down the column showing where, in a straight line and
easing out of each position and into the next: slow to leave, quickest in the middle, slow
to arrive (unless a position is a passing one, below). It
holds the first position on the frames before it and the last on the frames after. So for a slow
push in, set the camera wide on frame 1 and tight on the ball on frame 26, and the frames
between follow. A frame with no mark can be given a position by dragging the field there too, which bends
the move through it.

A mark is either a **stop** (the blue diamond), where the camera eases to a halt and sets off
again, or a **passing** position (a blue dot), where it keeps moving: it goes through at
speed and curves through the position rather than turning a corner, without swinging past
the positions either side. Use passing marks to redirect a move in the middle and stops
where the camera should really come to rest. New marks are stops. The first and last marks
are always stops, since the camera has nowhere to carry on to, whatever they are marked.

| Do this                          | To                                      |
| -------------------------------- | --------------------------------------- |
| `V`, or **Edit** → **Camera View** | Switch to seeing only what the camera sees: its field fills the sheet of paper on the frame the sheet is on, as the shot will look, while you play or step through the frames; the title bar says "camera view". Nothing can be drawn or dragged until you switch back. The light box and the washed-out background are left out |
| `Ctrl`+`↓` / `Ctrl`+`↑`, or **Edit** → **Next Camera Position** / **Previous Camera Position** | Go along the sheet to the next / previous frame the camera has a position on, stop or passing, however far away: only the sheet moves, and nothing in the shot changes. It beeps when there is none that way, and the menu items are greyed out |
| `K`, or **Edit** → **Set Camera Position** | Mark the frame the sheet is on as a stop, with the camera where it is on that frame, without moving it: the way to say "wide on frame 1" when the camera is already there; or make the mark already there a stop |
| `J`, or **Edit** → **Set Camera Position to Pass Through** | Mark the frame the sheet is on as a passing position, where the camera is on that frame; or make the mark already there passing, leaving it where it is. `K` makes it a stop again |
| `Shift`+`K`, or **Edit** → **Remove Camera Position** | Take the mark off the frame, so the camera finds its own way there between the marks either side |

The frame always has the paper's 4:3 shape, stays on the paper, and can't be made
smaller than a tenth of the paper's width. A whole drag is one step of undo, and undoing
or redoing a camera change takes the sheet to the frame it was on. The blank row at the
end of the sheet has no frame to set a position on. The camera's marks are rows of the
sheet like the levels' columns, and stay where they are when frames are inserted, deleted
or held longer in a level. They are saved with the shot.

If frames are taken off the end of the sheet so that a mark is left beyond the last one, the
mark is kept and saved, but the camera ignores it while it is out there: it moves as if the
mark weren't there, so the last mark still on the sheet ends the move, and the camera column
stops its line there. Lengthen the sheet to reach the mark again and it takes part once more.
The next and previous position keys skip it too, as there is no row to go to.

A shot is saved as one `.shot` file wherever you choose. The title shows the
file's name, with a `*` in front while there are unsaved changes; if you start
a new shot, open another or quit with unsaved changes, you are asked whether
to save first. The file is plain text, described at the top of
`src/shot_file.h`; it also keeps the levels, the fills, the exposure sheet, the camera's positions and the background's
and sound's paths. A background or sound in the same folder as the shot file, or inside it, is saved as a path
relative to it, so the folder can be moved or shared with the pictures. Shots saved by earlier
versions open as a single level, with every drawing on twos, or as long as it was held.

## Layout

- `src/shot.c` – the levels in a shot, the drawings in each and the pencil strokes and fills on each one
- `src/camera.c` – where the camera's field can be taken hold of, and how dragging it moves or resizes it
- `src/fill.c` – finding the closed shape around a click and tracing its outline for a fill
- `src/shot_file.c` – saving a shot to a file and reading it back
- `src/sound.c` – reading a WAV recording as how loud it is from moment to moment, and cutting out short pieces of it to listen to
- `src/scrub.c` – playing those pieces one after another on a thread of its own as the pointer drags along the sound; `src/audio_loop.c` – playing the sound round and round under the loop of frames; `src/audio_pulse.c` is where both send their sound
- `src/strip.c` – where each picture sits in the strip down the left
- `src/xsheet.c` – the rows and level columns of the exposure sheet down the right, what a click on it hits, and which frame playback shows when
- `src/render.c` – fitting the 4:3 sheet into the window and drawing it with cairo
- `src/main.c` – the GTK window, mouse and keyboard handling
- `tests/` – tests for everything outside `main.c`, run by CTest
