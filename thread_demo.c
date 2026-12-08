#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

static void *square(void *arg)
{
    int *value = arg;
    printf("worker received %d\n", *value);
    *value *= *value;
    return value;
}

int main(void)
{
    pthread_t thread;
    int value = 7;
    void *result;
    puts("main: start worker");
    if (pthread_create(&thread, NULL, square, &value) ||
        pthread_join(thread, &result))
        return EXIT_FAILURE;
    printf("main: joined worker, result=%d\n", *(int *)result);
    return EXIT_SUCCESS;
}
