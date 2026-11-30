#ifndef FPGAEXTBOARD_DISPLAY_H
#define FPGAEXTBOARD_DISPLAY_H

#include <stdint.h>

#include "st7735s.h"


#define DISPLAYER_WIDTH_PIXELS       80U
#define DISPLAYER_HEIGHT_PIXELS     160U
#define DISPLAYER_FONT_WIDTH          8U
#define DISPLAYER_FONT_HEIGHT         8U
#define DISPLAYER_CHAR_PIXELS \
    (DISPLAYER_FONT_WIDTH * DISPLAYER_FONT_HEIGHT)
#define DISPLAYER_LINE_PIXELS \
    (DISPLAYER_WIDTH_PIXELS * DISPLAYER_FONT_HEIGHT)
#define DISPLAYER_RING_SIZE         1024U
#define DISPLAYER_FORCE_INLINE \
    __attribute__((always_inline)) static inline


typedef struct Displayer
{
    ST7735S *lcd;
    uint16_t foreground;
    uint16_t background;

    uint16_t cursor_x;
    uint16_t cursor_y;
    uint16_t physical_top_y;

    uint8_t ring[DISPLAYER_RING_SIZE];
    volatile uint16_t read_index;
    volatile uint16_t write_index;
} Displayer;


void Displayer_Init(
    Displayer *self,
    ST7735S *lcd,
    uint16_t foreground,
    uint16_t background
);

void Displayer_Clear(Displayer *self);

DISPLAYER_FORCE_INLINE uint8_t Displayer_EnqueueChar(Displayer *self, char c)
{
    const uint16_t next = (uint16_t)((self->write_index + 1U) % DISPLAYER_RING_SIZE);

    if(next == self->read_index)
    {
        return 0U;
    }

    self->ring[self->write_index] = (uint8_t)c;
    self->write_index = next;
    return 1U;
}

DISPLAYER_FORCE_INLINE uint32_t Displayer_Enqueue(Displayer *self, const char *text)
{
    uint32_t count = 0U;

    while(text[count] != '\0')
    {
        if(Displayer_EnqueueChar(self, text[count]) == 0U)
        {
            break;
        }

        count++;
    }

    return count;
}

void Displayer_Poll(Displayer *self);

uint8_t Displayer_PutChar(Displayer *self, char c);
uint32_t Displayer_Write(Displayer *self, const char *text);

#endif //FPGAEXTBOARD_DISPLAY_H
