#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

#define IN_UP 0x0001
#define IN_DOWN 0x0002
#define IN_LEFT 0x0004
#define IN_RIGHT 0x0008
#define IN_FIRE 0x0010 /* The gun */
#define IN_ROTATE 0x0020 /* Turn to the other side */
#define IN_START 0x0040 /* Pauses, and goes on */
#define IN_OK 0x0080    /* On the menus: chooses */
#define IN_BACK 0x0100  /* On the menus: back */
#define IN_BOMB 0x0200
#define IN_FACE_L 0x0400 /* Turn to face left, or right */
#define IN_FACE_R 0x0800

extern uint16_t in_held;
extern uint16_t in_pressed; /* Went down this frame */

void input_init(void);
void input_update(void);

#endif /* INPUT_H */
