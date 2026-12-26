#include "page.h"

#include "style.h"
#include "text.h"

#define WIDTH_MAX 1200

Rectangle page_area(void)
{
    float space = (float)(GetScreenWidth() - COLUMN_WIDTH - 2 * MARGIN);
    float width = space < WIDTH_MAX ? space : WIDTH_MAX;
    return (Rectangle){COLUMN_WIDTH + MARGIN + (space - width) / 2, MARGIN, width,
                       (float)(GetScreenHeight() - 2 * MARGIN)};
}

float page_right(float width)
{
    Rectangle area = page_area();
    return area.x + area.width - width;
}

int page_center(void)
{
    Rectangle area = page_area();
    return (int)(area.x + area.width / 2);
}

void page_draw_headline(const char *format, const char *name, const char *no_name, int y)
{
    const char *text = TextFormat(format, name);
    if ((float)text_width(text, HEADING_SIZE) > page_area().width - 2 * MARGIN) {
        text = TextFormat(format, no_name);
    }
    text_draw_centered(text, page_center(), y, HEADING_SIZE, COLOR_TEXT);
}
