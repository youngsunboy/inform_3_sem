#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/wait.h>

int main(int argc, char *argv[])
{
    if (argc != 3)
        return 1;

    int N = atoi(argv[1]);

    if (N <= 0 || N > 32767)
        return 1;

    int fd = open(argv[2], O_RDONLY);

    if (fd == -1)
        return 1;

    // Создаём общий массив из N ячеек
    int id = shmget(IPC_PRIVATE, N * sizeof(int), 0666);
    int *buf = shmat(id, NULL, 0);

    // Создаём два семафора
    int sem = semget(IPC_PRIVATE, 2, 0666);

    semctl(sem, 0, SETVAL, N);
    semctl(sem, 1, SETVAL, 0);

    struct sembuf Pempty = {0, -1, 0};
    struct sembuf Vempty = {0, 1, 0};

    struct sembuf Pfull = {1, -1, 0};
    struct sembuf Vfull = {1, 1, 0};

    int i = 0;

    // Ребёнок — производитель
    if (fork() == 0)
    {
        unsigned char c;

        while (read(fd, &c, 1) == 1)
        {
            semop(sem, &Pempty, 1);

            buf[i] = c;
            i = (i + 1) % N;

            semop(sem, &Vfull, 1);
        }

        // Сообщаем о конце файла
        semop(sem, &Pempty, 1);

        buf[i] = -1;

        semop(sem, &Vfull, 1);

        close(fd);
        shmdt(buf);

        return 0;
    }

    // Родитель — потребитель
    close(fd);

    while (1)
    {
        semop(sem, &Pfull, 1);

        int x = buf[i];
        i = (i + 1) % N;

        semop(sem, &Vempty, 1);

        if (x == -1)
            break;

        unsigned char c = x;

        write(1, &c, 1);
    }

    wait(NULL);

    shmdt(buf);
    shmctl(id, IPC_RMID, NULL);
    semctl(sem, 0, IPC_RMID);

    return 0;
}
