#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))

ssize_t bulk_read(int fd, char *buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    do
    {
        c = TEMP_FAILURE_RETRY(read(fd, buf, count));
        if (c < 0)
            return c;
        if (c == 0)
            return len;  // EOF
        buf += c;
        len += c;
        count -= c;
    } while (count > 0);
    return len;
}

ssize_t bulk_write(int fd, char *buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    do
    {
        c = TEMP_FAILURE_RETRY(write(fd, buf, count));
        if (c < 0)
            return c;
        buf += c;
        len += c;
        count -= c;
    } while (count > 0);
    return len;
}

void show_stage2(const char *const path, const struct stat *const stat_buf)
{
    if (S_ISREG(stat_buf->st_mode))
    {
        int fd;
        if ((fd = open(path, O_RDONLY)) == -1)
            ERR("open");
        printf("Size of a file: %lu\n", stat_buf->st_size);
        ssize_t n;
        char buffer[2000];
        while ((n = bulk_read(fd, buffer, sizeof(buffer))) > 0)
        {
            if (bulk_write(STDOUT_FILENO, buffer, n) == -1)
                ERR("bulk_write");
        }
        if (n == -1)
            ERR("bulk_read");
        if (close(fd) == -1)
            ERR("close");
    }
    else if (S_ISDIR(stat_buf->st_mode))
    {
        DIR *dir;
        if ((dir = opendir(path)) == NULL)
            ERR("opendir");
        struct dirent *entry;
        errno = 0;
        while ((entry = readdir(dir)) != NULL)
        {
            printf("%s\n", entry->d_name);
            errno = 0;
        }
        if (errno != 0)
            ERR("readdir");
        if (closedir(dir) == -1)
            ERR("closedir");
    }
    else
        fprintf(stderr, "Other file\n");
}

void write_stage3(const char *const path)
{
    int fd;
    if ((fd = open(path, O_RDWR | O_APPEND)) == -1)
        ERR("open");
    ssize_t n;
    char buf[1024];
    while ((n = read(fd, buf, sizeof(buf))) > 0)
    {
        if (bulk_write(STDOUT_FILENO, buf, n) == -1)
            ERR("bulk_write");
    }
    if (n == -1)
        ERR("read");
    char input[1024];
    ssize_t k;
    while ((k = read(STDIN_FILENO, input, sizeof(input))) > 0)
    {
        if (k == 1 && input[0] == '\n')
            break;
        if (bulk_write(fd, input, n) == -1)
            ERR("bulk_write");
    }
    if (k == -1)
        ERR("read");
    if (close(fd) == -1)
        ERR("close");
}

void copy_stage4(const char *const path)
{
    char dest[1000];
    ssize_t n;
    if ((n = read(STDIN_FILENO, dest, sizeof(dest))) == -1)
        ERR("read");
    if (n == 0)
        exit(EXIT_FAILURE);
    dest[n] = '\0';
    dest[strcspn(dest, "\n")] = '\0';
    int fd1, fd2;
    if ((fd1 = open(path, O_RDONLY)) == -1)
        ERR("open");
    if ((fd2 = open(dest, O_WRONLY | O_CREAT | O_EXCL, 0666)) == -1)
        ERR("open");
    ssize_t bytes;
    char buffer[1024];
    while ((bytes = bulk_read(fd1, buffer, sizeof(buffer) - 1)) > 0)
    {
        if (bulk_write(fd2, buffer, bytes) == -1)
            ERR("bulk_write");
    }
    if (bytes == -1)
        ERR("bulk_read");
    if (close(fd1) == -1)
        ERR("close");
    if (close(fd2) == -1)
        ERR("close");
}

int interface_stage1()
{
    printf("1. show\n2. write\n3. copy\n4. exit\n");
    char choice[5];
    ssize_t k;
    if ((k = read(STDIN_FILENO, &choice, sizeof(choice) - 1)) == -1)
        ERR("read");
    if (k == 0)
        return 1;
    char c = choice[0];
    if (!(c == '1' || c == '2' || c == '3' || c == '4'))
    {
        fprintf(stderr, "Wrong number\n");
        return 1;
    }
    if (c == '4')
        return 0;
    char path[1000];
    ssize_t n;
    if ((n = read(STDIN_FILENO, path, sizeof(path) - 1)) == -1)
        ERR("read");
    if (n == 0)
        return 1;
    path[n] = '\0';
    path[strcspn(path, "\n")] = '\0';
    int fd;
    if ((fd = open(path, O_RDWR)) == -1)
        ERR("open");
    struct stat buf;
    if (fstat(fd, &buf) == -1)
        ERR("fstat");
    if (!S_ISREG(buf.st_mode))
    {
        fprintf(stderr, "Error. NOT a regular file\n");
        if (close(fd) == -1)
            ERR("close");
        return 1;
    }
    switch (c)
    {
        case '1':
            show_stage2(path, &buf);
            break;
        case '2':
            write_stage3(path);
            break;
        case '3':
            copy_stage4(path);
            break;
        default:
            return 1;
    }
    if (close(fd) == -1)
        ERR("close");
    return 0;
}

int main() { return interface_stage1(); }
