/* Pong Game for MiniKraft using VGA Graphics */

#include "../kernel/console.h"
#include "../kernel/vga.h"
#include "../kernel/keyboard.h"
#include "../kernel/mouse.h"
#include "../kernel/string.h"

/* Game constants */
#define PADDLE_WIDTH 4
#define PADDLE_HEIGHT 30
#define PADDLE_SPEED 2
#define BALL_SIZE 4
#define PADDLE_LEFT_X 10
#define PADDLE_RIGHT_X (VGA_WIDTH - 10 - PADDLE_WIDTH)
#define TIME_SCALE 0.1f

/* Game state */
typedef struct
{
    float left_paddle_y;      /* Use float for smooth movement with TIME_SCALE */
    float right_paddle_y;      /* Use float for smooth movement with TIME_SCALE */
    float ball_x;
    float ball_y;
    float ball_vel_x;
    float ball_vel_y;
    int left_score;
    int right_score;
    /* Previous positions for dirty rectangle tracking */
    int prev_left_paddle_y;
    int prev_right_paddle_y;
    int prev_ball_x;
    int prev_ball_y;
    int prev_left_score;
    int prev_right_score;
} game_state_t;

static game_state_t game;

/* Simple delay function */
static void delay (int count)
{
    for (volatile int i = 0; i < count; i++);
}

/* Initialize game state */
static void game_init (void)
{
    game.left_paddle_y = (VGA_HEIGHT - PADDLE_HEIGHT) / 2;
    game.right_paddle_y = (VGA_HEIGHT - PADDLE_HEIGHT) / 2;
    game.ball_x = VGA_WIDTH / 2;
    game.ball_y = VGA_HEIGHT / 2;
    game.ball_vel_x = 1.5f;
    game.ball_vel_y = 1;
    game.left_score = 0;
    game.right_score = 0;
    /* Initialize previous positions - use int conversion to match render */
    game.prev_left_paddle_y = (int) game.left_paddle_y;
    game.prev_right_paddle_y = (int) game.right_paddle_y;
    game.prev_ball_x = (int) game.ball_x;
    game.prev_ball_y = (int) game.ball_y;
    game.prev_left_score = 0;
    game.prev_right_score = 0;
}

/* Draw a number at position (x, y) */
static void draw_number (int x, int y, int number, unsigned char color)
{
    /* Simple 3x5 font for digits 0-9 */
    static const unsigned char digits[10][15] = {
        /* 0 */
        {1,1,1, 1,0,1, 1,0,1, 1,0,1, 1,1,1},
        /* 1 */
        {0,1,0, 1,1,0, 0,1,0, 0,1,0, 1,1,1},
        /* 2 */
        {1,1,1, 0,0,1, 1,1,1, 1,0,0, 1,1,1},
        /* 3 */
        {1,1,1, 0,0,1, 1,1,1, 0,0,1, 1,1,1},
        /* 4 */
        {1,0,1, 1,0,1, 1,1,1, 0,0,1, 0,0,1},
        /* 5 */
        {1,1,1, 1,0,0, 1,1,1, 0,0,1, 1,1,1},
        /* 6 */
        {1,1,1, 1,0,0, 1,1,1, 1,0,1, 1,1,1},
        /* 7 */
        {1,1,1, 0,0,1, 0,0,1, 0,0,1, 0,0,1},
        /* 8 */
        {1,1,1, 1,0,1, 1,1,1, 1,0,1, 1,1,1},
        /* 9 */
        {1,1,1, 1,0,1, 1,1,1, 0,0,1, 1,1,1}
    };
    
    if (number < 0 || number > 9)
        return;
    
    /* Clear the entire digit area first to remove any artifacts */
    vga_fill_rect (x, y, 3, 5, VGA_BLACK);
    
    /* Draw the digit using vga_fill_rect for each pixel */
    /* This uses the same reliable method as paddles and ball */
    const unsigned char *digit = digits[number];
    
    for (int dy = 0; dy < 5; dy ++)
        for (int dx = 0; dx < 3; dx ++)
            if (digit[dy * 3 + dx])
                /* Use vga_fill_rect for 1x1 pixel - same method that works for paddles/ball */
                vga_fill_rect(x + dx, y + dy, 1, 1, color);
}

/* Render the game - only redraws what changed */
static void game_render(void)
{
    int ball_x = (int) game.ball_x;
    int ball_y = (int) game.ball_y;
    
    /* Wait for vsync before drawing */
    vga_wait_vsync ();
    
    /* Convert paddle positions to int for comparison and rendering */
    int left_paddle_y_int = (int) game.left_paddle_y;
    int right_paddle_y_int = (int) game.right_paddle_y;
    
    /* Clear old ball position only if it moved */
    if (ball_x != game.prev_ball_x || ball_y != game.prev_ball_y)
        vga_fill_rect (game.prev_ball_x, game.prev_ball_y, BALL_SIZE, BALL_SIZE, VGA_BLACK);
    
    /* Clear old paddle positions if they moved */
    if (left_paddle_y_int != game.prev_left_paddle_y)
    {
        int old_y = game.prev_left_paddle_y;
        int new_y = left_paddle_y_int;
        if (old_y < new_y)
            /* Moved down - clear top */
            vga_fill_rect (PADDLE_LEFT_X, old_y, PADDLE_WIDTH, new_y - old_y, VGA_BLACK);
        else
            /* Moved up - clear bottom */
            vga_fill_rect (PADDLE_LEFT_X, new_y + PADDLE_HEIGHT, PADDLE_WIDTH, old_y - new_y, VGA_BLACK);
    }
    
    if (right_paddle_y_int != game.prev_right_paddle_y)
    {
        int old_y = game.prev_right_paddle_y;
        int new_y = right_paddle_y_int;
        if (old_y < new_y)
            /* Moved down - clear top */
            vga_fill_rect (PADDLE_RIGHT_X, old_y, PADDLE_WIDTH, new_y - old_y, VGA_BLACK);
        else
            /* Moved up - clear bottom */
            vga_fill_rect (PADDLE_RIGHT_X, new_y + PADDLE_HEIGHT, PADDLE_WIDTH, old_y - new_y, VGA_BLACK);
    }
    
    /* Always draw center line - it's static and small */
    for (int y = 0; y < VGA_HEIGHT; y += 10)
        vga_fill_rect (VGA_WIDTH / 2 - 1, y, 2, 5, VGA_DARK_GRAY);
    
    /* Draw paddles (convert float to int) */
    vga_fill_rect (PADDLE_LEFT_X, (int)game.left_paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, VGA_WHITE);
    vga_fill_rect (PADDLE_RIGHT_X, (int)game.right_paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, VGA_WHITE);
    
    /* Draw ball */
    vga_fill_rect (ball_x, ball_y, BALL_SIZE, BALL_SIZE, VGA_WHITE);
    
    /* Draw scores only if they changed to avoid flickering */
    if (game.left_score != game.prev_left_score)
    {
        /* Clear old score area */
        vga_fill_rect (50, 10, 4, 6, VGA_BLACK);
        /* Draw new score */
        draw_number (50, 10, game.left_score, VGA_WHITE);
        game.prev_left_score = game.left_score;
    }
    
    if (game.right_score != game.prev_right_score)
    {
        /* Clear old score area */
        vga_fill_rect (VGA_WIDTH - 54, 10, 4, 6, VGA_BLACK);
        /* Draw new score */
        draw_number (VGA_WIDTH - 54, 10, game.right_score, VGA_WHITE);
        game.prev_right_score = game.right_score;
    }
    
    /* Update previous positions */
    game.prev_left_paddle_y = left_paddle_y_int;
    game.prev_right_paddle_y = right_paddle_y_int;
    game.prev_ball_x = ball_x;
    game.prev_ball_y = ball_y;
    
    /* Draw test pixel at (100, 100) - your original blue pixel location */
    /* Using light blue for better visibility */
    vga_fill_rect (100, 100, 3, 3, VGA_LIGHT_BLUE);
}

/* Update game logic */
static void game_update(void)
{
    mouse_state_t mouse;
    
    /* Process all keyboard input first (drain the buffer) */
    /* This ensures all keys are detected even if called multiple times */
    keyboard_is_key_pressed (0);  /* Process buffer, ignore return value */
    
    /* Update mouse state */
    mouse_update ();
    mouse_get_state (&mouse);
    
    /* Handle mouse input for left paddle (mouse Y position) */
    if (mouse.y >= 0 && mouse.y < VGA_HEIGHT) {
        /* Set paddle position based on mouse Y, with paddle centered on mouse */
        float target_y = (float)mouse.y - (PADDLE_HEIGHT / 2.0f);
        if (target_y < 0.0f) target_y = 0.0f;
        if (target_y > (float)(VGA_HEIGHT - PADDLE_HEIGHT)) {
            target_y = (float)(VGA_HEIGHT - PADDLE_HEIGHT);
        }
        game.left_paddle_y = target_y;
    }
    
    /* Fallback: Handle keyboard input for left paddle (W/S keys) if mouse not available */
    if (keyboard_is_key_pressed(KEY_W) && game.left_paddle_y > 0.0f)
    {
        game.left_paddle_y -= PADDLE_SPEED * TIME_SCALE;
        if (game.left_paddle_y < 0.0f)
            game.left_paddle_y = 0.0f;
    }
    if (keyboard_is_key_pressed(KEY_S) && game.left_paddle_y < (float)(VGA_HEIGHT - PADDLE_HEIGHT)) {
        game.left_paddle_y += PADDLE_SPEED * TIME_SCALE;
        if (game.left_paddle_y > (float)(VGA_HEIGHT - PADDLE_HEIGHT)) {
            game.left_paddle_y = (float)(VGA_HEIGHT - PADDLE_HEIGHT);
        }
    }
    
    /* Handle keyboard input for right paddle (Up/Down arrows) */
    if (keyboard_is_key_pressed(KEY_UP) && game.right_paddle_y > 0.0f) {
        game.right_paddle_y -= PADDLE_SPEED * TIME_SCALE;
        if (game.right_paddle_y < 0.0f) game.right_paddle_y = 0.0f;
    }
    if (keyboard_is_key_pressed(KEY_DOWN) && game.right_paddle_y < (float)(VGA_HEIGHT - PADDLE_HEIGHT)) {
        game.right_paddle_y += PADDLE_SPEED * TIME_SCALE;
        if (game.right_paddle_y > (float)(VGA_HEIGHT - PADDLE_HEIGHT)) {
            game.right_paddle_y = (float)(VGA_HEIGHT - PADDLE_HEIGHT);
        }
    }
    
    /* Update ball position */
    game.ball_x += game.ball_vel_x * TIME_SCALE;
    game.ball_y += game.ball_vel_y * TIME_SCALE;
    
    /* Ball collision with top/bottom walls */
    if (game.ball_y <= 0 || game.ball_y >= VGA_HEIGHT - BALL_SIZE) {
        game.ball_vel_y = -game.ball_vel_y;
        if (game.ball_y < 0) game.ball_y = 0;
        if (game.ball_y > VGA_HEIGHT - BALL_SIZE) game.ball_y = VGA_HEIGHT - BALL_SIZE;
    }
    
    /* Ball collision with left paddle */
    if (game.ball_x <= PADDLE_LEFT_X + PADDLE_WIDTH &&
        game.ball_x >= PADDLE_LEFT_X - BALL_SIZE &&
        game.ball_y + BALL_SIZE >= game.left_paddle_y &&
        game.ball_y <= game.left_paddle_y + PADDLE_HEIGHT) {
        game.ball_vel_x = -game.ball_vel_x;
        game.ball_x = PADDLE_LEFT_X + PADDLE_WIDTH;
        /* Add some spin based on where ball hits paddle */
        float hit_pos = (game.ball_y + BALL_SIZE/2 - game.left_paddle_y) / (float)PADDLE_HEIGHT;
        game.ball_vel_y = (hit_pos - 0.5f) * 2.0f;
    }
    
    /* Ball collision with right paddle */
    if (game.ball_x + BALL_SIZE >= PADDLE_RIGHT_X &&
        game.ball_x <= PADDLE_RIGHT_X + PADDLE_WIDTH &&
        game.ball_y + BALL_SIZE >= game.right_paddle_y &&
        game.ball_y <= game.right_paddle_y + PADDLE_HEIGHT) {
        game.ball_vel_x = -game.ball_vel_x;
        game.ball_x = PADDLE_RIGHT_X - BALL_SIZE;
        /* Add some spin based on where ball hits paddle */
        float hit_pos = (game.ball_y + BALL_SIZE/2 - game.right_paddle_y) / (float)PADDLE_HEIGHT;
        game.ball_vel_y = (hit_pos - 0.5f) * 2.0f;
    }
    
    /* Ball out of bounds - score */
    if (game.ball_x < 0) {
        game.right_score++;
        game.ball_x = VGA_WIDTH / 2;
        game.ball_y = VGA_HEIGHT / 2;
        game.ball_vel_x = 1.5f;
        game.ball_vel_y = 1.0f;
    }
    if (game.ball_x > VGA_WIDTH) {
        game.left_score++;
        game.ball_x = VGA_WIDTH / 2;
        game.ball_y = VGA_HEIGHT / 2;
        game.ball_vel_x = -1.5f;
        game.ball_vel_y = 1.0f;
    }
}

// void app_main(void) {
void pong_main(void) {
#ifdef ENABLE_LOGGING
    console_puts_serial("\n");
    console_puts_serial("========================================\n");
    console_puts_serial("MiniKraft Pong Game\n");
    console_puts_serial("========================================\n\n");
    console_puts_serial("Initializing VGA graphics...\n");
#endif
    
    /* Initialize VGA graphics */
    vga_init();
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Initializing keyboard...\n");
#endif
    
    /* Initialize keyboard */
    keyboard_init();
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Initializing mouse...\n");
#endif
    
    /* Initialize mouse */
    mouse_init();
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Starting game...\n");
    console_puts_serial("Controls:\n");
    console_puts_serial("  Left player: Mouse Y position (or W/S keys)\n");
    console_puts_serial("  Right player: Up arrow (up), Down arrow (down)\n");
    console_puts_serial("  ESC to exit (if implemented)\n\n");
#endif
    
    /* Initialize game */
    game_init();
    
    /* Wait a moment for VGA to stabilize */
    delay(100000);
    
    /* Wait for vsync before initial render */
    vga_wait_vsync();
    
    /* Initial render - draw everything */
    vga_clear(VGA_BLACK);
    
    /* Draw a test pattern first to verify coordinates */
    /* Draw border around entire screen */
    vga_fill_rect(0, 0, VGA_WIDTH, 2, VGA_WHITE);  /* Top border */
    vga_fill_rect(0, VGA_HEIGHT - 2, VGA_WIDTH, 2, VGA_WHITE);  /* Bottom border */
    vga_fill_rect(0, 0, 2, VGA_HEIGHT, VGA_WHITE);  /* Left border */
    vga_fill_rect(VGA_WIDTH - 2, 0, 2, VGA_HEIGHT, VGA_WHITE);  /* Right border */
    
    /* Draw center line */
    for (int y = 0; y < VGA_HEIGHT; y += 10) {
        vga_fill_rect(VGA_WIDTH / 2 - 1, y, 2, 5, VGA_DARK_GRAY);
    }
    
    /* Draw paddles (convert float to int) */
    int left_paddle_y = (int)game.left_paddle_y;
    int right_paddle_y = (int)game.right_paddle_y;
    vga_fill_rect(PADDLE_LEFT_X, left_paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, VGA_WHITE);
    vga_fill_rect(PADDLE_RIGHT_X, right_paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, VGA_WHITE);
    
    /* Draw ball */
    int ball_x = (int)game.ball_x;
    int ball_y = (int)game.ball_y;
    vga_fill_rect(ball_x, ball_y, BALL_SIZE, BALL_SIZE, VGA_WHITE);
    
    /* Draw scores */
    draw_number(50, 10, game.left_score, VGA_WHITE);
    draw_number(VGA_WIDTH - 54, 10, game.right_score, VGA_WHITE);
    
    /* Draw test pixel at (100, 100) - your original blue pixel location */
    /* Using light blue for better visibility */
    vga_fill_rect (100, 100, 3, 3, VGA_LIGHT_BLUE);
    
    /* Wait a bit to ensure initial render is complete */
    delay(50000);
    
    /* Game loop */
    while (1) {
        /* Update game state */
        game_update();
        
        /* Render game (only what changed) */
        game_render();
        
        /* Small delay for frame rate limiting */
        delay(10000);
        
        /* Check for ESC key to exit (optional) */
        if (keyboard_is_key_pressed(KEY_ESC)) {
            break;
        }
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Game ended.\n");
#endif
}