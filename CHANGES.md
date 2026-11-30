# Media Center patch set

Drop these files over the project, same relative paths, then Rebuild in uVision.
Not compiled with armcc or run on the board: test on the MCB1700 before the demo.
snake.c, drawing.c and crossy_road_game.c passed a host gcc syntax check against stub headers.

| File | Change |
| --- | --- |
| audio_stream_files/usbdmain.c | Removed button polling from the 32 kHz Timer0 ISR. Added VuLevel (published from the ISR) and stop_music(): stops Timer0, USB_Connect(FALSE), disables USB IRQ, clears stream indices, centres the DAC. |
| audio_stream_files/usbdmain.h | Declares stop_music() and VuLevel. |
| main.c | MP3 screen now stays up with "INT0 to exit", drives LEDs as a VU meter, calls stop_music() on exit. Photo gallery redraws only when the picture changes and shows a n/4 counter. Pre-game text order fixed. Snake seeds rand() from reaction time. |
| snake.c | Draws head only and erases only the old tail (fixes border corruption and flicker). No 180-degree reversal, initial direction defined, only pure directions accepted. |
| crossy_road_game.c | Player glyph 0x02 (out-of-range font read) replaced with 0x8F. |
| drawing.c | Canvas buffer so pen-up moves no longer erase drawn cells. Pen starts up. |
| photo_gallery_images.h | Removed extern declarations that matched no real symbol. |
| .gitignore | Ignores Keil build output and per-user state. Also run: git rm -r --cached Objects Listings |

## Test checklist
1. MP3: enter, play audio from PC, LEDs move, press INT0. PC should show the device gone and the LCD returns to the menu. Re-enter and confirm it enumerates again.
2. Pot direction: spec says counter-clockwise = louder. Verify on the board.
3. Gallery: arrows cycle 1/4..4/4 with no flicker.
4. Snake: eat 3+ apples, border stays intact, LEFT while moving right does nothing.
5. Crossy Road: player shows a clean glyph.
6. Drawing: draw, lift pen, move across it, drawing stays.

## Nov 23 update: MP3 freeze fix + volume bar

| File | Change |
|---|---|
| audio_stream_files/usbcfg.h | `USB_DMA` 0 -> 1. USB hardware now moves audio into USB RAM itself; the SOF interrupt no longer busy-waits in `USB_ReadEP`, which froze the main loop (screen stuck at "Vol", INT0 dead). |
| main.c | Volume bar + percentage on the MP3 screen (pot value, redraws only on change). `MP3_DEBUG` shows live counters on rows 8-9. |
| audio_stream_files/usbhw.c | `USB_LED_DEBUG`: lights P2.2-P2.6 while a USB busy-wait runs, to show where a freeze is stuck. |
| audio_stream_files/usbdmain.c | `DBG_NO_USB` / `DBG_NO_TIMER` test switches (both 0 = normal). |
| RTE/Device/LPC1768/startup_LPC17xx.s | Stack 0x200 -> 0x800 (2 KB). |

Defaults are now the demo (prod) build: `MP3_DEBUG 0`, `USB_LED_DEBUG 0`. Set them to 1 to debug.

## Nov 23 (evening): the real USB fix

| File | Change |
|---|---|
| media_center.sct (new) | Scatter file. Puts the `USB_RAM` section (USB DMA tables) at 0x20080000, where the USB hardware expects it. Without it the linker put them in normal RAM and DMA read garbage. Same layout as the course USBAudio example's DMA.sct. |
| media_center_project.uvprojx | Linker now uses media_center.sct (Options for Target > Linker: "Use Memory Layout from Target Dialog" off). |
| audio_stream_files/usbdmain.c | `stop_music()`: disable the USB interrupt before `USB_Connect(FALSE)`, turn off USB/DMA interrupt enables, clear pending IRQs, reset `USB_Configuration`. Makes INT0 exit and re-entry reliable. |

## Nov 23 (late): MP3 start-up restructured

| File | Change |
|---|---|
| main.c | MP3 screen (label, volume bar, text) is drawn completely BEFORE `stream_music()` starts USB; the loop only touches the LCD when the pot level changes. |
| audio_stream_files/usbdmain.c | `stream_music()` resets the stream state (indices, VU, Mute, VolCur) and holds Timer 0 in reset while configuring it, clearing old flags before enabling. |
| media_center_project.uvprojx | MicroLIB on (Options for Target > Target > Use MicroLIB). |

## Root cause of the MP3 freeze (found with the debugger)

`usbhw.c`, `USB_IRQHandler`: the start-of-frame interrupt (`FRAME_INT`, every 1 ms) was enabled but never cleared, so after the first frame the USB interrupt re-entered forever and took 100% of the CPU. Audio still played (Timer 0 wins on priority), but the main loop - volume bar, LEDs, INT0 exit - never ran. Fix: `LPC_USB->DevIntClr = FRAME_INT;` before `USB_SOF_Event()`. The bug is in the Keil example; it is invisible there because its main() is an empty while(1).

## Y2K girly pop restyle
- New `y2k.h`: RGB565 palette (BubbleBg, HotPink, DeepPurple, Lime, BabyBlue, Lavender), glyph codes and a heart/flower border row helper.
- `Font_16x24_h.h`: added glyphs 0x90-0x96 (heart, star, flower, note, sparkle, empty heart, smiley).
- Menus renamed: Pretty Pics, Jam Session, Doodle Time, Play Time (games: Snake, Crossy Road, Back).
- Photo gallery: four 150x150 RGB565 images supplied by the author (Pic1_Anime, Pic2_Y2K, Pic3_Dino, Pic4_Yellow, dithered) replace the flower photos; image is now drawn at (85, 50) with a footer bar.
- Snake, Crossy Road (lavender roads, heart/star cars, smiley player) and the drawing app use the new palette and glyphs.
- MP3 pipeline, USB and timing code untouched.

## Debug code removed + code comments
- Removed all debug code: `MP3_DEBUG` screen (main.c), `UsbIrqCnt` counter and the `USB_LED_DEBUG` / `DBG_LED_*` / `WAIT_MARK` markers (usbhw.c), and the `DBG_NO_USB` / `DBG_NO_TIMER` switches (usbdmain.c). Behaviour is unchanged (the debug switches were all 0).
- Added detailed explanatory comments to main.c, snake.c, crossy_road_game.c, drawing.c, y2k.h, KBD.c, LED.c, the photo files and the USB/audio files. Only comments were added (verified by comparing the code with comments stripped).
