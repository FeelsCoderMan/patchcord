#include "check.h"
#include "platform/queue.h"

#include <pthread.h>
#include <sched.h>
#include <stdint.h>

static void test_order_and_limits(void)
{
    CHECK(queue_create(0, 1) == NULL);
    CHECK(queue_create(1, 0) == NULL);
    CHECK(queue_create(SIZE_MAX / 2, 4) == NULL);

    MessageQueue *queue = queue_create(sizeof(int), 3);
    CHECK(queue != NULL);
    int message;
    CHECK(!queue_try_pop(queue, &message));

    // More rounds than places, so the ring wraps around.
    for (int i = 0; i < 10; i++) {
        CHECK(queue_push(queue, &(int){i}));
        CHECK(queue_push(queue, &(int){i + 100}));
        CHECK(queue_try_pop(queue, &message) && message == i);
        CHECK(queue_pop(queue, &message) && message == i + 100);
    }

    for (int i = 0; i < 3; i++) {
        CHECK(queue_push(queue, &i));
    }
    CHECK(!queue_push(queue, &(int){3}));

    queue_close(queue);
    CHECK(queue_try_pop(queue, &message) && message == 0);
    CHECK(!queue_push(queue, &(int){3}));
    CHECK(queue_pop(queue, &message) && message == 1);
    CHECK(queue_pop(queue, &message) && message == 2);
    CHECK(!queue_pop(queue, &message));
    queue_destroy(queue);
}

// A full queue gives the oldest message back, and a closed one the new message.
static void test_newest(void)
{
    MessageQueue *queue = queue_create(sizeof(int), 2);
    CHECK(queue != NULL);
    int message = -1;
    CHECK(!queue_push_newest(queue, &(int){0}, &message));
    CHECK(!queue_push_newest(queue, &(int){1}, &message) && message == -1);
    for (int i = 2; i < 7; i++) {
        CHECK(queue_push_newest(queue, &i, &message) && message == i - 2);
    }
    CHECK(queue_try_pop(queue, &message) && message == 5);
    queue_close(queue);
    CHECK(queue_push_newest(queue, &(int){7}, &message) && message == 7);
    CHECK(queue_try_pop(queue, &message) && message == 6);
    CHECK(!queue_try_pop(queue, &message));
    queue_destroy(queue);
}

enum { THREADS = 4, PER_THREAD = 1000 };

static void *push_numbers(void *argument)
{
    for (int i = 1; i <= PER_THREAD; i++) {
        while (!queue_push(argument, &i)) {
            sched_yield();
        }
    }
    return NULL;
}

static void *add_numbers(void *argument)
{
    static long long sums[THREADS];
    static int next;
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mutex);
    long long *sum = &sums[next++];
    pthread_mutex_unlock(&mutex);

    int message;
    while (queue_pop(argument, &message)) {
        *sum += message;
    }
    return sum;
}

// Every message arrives exactly once, and closing wakes the threads that wait.
static void test_threads(void)
{
    MessageQueue *queue = queue_create(sizeof(int), 16);
    CHECK(queue != NULL);
    pthread_t pushers[THREADS], poppers[THREADS];
    for (int i = 0; i < THREADS; i++) {
        CHECK(pthread_create(&poppers[i], NULL, add_numbers, queue) == 0);
        CHECK(pthread_create(&pushers[i], NULL, push_numbers, queue) == 0);
    }
    for (int i = 0; i < THREADS; i++) {
        CHECK(pthread_join(pushers[i], NULL) == 0);
    }
    queue_close(queue);

    long long total = 0;
    for (int i = 0; i < THREADS; i++) {
        void *sum;
        CHECK(pthread_join(poppers[i], &sum) == 0);
        total += *(long long *)sum;
    }
    CHECK(total == (long long)THREADS * PER_THREAD * (PER_THREAD + 1) / 2);
    queue_destroy(queue);
}

int main(void)
{
    test_order_and_limits();
    test_newest();
    test_threads();
    return 0;
}
