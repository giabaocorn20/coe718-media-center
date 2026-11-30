/*----------------------------------------------------------------------------
 * CMSIS-RTOS 'main' function template
 *---------------------------------------------------------------------------*/

/*============================================================================
 * MEDIA CENTER: main.c  (READ THIS FILE FIRST)
 *
 * WHAT THIS PROGRAM IS
 *   A "media center" for the Keil MCB1700 board (NXP LPC1768, Cortex-M3).
 *   It shows a menu on the 320x240 LCD. You move around with the joystick and
 *   press the joystick centre to pick: photo gallery, MP3 (USB audio) player,
 *   drawing app, or the game center (Snake, Crossy Road).
 *
 * THE BIG IDEA: A "STATE MACHINE" INSIDE ONE ENDLESS LOOP
 *   There is no operating system and there are no threads here. main() just
 *   loops forever. Each time around it looks at a variable that says which
 *   PAGE (screen) we are on and calls that page's function.
 *   Every page function does a little work and RETURNS THE NEXT PAGE to show:
 *       - return its own page number  -> stay on this page
 *       - return another page number  -> switch to that page next loop
 *   That "return the next state" trick is what makes this a finite state
 *   machine (FSM). The page numbers are the #define STATES just below.
 *
 *   "previous_page" is passed into each page function so it can tell whether
 *   it was JUST entered (previous_page != THIS_PAGE). When it was just
 *   entered, it draws the whole screen once ("first pass"). On later passes it
 *   only reacts to the joystick, so the LCD is not redrawn needlessly.
 *
 * FOREGROUND vs BACKGROUND
 *   - Foreground = this main loop (polls the joystick, draws the LCD).
 *   - Background = interrupt service routines (ISRs) used only by the MP3
 *     player: Timer0 plays audio samples and the USB interrupt receives them.
 *     See audio_stream_files/usbdmain.c and usbhw.c.
 *
 * DISPLAY BASICS (used all over this file)
 *   The LCD text area is a grid of 20 columns x 10 rows. Each cell is one
 *   16x24-pixel character ("font index" 1, written __FI). Colours are 16-bit
 *   RGB565 values and are GLOBAL STATE: GLCD_SetTextColor / GLCD_SetBackColor
 *   change the colours used by every text call that follows, until changed
 *   again. That is why you see colours being "restored" after drawing.
 *
 *   Special character codes 0x90..0x96 are the heart / star / flower / note /
 *   sparkle / empty-heart / smiley glyphs added to Font_16x24_h.h. In a C
 *   string they are written as \x90, \x91 ... (see y2k.h for the names).
 *============================================================================*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "Board_Buttons.h"     /* INT0 push button on the board (used to exit MP3) */
#include "GLCD.h"              /* LCD driver: text, bitmaps, bargraph, colours     */
#include "KBD.h"               /* joystick driver: get_button()                    */
#include "LED.h"               /* the 8 LEDs: LED_Out()                            */
#include "LPC17xx.h"           /* register definitions of the LPC1768 chip         */
#include "audio_stream_files/usbdmain.h"  /* stream_music() / stop_music()         */
#include "crossy_road_game.h"  /* crossy_road_game()                               */
#include "drawing.h"           /* drawing_game()                                   */
#include "photo_gallery_images.h" /* images_for_photo_gallery[] (the 4 pictures)   */
#include "snake.h"             /* snake_game()                                     */
#include "y2k.h"               /* colour palette + heart/star glyph helpers        */

// Font index 16x24
#define __FI 1

/* Joystick values returned by get_button() (see KBD.c).
 * The joystick is wired to port 1 pins P1.20 and P1.23..P1.26. get_button()
 * shifts/inverts those pins so a pressed direction reads as a NON-ZERO value:
 *   centre press = 1 (bit 0), UP = 8, RIGHT = 16, DOWN = 32, LEFT = 64.
 *   Nothing pressed = 0 (NEUTRAL).                                            */
#define UP 8
#define DOWN 32
#define LEFT 64
#define RIGHT 16
#define NEUTRAL 0
#define PRESSED 1

// ARRAY SIZES: how many entries each menu/gallery has
#define PHOTO_GALLERY_ARRAY_SIZE 4   /* four pictures                          */
#define MENU_ARRAY_SIZE 4            /* home menu: gallery, MP3, drawing, games*/
#define GAME_ARRAY_SIZE 3            /* game menu: Snake, Crossy Road, Back    */

/* STATES: the "page numbers" of the state machine.
 * NOTE: the first four equal the home-menu row index (0..3), so when the user
 * presses the joystick on menu row N, returning N jumps straight to that page.
 * SNAKE (5) and CROSSY_ROAD (6) work the same way: game_center() returns
 * "selector + 5", so selector 0 -> 5 (SNAKE) and selector 1 -> 6 (CROSSY).   */
#define PHOTO_GALLERY 0
#define MP3_PLAYER 1
#define DRAWING 2
#define GAME_CENTER 3
#define HOME_SCREEN 4
#define SNAKE 5
#define CROSSY_ROAD 6

// Global Variables used for flow control between states
int selector = 0;                 /* which menu row / picture is highlighted      */
int prev_direction, direction;    /* joystick this pass / last pass (edge detect) */

/* Draw one 20-character line of text in the given colours, then put the
 * default colours back (so the next text call is not accidentally pink).
 *   ln   = text row 0..9      bg = background colour      fg = text colour
 * The strings passed in are exactly 20 characters wide so they fill the whole
 * row and the coloured bar spans the full width of the screen. */
static void pretty_row(unsigned int ln, unsigned short bg, unsigned short fg,
                       const char *text) {
    GLCD_SetBackColor(bg);
    GLCD_SetTextColor(fg);
    GLCD_DisplayString(ln, 0, __FI, (unsigned char *)text);
    GLCD_SetBackColor(BubbleBg);     /* restore the default colours */
    GLCD_SetTextColor(DeepPurple);
}

/* The common "page header": clear the screen to bubblegum pink and draw the
 * two title bars (row 0 = COE718 DEMO, row 1 = media center). Every page calls
 * this on its first pass, then draws its own content below. */
void LCD_Template() {
    GLCD_Clear(BubbleBg);
    pretty_row(0, DeepPurple, Lime, "  \x90 COE718 DEMO \x90   ");
    pretty_row(1, DeepPurple, HotPink, "  \x92 media center \x92  ");
    GLCD_SetBackColor(BubbleBg);
    GLCD_SetTextColor(DeepPurple);
}

/* Replace the pink subtitle bar (row 1) with the name of the current page */
static void page_subtitle(const char *text) {
    pretty_row(1, DeepPurple, HotPink, text);
}

/* Move a highlighted menu row UP or DOWN, wrapping around at the ends.
 *   selector       current row (0 .. array_size-1)
 *   joystick_value value from get_button()
 *   array_size     number of rows in the menu
 * Returns the new row. Only UP/DOWN change it; anything else returns it as is.
 * Example: at row 0, UP wraps to the last row; at the last row, DOWN wraps to 0. */
int menu_selector(int selector, int joystick_value, int array_size) {
    if (joystick_value == UP) {
        if (selector == 0) {
            selector = array_size - 1;    /* wrap from the top to the bottom */
        } else {
            selector--;
        }
    } else if (joystick_value == DOWN) {
        if (selector == array_size - 1) {
            selector = 0;                 /* wrap from the bottom to the top */
        } else {
            selector++;
        }
    }
    return selector;
}

/* Same idea as menu_selector but for LEFT/RIGHT (used by the photo gallery to
 * flip through pictures, wrapping from the last picture to the first). */
int side_ways_selector(int selector, int joystick_value, int array_size) {
    if (joystick_value == LEFT) {
        if (selector == 0) {
            selector = array_size - 1;
        } else {
            selector--;
        }
    } else if (joystick_value == RIGHT) {
        if (selector == array_size - 1) {
            selector = 0;
        } else {
            selector++;
        }
    }
    return selector;
}

/* Draw all the menu rows (rows 4, 5, 6 ... of the LCD). The row that equals
 * "selector" gets a hot-pink background = the highlight; the rest get the
 * normal background. Each menu string is 20 characters wide so the highlight
 * covers the whole row. */
void screen_options_select(int selector, char *screen_options[], int size_of_array) {
    int i;
    for (i = 0; i < size_of_array; i++) {
        if (i == selector) {
            GLCD_SetBackColor(HotPink);        /* highlighted row */
        } else {
            GLCD_SetBackColor(BubbleBg);       /* normal row      */
        }
        GLCD_DisplayString(4 + i, 0, __FI, (unsigned char *)screen_options[i]);
    }
    GLCD_SetBackColor(BubbleBg);               /* leave the default colour on */
}

/* HOME SCREEN page. Returns the next page.
 *  - First pass: draw the header, heart rows and the footer bar.
 *  - Every pass: read the joystick; move the highlight on a NEW press.
 *  - Centre press: return the highlighted row number (= the page to open).
 *
 * EDGE DETECTION: "prev_direction == NEUTRAL" means the stick was centred on
 * the previous pass, so the stick has just been pushed. Without it, holding
 * the stick down would make the menu spin at loop speed. */
int home_screen_main(int previous_page, char *home_screen_options[]) {
    if (previous_page != HOME_SCREEN) {     /* just arrived on this page */
        LCD_Template();
        y2k_glyph_row(2, 0);                /* heart/flower row under the title */
        y2k_glyph_row(8, 1);                /* same, shifted by one cell        */
        pretty_row(9, Lavender, DeepPurple, " \x90 pick your fave \x90 ");
        selector = 0;                       /* start with the first row selected */
    }
    direction = get_button();               /* read the joystick right now */
    if (prev_direction == NEUTRAL) {        /* only act on a fresh push    */
        selector = menu_selector(selector, direction, MENU_ARRAY_SIZE);
        screen_options_select(selector, home_screen_options, MENU_ARRAY_SIZE);
    }
    prev_direction = direction;             /* remember for the next pass  */

    if (get_button() == PRESSED) {          /* centre button = choose      */
        return selector;                    /* row number == page number   */
    }
    return HOME_SCREEN;                     /* otherwise stay here         */
}

/* PHOTO GALLERY page. LEFT/RIGHT flips between the 4 pictures; pressing the
 * INT0 button goes back home.
 *
 * Each picture is a 150x150 array of 16-bit RGB565 pixels stored in flash
 * (see photo_gallery_images.c and the Pic*.c files). GLCD_Bitmap() streams it
 * to the screen over SPI. A full picture is 45,000 bytes, so we only redraw
 * when the chosen picture CHANGES. "drawn" remembers which one is on screen. */
int photo_gallery(int previous_page) {
    static int drawn = -1;  // index currently on screen, -1 = nothing yet
    char counter[24];

    if (previous_page != PHOTO_GALLERY) {   /* first pass: set up the page */
        LCD_Template();
        page_subtitle("  \x90 Pretty Pics \x90   ");
        selector = 0;
        drawn = -1;                         /* force the first picture to draw */
    }
    direction = get_button();
    if (prev_direction == NEUTRAL) {        /* new push only */
        selector = side_ways_selector(selector, direction, PHOTO_GALLERY_ARRAY_SIZE);
    }
    prev_direction = direction;

    // Redraw only when the picture actually changes (no SPI flooding)
    if (selector != drawn) {
        /* x=85,y=50 centres a 150x150 picture between the title bars and the
         * footer on the 320x240 screen */
        GLCD_Bitmap(85, 50, 150, 150, (unsigned char *)images_for_photo_gallery[selector]);
        /* footer shows e.g. "1/4  browse" with hearts, on a lavender bar */
        snprintf(counter, sizeof(counter), "  \x90 %d/%d  browse \x90   ",
                 selector + 1, PHOTO_GALLERY_ARRAY_SIZE);
        pretty_row(9, Lavender, DeepPurple, counter);
        drawn = selector;
    }

    if (Buttons_GetState()) return HOME_SCREEN;   /* INT0 button = back */
    return PHOTO_GALLERY;
}

/* DRAWING page wrapper. drawing_game() (drawing.c) runs its own loop until the
 * user exits, then this returns to the home screen. */
int drawing(int previous_page) {
    if (previous_page != DRAWING) {
        LCD_Template();
    }

    drawing_game();

    return HOME_SCREEN;
}

/* Hard fault trap: instead of freezing silently, light all 8 LEDs and say so
 * on the LCD. Overrides the weak default handler in startup_LPC17xx.s.
 * A HardFault is the CPU's "something illegal happened" exception (bad
 * pointer, bad memory access ...). Getting here means a bug. */
void HardFault_Handler(void) {
    LED_Out(0xFF);                          /* all 8 LEDs on */
    GLCD_SetBackColor(Red);
    GLCD_SetTextColor(White);
    GLCD_DisplayString(9, 0, __FI, (unsigned char *)"    HARD FAULT!     ");
    while (1);                              /* stop here forever */
}

/* ---- Volume bar for the MP3 screen -------------------------------------
 * Shows the pot (knob) setting as a bar plus a percentage. The pot value
 * (PotVal, 0..256) is updated by the Timer 0 interrupt every 1024 ticks, so
 * the main loop only reads it. We quantize it to 33 steps and redraw only
 * when the step changes, which avoids ADC jitter and needless SPI traffic.
 * Higher value = louder, so the bar follows loudness, not knob direction.
 */
#define VOL_STEPS   32      /* the bar has 32 steps (0..32 = 33 positions)  */
#define BAR_X       20      /* bar position and size in PIXELS              */
#define BAR_Y       98
#define BAR_W       280
#define BAR_H       16
#define BAR_EMPTY   White           /* unfilled part of the bar */

/* Draw "Volume: NN%" and the bar for a level 0..VOL_STEPS. */
static void draw_volume_bar(int level) {
    char text[24];
    int pct = (level * 100) / VOL_STEPS;    /* convert the step to a percentage */

    /* \x93 is the music-note glyph. %3d pads the number to 3 digits so the
     * text always covers the old text (no leftover characters). */
    snprintf(text, sizeof(text), "\x93 Volume: %3d%%  ", pct);
    GLCD_SetBackColor(BubbleBg);
    GLCD_SetTextColor(DeepPurple);
    GLCD_DisplayString(3, 1, __FI, (unsigned char *)text);

    /* GLCD_Bargraph fills the LEFT part of the box with the TEXT colour and
     * the rest with the BACK colour, so we set those two colours first. The
     * last argument is the fill amount on a 0..1024 scale. */
    GLCD_SetBackColor(BAR_EMPTY);       /* unfilled part of the bar */
    GLCD_SetTextColor(HotPink);         /* filled part of the bar   */
    GLCD_Bargraph(BAR_X, BAR_Y, BAR_W, BAR_H, (level * 1024) / VOL_STEPS);

    GLCD_SetBackColor(BubbleBg);        /* restore colours for later text */
    GLCD_SetTextColor(DeepPurple);
}

/* MP3 (USB AUDIO) page. The PC sees this board as a USB speaker and streams
 * audio to it. This function only handles the SCREEN, THE LEDS and EXIT; the
 * real audio work is done in the background by interrupts:
 *    USB interrupt  -> receives audio packets, stores them in a ring buffer
 *    Timer0 interrupt (~32 kHz) -> takes one sample, applies volume, sends it
 *                                  to the DAC (speaker). See usbdmain.c.
 *
 * Order matters:
 *   1. Draw the whole screen FIRST (the LCD uses SPI; we do not want audio
 *      interrupts competing while the big redraw happens).
 *   2. stream_music() starts the timer + USB (the PC can now see the device).
 *   3. Loop: update LED VU meter + volume bar until INT0 is pressed.
 *   4. stop_music() detaches USB (the spec REQUIRES a clean disconnect on
 *      exit), stops the timer and silences the DAC.
 *   5. Wait for the button to be released so the home menu does not see the
 *      same press and immediately re-select something. */
int mp3_music_player() {
    int level, last_level = -1;         /* -1 forces the first bar update */
    uint16_t pot;

    /* Draw the whole screen first, while nothing is interrupting yet */
    LCD_Template();
    page_subtitle("  \x93 Jam Session \x93   ");
    y2k_glyph_row(2, 0);
    draw_volume_bar(0);
    GLCD_DisplayString(5, 0, __FI, (unsigned char *)"\x93 jamming from PC \x93 ");
    GLCD_DisplayString(7, 0, __FI, (unsigned char *)"  \x90 INT0 to exit \x90  ");
    y2k_glyph_row(8, 1);

    stream_music();                     /* now start the timer and USB */

    while (!Buttons_GetState()) {       /* loop until INT0 is pressed */
        /* VuLevel (0..7) is the loudness measured in the Timer0 ISR.
         * (1 << n) - 1 makes n low bits set: n=3 -> 0b00000111 = 3 LEDs lit.
         * So the LED row works like a volume-meter bar. */
        LED_Out((1u << VuLevel) - 1);   // LED VU meter

        /* PotVal is written by the ISR, so read it through a volatile pointer
         * so the compiler really re-reads memory every time. */
        pot = *(volatile uint16_t *)&PotVal;    /* written by the ISR */
        level = (pot * VOL_STEPS) / 256;        /* 0..256 -> 0..32 */
        if (level > VOL_STEPS) level = VOL_STEPS;
        if (level != last_level) {      /* touch the LCD only on change */
            draw_volume_bar(level);
            last_level = level;
        }
    }
    stop_music();                       // detach USB, stop timer, silence DAC
    LED_Out(0);                         /* all LEDs off */
    while (Buttons_GetState());         // wait for release before the menu
    return HOME_SCREEN;
}

/* GAME CENTER page (the sub-menu: Snake, Crossy Road, Back). Same pattern as
 * the home menu. Returns:
 *    selector + 5  -> SNAKE (5) or CROSSY_ROAD (6)
 *    HOME_SCREEN   -> "Back" (row 2)
 *    GAME_CENTER   -> stay here */
int game_center(int previous_page, char *game_center_options[]) {
    if (previous_page != GAME_CENTER) {
        LCD_Template();
        page_subtitle("   \x91 Play Time \x91    ");
        y2k_glyph_row(2, 1);
        y2k_glyph_row(8, 0);
        pretty_row(9, Lavender, DeepPurple, " \x90 choose a game \x90  ");
        selector = 0;
    }
    direction = get_button();
    if (prev_direction == NEUTRAL) {
        selector = menu_selector(selector, direction, GAME_ARRAY_SIZE);
        screen_options_select(selector, game_center_options, GAME_ARRAY_SIZE);
    }
    prev_direction = direction;


    if (get_button() == PRESSED) {
			  if (selector==2){
					return HOME_SCREEN;    /* "Back" */
				}
        return selector + 5;               /* 0 -> SNAKE, 1 -> CROSSY_ROAD */
    }

    return GAME_CENTER;
}

/* Screen shown BEFORE a game starts: "Move Joystick to start". */
void pre_game_screen() {
    GLCD_Clear(BubbleBg);
    GLCD_SetBackColor(BubbleBg);
    GLCD_SetTextColor(DeepPurple);
    y2k_glyph_row(0, 0);
    GLCD_SetTextColor(DeepPurple);   /* y2k_glyph_row changes the text colour */
    GLCD_DisplayString(2, 0, __FI, (unsigned char *)"\x90 Move Joystick");
    GLCD_DisplayString(3, 0, __FI, (unsigned char *)"  to start \x90");
    y2k_glyph_row(9, 1);
    GLCD_SetTextColor(DeepPurple);
}

/* Screen shown AFTER a game: the score, then wait for UP (play again, returns
 * the same game's state) or DOWN (back to the game center). This function
 * blocks in a loop until one of them is pressed. */
int post_game_screen(int score, int game) {
    char score_str[5];
    snprintf(score_str, 5, "%d", score);    /* number -> text */
    GLCD_Clear(BubbleBg);
    GLCD_SetBackColor(BubbleBg);
    GLCD_SetTextColor(DeepPurple);
    y2k_glyph_row(0, 0);
    GLCD_SetTextColor(DeepPurple);
    GLCD_DisplayString(3, 0, __FI, (unsigned char *)"\x91 Score:");
    GLCD_DisplayString(3, 9, __FI, (unsigned char *)score_str);
    GLCD_DisplayString(5, 0, __FI, (unsigned char *)"\x90 UP to Restart");
    GLCD_DisplayString(6, 0, __FI, (unsigned char *)"\x90 Down to Exit");
    y2k_glyph_row(9, 1);
    GLCD_SetTextColor(DeepPurple);
    while (1) {                             /* wait for UP or DOWN */
        if (get_button() == UP) {
            return game;                    /* same state again = restart */
        } else if (get_button() == DOWN) {
            return GAME_CENTER;
        }
    }
}

/* SNAKE page wrapper: show the intro, wait for the first joystick movement,
 * run the game (snake.c), then show the score screen.
 *
 * SEEDING THE RANDOM NUMBERS: rand() gives the same sequence every run unless
 * seeded. We count upward in a tight loop until the player first touches the
 * joystick; how long that takes (human reaction time) is different every
 * time, so we use that count as the seed -> the apple appears in different
 * places each game. */
int snake_main(int previous_page) {
    int game_score;

    if (previous_page != SNAKE) {
        pre_game_screen();
    }
    {   // human reaction time seeds rand() so apples differ every game
        unsigned int seed = 0;
        while (!get_button()) seed++;
        srand(seed);
    }
    GLCD_Clear(BubbleBg);
    GLCD_SetBackColor(BubbleBg);
    game_score = snake_game();              /* returns when the snake dies */
    return post_game_screen(game_score, SNAKE);
}

/* CROSSY ROAD page wrapper: same idea as snake_main (no random seed needed). */
int crossy_road_main(int previous_page) {
    int game_score;
    if (previous_page != CROSSY_ROAD) {
        pre_game_screen();
    }
    while (!get_button());                  /* wait for any joystick input */
		GLCD_Clear(BubbleBg);
    GLCD_SetBackColor(BubbleBg);
    game_score = crossy_road_game();
    return post_game_screen(game_score, CROSSY_ROAD);
}

/* PROGRAM ENTRY POINT. Initialises the hardware once, then loops forever,
 * running the state machine described at the top of this file. */
int main(void) {
    int page_to_show = HOME_SCREEN;   /* page being shown this pass          */
    int new_page = HOME_SCREEN;       /* page the last function asked for    */
    int previous_page = HOME_SCREEN;  /* page shown on the previous pass     */

    /* The menu texts. Each is exactly 20 characters so the highlight bar
     * covers the full row. \x90.. are the heart/star/flower glyphs. */
    char *home_screen_options[] = {"\x90 Pretty Pics \x90     ", "\x92 Jam Session \x93     ",
                                   "\x95 Doodle Time \x94     ", "\x91 Play Time \x90       "};
    char *game_center_options[] = {"\x91 Snake \x90           ", "\x92 Crossy Road \x90     ", "\x95 Back \x94            "};
    LED_Init();           /* LED pins as outputs                       */
    GLCD_Init();          /* start the LCD (SPI + controller setup)    */
    LCD_Template();
    KBD_Init();           /* joystick pins as inputs                   */
    Buttons_Initialize(); /* INT0 push button                          */

    for (;;) {            /* the superloop: runs forever */
        previous_page = page_to_show;   /* shift: what was current is now previous */
        page_to_show = new_page;        /* what the last page asked for is current */
        switch (page_to_show) {         /* call the function for that page         */
            case HOME_SCREEN:
                new_page = home_screen_main(previous_page, home_screen_options);
                break;
            case PHOTO_GALLERY:
                new_page = photo_gallery(previous_page);
                break;
            case MP3_PLAYER:
                new_page = mp3_music_player();
                break;
            case DRAWING:
                new_page = drawing(previous_page);
                break;
            case GAME_CENTER:
                new_page = game_center(previous_page, game_center_options);
                break;
            case SNAKE:
                new_page = snake_main(previous_page);
                break;
            case CROSSY_ROAD:
                new_page = crossy_road_main(previous_page);
                break;

        }
    }
}


