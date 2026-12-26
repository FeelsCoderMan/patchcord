#include "file_dialog.h"

#include <stdlib.h>
#include <string.h>

#define FIRST_CAPACITY 16

bool path_list_add(PathList *list, const char *path)
{
    if (list->count == list->capacity) {
        size_t capacity = list->capacity == 0 ? FIRST_CAPACITY : 2 * list->capacity;
        char **items = (char **)realloc((void *)list->items, capacity * sizeof *items);
        if (items == NULL) {
            return false;
        }
        list->items = items;
        list->capacity = capacity;
    }
    size_t size = strlen(path) + 1;
    char *copy = malloc(size);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, path, size);
    list->items[list->count++] = copy;
    return true;
}

void path_list_clear(PathList *list)
{
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i]);
    }
    free((void *)list->items);
    *list = (PathList){0};
}
