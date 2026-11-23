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

typedef struct
{
    char *header;
    char *message;
} Message;

Message *messages = NULL;
size_t message_count = 0;

char *mapped_file = NULL;
size_t mapped_size = 0;

void parse(char *file)
{
    int fd;
    if ((fd = open(file, O_RDONLY)) == -1)
        ERR("open");

    struct stat stats;
    if (fstat(fd, &stats) == -1)
        ERR("fstat");

    if (stats.st_size < 0)
        ERR("file size");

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

    mapped_file = map;
    mapped_size = size;

    ssize_t pos = 0;

    while (pos < size)
    {
        // Sprawdzamy, czy są dwa bajty z długościami
        if (size - pos < 2)
        {
            fprintf(stderr, "Invalid file\n");
            exit(EXIT_FAILURE);
        }

        // Odczytujemy długości nagłówka i treści
        unsigned char header_len = (unsigned char)map[pos];
        unsigned char message_len = (unsigned char)map[pos + 1];

        // Sprawdzamy długości
        if (header_len < 2 || message_len < 2 || (ssize_t)header_len + message_len > size - pos - 2)
        {
            fprintf(stderr, "Invalid file\n");
            exit(EXIT_FAILURE);
        }

        // Wyznaczamy wskaźniki na nagłówek i treść
        char *header = map + pos + 2;
        char *message = header + header_len;

        // Sprawdzamy zakończenia napisów
        if (header[header_len - 1] != '\0' || message[message_len - 1] != '\0' || strlen(header) != header_len - 1 ||
            strlen(message) != message_len - 1)
        {
            fprintf(stderr, "Invalid file\n");
            exit(EXIT_FAILURE);
        }

        // Powiększamy tablicę wiadomości
        Message *tmp = realloc(messages, (message_count + 1) * sizeof(Message));
        if (tmp == NULL)
            ERR("realloc");

        messages = tmp;

        // Zapamiętujemy nagłówek i treść
        messages[message_count].header = header;
        messages[message_count].message = message;
        message_count++;

        // Przechodzimy do kolejnej wiadomości
        pos += 2 + header_len + message_len;
    }

    if (close(fd) == -1)
        ERR("close");
}

void command_m(int num)
{
    if ((size_t)num >= message_count)
        return;

    struct iovec iov[4];

    iov[0].iov_base = messages[num].header;
    iov[0].iov_len = strlen(messages[num].header);

    iov[1].iov_base = "\n";
    iov[1].iov_len = 1;  // bo maja byc 2 linie

    iov[2].iov_base = messages[num].message;
    iov[2].iov_len = strlen(messages[num].message);

    iov[3].iov_base = "\n";
    iov[3].iov_len = 1;

    if (writev(STDOUT_FILENO, iov, 4) == -1)
        ERR("writev");
}

void command_h(int num)
{
    for (size_t j = 0; j < message_count; j++)
    {
        struct iovec iov[3];
        int count = 0;

        if (j == (size_t)num)
        {
            iov[count].iov_base = "-> ";
            iov[count].iov_len = 3;
            count++;
        }

        iov[count].iov_base = messages[j].header;
        iov[count].iov_len = strlen(messages[j].header);
        count++;

        iov[count].iov_base = "\n";
        iov[count].iov_len = 1;
        count++;

        if (writev(STDOUT_FILENO, iov, count) == -1)
            ERR("writev");
    }
}

void cleanup()
{
    if (mapped_file != NULL)
    {
        if (munmap(mapped_file, mapped_size) == -1)
            ERR("munmap");
    }
    free(messages);
}

int handle_commands(const char *buf, ssize_t bytes, int *num, char *file)
{
    for (ssize_t i = 0; i < bytes; i++)
    {
        char command = buf[i];

        if (command == '\n')
            continue;

        switch (command)
        {
            case 'w':
                if (*num > 0)
                    (*num)--;
                if (fflush(stdout) == EOF)
                    ERR("fflush");
                command_h(*num);
                break;

            case 's':
                if ((size_t)*num + 1 < message_count)
                    (*num)++;
                if (fflush(stdout) == EOF)
                    ERR("fflush");
                command_h(*num);
                break;

            case 'h':
                if (fflush(stdout) == EOF)
                    ERR("fflush");
                command_h(*num);
                break;

            case 'm':
                if (fflush(stdout) == EOF)
                    ERR("fflush");
                command_m(*num);
                break;

            case 'd':
                printf("Dumping the file...\n");
                if (fflush(stdout) == EOF)
                    ERR("fflush");
                command_d(file);
                break;

            case 'q':
                return 0;

            default:
                printf("Invalid input\n");
                break;
        }
    }
    return 1;
}

// PART 4 - Obsługujemy komendy ze standardowego wejścia i wielu FIFO za pomocą poll().
// Odczytujemy komendy przez read(), obsługujemy POLLHUP i ponownie otwieramy FIFO.
int main(int argc, char *argv[])
{
    if (argc < 2 || argc > 2 + MAX_FIFOS)
        usage(argv[0]);
    set_stdin_nonblock();
    parse(argv[1]);

    struct pollfd fds[MAX_FIFOS + 1];
    nfds_t nfds = argc - 1;

    // Standardowe wejście
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;
    fds[0].revents = 0;

    // Otwieranie wszystkich FIFO
    for (int i = 1; i < argc - 1; i++)
    {
        if ((fds[i].fd = open(argv[i + 1], O_RDONLY | O_NONBLOCK)) == -1)
            ERR("open");

        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }

    char buf[BATCH_BYTES];
    int num = 0;
    int running = 1;

    while (running)
    {
        // Czekamy na dane z dowolnego wejścia
        if (poll(fds, nfds, -1) == -1)
        {
            if (errno == EINTR)
                continue;
            ERR("poll");
        }

        int reopened = 0;

        // Sprawdzamy wszystkie deskryptory
        for (nfds_t i = 0; i < nfds; i++)
        {
            if (fds[i].revents & (POLLERR | POLLNVAL))
            {
                fprintf(stderr, "Input descriptor error\n");
                exit(EXIT_FAILURE);
            }

            if (fds[i].revents & (POLLIN | POLLHUP))
            {
                while (1)
                {
                    ssize_t bytes = read(fds[i].fd, buf, BATCH_BYTES);

                    if (bytes > 0)
                    {
                        running = handle_commands(buf, bytes, &num, argv[1]);
                        if (!running)
                            break;
                    }
                    else if (bytes == 0)
                    {
                        // Zamknięto standardowe wejście
                        if (i == 0)
                            fds[i].fd = -1;
                        break;
                    }
                    else
                    {
                        if (errno == EINTR)
                            continue;

                        if (errno == EAGAIN || errno == EWOULDBLOCK)
                            break;

                        ERR("read");
                    }
                }
            }

            if (!running)
                break;

            // Ponowne otwarcie FIFO po rozłączeniu nadawcy
            if (i > 0 && (fds[i].revents & POLLHUP))
            {
                if (close(fds[i].fd) == -1)
                    ERR("close");

                if ((fds[i].fd = open(argv[i + 1], O_RDONLY | O_NONBLOCK)) == -1)
                    ERR("open");

                reopened = 1;
            }
        }

        // Bez FIFO koniec stdin kończy program
        if (nfds == 1 && fds[0].fd == -1)
            running = 0;

        // Zapobiega ciągłej pętli POLLHUP, gdy brak nadawcy
        if (reopened && running)
            poll(NULL, 0, 100);
    }

    // Zamykanie FIFO
    for (nfds_t i = 1; i < nfds; i++)
    {
        if (close(fds[i].fd) == -1)
            ERR("close");
    }

    cleanup();
    return EXIT_SUCCESS;
}
