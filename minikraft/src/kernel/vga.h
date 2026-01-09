#ifndef VGA_H
#define VGA_H

/* VGA Graphics Mode 13h: 320x200, 256 colors */
#define VGA_WIDTH 320
#define VGA_HEIGHT 200
#define VGA_MEMORY_GRAPHICS 0xA0000

/* Initialize VGA graphics mode 13h */
void vga_init(void);

/* Set a pixel at (x, y) to color */
void vga_set_pixel(int x, int y, unsigned char color);

/* Clear the screen with a color */
void vga_clear(unsigned char color);

/* Draw a filled rectangle */
void vga_fill_rect(int x, int y, int width, int height, unsigned char color);

/* Draw a rectangle outline */
void vga_draw_rect(int x, int y, int width, int height, unsigned char color);

/* Wait for vertical retrace to avoid flickering */
void vga_wait_vsync(void);

/* Color definitions (VGA palette colors) */
#define VGA_BLACK 0
#define VGA_BLUE 1
#define VGA_GREEN 2
#define VGA_CYAN 3
#define VGA_RED 4
#define VGA_MAGENTA 5
#define VGA_BROWN 6
#define VGA_LIGHT_GRAY 7
#define VGA_DARK_GRAY 8
#define VGA_LIGHT_BLUE 9
#define VGA_LIGHT_GREEN 10
#define VGA_LIGHT_CYAN 11
#define VGA_LIGHT_RED 12
#define VGA_LIGHT_MAGENTA 13
#define VGA_YELLOW 14
#define VGA_WHITE 15

#endif /* VGA_H */

