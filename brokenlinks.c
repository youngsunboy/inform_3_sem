/*
Зачетная задача A1
int links = 0;
int broken = 0;
int files = 0;
int dirs = 0;
int verbose = 0;
рекурсивная проходка:
    проходим по элементам директории:
        проверяем на "." b ".."
        составляем путь к элементу;
        если ссылка:
            links++;
            если сломана:
                broken++;
                если verbose:
                    присылаем путь;
        если файл:
            file++;
        если директория:
            dir++;
            рекурсия;
    закрываем директорию;

    main:
     проверяем количество аргументов;
    проверяем на наличие verbose;
    проверяем директория или нет;
    запускаем рекурсивный обход;
    выводем глобальные переменные;



*/
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

int links = 0;
int broken = 0;
int files = 0;
int dirs = 0;
int verbose = 0;

void walk(char* path)
{
    DIR *dir = opendir(path);
    if (dir == NULL)
    {
        perror(path);
        return;
    }
    struct dirent *entry;
    struct stat st;

    while ((entry = readdir(dir)) != NULL) {

        if (strcmp(entry->d_name,".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

       
        char fullpath[4096];
        int len = snprintf(fullpath, sizeof(fullpath),
                    "%s/%s", path, entry->d_name);

        if(len < 0 || len >= sizeof(fullpath))
            continue;

        if (lstat(fullpath, &st) == -1)
        {
            perror(fullpath);
            continue;
        }

        if (S_ISLNK(st.st_mode))
        {
            links++;
            
            if(stat(fullpath, &st) == -1)
            {
                if (errno == ENOENT || errno == ENOTDIR)
                {
                    broken++;
                    if(verbose)
                    {
                        char target_link[4096];
                        int n = readlink(fullpath, target_link, sizeof(target_link) - 1);
    
                        if((n >= 0) && (n < sizeof(target_link) - 1))
                        {
                            target_link[n] = '\0';
    
                            printf("%s -> %s [broken]\n", fullpath, target_link);
                        }
                    }
                }
                else
                    perror(fullpath);
            }
        }

        else if (S_ISDIR(st.st_mode))
        {
            dirs++;
            walk(fullpath);
        } 
        else if (S_ISREG(st.st_mode))
            files++;           
    }
    closedir(dir);
    return;
}

int main(int argc, char *argv[])
{
    char *path;
    if (argc == 2)
    {
        path = argv[1];
    }
    else if(argc == 3 && (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--verbose") == 0))
    {
        verbose = 1;
        path = argv[2];
    }
    else
    {
        return 1;
    }

    struct stat st;

    if (stat(path, &st)== -1|| !S_ISDIR(st.st_mode))
        return 1;
    walk(path);
    printf("Symlinks: %d\n", links);
    printf("Broken symlinks: %d\n", broken);
    printf("Regular files: %d\n", files);
    printf("Directories: %d\n", dirs);

    return 0;
}




