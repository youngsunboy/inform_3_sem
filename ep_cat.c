#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/wait.h>
#include <signal.h>
#include <errno.h>

struct route
{
    int a[2], b[2];
    char buf[4096];
    ssize_t n, pos;
};

static struct route r[100];

int worker(int in, int out)
{
    char buf[4096];

    while (1)
    {
        ssize_t n = read(in, buf, sizeof(buf));

        if (n == 0)
            return 0;

        if (n < 0)
        {
            if (errno == EINTR)
                continue;

            perror("read");
            return 1;
        }

        for (ssize_t k = 0; k < n; )
        {
            ssize_t w = write(out, buf + k, n - k);

            if (w < 0 && errno == EINTR)
                continue;

            if (w <= 0)
            {
                perror("write");
                return 1;
            }

            k += w;
        }
    }
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        return 1;

    char *end;
    long number = strtol(argv[1], &end, 10);

    if (*end || number < 1 || number > 100)
        return 1;

    int N = number;
    int ep = -1, created = 0, result = 1;
    pid_t p[100];

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR)
        return 1;

    // Инициализация дескрипторов
    for (int i = 0; i < N - 1; i++)
        r[i].a[0] = r[i].a[1] = r[i].b[0] = r[i].b[1] = -1;

    // Создание каналов
    for (int i = 0; i < N - 1; i++)
        if (pipe(r[i].a) == -1 || pipe(r[i].b) == -1)
            goto error;

    // Создание дочерних процессов
    for (int i = 0; i < N; i++)
    {
        pid_t pid = fork();

        if (pid < 0)
            goto error;

        if (pid == 0)
        {
            int in = i == 0 ? 0 : r[i-1].b[0];
            int out = i == N-1 ? 1 : r[i].a[1];

            for (int j = 0; j < N-1; j++)
            {
                close(r[j].a[0]);
                close(r[j].b[1]);

                if (r[j].a[1] != out)
                    close(r[j].a[1]);

                if (r[j].b[0] != in)
                    close(r[j].b[0]);
            }

            _exit(worker(in, out));
        }

        p[created++] = pid;
    }

    // Создание epoll
    ep = epoll_create1(0);

    if (ep == -1)
        goto error;

    for (int i = 0; i < N-1; i++)
    {
        close(r[i].a[1]);
        close(r[i].b[0]);

        r[i].a[1] = r[i].b[0] = -1;

        // Неблокирующий режим
        if (fcntl(r[i].a[0], F_SETFL, O_NONBLOCK) == -1 ||
            fcntl(r[i].b[1], F_SETFL, O_NONBLOCK) == -1)
            goto error;

        struct epoll_event ev = {0};

        ev.events = EPOLLIN;
        ev.data.u32 = i;

        if (epoll_ctl(ep, EPOLL_CTL_ADD, r[i].a[0], &ev) == -1)
            goto error;
    }

    int active = N-1;

    // Передача данных родителем
    while (active > 0)
    {
        struct epoll_event ev;

        if (epoll_wait(ep, &ev, 1, -1) == -1)
        {
            if (errno == EINTR)
                continue;

            goto error;
        }

        int i = ev.data.u32;
        struct route *q = &r[i];

        // Если буфер пуст, читаем
        if (q->n == 0)
        {
            ssize_t n = read(q->a[0], q->buf, sizeof(q->buf));

            if (n < 0)
            {
                if (errno == EAGAIN || errno == EINTR)
                    continue;

                goto error;
            }

            // Конец файла
            if (n == 0)
            {
                close(q->a[0]);
                close(q->b[1]);

                q->a[0] = q->b[1] = -1;

                active--;
                continue;
            }

            q->n = n;
            q->pos = 0;

            // Перестаём следить за чтением
            if (epoll_ctl(ep, EPOLL_CTL_DEL, q->a[0], NULL) == -1)
                goto error;

            // Начинаем следить за записью
            ev.events = EPOLLOUT;

            if (epoll_ctl(ep, EPOLL_CTL_ADD, q->b[1], &ev) == -1)
                goto error;
        }
        else
        {
            // Записываем содержимое буфера
            ssize_t w = write(q->b[1],
                              q->buf + q->pos,
                              q->n - q->pos);

            if (w < 0)
            {
                if (errno == EAGAIN || errno == EINTR)
                    continue;

                goto error;
            }

            q->pos += w;

            // Если весь буфер записан
            if (q->pos == q->n)
            {
                q->n = 0;

                if (epoll_ctl(ep, EPOLL_CTL_DEL, q->b[1], NULL) == -1)
                    goto error;

                ev.events = EPOLLIN;

                if (epoll_ctl(ep, EPOLL_CTL_ADD, q->a[0], &ev) == -1)
                    goto error;
            }
        }
    }

    result = 0;
    goto cleanup;

error:
    perror("epcat");

    for (int i = 0; i < created; i++)
        kill(p[i], SIGKILL);

cleanup:

    if (ep != -1)
        close(ep);

    for (int i = 0; i < N-1; i++)
    {
        for (int j = 0; j < 2; j++)
        {
            if (r[i].a[j] != -1)
                close(r[i].a[j]);

            if (r[i].b[j] != -1)
                close(r[i].b[j]);
        }
    }

    // Ожидаем завершения всех процессов
    for (int i = 0; i < created; i++)
    {
        int status;
        pid_t w;

        do
        {
            w = waitpid(p[i], &status, 0);
        }
        while (w == -1 && errno == EINTR);

        if (w == -1 || !WIFEXITED(status) || WEXITSTATUS(status))
            result = 1;
    }

    return result;
}
