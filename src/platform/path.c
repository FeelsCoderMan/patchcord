#include "path.h"

bool path_join(Path *out, const char *folder, const char *name)
{
    int length = snprintf(out->text, sizeof out->text, "%s/%s", folder, name);
    return length > 0 && (size_t)length < sizeof out->text;
}
