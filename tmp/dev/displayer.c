#include "displayer.h"
#include "ascii_font.h"


extern uint16_t line_buffer[DISPLAYER_LINE_PIXELS] __attribute__((aligned(4)));


static uint16_t Displayer_LogicalToPhysicalY(Displayer *self, uint16_t y)
{
    y = (uint16_t)(self->physical_top_y + y);

    if(y >= DISPLAYER_HEIGHT_PIXELS)
    {
        y = (uint16_t)(y - DISPLAYER_HEIGHT_PIXELS);
    }

    return y;
}


static void Displayer_ClearCurrentLine(Displayer *self)
{
    const uint16_t physical_y =
        Displayer_LogicalToPhysicalY(self, self->cursor_y);

    for(uint32_t i = 0U; i < DISPLAYER_LINE_PIXELS; i++)
    {
        line_buffer[i] = self->background;
    }

    ST7735S_SetPos(
        self->lcd,
        0U,
        physical_y,
        DISPLAYER_WIDTH_PIXELS - 1U,
        physical_y + DISPLAYER_FONT_HEIGHT - 1U
    );
    ST7735_DMA_SendData(self->lcd, line_buffer, DISPLAYER_LINE_PIXELS);
}


static void Displayer_RenderChar(Displayer *self, uint8_t c)
{
    const uint8_t *glyph = AsciiFont_GetGlyph(c);
    const uint16_t physical_y =
        Displayer_LogicalToPhysicalY(self, self->cursor_y);
    uint32_t out = 0U;

    for(uint8_t pixel_y = 0U; pixel_y < DISPLAYER_FONT_HEIGHT; pixel_y++)
    {
        const uint8_t bits = (pixel_y < 7U) ? glyph[pixel_y] : 0U;

        for(uint8_t pixel_x = 0U; pixel_x < DISPLAYER_FONT_WIDTH; pixel_x++)
        {
            uint8_t on = 0U;

            if((pixel_x >= 1U) && (pixel_x <= 5U))
            {
                const uint8_t glyph_x = (uint8_t)(pixel_x - 1U);
                on = (uint8_t)((bits >> (4U - glyph_x)) & 1U);
            }

            line_buffer[out++] = on ? self->foreground : self->background;
        }
    }

    ST7735S_SetPos(
        self->lcd,
        self->cursor_x,
        physical_y,
        self->cursor_x + DISPLAYER_FONT_WIDTH - 1U,
        physical_y + DISPLAYER_FONT_HEIGHT - 1U
    );
    ST7735_DMA_SendData(self->lcd, line_buffer, DISPLAYER_CHAR_PIXELS);
}


static void Displayer_NewLine(Displayer *self)
{
    self->cursor_x = 0U;

    if((self->cursor_y + DISPLAYER_FONT_HEIGHT) < DISPLAYER_HEIGHT_PIXELS)
    {
        self->cursor_y += DISPLAYER_FONT_HEIGHT;
    }
    else
    {
        const uint16_t exposed_y = ST7735S_Scroll8(self->lcd);

        self->physical_top_y = (uint16_t)(exposed_y + DISPLAYER_FONT_HEIGHT);
        if(self->physical_top_y >= DISPLAYER_HEIGHT_PIXELS)
        {
            self->physical_top_y =
                (uint16_t)(self->physical_top_y - DISPLAYER_HEIGHT_PIXELS);
        }
    }

    Displayer_ClearCurrentLine(self);
}


static void Displayer_ProcessChar(Displayer *self, uint8_t c)
{
    if(c == '\0')
    {
        return;
    }

    if(c == '\r')
    {
        self->cursor_x = 0U;
        return;
    }

    if(c == '\n')
    {
        Displayer_NewLine(self);
        return;
    }

    if(c == '\t')
    {
        do
        {
            Displayer_ProcessChar(self, ' ');
        } while(((self->cursor_x / DISPLAYER_FONT_WIDTH) & 3U) != 0U);
        return;
    }

    if((c < 0x20U) || (c > 0x7EU))
    {
        c = '?';
    }

    if(self->cursor_x >= DISPLAYER_WIDTH_PIXELS)
    {
        Displayer_NewLine(self);
    }

    Displayer_RenderChar(self, c);

    self->cursor_x += DISPLAYER_FONT_WIDTH;
}


static uint8_t Displayer_DequeueChar(Displayer *self, uint8_t *out)
{
    if(self->read_index == self->write_index)
    {
        return 0U;
    }

    *out = self->ring[self->read_index];
    self->read_index = (uint16_t)((self->read_index + 1U) % DISPLAYER_RING_SIZE);
    return 1U;
}


void Displayer_Init(
    Displayer *self,
    ST7735S *lcd,
    uint16_t foreground,
    uint16_t background
)
{
    self->lcd = lcd;
    self->foreground = foreground;
    self->background = background;
    self->cursor_x = 0U;
    self->cursor_y = 0U;
    self->physical_top_y = 0U;
    self->read_index = 0U;
    self->write_index = 0U;
}


void Displayer_Clear(Displayer *self)
{
    self->cursor_x = 0U;
    self->cursor_y = 0U;
    self->physical_top_y = 0U;
    self->read_index = 0U;
    self->write_index = 0U;

    ST7735S_FillColor(self->lcd, self->background);
}


uint8_t Displayer_PutChar(Displayer *self, char c)
{
    const uint8_t accepted = Displayer_EnqueueChar(self, c);
    Displayer_Poll(self);
    return accepted;
}


uint32_t Displayer_Write(Displayer *self, const char *text)
{
    uint32_t count = 0U;

    while(text[count] != '\0')
    {
        if(Displayer_PutChar(self, text[count]) == 0U)
        {
            break;
        }

        count++;
    }

    return count;
}


void Displayer_Poll(Displayer *self)
{
    uint8_t c;

    while(Displayer_DequeueChar(self, &c) != 0U)
    {
        Displayer_ProcessChar(self, c);
    }
}
