#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#define P 5
#define W 10
#define S 3
#define Q 2
#define N 15

typedef struct
{
    char kitchen[W][6];
    char storage[S][6];

    int busy[W];
    int count;
    int started;
    int cooked;
    int delivered;
    int stop;

    pthread_mutex_t m;
    pthread_cond_t c_chef;
    pthread_cond_t c_del;

} Monitor;

void *chef(void *arg)
{
    Monitor *mn = arg;

    pthread_mutex_lock(&mn->m);

    while (!mn->stop && mn->cooked < N)
    {
        int place = -1;

        // Ищем доступное рабочее место
        for (int i = 0; i < W; i++)
        {
            if (mn->busy[i])
                continue;

            if (strcmp(mn->kitchen[i], "pizza") == 0)
            {
                if (mn->count == S)
                    continue;
            }
            else if (mn->kitchen[i][0] == 'x' &&
                     mn->started == N)
                continue;

            place = i;
            break;
        }

        // Если работы нет, ждём
        if (place == -1)
        {
            pthread_cond_wait(&mn->c_chef, &mn->m);
            continue;
        }

        // Переносим готовую пиццу на склад
        if (strcmp(mn->kitchen[place], "pizza") == 0)
        {
            strcpy(mn->storage[mn->count++],
                   mn->kitchen[place]);

            strcpy(mn->kitchen[place], "xxxxx");

            mn->cooked++;

            printf("Cooked: %d, storage: %d\n",
                   mn->cooked, mn->count);

            pthread_cond_broadcast(&mn->c_del);
            pthread_cond_broadcast(&mn->c_chef);

            continue;
        }

        // Начинаем новую пиццу
        if (mn->kitchen[place][0] == 'x')
            mn->started++;

        // Определяем следующую стадию
        int step = 0;

        while (mn->kitchen[place][step] != 'x')
            step++;

        mn->busy[place] = 1;

        pthread_mutex_unlock(&mn->m);

        // Приготовление
        usleep(10000);

        pthread_mutex_lock(&mn->m);

        mn->kitchen[place][step] = "pizza"[step];
        mn->busy[place] = 0;

        printf("Place %d: %s\n",
               place, mn->kitchen[place]);

        pthread_cond_broadcast(&mn->c_chef);
    }

    pthread_mutex_unlock(&mn->m);

    return NULL;
}

void *deliver(void *arg)
{
    Monitor *mn = arg;

    pthread_mutex_lock(&mn->m);

    while (!mn->stop && mn->delivered < N)
    {
        // Ждём появления пиццы на складе
        while (mn->count == 0 &&
               !mn->stop && mn->cooked < N)
        {
            pthread_cond_wait(&mn->c_del, &mn->m);
        }

        if (mn->stop || mn->count == 0)
            break;

        // Забираем пиццу
        mn->count--;

        printf("Courier takes %s, storage: %d\n",
               mn->storage[mn->count], mn->count);

        mn->delivered++;

        pthread_cond_broadcast(&mn->c_chef);
    }

    pthread_mutex_unlock(&mn->m);

    return NULL;
}

int main()
{
    Monitor mn = {0};

    for (int i = 0; i < W; i++)
        strcpy(mn.kitchen[i], "xxxxx");

    if (pthread_mutex_init(&mn.m, NULL) != 0)
        return 1;

    if (pthread_cond_init(&mn.c_chef, NULL) != 0)
    {
        pthread_mutex_destroy(&mn.m);
        return 1;
    }

    if (pthread_cond_init(&mn.c_del, NULL) != 0)
    {
        pthread_cond_destroy(&mn.c_chef);
        pthread_mutex_destroy(&mn.m);
        return 1;
    }

    pthread_t threads[P + Q];

    int i;

    // Создаём поваров и курьеров
    for (i = 0; i < P + Q; i++)
    {
        if (pthread_create(&threads[i], NULL,
                           i < P ? chef : deliver,
                           &mn) != 0)
        {
            pthread_mutex_lock(&mn.m);

            mn.stop = 1;

            pthread_cond_broadcast(&mn.c_chef);
            pthread_cond_broadcast(&mn.c_del);

            pthread_mutex_unlock(&mn.m);

            break;
        }
    }

    // Дожидаемся всех потоков
    for (int j = 0; j < i; j++)
        pthread_join(threads[j], NULL);

    printf("Cooked: %d, delivered: %d, storage: %d\n",
           mn.cooked, mn.delivered, mn.count);

    pthread_cond_destroy(&mn.c_chef);
    pthread_cond_destroy(&mn.c_del);
    pthread_mutex_destroy(&mn.m);

    return mn.stop;
}
