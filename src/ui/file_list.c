#include "file_list.h"

#include "style.h"
#include "text.h"

#include <stdio.h>

#define ROW_HEIGHT 30

// Values from here on would be shown as "1000.0", so they get the next unit.
#define UNIT_FULL 999.95

SizeText size_to_text(uint64_t size)
{
    static const char *const units[] = {"KB", "MB", "GB", "TB"};
    static const double step = 1000;
    SizeText out;
    if (size < (uint64_t)step) {
        (void)snprintf(out.text, sizeof out.text, "%u B", (unsigned)size);
        return out;
    }
    double value = (double)size / step;
    size_t unit = 0;
    while (value >= UNIT_FULL && unit + 1 < sizeof units / sizeof units[0]) {
        value /= step;
        unit++;
    }
    (void)snprintf(out.text, sizeof out.text, "%.1f %s", value, units[unit]);
    return out;
}

// How many whole rows fit in the area.
static size_t rows_that_fit(Rectangle area)
{
    return area.height < ROW_HEIGHT ? 0 : (size_t)(area.height / ROW_HEIGHT);
}

void file_list_update(size_t *first_row, const FileBatch *batch, Rectangle area)
{
    if (CheckCollisionPointRec(GetMousePosition(), area)) {
        float wheel = GetMouseWheelMove();
        if (wheel < 0) {
            (*first_row)++;
        } else if (wheel > 0 && *first_row > 0) {
            (*first_row)--;
        }
    }
    size_t fit = rows_that_fit(area);
    size_t last = batch->count > fit ? batch->count - fit : 0;
    if (*first_row > last) {
        *first_row = last;
    }
}

// What is on the right of a file.
typedef struct {
    const char *text; // NULL for its size.
    Color color;
} Label;

static Label label_for(const FileStatus *status, size_t place, const char *done_word)
{
    if (status == NULL || place >= status->done) {
        return (Label){NULL, COLOR_QUIET};
    }
    const FailedFiles *failed = &status->failed_files;
    for (size_t i = 0; i < failed->count; i++) {
        if (failed->places[i] == place) {
            return (Label){"Failed", COLOR_ERROR};
        }
    }
    // More failed than we know, so this one may be one of them.
    bool sure = status->failed == failed->count;
    return (Label){sure ? done_word : NULL, COLOR_QUIET};
}

void file_list_draw(size_t first_row, const FileBatch *batch, Rectangle area,
                    const FileStatus *status, const char *done_word)
{
    size_t fit = rows_that_fit(area);
    for (size_t i = 0; i < fit && first_row + i < batch->count; i++) {
        const FileEntry *file = &batch->files[first_row + i];
        int x = (int)area.x;
        int y = (int)area.y + (int)i * ROW_HEIGHT;
        SizeText size = size_to_text(file->size);
        Label label = label_for(status, first_row + i, done_word);
        const char *text = label.text != NULL ? label.text : size.text;
        int text_x = x + (int)area.width - text_width(text, TEXT_SIZE);
        text_draw(text, text_x, y, TEXT_SIZE, label.color);
        // A name that is too long loses its start, because the end tells what kind of file it is.
        int name_width = text_x - x - GAP;
        int hidden = text_width(file->name, TEXT_SIZE) - name_width;
        BeginScissorMode(x, y, name_width, ROW_HEIGHT);
        text_draw(file->name, hidden > 0 ? x - hidden : x, y, TEXT_SIZE, COLOR_TEXT);
        EndScissorMode();
    }
}
