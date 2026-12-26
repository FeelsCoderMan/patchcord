#include "only_copy.h"

#include <windows.h>

bool only_copy_take(const char *name)
{
    HANDLE mutex = CreateMutexA(NULL, FALSE, name);
    if (mutex != NULL && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return false;
    }
    return true; // Open until the program ends.
}
