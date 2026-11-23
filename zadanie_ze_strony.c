#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))

ssize_t bulk_read(int fd, char* buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    while (count > 0)
    {
        c = read(fd, buf, count);
        if (c == -1)
        {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (c == 0)
            return len;
        buf += c;
        len += c;
        count -= c;
    }
    return len;
}

ssize_t bulk_write(int fd, const char* buf, size_t count)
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

void usage(char* pname)
{
    fprintf(stderr, "USAGE:%s recpie tower1 [tower2 ... tower5]\n", pname);
    exit(EXIT_FAILURE);
}

// ETAP 1: Tworzenie i inicjalizacja pliku (open, lseek, memset, bulk_write).
// Otwieranie i weryfikacja FIFO (open, fstat, S_ISFIFO), odczyt (read) i wypisywanie danych (bulk_write).
void part1(char* recipe, char* tower)
{
    int fd1;
    off_t pos;
    if ((fd1 = open(recipe, O_RDWR | O_CREAT | O_EXCL, 0666)) == -1)
    {
        if (errno == EEXIST)
        {
            if ((fd1 = open(recipe, O_RDWR)) == -1)
                ERR("open");
            if ((pos = lseek(fd1, 0, SEEK_END)) == -1)
                ERR("lseek");
            if (pos != 2048)
            {
                fprintf(stderr, "Ta ksiega to nie przepis!\n");
                exit(EXIT_FAILURE);
            }
        }
        else
            ERR("open");
    }
    else
    {
        char line[64];
        memset(line, ' ', 63);
        line[63] = '\n';
        for (int i = 0; i < 32; i++)
        {
            if (bulk_write(fd1, line, sizeof(line)) < 0)
                ERR("bulk_write");
        }
    }
    if (close(fd1) == -1)
        ERR("close");
    int fd2;
    if ((fd2 = open(tower, O_RDONLY)) == -1)
    {
        if (errno == ENOENT)
        {
            fprintf(stderr, "Nie ma babci na wieży %s\n", tower);
            exit(EXIT_FAILURE);
        }
        else
            ERR("open");
    }
    struct stat buf;
    if (fstat(fd2, &buf) == -1)
        ERR("fstat");
    if (!S_ISFIFO(buf.st_mode))
    {
        fprintf(stderr, "Nie ma babci na wieży %s\n", tower);
        exit(EXIT_FAILURE);
    }
    char buffer[1024];
    ssize_t bytes;
    while ((bytes = read(fd2, buffer, sizeof(buffer))) > 0)
    {
        if (bulk_write(STDOUT_FILENO, buffer, bytes) == -1)
            ERR("bulk_write");
    }
    if (bytes == -1)
        ERR("read");
    if (close(fd2) == -1)
        ERR("close");
}

// process_message(): Sprawdzenie formatu NN:treść i poprawności numeru kroku.
// Przygotowanie 64-bajtowej linii (memset, memcpy) i zapis przez lseek() + bulk_write().
void process_message(int fd, char* msg)
{
    if (strlen(msg) < 3 || (!isdigit(msg[0]) || !isdigit(msg[1])) || msg[2] != ':')
    {
        fprintf(stderr, "Babcia się zagadała: %s\n", msg);
        return;
    }
    int num = (msg[0] - '0') * 10 + (msg[1] - '0');
    if (num < 0 || num > 31)
    {
        fprintf(stderr, "Babcia się zagadała: %s\n", msg);
        return;
    }
    char* text = msg + 3;
    char line[64];
    memset(line, ' ', 63);
    line[63] = '\n';
    size_t len = strlen(text);
    if (len > 63)
        len = 63;
    memcpy(line, text, len);
    if (lseek(fd, num * 64, SEEK_SET) == -1)
        ERR("lseek");
    if (bulk_write(fd, line, sizeof(line)) == -1)
        ERR("bulk_write");
    printf("Krok %02d zapisany\n", num);
}

// ETAP 2: Składanie pełnych wiadomości z fragmentów read() aż do '\n'.
// Walidacja wiadomości i zapis kroków w odpowiednich liniach pliku.
void part2(char* recipe, char* tower)
{
    int fd1;
    off_t pos;
    if ((fd1 = open(recipe, O_RDWR | O_CREAT | O_EXCL, 0666)) == -1)
    {
        if (errno == EEXIST)
        {
            if ((fd1 = open(recipe, O_RDWR)) == -1)
                ERR("open");
            if ((pos = lseek(fd1, 0, SEEK_END)) == -1)
                ERR("lseek");
            if (pos != 2048)
            {
                fprintf(stderr, "Ta ksiega to nie przepis!\n");
                exit(EXIT_FAILURE);
            }
        }
        else
            ERR("open");
    }
    else
    {
        char line[64];
        memset(line, ' ', 63);
        line[63] = '\n';
        for (int i = 0; i < 32; i++)
        {
            if (bulk_write(fd1, line, sizeof(line)) < 0)
                ERR("bulk_write");
        }
    }
    int fd2;
    if ((fd2 = open(tower, O_RDONLY)) == -1)
    {
        if (errno == ENOENT)
        {
            fprintf(stderr, "Nie ma babci na wieży %s\n", tower);
            exit(EXIT_FAILURE);
        }
        else
            ERR("open");
    }
    struct stat buf;
    if (fstat(fd2, &buf) == -1)
        ERR("fstat");
    if (!S_ISFIFO(buf.st_mode))
    {
        fprintf(stderr, "Nie ma babci na wieży %s\n", tower);
        exit(EXIT_FAILURE);
    }
    char buffer[1024];
    char message[1024];
    ssize_t bytes;
    size_t len = 0;
    int too_long = 0;
    while ((bytes = read(fd2, buffer, sizeof(buffer))) > 0)
    {
        for (ssize_t i = 0; i < bytes; i++)
        {
            if (buffer[i] != '\n')
            {
                if (len < sizeof(message) - 1)
                    message[len++] = buffer[i];
                else
                    too_long = 1;
            }
            else
            {
                message[len] = '\0';
                if (too_long)
                    fprintf(stderr, "Babcia się zagadała: za długa wiadomość\n");
                else
                    process_message(fd1, message);
                len = 0;
                too_long = 0;
            }
        }
    }
    if (bytes == -1)
        ERR("read");
    if (close(fd1) == -1)
        ERR("close");
    if (close(fd2) == -1)
        ERR("close");
}

// ETAP 4: Mapowanie pliku przez mmap(), wyszukiwanie (memcmp) i zamiana tekstu (memcpy).
// Wypisywanie niepustych linii, liczenie brakujących kroków oraz msync() i munmap().
void part4(int recipe_fd)
{
    char* buf = mmap(NULL, 2048, PROT_READ, MAP_SHARED, recipe_fd, 0);
    if (buf == MAP_FAILED)
        ERR("mmap");
    char* template = "raw~berries";
    int count = 0;
    for (int i = 0; i <= 2048 - 11; i++)
    {
        if (memcmp(buf + i, template, 11) == 0)
        {
            memcpy(buf + i, "raspberries", 11);
            count++;
        }
    }
    printf("Brudy księżniczki Joanny wyczyszczone: %d\n", count);
    int missing = 0;
    for (int i = 0; i < 32; i++)
    {
        char* line = buf + i * 64;
        int len = 63;
        while (len > 0 && line[len - 1] == ' ')
            len--;
        if (len == 0)
        {
            missing++;
            continue;
        }
        printf("%02d:%.*s\n", i, len, line);
    }
    printf("Brakuje %d kroków, tort sie zapadnie!\n", missing);
    if (msync(buf, 2048, MS_SYNC) == -1)
        ERR("msync");

    if (munmap(buf, 2048) == -1)
        ERR("munmap");
}

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 7)
        usage(argv[0]);
    // part1(argv[0], argv[1]);
    // part2(argv[0], argv[1]);

    // ETAP 3: Obsługa wielu FIFO jednocześnie za pomocą poll() i osobnych buforów wiadomości.
    // Obsługa POLLIN, POLLHUP, timeoutu oraz zamykanie deskryptorów po EOF.
    int fd1;
    off_t pos;
    if ((fd1 = open(argv[1], O_RDWR | O_CREAT | O_EXCL, 0666)) == -1)
    {
        if (errno == EEXIST)
        {
            if ((fd1 = open(argv[1], O_RDWR)) == -1)
                ERR("open");
            if ((pos = lseek(fd1, 0, SEEK_END)) == -1)
                ERR("lseek");
            if (pos != 2048)
            {
                fprintf(stderr, "Ta ksiega to nie przepis!\n");
                exit(EXIT_FAILURE);
            }
        }
        else
            ERR("open");
    }
    else
    {
        char line[64];
        memset(line, ' ', 63);
        line[63] = '\n';
        for (int i = 0; i < 32; i++)
        {
            if (bulk_write(fd1, line, sizeof(line)) < 0)
                ERR("bulk_write");
        }
    }
    struct pollfd fds[5];
    int count = argc - 2;
    for (int i = 0; i < count; i++)
    {
        if ((fds[i].fd = open(argv[i + 2], O_RDONLY | O_NONBLOCK)) == -1)
        {
            if (errno == ENOENT)
            {
                fprintf(stderr, "Nie ma babci na wieży %s\n", argv[i + 2]);
                exit(EXIT_FAILURE);
            }
            else
                ERR("open");
        }
        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }
    struct stat buf;
    for (int i = 0; i < 5; i++)
    {
        if (fstat(fds[i].fd, &buf) == -1)
            ERR("fstat");
        if (!S_ISFIFO(buf.st_mode))
        {
            fprintf(stderr, "Nie ma babci na wieży %s\n", argv[i]);
            exit(EXIT_FAILURE);
        }
    }
    char buffer[1024];
    char message[5][1024];
    ssize_t bytes;
    size_t len[5] = {0};
    int too_long[5] = {0};
    int active = count;
    int result;
    while (active > 0)
    {
        if ((result = poll(fds, count, 3000)) == -1)
        {
            if (errno == EINTR)
                continue;
            ERR("poll");
        }
        if (result == 0)
        {
            printf("Babcie dolewają herbatki...\n");
            continue;
        }
        for (int j = 0; j < count; j++)
        {
            if (fds[j].fd == -1)
                continue;
            if (fds[j].revents & (POLLERR | POLLNVAL))
                ERR("poll");
            if (fds[j].revents & (POLLIN | POLLHUP))
            {
                if ((bytes = read(fds[j].fd, buffer, sizeof(buffer))) == -1)
                {
                    if (errno == EINTR || errno == EAGAIN)
                        continue;
                    ERR("read");
                }
                if (bytes == 0)
                {
                    if (close(fds[j].fd) == -1)
                        ERR("close");
                    fds[j].fd = -1;
                    active--;
                    printf("Babcia z wieży %s skończyła dyktować\n", argv[j + 2]);
                    continue;
                }
                for (ssize_t i = 0; i < bytes; i++)
                {
                    if (buffer[i] != '\n')
                    {
                        if (len[j] < sizeof(message[j]) - 1)
                            message[j][len[j]++] = buffer[i];
                        else
                            too_long[j] = 1;
                    }
                    else
                    {
                        message[j][len[j]] = '\0';
                        if (too_long[j])
                            fprintf(stderr, "Babcia się zagadała: za długa wiadomość\n");
                        else
                            process_message(fd1, message[j]);
                        len[j] = 0;
                        too_long[j] = 0;
                    }
                }
            }
        }
    }
    if (close(fd1) == -1)
        ERR("close");
    return EXIT_SUCCESS;
}
