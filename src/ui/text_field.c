#include "text_field.h"

#include "box.h"
#include "style.h"
#include "text.h"

#include <string.h>

bool key_typed(int key)
{
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

bool text_field_edit(char *text, size_t size, const char *allowed)
{
    size_t length = strlen(text);
    bool changed = false;
    for (int key = GetCharPressed(); key != 0; key = GetCharPressed()) {
        bool plain = key >= ' ' && key <= '~';
        if (plain && strchr(allowed, key) != NULL && length + 1 < size) {
            text[length++] = (char)key;
            changed = true;
        }
    }
    if (length > 0 && key_typed(KEY_BACKSPACE)) {
        length--;
        changed = true;
    }
    text[length] = '\0';
    return changed;
}

void text_field_draw(Rectangle box, const char *text, int text_size)
{
    box_fill(box, BOX_RADIUS, COLOR_BOX);
    box_outline(box, BOX_RADIUS, 1, COLOR_BORDER);
    int y = (int)box.y + ((int)box.height - text_size) / 2;
    text_draw(TextFormat("%s_", text), (int)box.x + GAP, y, text_size, COLOR_TEXT);
}
