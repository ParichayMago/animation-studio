#ifndef ANIMATION_STUDIO_SHOT_H
#define ANIMATION_STUDIO_SHOT_H

#include <glib.h>

/* Paper is 4:3. Stroke points are stored in paper units, so drawings keep
 * their shape whatever size the window is. */
#define PAPER_WIDTH 1600.0
#define PAPER_HEIGHT 1200.0

typedef struct {
    double x;
    double y;
} Point;

/* The camera's field: the part of the paper the camera sees, a rectangle in paper
 * units with the same shape as the paper. x, y is its top-left corner; its height
 * follows from its width. It always lies inside the paper and is never narrower
 * than CAMERA_MIN_WIDTH. The shot sets it on some frames (see CameraKey) and the
 * camera travels between them. */
typedef struct {
    double x;
    double y;
    double width;
} Camera;

#define CAMERA_MIN_WIDTH (PAPER_WIDTH / 10)

double camera_height(const Camera *camera);

/* The camera seeing the whole paper, as it does until moved. */
Camera camera_whole_paper(void);

/* camera moved and resized as little as it takes to be a valid field, as above. */
Camera camera_clamp(Camera camera);

gboolean camera_equal(const Camera *a, const Camera *b);

/* The field a fraction t of the way from a to b, from 0 for a to 1 for b: the
 * corner and the width each change at a steady rate, so the frame moves in a
 * straight line and grows or shrinks steadily. */
Camera camera_between(const Camera *a, const Camera *b, double t);

/* How far along its way the camera is a fraction t of the way through the time
 * between two positions, from 0 to 1: slow to leave the first, fastest in the
 * middle, slow to arrive at the last (a smoothstep, 3t² − 2t³; its speed is nothing
 * at either end and twice the average at the middle). t outside 0 to 1 counts as
 * the nearer end. */
double camera_ease(double t);

/* A position the camera has been given on a frame of the sheet. The camera comes
 * to a stop on it, easing in and out as camera_ease does, unless it is a passing
 * position, which it goes through without slowing: it keeps its speed and
 * direction as far as the positions either side allow, so it curves through
 * rather than turning a corner. The first and last positions are always stops,
 * whatever they are marked, since the camera has nowhere to carry on to. */
typedef struct {
    guint frame; /* a row of the sheet, from 0 */
    Camera camera;
    gboolean passing;
} CameraKey;

/* A short label ("p", "th", "ee") left on a frame of the sheet beside the sound, to mark
 * where a sound or a mouth shape falls. */
#define SOUND_LABEL_MAX_CHARS 5

typedef struct {
    guint frame; /* a row of the sheet, from 0 */
    char *text;  /* owned; passes shot_sound_label_valid */
} SoundLabel;

/* The colour pencil lines were drawn in before there was a choice, and still are
 * unless the stroke says otherwise. */
#define PENCIL_RGB 0x3d3d45

typedef struct {
    GArray *points; /* of Point */
    guint32 rgb;    /* 0xRRGGBB; PENCIL_RGB until set */
} Stroke;

/* Every drawing is shot for two frames when it is added: on twos. */
#define DEFAULT_HOLD 2

/* A patch of flat colour, 0xRRGGBB, painted under every pencil line of its drawing.
 * Its outline is one or more closed loops of points in paper units, filled with the
 * even-odd rule, so a loop inside another is a hole in it. */
typedef struct {
    guint32 rgb;
    GPtrArray *loops; /* of GArray of Point, owned; each loop has at least 3 points */
} Fill;

typedef struct {
    GPtrArray *strokes; /* of Stroke*, owned */
    GPtrArray *fills;   /* of Fill*, owned, oldest first; later fills paint over earlier */
} Drawing;

/* A level is like a cel on the pegs: its own drawings, numbered from 1, and its
 * own column on the exposure sheet saying which of them is shot on each frame.
 * Every level shows on the paper at once, the later levels over the earlier. */
typedef struct {
    GPtrArray *drawings; /* of Drawing*, owned; never empty */

    /* The column: the drawing shot on each frame, in order. A drawing may be on
     * any number of frames, or none. Frames point at drawings in `drawings`, so
     * drawings keep their place on the sheet as they are renumbered. A column
     * may end before the shot does, and then shows nothing on the frames after. */
    GPtrArray *frames; /* of Drawing*, not owned */

    guint current; /* the drawing last on, kept while another level is selected */

    /* A hidden level isn't painted on the paper, while editing or playing the
     * shot, and playback runs only as long as the levels that aren't hidden. Its
     * drawings and column are kept. */
    gboolean hidden;

    /* A locked level can't be changed: no drawing on it, no drawings added or
     * deleted, no change to its column, and it can't be deleted, until it is
     * unlocked. Selecting it, looking at it and playing it still work. */
    gboolean locked;
} Level;

typedef struct {
    GPtrArray *levels; /* of Level*, owned, lowest first; never empty */
    guint level;       /* the level being drawn on and edited on the sheet */

    /* The selected level's drawings, column and current drawing. Everything
     * below that talks of drawings and frames means the selected level's; only
     * shot_select_level and the edits that add or delete levels change which. */
    GPtrArray *drawings;
    GPtrArray *frames;
    guint current;

    /* The picture painted underneath every level, fitted to the paper: the path
     * of a PNG file, or NULL for none. Owned. The shot only remembers the path;
     * it never reads the file. */
    char *background;

    /* The recording the shot is timed to: the path of a WAV file, or NULL for none.
     * Owned. The shot only remembers the path; it never reads the file. The sound
     * starts on the first frame of the sheet. */
    char *sound;
    /* The row of the sheet the sound begins on, from 0: the first frames of the sheet
     * can be a lead-in before the recording. 0 whenever there is no sound. */
    guint sound_start;

    /* The labels left on frames beside the sound, in order of frame, one at most to a
     * frame. Like the camera's positions they are rows of the sheet, since the sound
     * doesn't move when frames are inserted or deleted in a level, and a label on a
     * row past the end of the sheet (shot_frame_count), left there when frames were
     * taken off, is kept and saved but not shown. They are kept whether or not the
     * shot has a sound. Edits to them can be undone, and they are saved with the shot. */
    GArray *sound_labels; /* of SoundLabel */

    /* The frames the camera has a position set on, in order of frame, one at
     * most to a frame. The camera sees the whole paper while there are none, holds
     * the first position on the frames before it and the last on the frames after,
     * and travels between positions on the frames in between, easing out of each
     * position that is a stop and into the next (see shot_camera_at, camera_ease and
     * CameraKey). Like the columns of the levels they are rows of the
     * sheet, and don't move when frames are inserted or deleted in a level. Edits
     * to them can be undone, and they are saved with the shot.
     *
     * A position on a frame past the end of the sheet (shot_frame_count), left
     * there when frames were taken off, is kept and saved but takes no part in the
     * camera's move while it is out there: the camera acts as if it weren't, and
     * comes back into play if the sheet grows to reach it again. */
    GArray *camera_keys; /* of CameraKey */

    /* The row of the sheet the cursor is on, or shot_frame_count() for the blank
     * row after the longest column. */
    guint frame;

    /* The first and last frame marked for playback to loop over, or -1 for
     * none. Marks follow their frames as frames are added and taken away, and
     * aren't edits: they are not undone, saved, or counted as changes. */
    int mark_first;
    int mark_last;

    /* Whether the sheet or the strip was last used to move about, which decides
     * what the light box shows either side: the drawings on the frames either
     * side along the sheet, or the drawings either side in the strip. */
    gboolean by_sheet;

    /* Undo history, oldest first. Only the shot_ functions below that say they
     * can be undone record edits, so anything else that changes drawings or
     * frames must forget it. */
    GArray *undo_stack; /* of Edit (private to shot.c) */
    GArray *redo_stack; /* most recently undone last */
    guint64 last_edit_id;

    /* The erase edit a drag of the eraser is adding to, and the drawing it is
     * on; see shot_begin_erase. Private to shot.c. */
    guint64 erase_id;
    const Drawing *erase_drawing;

    /* The camera edit a drag of the camera is adding to, and the frame it is on;
     * see shot_begin_camera. Private to shot.c. */
    guint64 camera_id;
    guint camera_frame;
} Shot;

Shot *shot_new(void);
void shot_free(Shot *shot);
guint shot_count(const Shot *shot);
Drawing *shot_current_drawing(const Shot *shot);

/* The number of levels, and the number of rows on the sheet: the length of the
 * longest column. */
guint shot_level_count(const Shot *shot);
guint shot_frame_count(const Shot *shot);

/* The drawing shot on frame in the given level's column, or NULL if the column
 * has ended by then (or there is no such level). */
Drawing *shot_level_drawing_at(const Shot *shot, guint level, guint frame);

/* The run of frames in a level's column that frame is in, as shot_run_start and
 * shot_run_end give for the selected level. */
guint shot_level_run_start(const Shot *shot, guint level, guint frame);
guint shot_level_run_end(const Shot *shot, guint level, guint frame);

/* Selects another level, staying on the same row of the sheet. The drawing
 * shot there becomes current, or if the column has ended by then, the one the
 * level was last on. Returns FALSE, doing nothing, if there is no such level or
 * it is already selected. */
gboolean shot_select_level(Shot *shot, guint level);

/* Adds a level above the selected one and selects it. It starts with one blank
 * drawing, shot on every frame of the sheet so far (or DEFAULT_HOLD frames if
 * there are none). Can be undone. */
Level *shot_add_level(Shot *shot);

/* Makes the picture at path the background, or with NULL takes it away. Can be
 * undone. Returns FALSE, doing nothing, if it already is, or if path is empty or
 * has a line break in it, which a shot file can't hold. */
gboolean shot_set_background(Shot *shot, const char *path);

/* Makes the recording at path the shot's sound, or with NULL takes it away. Can be
 * undone, and works whether or not any level is locked. Returns FALSE, doing
 * nothing, if it already is, or if path is empty or has a line break in it, which
 * a shot file can't hold. */
gboolean shot_set_sound(Shot *shot, const char *path);

/* Moves the sound to begin on frame, a row of the sheet, and every label left beside
 * the sound moves along with it, by the same number of frames, so they keep their place
 * against the recording. Can be undone, which puts the sheet on frame. Works whether or
 * not any level is locked. Returns FALSE, doing nothing, if there is no sound, frame isn't
 * a row of the sheet (past shot_frame_count) or is where the sound begins already, or a
 * label would be moved to before the first row (see shot_can_move_sound_to).
 *
 * Taking the sound away (shot_set_sound with NULL) puts it back at the first row, as
 * a sound set from nothing starts there; replacing it with another keeps the place. Neither
 * moves any label. */
gboolean shot_set_sound_start(Shot *shot, guint frame);

/* Whether shot_set_sound_start would move the sound to frame, apart from the sound
 * being there already: there is a sound, frame is a row of the sheet, and no label
 * would be moved off the first row. */
gboolean shot_can_move_sound_to(const Shot *shot, guint frame);

/* Whether text can be a label: not empty, at most SOUND_LABEL_MAX_CHARS characters of
 * valid UTF-8, no control characters, and no space at either end. */
gboolean shot_sound_label_valid(const char *text);

/* The label on frame, or NULL if there is none. */
const char *shot_sound_label_at(const Shot *shot, guint frame);

/* Leaves the label text on frame, replacing the one there, or with NULL or text with
 * nothing but spaces in it takes the label off. Space at either end of text is
 * dropped. Can be undone, which puts the sheet on frame, and works whether or not any
 * level is locked. Returns FALSE, doing nothing, if frame isn't a row of the sheet,
 * the text (after dropping the space) isn't a valid label, or the frame already has
 * just that label (or none, when taking one off). */
gboolean shot_set_sound_label(Shot *shot, guint frame, const char *text);

/* Where the camera is on frame: the position set on it, if there is one, and
 * otherwise as described for camera_keys, using only the positions that are on rows
 * of the sheet. Frames past the sheet's end count too. */
Camera shot_camera_at(const Shot *shot, guint frame);

/* How many of the camera's positions are on rows of the sheet: the first this many
 * of camera_keys, which are the ones the camera's move is made of. */
guint shot_camera_key_count(const Shot *shot);

/* The position set on frame, or NULL if there is none. */
const CameraKey *shot_camera_key_at(const Shot *shot, guint frame);

/* Sets the camera's position on frame to camera, after camera_clamp has made it
 * valid, making that a frame the camera has been given a position on, as moving
 * the frame on the paper does. A position already there stays a stop or passing as
 * it was; a new one is a stop. Can be undone, and works whether or not any level is
 * locked. Returns FALSE, doing nothing, if frame isn't a row of the sheet (past
 * shot_frame_count) or the position set on it already is camera. */
gboolean shot_set_camera(Shot *shot, guint frame, Camera camera);

/* Makes the position on frame a passing position, or with FALSE a stop, leaving
 * where the camera is on that frame as it is. A frame with no position gets one,
 * where the camera is on that frame now (shot_camera_at), of that kind. Can be
 * undone. Returns FALSE, doing nothing, if frame isn't a row of the sheet or the
 * position there already is that kind. */
gboolean shot_set_camera_passing(Shot *shot, guint frame, gboolean passing);

/* Dragging the camera's field about is one undo: call shot_begin_camera when the
 * mouse goes down, then shot_drag_camera for each place the field is taken to. It
 * is shot_set_camera, except that every call after the first on the same frame,
 * until the next edit of any kind, goes into the edit the first made. */
void shot_begin_camera(Shot *shot);
gboolean shot_drag_camera(Shot *shot, guint frame, Camera camera);

/* Takes away the position set on frame, so the camera finds its own way there
 * between the positions either side. Can be undone. Returns FALSE, doing nothing,
 * if none is set on it. */
gboolean shot_remove_camera_key(Shot *shot, guint frame);

/* The nearest frame after frame, or before it, that the camera has a position on,
 * stop or passing, to go to it along the sheet. Only rows of the sheet count: a
 * position left on a frame past the end of the sheet, after frames were taken
 * off, can't be gone to. Returns FALSE, leaving *found alone, if there is none. */
gboolean shot_next_camera_key(const Shot *shot, guint frame, guint *found);
gboolean shot_previous_camera_key(const Shot *shot, guint frame, guint *found);

/* Hides a level, or shows it again. Can be undone, and doesn't change which
 * level is selected. Returns FALSE, doing nothing, if there is no such level or
 * it is already so. */
gboolean shot_set_level_hidden(Shot *shot, guint level, gboolean hidden);

/* Locks a level, or unlocks it. Can be undone, and doesn't change which level
 * is selected. Returns FALSE, doing nothing, if there is no such level or it is
 * already so. Locked or not, a level can be hidden and shown. */
gboolean shot_set_level_locked(Shot *shot, guint level, gboolean locked);

/* Whether the selected level is locked, so that the edits below to its drawings
 * and column (shot_begin_stroke, shot_begin_erase, shot_fill, shot_remove_fill, shot_add_drawing, shot_delete_drawing,
 * shot_set_frame_drawing, shot_shoot_drawing, shot_hold_more, shot_hold_less,
 * shot_delete_frame, shot_insert_frame) and shot_delete_level do nothing. */
gboolean shot_is_locked(const Shot *shot);

/* Moves the selected level one place up the stack (delta 1), over the level that
 * was above it, or down (delta -1), under the one below, taking its drawings and
 * its column of the sheet with it. It stays selected, and the sheet stays on the
 * same row. Levels are numbered from the bottom, so its number changes. Can be
 * undone. Returns FALSE, doing nothing, at the top or bottom of the stack. A
 * hidden or locked level can be moved: only its place changes, not what is on
 * it. */
gboolean shot_move_level(Shot *shot, int delta);
gboolean shot_can_move_level(const Shot *shot, int delta);

/* Removes the selected level with its drawings and column; the level now at its
 * place, or else the one below, is selected. Can be undone. Returns FALSE,
 * doing nothing, when it is the only level, since a shot always has at least
 * one. */
gboolean shot_delete_level(Shot *shot);
gboolean shot_can_delete_level(const Shot *shot);

/* The drawing before the current one, or NULL on the first drawing; and the
 * drawing after it, or NULL on the last. After moving along the sheet (see
 * shot_select_frame and the edits to frames) they are instead the nearest
 * different drawings on the frames before and after the frame the sheet is on,
 * so a drawing shot on the way back has the one it follows before it, and NULL
 * if there is none. Moving by drawing again, as with shot_go_to, goes back to
 * the strip's order. */
Drawing *shot_previous_drawing(const Shot *shot);
Drawing *shot_next_drawing(const Shot *shot);

/* Inserts a blank drawing right after the current one and makes it current.
 * It is shot for DEFAULT_HOLD frames, put on the sheet after the run of frames
 * the sheet is on, or at its end if the sheet is on the blank row. Can be
 * undone. Returns NULL, doing nothing, if the level is locked. */
Drawing *shot_add_drawing(Shot *shot);

/* Removes the current drawing and the frames it is on; the one after it, or
 * else the one before, becomes current. Can be undone. Returns FALSE, doing
 * nothing, when it is the only drawing, since a shot always has at least one. */
gboolean shot_delete_drawing(Shot *shot);
gboolean shot_can_delete_drawing(const Shot *shot);

/* The drawing's number on the sheet is its index plus one. These work on the
 * sheet, whose frames count from 0. */

/* The run of consecutive frames showing the same drawing that frame is in:
 * its first frame, and the frame after its last. */
guint shot_run_start(const Shot *shot, guint frame);
guint shot_run_end(const Shot *shot, guint frame);

/* Puts the sheet on frame, or the blank row after the last row, and makes
 * the drawing shot on that frame current, when the selected level has one
 * there. Returns TRUE if either changed. */
gboolean shot_select_frame(Shot *shot, guint frame);

/* Shoots the drawing at index on frame; on the frame after the column's last
 * that adds a frame. On a later row, where the column has already ended, the
 * frames between are held on the column's last drawing (or on the new drawing,
 * if the column is empty). Can be undone. Returns FALSE, doing nothing, if index
 * or frame is out of range (past the blank row of the sheet) or the frame
 * already shows that drawing. */
gboolean shot_set_frame_drawing(Shot *shot, guint frame, guint index);

/* Shoots the drawing at index on the given number of consecutive frames
 * starting at frame, changing the frames that exist and adding frames past the
 * end. Undone and redone as one edit. The sheet ends on the last of the frames.
 * Returns FALSE if index or frame is out of range or no frame changed. */
gboolean shot_shoot_drawing(Shot *shot, guint frame, guint index, guint frames);

/* Holds the run frame is in for one frame more, pushing the frames after it
 * down, or one fewer, which a run of a single frame can't do. Can be undone. */
gboolean shot_hold_more(Shot *shot, guint frame);
gboolean shot_hold_less(Shot *shot, guint frame);

/* Takes frame off the sheet, closing the gap so the frames after it move up,
 * or opens a frame at frame showing the same drawing as it did, pushing it and
 * the frames after it down. Neither touches the drawings, and the sheet stays
 * on frame. Can be undone. Return FALSE, doing nothing, on the blank row or past
 * it, which has no frame. */
gboolean shot_delete_frame(Shot *shot, guint frame);
gboolean shot_insert_frame(Shot *shot, guint frame);

/* Marks frame as where playback starts or where it ends, or removes the marks.
 * Marking a first frame after the last mark, or a last frame before the first,
 * removes the other mark. Return FALSE, doing nothing, on the blank row or past
 * it, or when there are no marks to clear. Marks are rows of the sheet and play
 * every level; they move with the frames that edits to the selected level's
 * column move. */
gboolean shot_mark_first(Shot *shot, guint frame);
gboolean shot_mark_last(Shot *shot, guint frame);
gboolean shot_clear_marks(Shot *shot);

/* The frames the marks span, counting a missing mark as the start or end of the
 * sheet. Returns FALSE if the sheet has no frames. */
gboolean shot_mark_range(const Shot *shot, guint *first, guint *last);

/* The frames playback loops over: those between the marks, as shot_mark_range
 * gives them, but only as far as the longest level that isn't hidden (the
 * longest of all, if every level is hidden). Returns FALSE if that leaves no
 * frames to play. */
gboolean shot_play_range(const Shot *shot, guint *first, guint *last);

/* Goes to the first drawing of the first level and the first frame showing it,
 * as when a shot is opened. */
void shot_reset_view(Shot *shot);

/* Starts a stroke on the current drawing, in PENCIL_RGB; set its rgb before it is
 * painted to draw in another colour. Can be undone; points added to the
 * stroke later are undone with it. Returns NULL, doing nothing, if the level is
 * locked. */
Stroke *shot_begin_stroke(Shot *shot, double x, double y);

/* How far the eraser reaches from where it is, in paper units. */
#define ERASER_RADIUS 24.0

/* The eraser rubs out parts of lines on the current drawing, and nothing on any
 * other drawing or level. Dragging it is one undo: call shot_begin_erase when
 * the mouse goes down, then shot_erase for each stretch it moves (from and to
 * the same point for a dab). Every point of a line within radius of the line
 * from..to is removed, and a line it cuts through becomes two lines. A line
 * wholly rubbed out is removed.
 *
 * shot_begin_erase returns FALSE, doing nothing, if the level is locked. shot_erase
 * returns TRUE if it changed the drawing, and FALSE if it touched nothing, which
 * records no edit, or if the level is locked. */
gboolean shot_begin_erase(Shot *shot);
gboolean shot_erase(Shot *shot, Point from, Point to, double radius);

/* Paints the closed shape the pencil lines of the current drawing make around
 * the point seed with the colour rgb (0xRRGGBB), under the lines. The shape is
 * wherever can be reached from seed without crossing a line, so a gap in the
 * lines lets the colour out into the rest of the paper. A line that ends no more
 * than gap paper units short of another counts as meeting it (see fill_trace). Only this drawing's own
 * lines count, not the other levels'. Can be undone. Returns FALSE, doing
 * nothing, if seed is off the paper or on a line, or if the level is locked. */
gboolean shot_fill(Shot *shot, Point seed, guint32 rgb, double gap);

/* Takes the colour back out of the shape at the point at: the newest fill of the
 * current drawing that is painted there, whole, so a shape poured twice gives up
 * the newer colour first and then the older. Lines are left as they are. Can be
 * undone, which puts the fill back where it was among the others. Returns FALSE,
 * doing nothing, if no fill is painted at at, or the level is locked. */
gboolean shot_remove_fill(Shot *shot, Point at);

gboolean shot_can_undo(const Shot *shot);
gboolean shot_can_redo(const Shot *shot);

/* Undo or redo the latest edit and make the drawing it changed current.
 * Return FALSE if there was nothing to undo or redo. */
gboolean shot_undo(Shot *shot);
gboolean shot_redo(Shot *shot);

/* Identifies how far through its history the shot is. Comparing it with the
 * value from when the shot was saved tells whether it has changed since. */
guint64 shot_edit_state(const Shot *shot);

void shot_forget_history(Shot *shot);

/* Moves the current drawing by delta, stopping at the first and last.
 * Returns TRUE if the current drawing changed, or the light box went back to
 * the strip's order. The sheet moves to the new
 * drawing's first frame, unless it is already on a frame showing that drawing
 * or the drawing is on no frame. */
gboolean shot_step(Shot *shot, int delta);
gboolean shot_go_to(Shot *shot, guint index);

/* Adds a stroke without recording it for undo, as when reading a file. */
Stroke *drawing_begin_stroke(Drawing *drawing, double x, double y);
void stroke_add_point(Stroke *stroke, double x, double y);

Fill *fill_new(guint32 rgb); /* no loops yet, and in no drawing */
void fill_free(gpointer fill);

/* Add a fill, and a loop to a fill, without recording them for undo, as when
 * reading a file. The loop is returned empty, for the caller to add points to. */
Fill *drawing_begin_fill(Drawing *drawing, guint32 rgb);
GArray *fill_begin_loop(Fill *fill);

#endif
