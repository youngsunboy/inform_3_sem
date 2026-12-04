#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

int main()
{
    char line[4096];

    while (1)
    {
        printf("myshell> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL)
            break;

        line[strcspn(line, "\n")] = '\0';

        if (strcmp(line, "myexit") == 0)
            break;

        char *cmds[100][100];
        char *save1, *save2;

        int N = 0;

        // Разделяем строку на команды
        char *cmd = strtok_r(line, "|", &save1);

        while (cmd != NULL && N < 100)
        {
            int k = 0;

            // Разделяем команду на аргументы
            char *arg = strtok_r(cmd, " \t", &save2);

            while (arg != NULL && k < 99)
            {
                cmds[N][k] = arg;
                k++;

                arg = strtok_r(NULL, " \t", &save2);
            }

            cmds[N][k] = NULL;

            if (k > 0)
                N++;

            cmd = strtok_r(NULL, "|", &save1);
        }

        if (N == 0)
            continue;

        // Создаём N-1 каналов
        int fd[100][2];

        for (int i = 0; i < N - 1; i++)
            pipe(fd[i]);

        // Создаём N процессов
        for (int i = 0; i < N; i++)
        {
            if (fork() == 0)
            {
                // Читаем из предыдущего канала
                if (i > 0)
                    dup2(fd[i-1][0], 0);

                // Пишем в следующий канал
                if (i < N - 1)
                    dup2(fd[i][1], 1);

                // Закрываем лишние дескрипторы
                for (int j = 0; j < N - 1; j++)
                {
                    close(fd[j][0]);
                    close(fd[j][1]);
                }

                // Запускаем команду
                execvp(cmds[i][0], cmds[i]);

                perror("execvp");
                _exit(1);
            }
        }

        // Родитель закрывает все каналы
        for (int i = 0; i < N - 1; i++)
        {
            close(fd[i][0]);
            close(fd[i][1]);
        }

        // Родитель ждёт всех детей
        for (int i = 0; i < N; i++)
            wait(NULL);
    }

    return 0;
}
