/*============================================================================
 * drawing.c : the DRAWING app ("Doodle Time")
 *
 * WHAT IT DOES: a tiny paint program on the text grid. A cursor (a heart)
 * moves around one cell at a time. With the pen DOWN, every cell you leave is
 * filled with pink "ink". With the pen UP the cursor just moves and
 * leaves what was already drawn untouched.
 *
 * CONTROLS
 *   joystick direction : move the cursor one cell
 *   joystick centre    : toggle pen up / pen down
 *   INT0 button        : exit back to the menu
 *
 * HOW IT REMEMBERS THE DRAWING
 *   The LCD cannot be read back, so the program keeps its own copy in the
 *   canvas[][] array: canvas[row][col] = 1 means "this cell has ink". When the
 *   cursor leaves a cell, that cell is repainted from the array (pink if inked,
 *   background if not). That is how pen-up moves "restore" the drawing under
 *   the cursor.
 *
 * COORDINATES: cursor.x = COLUMN (0..19), cursor.y = ROW (0..9).
 *============================================================================*/

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include "GLCD.h"
#include "KBD.h"
#include "y2k.h"
#include "Board_Buttons.h"

#define UP 8
#define DOWN 32
#define LEFT 64
#define RIGHT 16
#define NEUTRAL 0
#define PRESSED 1

#define SCREEN_WIDTH 20      /* columns on the LCD */
#define SCREEN_HEIGHT 9      /* last row index (rows 0..9) */
#define CURSOR_CHAR 0xFE     /* (unused: the cursor is now a heart glyph) */
#define MOVE_STEP 1          /* cells moved per joystick push */

// Font index
#define __FI 1

/* The cursor: where it is, whether the pen is down, and where it was last
 * (prev_x/prev_y are used to repaint the cell it just left). */
typedef struct {
    int x;
    int y;
    int pen_down;
    int prev_x;
    int prev_y;
} Cursor;

Cursor cursor;

// 1 = this cell has been drawn on. Lets pen-up moves restore the drawing.
static unsigned char canvas[SCREEN_HEIGHT + 1][SCREEN_WIDTH];

/* Short busy-wait so the loop does not run at full speed (also acts as a crude
 * debounce for the joystick). Shorter than the game delays, so drawing feels
 * responsive. */
void delay_draw() {
    int i;
    for (i = 0; i < 300000; i++) {
        __nop();
    }
}

/* Clear the canvas memory and draw the frame: heart rows on the top and bottom,
 * hearts down both sides, and the "Doodle Time" title bar. */
void init_canvas() {
    int i, j;
    for (i = 0; i <= SCREEN_HEIGHT; i++)          /* forget any old drawing */
        for (j = 0; j < SCREEN_WIDTH; j++)
            canvas[i][j] = 0;
    GLCD_Clear(BubbleBg);
    GLCD_SetBackColor(BubbleBg);
    y2k_glyph_row(0, 0);                          /* top frame row    */
    y2k_glyph_row(SCREEN_HEIGHT, 1);              /* bottom frame row */
    GLCD_SetTextColor(HotPink);
    for (i = 1; i < SCREEN_HEIGHT; i++) {         /* left and right walls */
        GLCD_DisplayChar(i, 0, __FI, G_HEART);
        GLCD_DisplayChar(i, SCREEN_WIDTH - 1, __FI, G_HEART);
    }

    GLCD_SetBackColor(DeepPurple);
    GLCD_SetTextColor(Lime);
    GLCD_DisplayString(0, 3, __FI, (unsigned char *)"\x92 Doodle Time \x92");
    GLCD_SetBackColor(BubbleBg);
}

/* Put the cursor in the middle of the screen with the pen up. */
void init_cursor() {
    cursor.x = SCREEN_WIDTH / 2;      /* column 10 */
    cursor.y = SCREEN_HEIGHT / 2;     /* row 4     */
    cursor.pen_down = 0;  // start with the pen up
    cursor.prev_x = cursor.x;
    cursor.prev_y = cursor.y;
}

/* Draw the cursor on top of whatever is in its cell:
 * full heart = pen down (dark purple), empty heart = pen up (pink). */
void draw_cursor() {
    // Draw cursor at current position
    GLCD_SetBackColor(BubbleBg);
    if (cursor.pen_down) {
        GLCD_SetTextColor(DeepPurple);
        GLCD_DisplayChar(cursor.y, cursor.x, __FI, G_HEART);   // full heart = pen down
    } else {
        GLCD_SetTextColor(HotPink);
        GLCD_DisplayChar(cursor.y, cursor.x, __FI, G_HEART_O); // empty heart = pen up
    }
}

/* Move the cursor one cell in "direction".
 * Step 1: remember the old cell. If the pen is down, mark it as ink.
 * Step 2: repaint the old cell: pink block if it has ink, otherwise blank
 *         (text colour = back colour, so the space character is invisible).
 * Step 3: change cursor.x / cursor.y, stopping at the frame (the limits keep
 *         the cursor inside columns 1..18 and rows 1..8). */
void move_cursor(int direction) {
    cursor.prev_x = cursor.x;
    cursor.prev_y = cursor.y;

    // Leave ink behind if the pen is down; otherwise restore whatever
    // was already drawn in that cell (white if nothing)
    if (cursor.pen_down) {
        canvas[cursor.prev_y][cursor.prev_x] = 1;     /* remember the ink */
    }
    if (canvas[cursor.prev_y][cursor.prev_x]) {
        GLCD_SetBackColor(HotPink);                   /* inked cell: pink block */
        GLCD_SetTextColor(HotPink);
    } else {
        GLCD_SetBackColor(BubbleBg);                  /* empty cell: background */
        GLCD_SetTextColor(BubbleBg);
    }
    GLCD_DisplayChar(cursor.prev_y, cursor.prev_x, __FI, ' ');

    // Update cursor position
    switch (direction) {
        case UP:
            if (cursor.y > 1) {
                cursor.y -= MOVE_STEP;
            }
            break;
        case DOWN:
            if (cursor.y < SCREEN_HEIGHT - 1) {
                cursor.y += MOVE_STEP;
            }
            break;
        case LEFT:
            if (cursor.x > 1) {
                cursor.x -= MOVE_STEP;
            }
            break;
        case RIGHT:
            if (cursor.x < SCREEN_WIDTH - 2) {
                cursor.x += MOVE_STEP;
            }
            break;
    }
}

/* Write "PEN DOWN" or "PEN UP" on row 1. The blank string first wipes the old
 * text, because "PEN UP  " and "PEN DOWN" have different lengths. */
void show_pen_status() {
    GLCD_SetBackColor(BubbleBg);
    GLCD_DisplayString(1, 2, __FI, (unsigned char *)"          ");

    if (cursor.pen_down) {
        GLCD_SetTextColor(DeepPurple);
        GLCD_DisplayString(1, 2, __FI, (unsigned char *)"PEN DOWN");
    } else {
        GLCD_SetTextColor(HotPink);
        GLCD_DisplayString(1, 2, __FI, (unsigned char *)"PEN UP  ");
    }
}

/* Flip the pen state (up <-> down) and update the status text. */
void toggle_pen() {
    cursor.pen_down = !cursor.pen_down;
    show_pen_status();
}

/* The whole drawing app: set up, then loop until INT0 is pressed. */
void drawing_game() {
    int direction = NEUTRAL;
    int prev_direction = NEUTRAL;        /* joystick on the previous pass       */
    int joystick_pressed = 0;            /* centre button state, this pass      */
    int prev_joystick_pressed = 0;       /* ... and last pass (edge detection)  */

    init_canvas();
    init_cursor();
    show_pen_status();
    draw_cursor();

    while (1) {
        // Check if back button is pressed (exit immediately)
        if (Buttons_GetState()) {
            break;
        }

        // Get joystick direction
        direction = get_button();

        // Check if joystick center is pressed
        if (direction == PRESSED) {
            joystick_pressed = 1;
        } else {
            joystick_pressed = 0;
        }

        // Toggle pen on joystick center press (only on the moment it goes down)
        if (joystick_pressed && !prev_joystick_pressed) {
            toggle_pen();
        }

        // Move cursor: only on a fresh push of a real direction
        if (prev_direction == NEUTRAL && direction != NEUTRAL && direction != PRESSED) {
            move_cursor(direction);
            draw_cursor();
        }

        prev_direction = direction;
        prev_joystick_pressed = joystick_pressed;
        delay_draw();
    }
}


