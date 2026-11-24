#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))

void usage(char* pname)
{
    fprintf(stderr, "USAGE:%s path_1 path_2\n", pname);
    exit(EXIT_FAILURE);
}

// zakladamy ze read wczyta wszystkie bajty podczas jednego wywolania
void create_a_copy1(char* path_1, char* path_2)
{
    const int source = open(path_1, O_RDONLY);
    if (source == -1)
        ERR("open");
    const int destination = open(path_2, O_WRONLY | O_CREAT | O_EXCL, 0777);
    if (destination == -1)
        ERR("open");
    char buf[1000];
    while (1)
    {
        const ssize_t readed = read(source, buf, sizeof(buf));
        if (readed == -1)
            ERR("read");
        if (readed == 0)
            break;
        if (write(destination, buf, readed) == -1)
            ERR("write");
    }
    if (close(source) == -1)
        ERR("close");
    if (close(destination) == -1)
        ERR("close");
}

// NIE zakladamy ze read wczyta od razu wszystkie bajty podczas jednego wywolania (bo NIE musi)
void create_a_copy2(char* path_1, char* path_2)
{
    int source, destination;
    if ((source = open(path_1, O_RDONLY)) == -1)
        ERR("open");
    if ((destination = open(path_2, O_WRONLY | O_CREAT | O_EXCL, 0777)) == -1)
        ERR("open");
    ssize_t readed_bytes;
    char buf[1000];
    ssize_t written_bytes;
    while ((readed_bytes = read(source, buf, sizeof(buf))) > 0)
    {
        ssize_t total_written = 0;
        while (total_written < readed_bytes)
        {
            if ((written_bytes = write(destination, buf + total_written, readed_bytes - total_written)) == -1)
                ERR("write");
            total_written += written_bytes;
        }
    }
    if (readed_bytes == -1)
        ERR("read");
    if (close(source) == -1)
        ERR("close");
    if (close(destination) == -1)
        ERR("close");
}

typedef struct
{
    unsigned int size;
    char title[65];
} Book;

void library(char* database, char* file)
{
    const int fd = open(database, O_RDONLY);
    if (fd == -1)
        ERR("open");
    struct stat buf;
    if (fstat(fd, &buf))
        ERR("fstat");
    const int file_size = (int)buf.st_size;
    const int num_of_rec = file_size / 68;
    struct iovec* iov = malloc(sizeof(struct iovec) * num_of_rec);
    if (iov == NULL)
        ERR("malloc");
    Book* books = malloc(sizeof(Book) * num_of_rec);
    if (books == NULL)
        ERR("malloc");

    for (int i = 0; i < num_of_rec; i++)
    {
        iov[i].iov_base = &books[i];
        iov[i].iov_len = 68;
        books[i].title[64] = 0;
    }
    if (readv(fd, iov, num_of_rec) < file_size)
        ERR("readv");
    for (int i = 0; i < num_of_rec; i++)
    {
        printf("Size: %d, Title: %s\n", books[i].size, books[i].title);
        books[i].size++;
    }
    if (close(fd) == -1)
        ERR("close");
    const int fd2 = open(file, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd2 == -1)
        ERR("open");
    if (writev(fd2, iov, num_of_rec) < file_size)
        ERR("writev");
    if (close(fd2) == -1)
        ERR("close");
    free(iov);
    free(books);
}

void change_a_letter(char* path)
{
    const int fd = open(path, O_RDWR);
    if (fd == -1)
        ERR("open");
    struct stat st;
    if (fstat(fd, &st) == -1)
        ERR("fstat");
    size_t length = st.st_size;
    char* buf = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (buf == MAP_FAILED)
        ERR("mmap");
    buf[0] = 'x';
    printf("%s\n", buf);
    msync(buf, length, MS_SYNC);
    munmap(buf, length);
    if (close(fd) == -1)
        ERR("close");
}

void set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        ERR("fcntl");
    flags |= O_NONBLOCK;
    if (fcntl(fd, F_SETFL, flags) == -1)
        ERR("fcntl");
}

int main(int argc, char** argv)
{
    // if (argc != 2)
    // usage(argv[0]);
    // create_a_copy1(argv[1], argv[2]);
    // library(argv[0],argv[1]);
    // change_a_letter(argv[1]);
    // char buf[128];
    // ssize_t n;
    // puts("Testing blocking scanf - type something and press enter:");
    // scanf("%100s", buf);
    // printf("You typed: %s\n", buf);
    //
    // puts("Testing blocking read - type something and press enter:");
    // n = read(STDIN_FILENO, buf, sizeof(buf) - 1);
    // if (n < 0)
    //     ERR("read");
    // buf[n] = 0;
    // printf("Got %lu bytes: \"%s\"\n", n, buf);
    // if (buf[n - 1] == '\n')
    //     puts("(your last character was \\n)");
    //
    // set_nonblocking(STDIN_FILENO);
    // printf("Nonblocking read for ~10s, type something and press enter\n");
    //
    // for (int i = 0; i < 10; i++)
    // {
    //     printf("Try %d/10...\n", i + 1);
    //     n = read(STDIN_FILENO, buf, sizeof(buf) - 1);
    //     if (n > 0)
    //     {
    //         buf[n] = '\0';
    //         printf("Got %zd bytes: %s", n, buf);
    //     }
    //     else if (n == 0)
    //     {
    //         printf("EOF\n");
    //         break;
    //     }
    //     else if (errno == EAGAIN || errno == EWOULDBLOCK)
    //     {
    //         printf("No data yet (EAGAIN)...\n");
    //     }
    //     else
    //     {
    //         ERR("read");
    //     }
    //     sleep(1);
    // }
    int counter = 0;
    struct pollfd fds[1];
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;
    fds[0].revents = 0;
    while (counter < 3)
    {
        int result = poll(fds, 1, 5000);
        if (result == 0)
            printf("Brak danych\n");
        else if (result == -1)
            ERR("poll");
        char buff[100];
        if (fds[0].revents & POLLIN)
        {
            ssize_t readed;
            if ((readed = read(fds[0].fd, buff, sizeof(buff))) == -1)
                ERR("read");
            if (readed == 0)
                break;
            if (write(STDOUT_FILENO, buff, readed) == -1)
                ERR("write");
            counter++;
        }
        if (fds[0].revents & (POLLERR | POLLNVAL | POLLHUP))
            break;
    }
    return EXIT_SUCCESS;
}
