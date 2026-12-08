#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int child_turn = 1;
static struct timespec start;

static void print_turns(int child)
{
    for (int i = 0; i < 3; ++i) {
        pthread_mutex_lock(&lock);
        while (child_turn != child)
            pthread_cond_wait(&changed, &lock);
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        double seconds = (now.tv_sec - start.tv_sec)
                       + (now.tv_nsec - start.tv_nsec) / 1e9;
        printf("[%5.2fs] hello %s\n", seconds, child ? "child" : "parent");
        pthread_mutex_unlock(&lock);

        if (!(child == 0 && i == 2)) {
            struct timespec delay = {1, 0};
            while (nanosleep(&delay, &delay) == -1 && errno == EINTR)
                continue;
        }
        pthread_mutex_lock(&lock);
        child_turn = !child_turn;
        pthread_cond_signal(&changed);
        pthread_mutex_unlock(&lock);
    }
}

static void *child_main(void *unused)
{
    (void)unused;
    print_turns(1);
    return NULL;
}

int main(void)
{
    pthread_t child;
    if (clock_gettime(CLOCK_MONOTONIC, &start) < 0 ||
        pthread_create(&child, NULL, child_main, NULL))
        return 1;
    print_turns(0);
    return pthread_join(child, NULL) != 0;
}
