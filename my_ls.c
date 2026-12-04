#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>

int main(int argc, char *argv[])
{
    char *path = ".";
    int flag = 0;

    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-l") == 0)
            flag = 1;
        else
            path = argv[i];
    }

    DIR *dir = opendir(path);

    if (dir == NULL)
    {
        perror(path);
        return 1;
    }

    struct dirent *entry;
    struct stat st;

    while ((entry = readdir(dir)) != NULL)
    {
        if (entry->d_name[0] == '.')
            continue;

        if (flag)
        {
            char fullpath[4096];

            snprintf(fullpath, sizeof(fullpath),
                     "%s/%s", path, entry->d_name);

            if (lstat(fullpath, &st) == -1)
                continue;

            // Тип файла
            if (S_ISDIR(st.st_mode))
                printf("d");
            else if (S_ISLNK(st.st_mode))
                printf("l");
            else
                printf("-");

            // Права доступа
            for (int i = 8; i >= 0; i--)
            {
                if (st.st_mode & (1 << i))
                    printf("%c", "rwx"[(8-i)%3]);
                else
                    printf("-");
            }

            // Количество жестких ссылок
            printf(" %lu ", st.st_nlink);

            // Владелец и группа
            struct passwd *pw = getpwuid(st.st_uid);
            struct group *gr = getgrgid(st.st_gid);

            if (pw)
                printf("%s ", pw->pw_name);
            else
                printf("%u ", st.st_uid);

            if (gr)
                printf("%s ", gr->gr_name);
            else
                printf("%u ", st.st_gid);

            // Размер файла
            printf("%ld ", st.st_size);

            // Время изменения
            char date[100];

            strftime(date, sizeof(date),
                     "%b %d %H:%M",
                     localtime(&st.st_mtime));

            printf("%s ", date);
        }

        // Название файла
        printf("%s\n", entry->d_name);
    }

    closedir(dir);

    return 0;
}
