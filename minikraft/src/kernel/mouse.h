#ifndef MOUSE_H
#define MOUSE_H

/* Mouse button masks */
#define MOUSE_BUTTON_LEFT   0x01
#define MOUSE_BUTTON_RIGHT  0x02
#define MOUSE_BUTTON_MIDDLE 0x04

/* Mouse state structure */
typedef struct {
    int x;              /* Current X position (clamped to screen bounds) */
    int y;              /* Current Y position (clamped to screen bounds) */
    int buttons;        /* Button state (bitmask: MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE) */
    int delta_x;        /* Change in X since last read */
    int delta_y;        /* Change in Y since last read */
} mouse_state_t;

/* Initialize PS/2 mouse */
void mouse_init(void);

/* Get current mouse state */
void mouse_get_state(mouse_state_t *state);

/* Check if a specific button is pressed */
int mouse_is_button_pressed(int button_mask);

/* Update mouse state (call this regularly to poll mouse) */
void mouse_update(void);

#endif /* MOUSE_H */

