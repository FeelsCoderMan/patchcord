#include "keep_alive.h"

#include "platform/clock.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <time.h>

// How often the thread looks whether a sign of life is due.
#define CHECK_EVERY_NS 100000000

struct KeepAlive {
    pthread_t thread;
    atomic_bool stopping;
    pthread_mutex_t mutex;  // For the rest.
    Connection *connection; // The one to keep alive now. NULL if its own thread uses it.
    int64_t since_ms;
};

static void *run(void *argument)
{
    KeepAlive *keep_alive = argument;
    while (!atomic_load(&keep_alive->stopping)) {
        nanosleep(&(struct timespec){.tv_nsec = CHECK_EVERY_NS}, NULL);
        pthread_mutex_lock(&keep_alive->mutex);
        if (keep_alive->connection != NULL) {
            connection_show_alive(keep_alive->connection, clock_now_ms());
        }
        pthread_mutex_unlock(&keep_alive->mutex);
    }
    return NULL;
}

KeepAlive *keep_alive_start(void)
{
    KeepAlive *keep_alive = calloc(1, sizeof *keep_alive);
    if (keep_alive == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&keep_alive->mutex, NULL) != 0) {
        free(keep_alive);
        return NULL;
    }
    if (pthread_create(&keep_alive->thread, NULL, run, keep_alive) != 0) {
        pthread_mutex_destroy(&keep_alive->mutex);
        free(keep_alive);
        return NULL;
    }
    return keep_alive;
}

void keep_alive_stop(KeepAlive *keep_alive)
{
    if (keep_alive == NULL) {
        return;
    }
    atomic_store(&keep_alive->stopping, true);
    pthread_join(keep_alive->thread, NULL);
    pthread_mutex_destroy(&keep_alive->mutex);
    free(keep_alive);
}

void keep_alive_begin(Connection *connection)
{
    KeepAlive *keep_alive = connection->keep_alive;
    if (keep_alive == NULL) {
        return;
    }
    pthread_mutex_lock(&keep_alive->mutex);
    keep_alive->connection = connection;
    keep_alive->since_ms = clock_now_ms();
    pthread_mutex_unlock(&keep_alive->mutex);
}

void keep_alive_end(Connection *connection)
{
    KeepAlive *keep_alive = connection->keep_alive;
    if (keep_alive == NULL) {
        return;
    }
    pthread_mutex_lock(&keep_alive->mutex);
    keep_alive->connection = NULL;
    // We did not listen in the meantime, so the other device was not silent.
    connection->last_heard_ms += clock_now_ms() - keep_alive->since_ms;
    pthread_mutex_unlock(&keep_alive->mutex);
}
