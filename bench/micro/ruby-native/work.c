/* AI-authored C port of the Ruby compiler blog worker workloads. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct job {
    int id;
    int workers;
    int primes;
    long total;
};

static int prime(int n)
{
    for (int divisor = 3; divisor * divisor <= n; divisor += 2)
        if (n % divisor == 0)
            return 0;
    return 1;
}

static long fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static void *worker(void *argument)
{
    struct job *job = argument;
    if (job->primes) {
        for (int n = 3 + 2 * job->id; n < 2000000; n += 2 * job->workers)
            job->total += prime(n);
    } else {
        for (int i = 0; i < 24 / job->workers; ++i) {
            /* Avoid hoisting the repeated recursive call out of the loop. */
            volatile int n = 30;
            job->total += fib(n);
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[1], "primes") && strcmp(argv[1], "fib")))
        return 2;
    int workers = atoi(argv[2]);
    if (workers <= 0 || workers > 24 || 24 % workers != 0)
        return 2;
    int primes = strcmp(argv[1], "primes") == 0;
    struct job jobs[24];
    pthread_t threads[24];
    int launched = 0;
    for (; launched < workers; ++launched) {
        jobs[launched] = (struct job){launched, workers, primes, 0};
        if (pthread_create(&threads[launched], NULL, worker, &jobs[launched]))
            break;
    }
    long result = primes;
    for (int i = 0; i < launched; ++i) {
        if (pthread_join(threads[i], NULL))
            return 1;
        result += jobs[i].total;
    }
    if (launched != workers)
        return 1;
    printf("%ld\n", result);
    return 0;
}
