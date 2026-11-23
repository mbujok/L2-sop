#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))
#ifndef BATCH_BYTES
#define BATCH_BYTES 128
#endif

#ifndef MAX_FIFOS
#define MAX_FIFOS 16
#endif

static void usage(const char *name)
{
    fprintf(stderr, "Usage: %s <smbox_file> [fifo...]\n", name);
    exit(EXIT_FAILURE);
}

void set_stdin_nonblock()
{
    int flags;
    if ((flags = fcntl(STDIN_FILENO, F_GETFL)) == -1)
        ERR("fcntl");
    flags |= O_NONBLOCK;
    if (fcntl(STDIN_FILENO, F_SETFL, flags) == -1)
        ERR("fcntl");
}

ssize_t bulk_write(int fd, const char *buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    while (count > 0)
    {
        c = write(fd, buf, count);
        if (c == -1)
        {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (c == 0)
        {
            errno = EIO;
            return -1;
        }
        buf += c;
        len += c;
        count -= c;
    }
    return len;
}

void command_d(char *file)
{
    int fd;
    if ((fd = open(file, O_RDONLY)) == -1)
        ERR("open");
    struct stat stats;
    if (fstat(fd, &stats) == -1)
        ERR("fstat");
    ssize_t size = stats.st_size;
    if (size == 0)
    {
        if (close(fd) == -1)
            ERR("close");
        return;
    }
    char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map == MAP_FAILED)
        ERR("mmap");
    if (bulk_write(STDOUT_FILENO, map, size) == -1)
        ERR("bulk_write");
    if (munmap(map, size) == -1)
        ERR("munmap");
    if (close(fd) == -1)
        ERR("close");
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        usage(argv[0]);
    // part 1
    set_stdin_nonblock();
    ssize_t bytes;
    char buf[BATCH_BYTES];
    int num = 0;
    while (1)
    {
        bytes = read(STDIN_FILENO, buf, BATCH_BYTES);
        if (bytes == -1)
        {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                poll(NULL, 0, 100);
                continue;
            }
            if (errno == EINTR)
                continue;
            ERR("read");
        }
        else if (bytes == 0)
            break;
        else if (bytes > 0)
        {
            for (int i = 0; i < bytes; i++)
            {
                char command = buf[i];
                if (command == '\n')
                    continue;
                switch (command)
                {
                    case 'w':
                        if (num > 0)
                            num--;
                        printf("Selected message: %d\n", num);
                        break;
                    case 's':
                        num++;
                        printf("Selected message: %d\n", num);
                        break;
                    case 'd':
                        printf("Dumping the file...\n");
                        fflush(stdout);
                        command_d(argv[1]);
                        break;
                    case 'h':
                        printf("Printing headers...\n");
                        break;
                    case 'm':
                        printf("Printing message %d\n", num);
                        break;
                    case 'q':
                        return EXIT_SUCCESS;
                    default:
                        printf("Invalid input\n");
                        break;
                }
            }
        }
    }
    return EXIT_SUCCESS;
}
