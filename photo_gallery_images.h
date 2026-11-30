#ifndef PHOTO_GALLERY_IMAGES_H
#define PHOTO_GALLERY_IMAGES_H

/* "extern" = "this variable exists, it is defined in photo_gallery_images.c".
 * Any file that includes this header can use the table without duplicating the
 * 180 KB of pixel data. */
// Array of pointers to images
extern const unsigned char *images_for_photo_gallery[4];

#endif


