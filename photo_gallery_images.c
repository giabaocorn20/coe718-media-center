#include "photo_gallery_images.h"

/* PHOTO DATA
 * Each Pic*.c file holds ONE 150x150 picture as a C array of bytes: 2 bytes
 * per pixel (RGB565, little-endian), 150*150*2 = 45,000 bytes. "const" puts the
 * arrays in FLASH (not RAM): 32 KB of RAM could not even hold one picture.
 * The rows are stored BOTTOM ROW FIRST, because GLCD_Bitmap() sends the last
 * row first (the LCD fills from the bottom), so the picture comes out upright.
 *
 * They are #included here (not compiled separately) so each array is DEFINED
 * exactly once; every other file just uses "extern" (see the .h file). */
// Include the actual image data (DEFINE once here)
#include "Pic1_Anime.c"
#include "Pic2_Y2K.c"
#include "Pic3_Dino.c"
#include "Pic4_Yellow.c"

/* A table of pointers: images_for_photo_gallery[0..3] each point to the first
 * byte of one picture. main.c indexes this with the gallery selector. */
// Create array of pointers
const unsigned char *images_for_photo_gallery[] = {
    PIC1_ANIME_pixel_data,
    PIC2_Y2K_pixel_data,
    PIC3_DINO_pixel_data,
    PIC4_YELLOW_pixel_data
};
