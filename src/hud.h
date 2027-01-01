#ifndef CHOPPER_HUD_H
#define CHOPPER_HUD_H

#include <stdint.h>
#include <stdbool.h>

/* Text colors: each is shaded from line to line (RAMPS in
 * gtools/chop/text.py). 1-3, 13 and 15 draw the panels. */
#define C_DIM 4
#define C_GREEN 5
#define C_ORANGE 6
#define C_WHITE 7
#define C_GOLD 8
#define C_RED 9
#define C_LGREEN 10
#define C_CYAN 11
#define C_GREY 12
#define C_AURORA 14

void hud_init(void);
/* Turn its layers on, once what they show is in XRAM. */
void hud_show(void);
/* The status bar's text, two rows. */
void hud_clear(void);
void hud_text(uint8_t col, uint8_t row, const char *str, uint8_t fg);
void hud_num(uint8_t col, uint8_t row, uint32_t val, uint8_t width, uint8_t fg);
/* The map at its right, or just the bar. */
void hud_map(bool on);
/* Bring the numbers up to date, and the map. */
void hud_update(void);
void hud_map_update(void);
void hud_commit(void);

/* The message box over the sky: MSG_ROWS lines, clear behind but for a
 * panel. Text keeps to the panel it is written on. */
void msg_clear(void);
/* A framed panel, its edges in the first and last of its rows, `w` wide, centered. */
void msg_panel(uint8_t row, uint8_t rows, uint8_t w);
void msg_text(uint8_t col, uint8_t row, const char *str, uint8_t fg);
/* Centered. Clears the rest of the row where there is no panel. */
void msg_center(uint8_t row, const char *str, uint8_t fg);
void msg_num(uint8_t col, uint8_t row, uint32_t val, uint8_t width, uint8_t fg);
/* Clear the whole box in this many frames. */
void msg_timeout(uint8_t frames);
/* A line on a panel, for a moment. */
void msg_flash(const char *str, uint8_t fg, uint8_t frames);
void msg_tick(void);

#endif /* CHOPPER_HUD_H */
