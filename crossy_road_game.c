/*============================================================================
 * crossy_road_game.c : the CROSSY ROAD game
 *
 * GOAL: walk the smiley from the bottom of the screen to the top row without
 * touching a car. Three lavender "roads" (rows 3, 5 and 7) each have two cars
 * driving across and wrapping around the edge.
 *
 * HOW IT WORKS (one pass of the main loop = one game tick):
 *   1. Read the joystick. If it was just pushed (edge detection) move the
 *      player one cell (and erase the old spot).
 *   2. move_cars(): erase every car, move each one cell along its lane
 *      (wrapping at the screen edge), redraw them.
 *   3. update_player(): redraw the smiley.
 *   4. check_collision(): a car on the player's cell = game over, score 0.
 *   5. check_win(): player on the top playable row = win, score 100.
 *   6. delay_crossy(): busy-wait so the cars move at a watchable speed.
 *
 * COORDINATES: here "x" means ROW and "y" means COLUMN (same odd naming as in
 * snake.c). player_x = row (1..8), player_y = column (1..18).
 *   cars[i][0] = row, cars[i][1] = column, cars[i][2] = direction.
 *============================================================================*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "Board_Buttons.h"
#include "GLCD.h"
#include "KBD.h"
#include "y2k.h"      /* colours and glyph codes (G_HEART, G_STAR, G_SMILEY...) */

/* Joystick values from get_button() */
#define UP 8
#define DOWN 32
#define LEFT 64
#define RIGHT 16
#define NEUTRAL 0
#define PRESSED 1
#define SCREEN_LENGTH 9      /* number of rows (the last row is the border)    */
#define SCREEN_WIDTH 19      /* last column (column 19 is the right border)    */
// Font index 16x24
#define __FI 1

// Game constants
#define NUM_ROADS 3
#define MAX_CARS 6
#define FINISH_LINE 1        /* reaching row 1 (the top playable row) wins */

// Player position
int player_x, player_y;      /* row, column of the smiley */

// Car structure: [row, column, direction] for each car
// direction: 0 = left to right, 1 = right to left
int cars[MAX_CARS][3];
int car_count = 0;

/* Busy-wait delay: sets the game speed (see delay() in snake.c). */
void delay_crossy() {
    int i;
    for (i = 0; i < 2500000; i++) {
        __nop();
        __nop();
    }
}

/* Lanes 3, 5 and 7 are lavender "roads"; everything else is bubblegum.
 * The LCD draws a character on top of a BACKGROUND colour, so before drawing
 * or erasing anything on a given row we pick that row's background. If we did
 * not, erasing a car would paint a pink hole in the lavender road. */
static void road_bg(int row) {
    GLCD_SetBackColor((row == 3 || row == 5 || row == 7) ? Lavender : BubbleBg);
}

/* Draw the static scenery: top and bottom heart rows, side walls, and a
 * lavender strip (18 spaces wide, columns 1..18) on each road row. */
void setup_window_crossy() {
    int i;
    y2k_glyph_row(0, 0);
    y2k_glyph_row(9, 1);
    GLCD_SetTextColor(HotPink);
    for (i = 1; i < 9; i++) {
        GLCD_SetBackColor(BubbleBg);
        GLCD_DisplayChar(i, 0, __FI, G_HEART);
        GLCD_DisplayChar(i, 19, __FI, G_HEART);
    }
    for (i = 3; i <= 7; i += 2) {                /* rows 3, 5, 7 */
        GLCD_SetBackColor(Lavender);
        GLCD_DisplayString(i, 1, __FI, (unsigned char *)"                  ");
    }
}

/* Reset the player and fill the car table with the six starting cars.
 * Format of each entry: {row, column, direction}. */
void init_game_crossy() {
    // Start player at bottom middle
    player_x = 8;     /* row 8 = bottom playable row                          */
    player_y = 10;    /* column 10 = roughly the middle                       */
    car_count = 0;

    // Initialize cars on roads (rows 3, 5, 7)
    // Road 1 - two cars moving left to right
    cars[car_count][0] = 3; // row
    cars[car_count][1] = 2; // column
    cars[car_count][2] = 0; // direction (left to right)
    car_count++;

    cars[car_count][0] = 3;
    cars[car_count][1] = 10;
    cars[car_count][2] = 0;
    car_count++;

    // Road 2 - two cars moving right to left
    cars[car_count][0] = 5;
    cars[car_count][1] = 15;
    cars[car_count][2] = 1; // direction (right to left)
    car_count++;

    cars[car_count][0] = 5;
    cars[car_count][1] = 7;
    cars[car_count][2] = 1;
    car_count++;

    // Road 3 - two cars moving left to right
    cars[car_count][0] = 7;
    cars[car_count][1] = 4;
    cars[car_count][2] = 0;
    car_count++;

    cars[car_count][0] = 7;
    cars[car_count][1] = 14;
    cars[car_count][2] = 0;
    car_count++;
}

/* Returns 1 if any car is on the same cell as the player.
 * KNOWN QUIRK: this is only checked AFTER cars and player have each moved, so
 * a player and a car can swap places in the same tick without being detected
 * ("tunnelling"). */
int check_collision() {
    // Check if player collides with any car
    int i;
    for (i = 0; i < car_count; i++) {
        if (player_x == cars[i][0] && player_y == cars[i][1]) {
            return 1; // Collision detected
        }
    }
    return 0; // No collision
}

/* Returns 1 when the player has reached the top playable row. */
int check_win() {
    // Check if player reached the finish line (top of screen)
    if (player_x <= FINISH_LINE) {
        return 1; // Player wins
    }
    return 0;
}

/* Move every car one cell along its lane and redraw it.
 * Done in three separate loops so a car is never erased AFTER another car has
 * been drawn on top of its old cell:
 *   1. erase all cars at their old positions
 *   2. update all positions (wrap around the edges)
 *   3. draw all cars at their new positions */
void move_cars() {
    int i;
    // Clear old car positions
    for (i = 0; i < car_count; i++) {
        road_bg(cars[i][0]);          /* keep the road colour behind the blank */
        GLCD_DisplayChar(cars[i][0], cars[i][1], __FI, ' ');
    }

    // Update car positions
    for (i = 0; i < car_count; i++) {
        if (cars[i][2] == 0) { // Moving left to right
            cars[i][1]++;
            if (cars[i][1] >= SCREEN_WIDTH) {
                cars[i][1] = 1; // Wrap around
            }
        } else { // Moving right to left
            cars[i][1]--;
            if (cars[i][1] <= 0) {
                cars[i][1] = SCREEN_WIDTH - 1; // Wrap around
            }
        }
    }

    // Draw cars at new positions
    for (i = 0; i < car_count; i++) {
        road_bg(cars[i][0]);
        /* odd-numbered cars are blue, even ones pink; cars with bit 1 set
         * (i = 2, 3) are stars, the others are hearts - just for variety */
        GLCD_SetTextColor((i & 1) ? BabyBlue : HotPink);
        GLCD_DisplayChar(cars[i][0], cars[i][1], __FI, (i & 2) ? G_STAR : G_HEART); // Car symbol
    }
}

/* Draw the player (smiley glyph) at its current cell. */
void update_player() {
    // Draw player at current position
    road_bg(player_x);
    GLCD_SetTextColor(DeepPurple);
    GLCD_DisplayChar(player_x, player_y, __FI, G_SMILEY); // Player symbol (smiley glyph)
}

/* The whole game. Returns the score: 0 if you were hit, 100 if you crossed.
 * (There is no scoring in between, so the score is only ever 0 or 100.) */
int crossy_road_game() {
    int direction = NEUTRAL;
    int prev_direction = NEUTRAL;   /* joystick on the previous tick */
    int prev_x, prev_y;
    int score = 0;

    init_game_crossy();
    setup_window_crossy();
    update_player();

    while (1) {
        // Get button input
        direction = get_button();

        /* EDGE DETECTION: move only when the stick goes from centred to
         * pushed, so holding it does not make the player run across. */
        if (prev_direction == NEUTRAL && direction != NEUTRAL) {
            // Save previous position
            prev_x = player_x;
            prev_y = player_y;

            // Move player based on input (each case also stops at the border)
            switch (direction) {
                case UP:
                    if (player_x > 1) player_x--;
                    break;
                case DOWN:
                    if (player_x < SCREEN_LENGTH - 1) player_x++;
                    break;
                case LEFT:
                    if (player_y > 1) player_y--;
                    break;
                case RIGHT:
                    if (player_y < SCREEN_WIDTH - 1) player_y++;
                    break;
            }

            // Clear previous player position
            road_bg(prev_x);
            GLCD_DisplayChar(prev_x, prev_y, __FI, ' ');
        }

        prev_direction = direction;

        // Move cars
        move_cars();

        // Update player display
        update_player();

        // Check for collision
        if (check_collision()) {
            return score; // Game over - loss
        }

        // Check for win
        if (check_win()) {
            return score + 100; // Game over - win, bonus points
        }

        delay_crossy();     /* sets the game speed */
    }
}
