#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAP = 3, PRODUCERS = 2, CONSUMERS = 2, ITEMS = 4 };
static int queue[CAP], head, tail, count, complete;
static int produced, consumed;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t not_empty = PTHREAD_COND_INITIALIZER;
static pthread_cond_t not_full = PTHREAD_COND_INITIALIZER;

static void *produce(void *arg)
{
    int id = *(int *)arg;
    for (int i = 1; i <= ITEMS; ++i) {
        int value = id * 100 + i;
        pthread_mutex_lock(&lock);
        while (count == CAP)
            pthread_cond_wait(&not_full, &lock);
        queue[tail] = value;
        tail = (tail + 1) % CAP;
        ++count;
        ++produced;
        printf("P%d put %d | count=%d/%d\n", id, value, count, CAP);
        pthread_cond_signal(&not_empty);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static void *consume(void *arg)
{
    int id = *(int *)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        while (count == 0 && !complete)
            pthread_cond_wait(&not_empty, &lock);
        if (count == 0) {
            pthread_mutex_unlock(&lock);
            return NULL;
        }
        int value = queue[head];
        head = (head + 1) % CAP;
        --count;
        ++consumed;
        printf("C%d got %d | count=%d/%d\n", id, value, count, CAP);
        pthread_cond_signal(&not_full);
        pthread_mutex_unlock(&lock);
    }
}

int main(void)
{
    pthread_t p[PRODUCERS], c[CONSUMERS];
    int p_id[] = {1, 2}, c_id[] = {1, 2};
    for (int i = 0; i < CONSUMERS; ++i)
        if (pthread_create(&c[i], NULL, consume, &c_id[i]))
            return EXIT_FAILURE;
    for (int i = 0; i < PRODUCERS; ++i)
        if (pthread_create(&p[i], NULL, produce, &p_id[i]))
            return EXIT_FAILURE;
    for (int i = 0; i < PRODUCERS; ++i)
        pthread_join(p[i], NULL);

    pthread_mutex_lock(&lock);
    complete = 1;
    pthread_cond_broadcast(&not_empty);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < CONSUMERS; ++i)
        pthread_join(c[i], NULL);
    printf("produced=%d consumed=%d remaining=%d\n", produced, consumed, count);
    return consumed == PRODUCERS * ITEMS && count == 0 ? 0 : 1;
}
