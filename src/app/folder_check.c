#include "folder_check.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

struct FolderCheck {
    Settings settings;
    atomic_int users; // Our caller and the thread. The last one frees it.
    atomic_bool done;
    FolderCheckResult result; // Belongs to the thread until it is done.
};

static void release(FolderCheck *check)
{
    if (atomic_fetch_sub(&check->users, 1) == 1) {
        free(check);
    }
}

static void *run(void *data)
{
    FolderCheck *check = data;
    check->result.folder = settings_save_folder(&check->settings);
    check->result.state = save_folder_check(check->result.folder.text);
    atomic_store(&check->done, true);
    release(check);
    return NULL;
}

FolderCheck *folder_check_start(const Settings *settings)
{
    FolderCheck *check = calloc(1, sizeof *check);
    if (check == NULL) {
        return NULL;
    }
    check->settings = *settings;
    atomic_store(&check->users, 2);
    pthread_t thread;
    if (pthread_create(&thread, NULL, run, check) != 0) {
        free(check);
        return NULL;
    }
    pthread_detach(thread);
    return check;
}

bool folder_check_result(const FolderCheck *check, FolderCheckResult *out)
{
    if (!atomic_load(&check->done)) {
        return false;
    }
    *out = check->result;
    return true;
}

void folder_check_stop(FolderCheck *check)
{
    if (check != NULL) {
        release(check);
    }
}
