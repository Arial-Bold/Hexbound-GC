/* pcemu.h - (PC test builds) what the test host and the GX emulator share */
#pragma once
#include <stdint.h>
typedef struct { uint16_t held, down; int8_t sx, sy, cx, cy; } PcPad;
extern PcPad pcemu_pad[4];
void pcemu_vsync(void);                        /* the test host: one frame has been shown */
int  pcemu_save_ppm(const char *path, int wide);
const uint8_t *pcemu_display(void);
void pcemu_texture_changed(const void *img);
