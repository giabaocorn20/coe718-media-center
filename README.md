# Media Center: Y2K Edition

A pastel "media center" for the Keil MCB1700 board (NXP LPC1768, ARM Cortex-M3). A joystick-driven menu on the 320 x 240 LCD opens four things: a photo gallery, a USB audio player, a doodle pad, and two small games (Snake and Crossy Road).

COE718 (Embedded Systems Design) project. Written in C, built with Keil uVision.

> **About the pictures in this README.** They are mock-ups, not photos of the board. A small script ([`tools/render_screens.js`](tools/render_screens.js)) draws each screen using the project's own 16 x 24 font, colour palette, layout code and the four gallery images, so each one shows what the firmware puts on the LCD at that moment. Game screens are example moments, since a game is different every run.

## What you see

| Home menu | Photo gallery |
|---|---|
| <img src="docs/screens/home.png" width="320" alt="Home menu with four rows: Pretty Pics, Jam Session, Doodle Time, Play Time"> | <img src="docs/screens/gallery-all.png" width="320" alt="The four gallery pictures as they appear on the LCD, with a 1/4 to 4/4 counter in the footer"> |
| Pick a row with up and down, press the joystick centre to open it. | Left and right flip through the four pictures. The footer shows the picture number (1/4 to 4/4). INT0 goes back. |

| Jam Session (USB audio) | Doodle Time |
|---|---|
| <img src="docs/screens/jam-session.png" width="320" alt="Jam Session screen with a 50 percent volume bar and the text jamming from PC"> | <img src="docs/screens/doodle-time.png" width="320" alt="Doodle Time screen with a pink heart drawn out of blocks and the text PEN DOWN"> |
| The PC sees the board as a USB speaker. The bar and percentage follow the volume knob, and the LEDs act as a level meter. INT0 exits. | A cursor moves one cell per push. The centre press toggles the pen, and a pen-down cursor leaves pink blocks behind. INT0 exits. |

| Play Time (game menu) | Snake |
|---|---|
| <img src="docs/screens/play-time.png" width="320" alt="Play Time menu with Snake, Crossy Road and Back"> | <img src="docs/screens/snake.png" width="320" alt="Snake game: a five cell pink snake heading right towards a star"> |
| Same menu pattern as the home screen. | Eat the stars to grow. Hitting the border or yourself ends the game. |

| Crossy Road | After a game |
|---|---|
| <img src="docs/screens/crossy-road.png" width="320" alt="Crossy Road: a smiley between three lavender roads with hearts and stars as cars"> | <img src="docs/screens/score.png" width="320" alt="Score screen: Score 4, UP to Restart, Down to Exit"> |
| Walk the smiley to the top row without touching a car. | UP plays again, DOWN goes back to the game menu. |

Before each game, a "Move Joystick to start" screen waits for the first push ([preview](docs/screens/pre-game.png)).

## Controls

| Input | What it does |
|---|---|
| Joystick up / down | Move the highlight in a menu. Move the cursor, snake or smiley. |
| Joystick left / right | Flip gallery pictures. Move the cursor, snake or smiley. |
| Joystick centre | Open the highlighted row. Toggle the pen in Doodle Time. |
| INT0 button | Leave the gallery, Jam Session or Doodle Time. |
| Potentiometer | Volume in Jam Session. |
| 8 LEDs | Level meter in Jam Session (up to 7 of them light up). |

## How it works

### One loop, one state machine

There is no RTOS. `main()` loops forever, and each pass calls the function for the current page. Every page function returns the page to show next: its own number to stay put, another number to switch. A page that was just entered (`previous_page != THIS_PAGE`) draws its whole screen once, then only reacts to input so the LCD isn't redrawn for nothing.

```mermaid
stateDiagram-v2
    [*] --> HOME_SCREEN
    HOME_SCREEN --> PHOTO_GALLERY: row 0
    HOME_SCREEN --> MP3_PLAYER: row 1
    HOME_SCREEN --> DRAWING: row 2
    HOME_SCREEN --> GAME_CENTER: row 3
    PHOTO_GALLERY --> HOME_SCREEN: INT0
    MP3_PLAYER --> HOME_SCREEN: INT0
    DRAWING --> HOME_SCREEN: INT0
    GAME_CENTER --> SNAKE: row 0
    GAME_CENTER --> CROSSY_ROAD: row 1
    GAME_CENTER --> HOME_SCREEN: Back
    SNAKE --> SNAKE: UP (restart)
    SNAKE --> GAME_CENTER: DOWN
    CROSSY_ROAD --> CROSSY_ROAD: UP (restart)
    CROSSY_ROAD --> GAME_CENTER: DOWN
```

### Drawing without a framebuffer to read back

The LCD can't be read, so the apps keep their own copy of what is on screen (the snake's cell list, the car table, the doodle `canvas[][]`) and redraw only the cells that changed. The screen is a grid of 20 x 10 text cells, each 16 x 24 pixels, and colours are RGB565 values defined once in [`y2k.h`](y2k.h). The heart, star, flower, note, sparkle and smiley glyphs were added to the font table in `Font_16x24_h.h` (codes `0x90` to `0x96`).

### Jam Session: USB audio

1. The PC enumerates the board as a USB audio device and streams 32 kHz, 16-bit samples, 32 per 1 ms packet.
2. The USB hardware copies the packets into RAM by DMA. A 1,024-sample ring buffer (32 ms of audio) sits between USB and playback.
3. A 32 kHz Timer0 interrupt takes one sample per tick, scales it by the volume knob (ADC channel 2, pin P0.25) and writes it to the DAC (pin P0.26). If the buffer runs low or high it repeats or skips a sample, so the two clocks stay in step.
4. The same interrupt measures loudness and publishes a level from 0 to 7. `main()` turns that into LEDs with `LED_Out((1 << level) - 1)`.
5. INT0 calls `stop_music()`, which detaches USB cleanly so the PC sees the device disappear, stops the timer and centres the DAC.

The USB descriptor and endpoint code comes from the Keil USB audio example. The changes for this project are in [`CHANGES.md`](CHANGES.md).

### A bug worth remembering

At one point the screen froze on "Volume" while audio kept playing. The cause was in the Keil example's `USB_IRQHandler`: the 1 ms start-of-frame interrupt was enabled but never cleared, so it fired again immediately and used 100 % of the CPU. Audio survived because Timer0 has higher priority, but `main()` (volume bar, LEDs, INT0) never ran. The fix is one line, `LPC_USB->DevIntClr = FRAME_INT;`. The example never showed it because its `main()` is an empty `while(1)`. More detail is in `CHANGES.md`.

## Project layout

| Path | What is in it |
|---|---|
| `main.c` | Start here. State machine, home menu, gallery, Jam Session page. |
| `snake.c`, `crossy_road_game.c`, `drawing.c` | The three apps. |
| `y2k.h` | Colour palette, glyph codes, heart and flower row helper. |
| `Font_16x24_h.h` | 16 x 24 font, including the added glyphs. |
| `Pic1_Anime.c` ... `Pic4_Yellow.c`, `photo_gallery_images.c` | Four 150 x 150 RGB565 pictures stored in flash. |
| `audio_stream_files/` | USB audio device: descriptors, endpoints, Timer0 playback, ADC volume. |
| `GLCD_SPI_LPC1700.c`, `KBD.c`, `LED.c` | LCD, joystick and LED drivers. |
| `media_center.sct` | Linker scatter file. Places the USB DMA tables at `0x20080000`. |
| `media_center_project.uvprojx` | Keil uVision project. |
| `tools/render_screens.js` | Generates the pictures in `docs/screens/`. |

## Build and run

1. Open `media_center_project.uvprojx` in Keil uVision (device pack `Keil.LPC1700_DFP`).
2. Rebuild. The project uses MicroLIB and the scatter file `media_center.sct`.
3. Download to the MCB1700 with your debug adapter.
4. For Jam Session, connect the board's USB device port to a PC and choose the board as the PC's audio output.

To regenerate the README pictures (needs Node.js):

```
node tools/render_screens.js . docs/screens
```

## Known quirks

- **Snake food:** the "is this cell free" check compares row and column the wrong way round, so food can occasionally land on the snake.
- **Crossy Road:** the collision check runs after both the player and the cars have moved, so a player and a car swapping cells in one tick can pass through each other. The score is only ever 0 (hit) or 100 (crossed).
- **Game speed:** the games use busy-wait delays, and the joystick is only read once per tick.

## Credits

The LCD, joystick and LED drivers, the CMSIS core files and the USB audio device code are Keil / Arm example code supplied for the course, with the changes described in `CHANGES.md`. The gallery pictures show characters and artwork made by other people, used here only as sample images for a class demo.
