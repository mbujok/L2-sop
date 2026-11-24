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
#include <time.h>
#include <unistd.h>
#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))
#define COUNT 30
#define RECORD_SIZE 18
#define FILE_SIZE (COUNT * RECORD_SIZE)
#define TIMEOUT_MS 5000
/*
 * SZKIELET TRENINGOWY, NIE OFICJALNE POLECENIE Z LABU.
 * Przykladowe komendy P, M, Q i rekordy 18 B pochodza z naszej symulacji.
 * Tu wszystkie etapy sa w main(), a ich fragmenty sa podpisane.
 * W notatkach prowadzacego pewne sa mechanizmy open, write, read, fstat,
 * poll, mmap, msync, munmap oraz timeout poll; komendy moga byc inne.
 */
int main(int argc, char **argv)
{
    // ===== PART 1: argc, open, O_CREAT, O_EXCL, O_TRUNC, errno, rand, write =====
    bool reset = false;
    const char *path = NULL;
    if (argc == 2)
        path = argv[1];
    else if (argc == 3 && strcmp(argv[1], "-r") == 0)
    {
        reset = true;
        path = argv[2];
    }
    else
    {
        fprintf(stderr, "Usage: %s [-r] FILE\n", argv[0]);
        return EXIT_FAILURE;
    }
    int fd;
    bool generate = reset;
    if (reset)
    {
        if ((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666)) == -1)
            ERR("open");
    }
    else
    {
        if ((fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0666)) == -1)
        {
            if (errno == EEXIST)
            {
                if ((fd = open(path, O_RDWR)) == -1)
                    ERR("open");
            }
            else
                ERR("open");
        }
        else
            generate = true;
    }
    if (generate)
    {
        srand((unsigned)time(NULL));
        for (int i = 0; i < COUNT; i++)
        {
            char name[9];
            char buffer[RECORD_SIZE + 1];
            for (int j = 0; j < 8; j++)
                name[j] = 'a' + rand() % ('z' - 'a' + 1);
            name[8] = '\0';
            int exp = rand() % 1000;
            int n = snprintf(buffer, sizeof(buffer), "%02d|%s|%03d|N\n", i, name, exp);
            if (n != RECORD_SIZE)
            {
                fprintf(stderr, "Invalid record size\n");
                return EXIT_FAILURE;
            }
            size_t done = 0;
            while (done < RECORD_SIZE)
            {
                ssize_t w = write(fd, buffer + done, RECORD_SIZE - done);
                if (w == -1)
                {
                    if (errno == EINTR)
                        continue;
                    ERR("write");
                }
                if (w == 0)
                {
                    fprintf(stderr, "Zero write\n");
                    return EXIT_FAILURE;
                }
                done += (size_t)w;
            }
        }
    }
    // ===== PART 2: fstat, st_size, read/write/lseek na pliku =====
    struct stat st;
    if (fstat(fd, &st) == -1)
        ERR("fstat");
    if (!S_ISREG(st.st_mode) || st.st_size != FILE_SIZE)
    {
        fprintf(stderr, "Broken register\n");
        if (close(fd) == -1)
            ERR("close");
        return 28;
    }
    // W symulacji PART 2 obsluguje polecenia, np. P (czytanie calego pliku).
    // W rzeczywistym arkuszu dopasuj komendy i format danych do polecenia.
    // ===== PART 3: mmap, msync, munmap, poll przed read(STDIN_FILENO) =====
    char *map = mmap(NULL, FILE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED)
        ERR("mmap");
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;
    char input[256];
    char line[128];
    size_t used = 0;
    bool too_long = false;
    bool quit = false;
    // ===== PART 4: deadline; ostatni argument poll to pozostale milisekundy =====
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
        ERR("clock_gettime");
    long long deadline = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + TIMEOUT_MS;
    while (!quit)
    {
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
            ERR("clock_gettime");
        long long now = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        long long remaining = deadline - now;
        if (remaining <= 0)
        {
            puts("Timeout");
            break;
        }
        pfd.revents = 0;
        int ready = poll(&pfd, 1, (int)remaining);
        if (ready == -1)
        {
            if (errno == EINTR)
                continue; // nie resetuj timeoutu
            ERR("poll");
        }
        if (ready == 0)
        {
            puts("Timeout");
            break;
        }
        if (pfd.revents & (POLLERR | POLLNVAL))
        {
            fprintf(stderr, "poll input error\n");
            break;
        }
        if (!(pfd.revents & (POLLIN | POLLHUP)))
            continue;
        ssize_t n = read(STDIN_FILENO, input, sizeof(input));
        if (n == -1)
        {
            if (errno == EINTR)
                continue;
            ERR("read");
        }
        if (n == 0)
            break;
        for (ssize_t i = 0; i < n; i++)
        {
            if (input[i] != '\n')
            {
                if (!too_long)
                {
                    if (used < sizeof(line) - 1)
                        line[used++] = input[i];
                    else
                        too_long = true;
                }
                continue;
            }
            if (too_long)
            {
                fprintf(stderr, "Bad command\n");
                used = 0;
                too_long = false;
                continue;
            }
            if (used > 0 && line[used - 1] == '\r')
                used--;
            line[used] = '\0';
            used = 0;
            bool valid = false;
            // ===== PRZYKLADOWE KOMENDY, NIE Z NOTATEK PROWADZACEGO =====
            if (strcmp(line, "Q") == 0)
            {
                quit = true;
                valid = true;
            }
            else if (strcmp(line, "P") == 0)
            {
                // PART 2: lseek + read z pliku i write na stdout.
                if (lseek(fd, 0, SEEK_SET) == (off_t)-1)
                    ERR("lseek");
                size_t left = FILE_SIZE;
                while (left > 0)
                {
                    char buf[256];
                    size_t need = left < sizeof(buf) ? left : sizeof(buf);
                    ssize_t r = read(fd, buf, need);
                    if (r == -1)
                    {
                        if (errno == EINTR)
                            continue;
                        ERR("read file");
                    }
                    if (r == 0)
                    {
                        fprintf(stderr, "Unexpected EOF\n");
                        return 28;
                    }
                    size_t done = 0;
                    while (done < (size_t)r)
                    {
                        ssize_t w = write(STDOUT_FILENO, buf + done, (size_t)r - done);
                        if (w == -1)
                        {
                            if (errno == EINTR)
                                continue;
                            ERR("write stdout");
                        }
                        if (w == 0)
                            ERR("write stdout");
                        done += (size_t)w;
                    }
                    left -= (size_t)r;
                }
                valid = true;
            }
            else
            {
                int id;
                char status, extra;
                if (sscanf(line, "M %d %c %c", &id, &status, &extra) == 2 &&
                    id >= 0 && id < COUNT &&
                    (status == 'N' || status == 'T' || status == 'G'))
                {
                    // PART 3: status to 17. bajt rekordu, offset 16 (od zera).
                    map[id * RECORD_SIZE + 16] = status;
                    if (msync(map, FILE_SIZE, MS_SYNC) == -1)
                        ERR("msync");
                    puts("Marked");
                    valid = true;
                }
                else
                    puts("Bad command");
            }
            // ===== PART 4: tylko poprawna kompletna komenda odnawia deadline =====
            if (valid)
            {
                if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
                    ERR("clock_gettime");
                deadline = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + TIMEOUT_MS;
            }
            if (quit)
                break;
        }
    }
    // ===== SPRZATANIE: mmap, fd =====
    if (munmap(map, FILE_SIZE) == -1)
        ERR("munmap");
    if (close(fd) == -1)
        ERR("close");
    return EXIT_SUCCESS;
}
