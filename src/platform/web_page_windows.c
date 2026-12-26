#include "web_page.h"

#include <windows.h>
#include <shellapi.h>

void web_page_open(const char *url)
{
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}
