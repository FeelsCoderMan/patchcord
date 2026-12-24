// A message queue between threads. Any thread may push and pop.
// Threads themselves come from pthread.h, which works the same on both systems.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct MessageQueue MessageQueue;

// Messages are copied in and out, so a message that is a pointer hands over what it points to.
// Returns NULL if there is no memory.
MessageQueue *queue_create(size_t message_size, size_t capacity);

// Only when no other thread uses the queue any more.
void queue_destroy(MessageQueue *queue);

// Never waits. False if the queue is full or closed; the caller then still owns the message.
bool queue_push(MessageQueue *queue, const void *message);

// Never waits, so the UI can call it every frame. False if the queue is empty.
bool queue_try_pop(MessageQueue *queue, void *message);

// Waits for a message. False once the queue is closed and empty.
bool queue_pop(MessageQueue *queue, void *message);

// Refuses new messages and wakes every waiting thread. Messages already inside can still be popped.
void queue_close(MessageQueue *queue);
