#ifndef DEAD_ORBIT_H
#define DEAD_ORBIT_H

#include <stddef.h>

/* Implemented by main.c (USART2) or tests/host_main.c (terminal). */
void DO_IO_Write(const char *message);
int DO_IO_ReadLine(char *buffer, size_t capacity);

/* ARM Thumb assembly function from Core/Src/dead_orbit_asm.s.
 * Returns max(0, oxygen - amount). */
int DO_SubtractOxygen(int oxygen, int amount);

/* Runs the complete text RPG until the user chooses Quit. */
void DO_Run(void);

#endif
