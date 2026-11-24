#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <poll.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))

int check_size(int fd)
{
    struct stat stats;
    if (fstat(fd, &stats) == -1)
        ERR("fstat");
    off_t size = stats.st_size;
    if (!S_ISREG(stats.st_mode) || size != 30 * 18)
    {
        fprintf(stderr, "Broken register\n");
        return 28;
    }
    return 0;
}

int main(int argc, char **argv)
{
    // ===== POCZATEK PART 4 (5 pkt): zegar uruchamiany od startu programu =====
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
        ERR("clock_gettime");
    int64_t deadline = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + 5000;
    // ===== PART 1 (6 pkt): otwarcie i wygenerowanie 30 rekordow =====
    bool reset = false;
    const char *path = NULL;
    if (argc == 2)
    {
        path = argv[1];
    }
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
        int num;
        char name[9];
        int exp;
        char buffer[19];
        for (int i = 0; i < 30; i++)
        {
            num = i;
            for (int j = 0; j < 8; j++)
            {
                name[j] = 'a' + rand() % ('z' - 'a' + 1);
            }
            name[8] = '\0';
            exp = rand() % (999 - 0 + 1);
            int n = snprintf(buffer, sizeof(buffer), "%02d|%s|%03d|N\n", num, name, exp);
            if (n != 18)
            {
                fprintf(stderr, "Invalid record length\n");
                return EXIT_FAILURE;
            }
            ssize_t bytes = write(fd, buffer, 18);
            if (bytes == -1)
                ERR("write");
            if (bytes != 18)
            {
                fprintf(stderr, "Incomplete write\n");
                return EXIT_FAILURE;
            }
        }
    }
    // ===== KONIEC PART 1 / POCZATEK PART 2 (7 pkt) =====
    // Weryfikacja przez fstat(), komendy P/S/T/Q przez read/write/lseek.
    int result = check_size(fd);
    if (result != 0)
    {
        if (close(fd) == -1)
            ERR("close");
        return result;
    }
    // ===== POCZATEK PART 3 (6 pkt): poll + mmap + komenda M =====
    // W PART 2 NIE BYLO: mmap(), msync(), munmap() ani poll().
    char *map = mmap(NULL, 30 * 18, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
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
    while (!quit)
    {
        // ===== PART 4: obliczanie czasu pozostalego do deadline =====
        // EINTR i niepelna linia nie resetuja limitu.
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
            ERR("clock_gettime");
        int64_t now = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        int64_t remaining_ms = deadline - now;
        if (remaining_ms <= 0)
        {
            printf("Training has ended\n");
            break;
        }
        // PART 3: poll() sprawdza gotowosc. PART 4: timeout != -1.
        pfd.revents = 0;
        int ready = poll(&pfd, 1, (int)remaining_ms);
        if (ready == 0)
        {
            printf("Training has ended\n");
            break;
        }
        if (ready == -1)
        {
            if (errno == EINTR)
                continue;
            ERR("poll");
        }
        if (pfd.revents & (POLLERR | POLLNVAL))
        {
            fprintf(stderr, "Input error\n");
            break;
        }
        if (!(pfd.revents & (POLLIN | POLLHUP)))
            continue;
        ssize_t bytes = read(STDIN_FILENO, input, sizeof(input));
        if (bytes == -1)
        {
            if (errno == EINTR)
                continue;
            ERR("read");
        }
        if (bytes == 0)
            break;
        for (ssize_t i = 0; i < bytes; i++)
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
                printf("Bad command\n");
                used = 0;
                too_long = false;
                continue;
            }
            if (used > 0 && line[used - 1] == '\r')
                used--;
            line[used] = '\0';
            used = 0;
            int id, amount;
            char extra, status;
            bool valid_command = false;
            // PART 2: komendy P, S, T i Q (lseek + read/write, bez mmap).
            if (strcmp(line, "Q") == 0)
            {
                quit = true;
                break;
            }
            if (strcmp(line, "P") == 0)
            {
                if (lseek(fd, 0, SEEK_SET) == (off_t)-1)
                    ERR("lseek");
                char buffer[128];
                size_t remaining = 30 * 18;
                while (remaining > 0)
                {
                    size_t need = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
                    ssize_t n = read(fd, buffer, need);
                    if (n == -1)
                    {
                        if (errno == EINTR)
                            continue;
                        ERR("read");
                    }
                    if (n == 0)
                    {
                        fprintf(stderr, "Broken register\n");
                        return 28;
                    }
                    size_t written = 0;
                    while (written < (size_t)n)
                    {
                        ssize_t w = write(STDOUT_FILENO, buffer + written, (size_t)n - written);
                        if (w == -1)
                        {
                            if (errno == EINTR)
                                continue;
                            ERR("write");
                        }
                        if (w == 0)
                            ERR("write");
                        written += (size_t)w;
                    }
                    remaining -= (size_t)n;
                }
                valid_command = true;
            }
            else if (sscanf(line, "S %d %c", &id, &extra) == 1)
            {
                if (id < 0 || id >= 30)
                    printf("Bad command\n");
                else
                {
                    if (lseek(fd, (off_t)id * 18, SEEK_SET) == (off_t)-1)
                        ERR("lseek");
                    char buffer[18];
                    size_t received = 0;
                    while (received < sizeof(buffer))
                    {
                        ssize_t n = read(fd, buffer + received, sizeof(buffer) - received);
                        if (n == -1)
                        {
                            if (errno == EINTR)
                                continue;
                            ERR("read");
                        }
                        if (n == 0)
                        {
                            fprintf(stderr, "Broken register\n");
                            return 28;
                        }
                        received += (size_t)n;
                    }
                    size_t written = 0;
                    while (written < sizeof(buffer))
                    {
                        ssize_t w = write(STDOUT_FILENO, buffer + written, sizeof(buffer) - written);
                        if (w == -1)
                        {
                            if (errno == EINTR)
                                continue;
                            ERR("write");
                        }
                        if (w == 0)
                            ERR("write");
                        written += (size_t)w;
                    }
                    valid_command = true;
                }
            }
            else if (sscanf(line, "T %d %d %c", &id, &amount, &extra) == 2)
            {
                if (id < 0 || id >= 30 || amount <= 0)
                    printf("Cannot train\n");
                else
                {
                    if (lseek(fd, (off_t)id * 18, SEEK_SET) == (off_t)-1)
                        ERR("lseek");
                    char buffer[18];
                    size_t received = 0;
                    while (received < sizeof(buffer))
                    {
                        ssize_t n = read(fd, buffer + received, sizeof(buffer) - received);
                        if (n == -1)
                        {
                            if (errno == EINTR)
                                continue;
                            ERR("read");
                        }
                        if (n == 0)
                        {
                            fprintf(stderr, "Broken register\n");
                            return 28;
                        }
                        received += (size_t)n;
                    }
                    int exp = (buffer[12] - '0') * 100 + (buffer[13] - '0') * 10 + (buffer[14] - '0');
                    if (amount > 999 - exp)
                        printf("Cannot train\n");
                    else
                    {
                        exp += amount;
                        char digits[4];
                        if (snprintf(digits, sizeof(digits), "%03d", exp) != 3)
                            ERR("snprintf");
                        if (lseek(fd, (off_t)id * 18 + 12, SEEK_SET) == (off_t)-1)
                            ERR("lseek");
                        size_t written = 0;
                        while (written < 3)
                        {
                            ssize_t w = write(fd, digits + written, 3 - written);
                            if (w == -1)
                            {
                                if (errno == EINTR)
                                    continue;
                                ERR("write");
                            }
                            if (w == 0)
                                ERR("write");
                            written += (size_t)w;
                        }
                        printf("Trained\n");
                        valid_command = true;
                    }
                }
            }
            // PART 3: nowa komenda M, status przez mmap + msync.
            else if (sscanf(line, "M %d %c %c", &id, &status, &extra) == 2)
            {
                if (id < 0 || id >= 30 || (status != 'N' && status != 'T' && status != 'G'))
                    printf("Cannot mark\n");
                else
                {
                    map[id * 18 + 16] = status;
                    if (msync(map, 30 * 18, MS_SYNC) == -1)
                        ERR("msync");
                    printf("Marked\n");
                    valid_command = true;
                }
            }
            else
                printf("Bad command\n");
            fflush(stdout);
            // ===== PART 4: poprawna pelna komenda odnawia limit 5 sekund =====
            if (valid_command)
            {
                if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
                    ERR("clock_gettime");
                deadline = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + 5000;
            }
        }
    }
    // ===== KONIEC PART 3: zwolnienie odwzorowania =====
    if (munmap(map, 30 * 18) == -1)
        ERR("munmap");
    // ===== KONIEC PART 4 / PROGRAMU =====
    if (close(fd) == -1)
        ERR("close");
    return EXIT_SUCCESS;
}
