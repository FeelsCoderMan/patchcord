#include "queue.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct MessageQueue {
    pthread_mutex_t mutex;
    pthread_cond_t changed; // A message arrived or the queue closed.
    size_t message_size;
    size_t capacity;
    size_t first;
    size_t count;
    bool closed;
    unsigned char messages[]; // A ring: after the last place comes the first again.
};

MessageQueue *queue_create(size_t message_size, size_t capacity)
{
    if (message_size == 0 || capacity == 0 ||
        capacity > (SIZE_MAX - sizeof(MessageQueue)) / message_size) {
        return NULL;
    }
    MessageQueue *queue = calloc(1, sizeof *queue + message_size * capacity);
    if (queue == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&queue->mutex, NULL) != 0) {
        free(queue);
        return NULL;
    }
    if (pthread_cond_init(&queue->changed, NULL) != 0) {
        pthread_mutex_destroy(&queue->mutex);
        free(queue);
        return NULL;
    }
    queue->message_size = message_size;
    queue->capacity = capacity;
    return queue;
}

void queue_destroy(MessageQueue *queue)
{
    if (queue == NULL) {
        return;
    }
    pthread_cond_destroy(&queue->changed);
    pthread_mutex_destroy(&queue->mutex);
    free(queue);
}

// Puts a message at the end. Only with the mutex locked and room in the queue.
static void add_last(MessageQueue *queue, const void *message)
{
    size_t place = (queue->first + queue->count) % queue->capacity;
    memcpy(queue->messages + place * queue->message_size, message, queue->message_size);
    queue->count++;
    pthread_cond_signal(&queue->changed);
}

// Takes the oldest message out. Only with the mutex locked and a message in the queue.
static void take_first(MessageQueue *queue, void *message)
{
    memcpy(message, queue->messages + queue->first * queue->message_size, queue->message_size);
    queue->first = (queue->first + 1) % queue->capacity;
    queue->count--;
}

bool queue_push(MessageQueue *queue, const void *message)
{
    pthread_mutex_lock(&queue->mutex);
    bool ok = !queue->closed && queue->count < queue->capacity;
    if (ok) {
        add_last(queue, message);
    }
    pthread_mutex_unlock(&queue->mutex);
    return ok;
}

bool queue_push_newest(MessageQueue *queue, const void *message, void *removed)
{
    pthread_mutex_lock(&queue->mutex);
    bool full = queue->count == queue->capacity;
    bool closed = queue->closed;
    if (closed) {
        memcpy(removed, message, queue->message_size);
    } else {
        if (full) {
            take_first(queue, removed);
        }
        add_last(queue, message);
    }
    pthread_mutex_unlock(&queue->mutex);
    return closed || full;
}

static bool pop(MessageQueue *queue, void *message, bool wait)
{
    pthread_mutex_lock(&queue->mutex);
    while (wait && queue->count == 0 && !queue->closed) {
        pthread_cond_wait(&queue->changed, &queue->mutex);
    }
    bool ok = queue->count > 0;
    if (ok) {
        take_first(queue, message);
    }
    pthread_mutex_unlock(&queue->mutex);
    return ok;
}

bool queue_try_pop(MessageQueue *queue, void *message)
{
    return pop(queue, message, false);
}

bool queue_pop(MessageQueue *queue, void *message)
{
    return pop(queue, message, true);
}

void queue_close(MessageQueue *queue)
{
    pthread_mutex_lock(&queue->mutex);
    queue->closed = true;
    pthread_cond_broadcast(&queue->changed);
    pthread_mutex_unlock(&queue->mutex);
}
