#include "page.h"

#include "style.h"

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
