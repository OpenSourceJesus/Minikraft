/* VGA Graphics Mode 13h Driver - 320x200, 256 colors */

#include "vga.h"

#define VGA_MISC_PORT 0x3C2
#define VGA_SEQ_INDEX 0x3C4
#define VGA_SEQ_DATA 0x3C5
#define VGA_CRTC_INDEX 0x3D4
#define VGA_CRTC_DATA 0x3D5
#define VGA_GC_INDEX 0x3CE
#define VGA_GC_DATA 0x3CF
#define VGA_AC_INDEX 0x3C0
#define VGA_AC_WRITE 0x3C0
#define VGA_AC_READ 0x3C1
#define VGA_INSTAT_READ 0x3DA
#define VGA_DAC_READ_INDEX 0x3C7
#define VGA_DAC_WRITE_INDEX 0x3C8
#define VGA_DAC_DATA 0x3C9

static unsigned char *vga_framebuffer = (unsigned char *)VGA_MEMORY_GRAPHICS;

/* I/O port functions */
static inline unsigned char inb(unsigned short port) {
    unsigned char value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(unsigned short port, unsigned char value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

/* Write to VGA register */
static void vga_write_reg(unsigned short index_port, unsigned short data_port, unsigned char index, unsigned char value) {
    outb(index_port, index);
    outb(data_port, value);
}

/* Mode 13h register values - set VGA to 320x200 256-color mode */
static void set_mode_13h(void) {
    /* Wait for vertical retrace to avoid flicker */
    while (inb(VGA_INSTAT_READ) & 0x08);
    while (!(inb(VGA_INSTAT_READ) & 0x08));
    
    /* Set Misc Output Register for mode 13h */
    /* Bit 2-3: clock select (00 = 25.175 MHz for mode 13h) */
    /* Bit 1: RAM enable (1 = enable) */
    /* Bit 0: I/O address select (1 = 0x3Dx for color) */
    /* Value 0x63 = 0110 0011 = 25.175 MHz clock, RAM enabled, 0x3Dx */
    outb(VGA_MISC_PORT, 0x63);
    
    /* Unlock CRTC registers (bit 7 of register 0x11 must be clear) */
    /* Read current value of register 0x11 */
    outb(VGA_CRTC_INDEX, 0x11);
    unsigned char crtc11 = inb(VGA_CRTC_DATA);
    /* Clear bit 7 to unlock registers 0x00-0x07 */
    outb(VGA_CRTC_INDEX, 0x11);
    outb(VGA_CRTC_DATA, crtc11 & 0x7F);
    
    /* Sequencer: Reset and enable */
    vga_write_reg(VGA_SEQ_INDEX, VGA_SEQ_DATA, 0x00, 0x03);
    
    /* Sequencer: Memory mode - for mode 13h */
    /* Bit 3 = chain-4 (DISABLE = 0 for mode 13h), Bit 2 = odd/even (ENABLE = 1 for mode 13h) */
    /* 0x06 = extended memory, chain-4 DISABLED, odd/even ENABLED */
    /* Mode 13h uses odd/even addressing, not chain-4 */
    vga_write_reg(VGA_SEQ_INDEX, VGA_SEQ_DATA, 0x04, 0x06);
    
    /* Set map mask to enable all planes by default */
    vga_write_reg(VGA_SEQ_INDEX, VGA_SEQ_DATA, 0x02, 0x0F);
    
    /* Graphics Controller: Set/Reset and Enable Set/Reset */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x00, 0x00);
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x01, 0x00);
    
    /* Graphics Controller: Color Compare */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x02, 0x00);
    
    /* Graphics Controller: Data Rotate */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x03, 0x00);
    
    /* Graphics Controller: Read Map Select */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x04, 0x00);
    
    /* Graphics Controller: Graphics Mode - write mode 0 for mode 13h */
    /* Write mode 0: Standard write mode for mode 13h chain-4 addressing */
    /* Bits 1-0 = write mode (00 = write mode 0), Bit 3 = read mode (0 = read mode 0) */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x05, 0x00);  /* Write mode 0, read mode 0 */
    
    /* Graphics Controller: Miscellaneous - graphics mode, memory at A0000 */
    /* Bit 1 = memory map (0 = A0000-BFFFF), Bit 0 = graphics mode (1 = graphics) */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x06, 0x05);
    
    /* Graphics Controller: Color Don't Care */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x07, 0x0F);
    
    /* Graphics Controller: Bit Mask */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x08, 0xFF);
    
    /* CRTC: Set up for 320x200 mode 13h */
    /* Horizontal Total - standard value for mode 13h (95 character clocks) */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x00, 0x5F);
    /* Horizontal Display End - standard value for mode 13h */
    /* Standard is 0x4F (79) for 320 pixels width */
    /* Note: QEMU appears to ignore CRTC register changes for mode 13h horizontal timing */
    /* This is a known limitation of QEMU's VGA emulation */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x01, 0x4F);
    /* Start Horizontal Blanking - should be just after display end */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x02, 0x50);
    /* End Horizontal Blanking - standard value for mode 13h */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x03, 0x82);
    /* Start Horizontal Retrace */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x04, 0x54);
    /* End Horizontal Retrace */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x05, 0x80);
    /* Vertical Total */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x06, 0xBF);
    /* Overflow */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x07, 0x1F);
    /* Preset Row Scan */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x08, 0x00);
    /* Maximum Scan Line - bit 7 enables double-scanning for 200-line modes */
    /* Value 0x41 = bit 6 set (double-scan) + bit 0 set (max scanline = 1) */
    /* This is correct for mode 13h - keeps it at 0x41 */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x09, 0x41);
    /* Cursor Start */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0A, 0x00);
    /* Cursor End */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0B, 0x00);
    /* Start Address High */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0C, 0x00);
    /* Start Address Low */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0D, 0x00);
    /* Cursor Location High */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0E, 0x00);
    /* Cursor Location Low */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x0F, 0x00);
    /* Vertical Retrace Start */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x10, 0x9C);
    /* Vertical Retrace End */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x11, 0x8E);
    /* Vertical Display End */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x12, 0x8F);
    /* Offset register - CRTC offset for scanline addressing */
    /* Set to 0xA0 (160) for correct vertical pixel addressing - fixes vertical spacing */
    /* This represents 320 bytes per scanline (160 words of 2 bytes each) */
    /* Note: This is correct for linear framebuffer addressing */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x13, 0xA0);
    /* Underline Location */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x14, 0x00);
    /* Start Vertical Blank */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x15, 0x96);
    /* End Vertical Blank */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x16, 0xB9);
    /* Mode Control */
    vga_write_reg(VGA_CRTC_INDEX, VGA_CRTC_DATA, 0x17, 0xE3);
    
    /* Attribute Controller: Reset flip-flop */
    inb(VGA_INSTAT_READ);
    
    /* Set palette registers (simplified - use default palette) */
    for (int i = 0; i < 16; i++) {
        outb(VGA_AC_INDEX, i);
        outb(VGA_AC_WRITE, i);
    }
    
    /* Enable video output */
    outb(VGA_AC_INDEX, 0x20);
    
    /* Initialize DAC palette for mode 13h - only set essential colors for now */
    /* Set up first 16 colors (standard EGA palette) */
    for (int i = 0; i < 16; i++) {
        outb(VGA_DAC_WRITE_INDEX, i);
        
        unsigned char r, g, b;
        switch(i) {
            case 0:  r = 0;   g = 0;   b = 0;   break;  /* Black */
            case 1:  r = 0;   g = 0;   b = 42;  break;  /* Blue */
            case 2:  r = 0;   g = 42;  b = 0;   break;  /* Green */
            case 3:  r = 0;   g = 42;  b = 42;  break;  /* Cyan */
            case 4:  r = 42;  g = 0;   b = 0;   break;  /* Red */
            case 5:  r = 42;  g = 0;   b = 42;  break;  /* Magenta */
            case 6:  r = 42;  g = 21;  b = 0;   break;  /* Brown */
            case 7:  r = 42;  g = 42;  b = 42;  break;  /* Light Gray */
            case 8:  r = 21;  g = 21;  b = 21;  break;  /* Dark Gray */
            case 9:  r = 21;  g = 21;  b = 63;  break;  /* Light Blue */
            case 10: r = 21;  g = 63;  b = 21;  break;  /* Light Green */
            case 11: r = 21;  g = 63;  b = 63;  break;  /* Light Cyan */
            case 12: r = 63;  g = 21;  b = 21;  break;  /* Light Red */
            case 13: r = 63;  g = 21;  b = 63;  break;  /* Light Magenta */
            case 14: r = 63;  g = 63;  b = 21;  break;  /* Yellow */
            case 15: r = 63;  g = 63;  b = 63;  break;  /* White */
            default: r = 0;   g = 0;   b = 0;   break;
        }
        outb(VGA_DAC_DATA, r);
        outb(VGA_DAC_DATA, g);
        outb(VGA_DAC_DATA, b);
    }
    
    /* For colors 16-255, use a simple pattern to ensure they're defined */
    /* This is faster than setting each individually */
    for (int i = 16; i < 256; i++) {
        outb(VGA_DAC_WRITE_INDEX, i);
        unsigned char r = (i & 0x07) * 9;
        unsigned char g = ((i >> 3) & 0x07) * 9;
        unsigned char b = ((i >> 6) & 0x03) * 21;
        outb(VGA_DAC_DATA, r);
        outb(VGA_DAC_DATA, g);
        outb(VGA_DAC_DATA, b);
    }
    
    /* Re-enable sequencer (clear reset) */
    vga_write_reg(VGA_SEQ_INDEX, VGA_SEQ_DATA, 0x00, 0x03);
}

void vga_init(void) {
    /* Set VGA mode 13h (320x200, 256 colors) via register writes */
    /* We're in protected mode so can't use BIOS interrupts */
    set_mode_13h();
    
    /* Clear the framebuffer completely - ensure all memory is zeroed */
    /* Set map mask to write to all planes */
    outb(VGA_SEQ_INDEX, 0x02);
    outb(VGA_SEQ_DATA, 0x0F);
    
    /* Clear framebuffer */
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        vga_framebuffer[i] = 0;  /* Black = 0 */
    }
    
    /* Wait a bit for mode and palette to stabilize */
    for (volatile int i = 0; i < 200000; i++);
}

void vga_set_pixel(int x, int y, unsigned char color) {
    if (x >= 0 && x < VGA_WIDTH && y >= 0 && y < VGA_HEIGHT) {
        unsigned int offset = (unsigned int)(y * VGA_WIDTH + x);
        
        /* In mode 13h with write mode 0, set map mask to write to all planes */
        outb(VGA_SEQ_INDEX, 0x02);
        outb(VGA_SEQ_DATA, 0x0F);
        
        /* Set the set/reset value to the color */
        vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x00, color);
        /* Enable set/reset for all planes */
        vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x01, 0x0F);
        
        /* Write to trigger the set/reset (write 0xFF to set all bits) */
        vga_framebuffer[offset] = 0xFF;
    }
}

void vga_clear(unsigned char color) {
    /* In mode 13h with write mode 0, set map mask to write to all planes */
    outb(VGA_SEQ_INDEX, 0x02);
    outb(VGA_SEQ_DATA, 0x0F);
    
    /* Set the set/reset value to the color */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x00, color);
    /* Enable set/reset for all planes */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x01, 0x0F);
    
    /* Clear entire framebuffer */
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        vga_framebuffer[i] = 0xFF;
    }
}

void vga_fill_rect(int x, int y, int width, int height, unsigned char color) {
    /* In mode 13h with write mode 0, use set/reset registers */
    /* Set map mask to write to all planes */
    outb(VGA_SEQ_INDEX, 0x02);
    outb(VGA_SEQ_DATA, 0x0F);
    
    /* Set the set/reset value to the color */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x00, color);
    /* Enable set/reset for all planes */
    vga_write_reg(VGA_GC_INDEX, VGA_GC_DATA, 0x01, 0x0F);
    
    /* Fill rectangle directly in framebuffer for better performance */
    for (int dy = 0; dy < height; dy++) {
        int row = y + dy;
        if (row >= 0 && row < VGA_HEIGHT) {
            unsigned int row_offset = (unsigned int)(row * VGA_WIDTH);
            for (int dx = 0; dx < width; dx++) {
                int col = x + dx;
                if (col >= 0 && col < VGA_WIDTH) {
                    /* Write 0xFF to trigger set/reset for all bits */
                    vga_framebuffer[row_offset + col] = 0xFF;
                }
            }
        }
    }
}

void vga_draw_rect(int x, int y, int width, int height, unsigned char color) {
    /* Top edge */
    for (int dx = 0; dx < width; dx++) {
        vga_set_pixel(x + dx, y, color);
    }
    /* Bottom edge */
    for (int dx = 0; dx < width; dx++) {
        vga_set_pixel(x + dx, y + height - 1, color);
    }
    /* Left edge */
    for (int dy = 0; dy < height; dy++) {
        vga_set_pixel(x, y + dy, color);
    }
    /* Right edge */
    for (int dy = 0; dy < height; dy++) {
        vga_set_pixel(x + width - 1, y + dy, color);
    }
}

void vga_wait_vsync(void) {
    /* Wait for vertical retrace to start (bit 3 of input status register) */
    while ((inb(VGA_INSTAT_READ) & 0x08));
    /* Wait for vertical retrace to end */
    while (!(inb(VGA_INSTAT_READ) & 0x08));
}

