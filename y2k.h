#ifndef Y2K_H
#define Y2K_H
/*============================================================================
 * y2k.h : the "girly pop Y2K" look, in one place
 *
 * WHY A SEPARATE FILE: every screen (menus, games, drawing) needs the same
 * colours and the same special heart/star characters, so they are defined once
 * here and included everywhere with #include "y2k.h".
 *
 * COLOURS
 *   The LCD uses 16-bit "RGB565" colour: 5 bits of red, 6 of green, 5 of blue
 *   packed into one 16-bit number:   RRRRR GGGGGG BBBBB
 *   To convert an 8-bit-per-channel colour (r,g,b) to RGB565:
 *        value = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
 *   Example: hot pink (255,105,180) -> (31<<11)|(26<<5)|22 = 0xFB56.
 *============================================================================*/
/* Girly pop Y2K look: RGB565 palette + glyph codes added to Font_16x24_h.h */
#include "GLCD.h"

#define BubbleBg    0xFE1C   /* 255,194,230 bubblegum background */
#define HotPink     0xFB56   /* 255,105,180 */
#define DeepPurple  0x310C   /*  49, 32, 99 */
#define Lime        0xB788   /* 181,243, 66 */
#define BabyBlue    0x869F   /* 132,210,255 */
#define Lavender    0xC51F   /* 197,162,255 */

/* Character codes of the extra glyphs we appended to Font_16x24_h.h.
 * The text routines draw "character code 0x90" using the 24 rows of 16 pixels
 * stored at that position of the font table. The original font only had
 * ASCII (0x20..0x7F) plus a few symbols up to 0x8F. */
#define G_HEART     0x90     /* solid heart  */
#define G_STAR      0x91     /* 5-point star */
#define G_FLOWER    0x92     /* flower       */
#define G_NOTE      0x93     /* music note   */
#define G_SPARKLE   0x94     /* 4-point sparkle */
#define G_HEART_O   0x95     /* outline (empty) heart */
#define G_SMILEY    0x96     /* smiley face  */

/* One whole text row of alternating hearts and flowers (pink / blue).
 *   ln     = which text row (0..9)
 *   offset = 0 or 1: swaps which cell gets a heart and which a flower, so two
 *            rows can be offset from each other like a checkerboard.
 * It fills the 20 columns of that row: even columns get a glyph, odd columns
 * get a blank space. The "1" passed to the draw calls is the font index
 * (16x24 font).  It is "static" so each .c file that includes this header
 * gets its own private copy. */
static void y2k_glyph_row(unsigned int ln, int offset) {
    unsigned int c;
    GLCD_SetBackColor(BubbleBg);
    for (c = 0; c < 20; c++) {
        if (c & 1) {
            GLCD_DisplayChar(ln, c, 1, ' ');     /* odd column: blank        */
        } else {
            int flower = ((int)(c / 2) + offset) & 1;   /* 0 = heart, 1 = flower */
            GLCD_SetTextColor(flower ? BabyBlue : HotPink);
            GLCD_DisplayChar(ln, c, 1, flower ? G_FLOWER : G_HEART);
        }
    }
}
#endif
