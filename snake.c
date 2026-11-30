/*============================================================================
 * snake.c : the SNAKE game
 *
 * HOW THE GAME WORKS (big picture)
 *   - The playfield is the LCD's text grid: 20 columns x 10 rows of 16x24
 *     cells. The border is drawn as hearts; the snake lives inside it.
 *   - The snake is stored as a list of cells: snake[i][0] = ROW and
 *     snake[i][1] = COLUMN. Index 0 is the HEAD, the last index is the TAIL.
 *   - Every "tick" of the game (about every 0.1 s, set by delay()):
 *        1. read the joystick -> maybe change direction
 *        2. move the head one cell in that direction
 *        3. shift every body cell into the slot behind it (update_snake)
 *        4. if the head is on the food: keep the old tail (snake grows by 1),
 *           score++ and place new food; otherwise erase the old tail cell
 *        5. if the head hit a wall or the body: game over, return the score
 *   - Only the head and tail cells are redrawn each tick (not the whole snake)
 *     because redrawing the screen over SPI is slow.
 *
 * NAMING WARNING: snake_x is the head ROW and snake_y is the head COLUMN (the
 * names are "backwards" from normal x/y). Likewise food_x is a COLUMN and
 * food_y is a ROW. Keep that in mind when reading the code below.
 *============================================================================*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "Board_Buttons.h"
#include "GLCD.h"
#include "KBD.h"
#include "y2k.h"      /* colours (HotPink, DeepPurple ...) and glyph codes */

/* Joystick values from get_button() (same numbers as in main.c) */
#define UP 8
#define DOWN 32
#define LEFT 64
#define RIGHT 16
#define NEUTRAL 0
#define PRESSED 1

/* Playfield limits in text cells. A head at row 0, row 9, column 0 or column
 * 19 is touching the heart border = a wall hit (see detect_collisions). */
#define SCREEN_LENGTH 9      /* last row    */
#define SCREEN_WIDTH 19      /* last column */

// Font index 16x24
#define __FI 1

int snake[144][2];      /* the body: [i][0]=row, [i][1]=column. 144 = max length */
int food_x, food_y;     /* food position: food_x = COLUMN, food_y = ROW           */

int snake_x, snake_y;   /* head position: snake_x = ROW, snake_y = COLUMN         */
int snake_length = 3;   /* how many cells the snake currently has                 */

/* Busy-wait delay = the game speed. The loop just burns CPU time doing
 * nothing (__nop() is a "no operation" instruction). At 100 MHz this is
 * roughly a tenth of a second. A bigger number = slower snake.
 * Downside: the joystick is only read once per tick, not during the delay. */
void delay() {
    int i;
    for (i = 0; i < 2500000; i++) {
        __nop();
        __nop();
    }
}

/* Draw the border: a heart/flower row on top (row 0) and bottom (row 9), and
 * a column of hearts down the left (col 0) and right (col 19) edges. */
void setup_window() {
    int i;
    y2k_glyph_row(0, 0);                 /* top border row    */
    y2k_glyph_row(9, 1);                 /* bottom border row */
    GLCD_SetBackColor(BubbleBg);
    GLCD_SetTextColor(HotPink);
    for (i = 1; i < 9; i++) {            /* side walls, rows 1..8 */
        GLCD_DisplayChar(i, 0, __FI, G_HEART);
        GLCD_DisplayChar(i, 19, __FI, G_HEART);
    }
}

/* Put the starting 3-cell snake on row 7, heading right:
 *   tail = column 3, body = column 4, head = column 5. */
void init_game() {
    snake_x = 7;     /* head row    */
    snake_y = 5;     /* head column */
    // Snake head at index 0
    snake[0][0] = snake_x;
    snake[0][1] = snake_y;

    snake[1][0] = snake_x;
    snake[1][1] = snake_y - 1;

    snake[2][0] = snake_x;
    snake[2][1] = snake_y - 2;
}

/* Returns 1 if the proposed food cell is NOT on the snake, 0 if it is.
 * KNOWN QUIRK: the caller passes (food_x = column, food_y = row), but the
 * comparison below matches food_x against snake[i][0] (a ROW) and food_y
 * against snake[i][1] (a COLUMN). The coordinates are swapped, so the check
 * does not always catch food landing on the snake. (Left as-is on purpose:
 * this file only documents the code, it does not change behaviour.) */
int generate_food_helper(int food_x, int food_y) {
    // returns true if the food generated is not in the snake
    int i;
    for (i = 0; i < snake_length; i++) {
        if (food_x == snake[i][0] && food_y == snake[i][1]) {
            return 0;
        }
    }
    return 1;
}

/* Pick a random food cell inside the border and retry until the helper says
 * the cell is free. rand() % 8 + 1 -> rows 1..8; rand() % 18 + 1 -> cols 1..18 */
void generate_food() {
    do {
        food_y = rand() % (SCREEN_LENGTH - 1) + 1;   /* row    1..8  */
        food_x = rand() % (SCREEN_WIDTH - 1) + 1;    /* column 1..18 */

    } while (!generate_food_helper(food_x, food_y));
}

/* Returns 1 if the snake just died, else 0. Two ways to die:
 *   (a) the head is on the same cell as any body cell (loop starts at i = 1
 *       so the head is not compared with itself);
 *   (b) the head is on the border: row 0 or row 9, column 0 or column 19. */
int detect_collisions() {
    // checks if the snake ate itself
    int i;
    for (i = 1; i < snake_length; i++)
        if (snake[0][0] == snake[i][0] && snake[0][1] == snake[i][1]) return 1;
    if (snake[0][0] == 0 || snake[0][0] == SCREEN_LENGTH || snake[0][1] == 0 ||
        snake[0][1] == SCREEN_WIDTH)
        return 1;

    return 0;
}

// old tail cell, kept so the game loop can erase it or grow into it
static int tail_r, tail_c;

/* Advance the body by one step.
 *   1. Remember where the tail was (tail_r/tail_c) BEFORE it is overwritten.
 *   2. Copy each cell into the slot behind it, from the tail forward:
 *        snake[n-1] <- snake[n-2] ... snake[1] <- snake[0]
 *      (looping backwards so nothing is overwritten before it is copied)
 *   3. Put the new head position in snake[0].
 *   4. Draw only the new head (glyph 0x83 = solid square, in pink). */
void update_snake() {
    int i;
    tail_r = snake[snake_length - 1][0];
    tail_c = snake[snake_length - 1][1];
    for (i = snake_length - 1; i > 0; i--) {
        snake[i][0] = snake[i - 1][0];
        snake[i][1] = snake[i - 1][1];
    }
    snake[0][0] = snake_x;
    snake[0][1] = snake_y;
    GLCD_SetTextColor(HotPink);
    GLCD_DisplayChar(snake[0][0], snake[0][1], __FI, 0x83);  // draw new head only
}

/* The whole game. Returns the score (number of food items eaten) when the
 * snake dies. main.c then shows the score screen. */
int snake_game() {
    int direction = RIGHT;  // matches the starting body layout
    int d, i, ate;
    int score = 0;

    /* ---- setup: reset state and draw the first frame ---- */
    snake_length = 3;
    init_game();
    setup_window();
    GLCD_SetTextColor(HotPink);
    for (i = 0; i < snake_length; i++) {         /* draw the starting body */
        GLCD_DisplayChar(snake[i][0], snake[i][1], __FI, 0x83);
    }
    generate_food();
    GLCD_SetTextColor(DeepPurple);
    GLCD_DisplayChar(food_y, food_x, __FI, G_STAR);   /* food = star glyph */

    /* ---- the game loop: one pass = one move ---- */
    while (1) {
        // accept only the four pure directions, and never a 180 degree reversal
        // (going straight back into your own neck would be instant death)
        d = get_button();
        if ((d == UP    && direction != DOWN)  ||
            (d == DOWN  && direction != UP)    ||
            (d == LEFT  && direction != RIGHT) ||
            (d == RIGHT && direction != LEFT)) {
            direction = d;
        }

        /* move the head one cell. UP/DOWN change the ROW, LEFT/RIGHT the
         * COLUMN. If nothing new was pressed, "direction" keeps the old
         * heading, so the snake keeps going by itself. */
        switch (direction) {
            case UP:    snake_x--; break;
            case DOWN:  snake_x++; break;
            case LEFT:  snake_y--; break;
            default:    snake_y++; break;
        }
        update_snake();

        /* did the head land on the food? (food_y is the row, food_x the column) */
        ate = (snake[0][0] == food_y && snake[0][1] == food_x);
        if (ate) {
            /* GROW: put the old tail back as a new last cell, so the snake is
             * one longer and nothing needs erasing */
            snake[snake_length][0] = tail_r;  // grow into the old tail cell
            snake[snake_length][1] = tail_c;
            snake_length++;
            score++;
            generate_food();
            GLCD_SetTextColor(DeepPurple);
            GLCD_DisplayChar(food_y, food_x, __FI, G_STAR);
        } else {
            /* NORMAL MOVE: erase the cell the tail just left (a space) */
            GLCD_DisplayChar(tail_r, tail_c, __FI, ' ');  // erase only the old tail
        }
        if (detect_collisions()) return score;   /* dead -> back to main.c */
        delay();                                 /* sets the game speed    */
    }
}
