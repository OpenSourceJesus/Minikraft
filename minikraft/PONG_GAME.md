# MiniKraft Pong Game

A classic Pong game implemented for MiniKraft using VGA graphics mode 13h (320x200, 256 colors).

## Features

- **VGA Graphics**: Uses VGA mode 13h for pixel-perfect graphics
- **Two-Player Pong**: Classic paddle game with ball physics
- **Keyboard Controls**: Real-time keyboard input handling
- **Score Display**: Shows scores for both players
- **Smooth Gameplay**: Frame-rate limited for consistent gameplay

## Controls

- **Left Player**:
  - `W` - Move paddle up
  - `S` - Move paddle down

- **Right Player**:
  - `Up Arrow` - Move paddle up
  - `Down Arrow` - Move paddle down

- **Exit**: `ESC` key (if implemented)

## Building and Running

```bash
cd minikraft
python3 build.py
```

This will:
1. Build the unikernel with the Pong game
2. Automatically launch QEMU with VGA display

## How It Works

### VGA Graphics Driver (`src/kernel/vga.c`)

The VGA driver provides:
- `vga_init()` - Initializes VGA mode 13h (320x200, 256 colors)
- `vga_set_pixel()` - Draws a single pixel
- `vga_clear()` - Clears the screen
- `vga_fill_rect()` - Draws a filled rectangle
- `vga_draw_rect()` - Draws a rectangle outline

The framebuffer is located at memory address `0xA0000` and is mapped linearly (320 pixels × 200 pixels = 64,000 bytes).

### Keyboard Input (`src/kernel/keyboard.c`)

The keyboard driver provides:
- `keyboard_init()` - Initializes keyboard
- `keyboard_is_key_pressed()` - Checks if a key is currently pressed (non-blocking)
- `keyboard_get_key()` - Gets the last pressed key

### Game Logic (`src/app/app.c`)

The Pong game includes:
- **Game State**: Tracks paddle positions, ball position/velocity, and scores
- **Physics**: Ball bounces off walls and paddles with spin based on hit position
- **Collision Detection**: Paddle-ball and wall-ball collisions
- **Scoring**: Points awarded when ball goes off screen
- **Rendering**: Draws paddles, ball, center line, and scores

## Technical Details

### VGA Mode 13h

- **Resolution**: 320×200 pixels
- **Colors**: 256 colors (8-bit color index)
- **Memory**: Linear framebuffer at 0xA0000
- **Pixel Format**: 1 byte per pixel (color index)

### Game Constants

- Paddle size: 4×30 pixels
- Ball size: 4×4 pixels
- Paddle speed: 2 pixels per frame
- Ball velocity: Variable (1.0-2.0 pixels per frame)

## Troubleshooting

**No graphics displayed:**
- Make sure QEMU is not running with `-nographic` flag
- Check that VGA mode 13h is properly initialized
- Verify QEMU VGA emulation is working

**Keyboard not responding:**
- Make sure keyboard focus is on QEMU window
- Try clicking in the QEMU window first
- Check that keyboard interrupts are enabled

**Game runs too fast/slow:**
- Adjust the delay value in `game_update()` function
- Modify the `delay()` function call in the game loop

## Future Enhancements

Possible improvements:
- AI opponent for single-player mode
- Sound effects
- Different difficulty levels
- Power-ups or special effects
- Menu system
- High score tracking

## License

This is a minimal educational implementation. Use as you wish.

