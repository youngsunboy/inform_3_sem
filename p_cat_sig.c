#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <errno.h>

volatile sig_atomic_t received = 0;
volatile sig_atomic_t child_done = 0;

void handler(int sig)
{
    if (sig == SIGCHLD)
        child_done = 1;
    else
        received = sig;
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        return 1;

    int fd = open(argv[1], O_RDONLY);

    if (fd == -1)
    {
        perror("open");
        return 1;
    }

    sigset_t mask, oldmask, waitmask;

    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigaddset(&mask, SIGUSR2);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGCHLD);

    struct sigaction sa = {0};

    sa.sa_handler = handler;
    sa.sa_mask = mask;
    sa.sa_flags = SA_NOCLDSTOP;

    if (sigprocmask(SIG_BLOCK, &mask, &oldmask) == -1 ||
        sigaction(SIGUSR1, &sa, NULL) == -1 ||
        sigaction(SIGUSR2, &sa, NULL) == -1 ||
        sigaction(SIGTERM, &sa, NULL) == -1 ||
        sigaction(SIGCHLD, &sa, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR)
    {
        perror("signal setup");
        close(fd);
        return 1;
    }

    waitmask = oldmask;

    sigdelset(&waitmask, SIGUSR1);
    sigdelset(&waitmask, SIGUSR2);
    sigdelset(&waitmask, SIGTERM);
    sigdelset(&waitmask, SIGCHLD);

    pid_t parent = getpid();
    pid_t p = fork();

    if (p == -1)
    {
        perror("fork");
        close(fd);
        return 1;
    }

    // Дочерний процесс
    if (p == 0)
    {
        unsigned char byte;
        ssize_t n;

        while (1)
        {
            n = read(fd, &byte, 1);

            if (n == -1 && errno == EINTR)
                continue;

            if (n <= 0)
                break;

            for (int i = 0; i < 8; i++)
            {
                int bit = (byte >> i) & 1;

                received = 0;

                if (kill(parent, bit ? SIGUSR2 : SIGUSR1) == -1)
                    _exit(1);

                // Ждём подтверждения
                while (received == 0)
                    sigsuspend(&waitmask);

                if (received != SIGUSR1)
                    _exit(1);
            }
        }

        close(fd);

        if (n == -1)
        {
            perror("read");
            _exit(1);
        }

        // Сообщаем о конце файла
        received = 0;

        if (kill(parent, SIGTERM) == -1)
            _exit(1);

        while (received == 0)
            sigsuspend(&waitmask);

        _exit(received != SIGUSR1);
    }

    // Родительский процесс
    close(fd);

    unsigned char byte = 0;
    int i = 0;
    int result = 0;

    while (1)
    {
        while (received == 0 && !child_done)
            sigsuspend(&waitmask);

        if (child_done || received == 0)
        {
            result = 1;
            break;
        }

        int sig = received;
        received = 0;

        // Конец файла
        if (sig == SIGTERM)
        {
            if (i != 0 || kill(p, SIGUSR1) == -1)
                result = 1;

            break;
        }

        // Записываем полученный бит
        if (sig == SIGUSR2)
            byte |= 1 << i;

        i++;

        // Если собрали целый байт
        if (i == 8)
        {
            ssize_t w;

            do
            {
                w = write(1, &byte, 1);
            }
            while (w == -1 && errno == EINTR);

            if (w != 1)
            {
                perror("write");
                result = 1;
                break;
            }

            byte = 0;
            i = 0;
        }

        // Отправляем подтверждение
        if (kill(p, SIGUSR1) == -1)
        {
            result = 1;
            break;
        }
    }

    if (result)
        kill(p, SIGKILL);

    int status;
    pid_t w;

    do
    {
        w = waitpid(p, &status, 0);
    }
    while (w == -1 && errno == EINTR);

    if (w == -1 || !WIFEXITED(status) || WEXITSTATUS(status))
        result = 1;

    return result;
}
