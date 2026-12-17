/* Download-path check: writes /root/Downloads/hello.txt (create, write, fsync, rename), a 3 MiB file in chunks, a copy, and reads them back. Prints WRTEST lines to the console. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
static int put(const char *path, const char *tmp, const char *data, size_t n, size_t chunk) {
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { printf("WRTEST open %s failed\n", tmp); return 1; }
    for (size_t o = 0; o < n; o += chunk) { size_t c = n - o < chunk ? n - o : chunk; if (write(fd, data + o, c) != (ssize_t)c) { printf("WRTEST write failed\n"); return 1; } }
    if (fsync(fd)) printf("WRTEST fsync failed\n");
    close(fd);
    if (rename(tmp, path)) { printf("WRTEST rename %s failed\n", path); return 1; }
    return 0;
}
static int check(const char *path, size_t n) {
    struct stat st; if (stat(path, &st)) { printf("WRTEST stat %s failed\n", path); return 1; }
    char *b = malloc(n + 1); int fd = open(path, O_RDONLY); ssize_t r = fd < 0 ? -1 : read(fd, b, n + 1); close(fd);
    printf("WRTEST %s size %ld read %ld\n", path, (long)st.st_size, (long)r); free(b); return r != (ssize_t)n;
}
int main(void) {
    mkdir("/root", 0755); mkdir("/root/Downloads", 0755);
    const char *h = "Hello SprintOS\n";
    int bad = put("/root/Downloads/hello.txt", "/root/Downloads/hello.txt.part", h, strlen(h), 4096);
    size_t n = 3 << 20; char *big = malloc(n); for (size_t i = 0; i < n; i++) big[i] = (char)('a' + i % 26);
    bad |= put("/root/Downloads/big.bin", "/root/Downloads/big.bin.part", big, n, 65536);
    bad |= check("/root/Downloads/hello.txt", strlen(h)); bad |= check("/root/Downloads/big.bin", n);
    printf("WRTEST %s\n", bad ? "FAIL" : "PASS"); fflush(stdout); return bad;
}
