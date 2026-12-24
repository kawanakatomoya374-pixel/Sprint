/* A battery of everyday Linux interfaces: each line is "compat: <name> ok" or "compat: <name> FAIL <errno text>". */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/sendfile.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/xattr.h>
#include <sys/ptrace.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/personality.h>
#include <sys/mount.h>
#include <sys/syscall.h>


/* the Linux AIO ABI (musl has no linux/aio_abi.h) */
typedef unsigned long aio_context_t;
struct iocb {
    unsigned long long aio_data;
    unsigned int aio_key;
    int aio_rw_flags;
    unsigned short aio_lio_opcode;
    short aio_reqprio;
    unsigned int aio_fildes;
    unsigned long long aio_buf, aio_nbytes;
    long long aio_offset;
    unsigned long long aio_reserved2;
    unsigned int aio_flags, aio_resfd;
};
struct io_event { unsigned long long data, obj; long long res, res2; };
enum { IOCB_CMD_PREAD = 0, IOCB_CMD_PWRITE = 1 };
static int bad;
static void res(const char *name, int ok) {
    if (ok) printf("compat: %s ok\n", name);
    else { printf("compat: %s FAIL %s\n", name, strerror(errno)); bad++; }
}
#define T(name, expr) do { errno = 0; res(name, (expr)); } while (0)

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    char buf[256];
    unsigned char rnd[16];
    T("getrandom", getrandom(rnd, sizeof rnd, 0) == (ssize_t)sizeof rnd);

    int p[2];
    T("pipe2", pipe2(p, O_CLOEXEC | O_NONBLOCK) == 0);
    int ep = epoll_create1(0);
    T("epoll_create1", ep >= 0);
    struct epoll_event ev = {.events = EPOLLIN, .data.fd = p[0]}, out[4];
    T("epoll_ctl", epoll_ctl(ep, EPOLL_CTL_ADD, p[0], &ev) == 0);
    T("epoll_wait timeout", epoll_wait(ep, out, 4, 10) == 0);
    (void)!write(p[1], "x", 1);
    T("epoll_wait ready", epoll_wait(ep, out, 4, 100) == 1 && out[0].data.fd == p[0]);
    struct pollfd pf = {p[0], POLLIN, 0};
    T("poll", poll(&pf, 1, 100) == 1 && (pf.revents & POLLIN));
    fd_set rs; FD_ZERO(&rs); FD_SET(p[0], &rs);
    struct timeval tv = {0, 100000};
    T("select", select(p[0] + 1, &rs, NULL, NULL, &tv) == 1);
    struct timespec ts = {0, 100000000};
    struct pollfd pf2 = {p[0], POLLIN, 0};
    T("ppoll", ppoll(&pf2, 1, &ts, NULL) == 1);

    int efd = eventfd(0, EFD_NONBLOCK);
    uint64_t one = 5, got = 0;
    T("eventfd", efd >= 0 && write(efd, &one, 8) == 8 && read(efd, &got, 8) == 8 && got == 5);

    mkdir("/tmp/cmp", 0777);
    int fd = open("/tmp/cmp/a.txt", O_CREAT | O_RDWR | O_TRUNC, 0644);
    T("open create", fd >= 0);
    T("write", write(fd, "hello world\n", 12) == 12);
    T("pwrite/pread", pwrite(fd, "HE", 2, 0) == 2 && pread(fd, buf, 5, 0) == 5 && memcmp(buf, "HEllo", 5) == 0);
    struct iovec iv[2] = {{"ab", 2}, {"cd", 2}};
    T("writev", writev(fd, iv, 2) == 4);
    char r1[4], r2[4]; struct iovec rv[2] = {{r1, 4}, {r2, 4}};
    T("preadv", preadv(fd, rv, 2, 0) == 8);
    T("ftruncate", ftruncate(fd, 5) == 0);
    struct stat st;
    T("fstat size after ftruncate", fstat(fd, &st) == 0 && st.st_size == 5);
    T("fsync", fsync(fd) == 0);
    T("fdatasync", fdatasync(fd) == 0);
    T("fchmod", fchmod(fd, 0600) == 0);
    T("flock", flock(fd, LOCK_EX) == 0 && flock(fd, LOCK_UN) == 0);
    int d2 = dup3(fd, 20, O_CLOEXEC);
    T("dup3", d2 == 20);
    T("fcntl F_DUPFD_CLOEXEC", fcntl(fd, F_DUPFD_CLOEXEC, 30) >= 30);
    T("fcntl F_GETFD", (fcntl(d2, F_GETFD) & FD_CLOEXEC) != 0);
    T("rename", rename("/tmp/cmp/a.txt", "/tmp/cmp/b.txt") == 0 && access("/tmp/cmp/b.txt", F_OK) == 0 && access("/tmp/cmp/a.txt", F_OK) != 0);
    T("link", link("/tmp/cmp/b.txt", "/tmp/cmp/c.txt") == 0);
    T("symlink/readlink", symlink("b.txt", "/tmp/cmp/s") == 0 && readlink("/tmp/cmp/s", buf, sizeof buf) == 5);
    T("lstat symlink", lstat("/tmp/cmp/s", &st) == 0 && S_ISLNK(st.st_mode));
    T("utimensat", utimensat(AT_FDCWD, "/tmp/cmp/b.txt", (struct timespec[]){{1000000, 0}, {1000000, 0}}, 0) == 0 && stat("/tmp/cmp/b.txt", &st) == 0 && st.st_mtime == 1000000);
    T("chmod", chmod("/tmp/cmp/b.txt", 0640) == 0 && stat("/tmp/cmp/b.txt", &st) == 0 && (st.st_mode & 0777) == 0640);
    int src = open("/tmp/cmp/b.txt", O_RDONLY), dst = open("/tmp/cmp/d.txt", O_CREAT | O_WRONLY | O_TRUNC, 0644);
    off_t off = 0;
    T("sendfile", sendfile(dst, src, &off, 5) == 5);
    T("copy_file_range", copy_file_range(src, NULL, dst, NULL, 3, 0) >= 0);
    T("unlink", unlink("/tmp/cmp/c.txt") == 0 && unlink("/tmp/cmp/d.txt") == 0 && unlink("/tmp/cmp/s") == 0);
    T("mkdir/rmdir", mkdir("/tmp/cmp/sub", 0755) == 0 && rmdir("/tmp/cmp/sub") == 0);
    T("truncate", truncate("/tmp/cmp/b.txt", 2) == 0 && stat("/tmp/cmp/b.txt", &st) == 0 && st.st_size == 2);
    T("statvfs", statvfs("/tmp", &(struct statvfs){0}) == 0);
    T("umask", (umask(022), 1));
    T("chdir/getcwd", chdir("/tmp/cmp") == 0 && getcwd(buf, sizeof buf) && strcmp(buf, "/tmp/cmp") == 0);
    T("realpath", realpath("./b.txt", buf) && strcmp(buf, "/tmp/cmp/b.txt") == 0);
    char tmpl[] = "/tmp/cmp/XXXXXX";
    int mk = mkstemp(tmpl);
    T("mkstemp", mk >= 0);
    if (mk >= 0) unlink(tmpl);
    T("tmpfile", tmpfile() != NULL);
    T("openat O_TMPFILE", open("/tmp/cmp", O_TMPFILE | O_RDWR, 0600) >= 0);
    T("memfd_create", memfd_create("x", 0) >= 0);

    T("clock_getres", clock_getres(CLOCK_MONOTONIC, &ts) == 0);
    T("clock_gettime variants", clock_gettime(CLOCK_REALTIME, &ts) == 0 && clock_gettime(CLOCK_MONOTONIC, &ts) == 0 && clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) == 0 && clock_gettime(CLOCK_BOOTTIME, &ts) == 0);
    T("gettimeofday", gettimeofday(&tv, NULL) == 0);
    T("clock_nanosleep", clock_nanosleep(CLOCK_MONOTONIC, 0, &(struct timespec){0, 1000000}, NULL) == 0);
    struct rlimit rl;
    T("getrlimit", getrlimit(RLIMIT_NOFILE, &rl) == 0);
    T("setrlimit", setrlimit(RLIMIT_NOFILE, &rl) == 0);
    T("getrusage", getrusage(RUSAGE_SELF, &(struct rusage){0}) == 0);
    T("times", times(&(struct tms){0}) != (clock_t)-1);
    struct sysinfo si;
    T("sysinfo", sysinfo(&si) == 0 && si.totalram > 0);
    cpu_set_t cs;
    T("sched_getaffinity", sched_getaffinity(0, sizeof cs, &cs) == 0 && CPU_COUNT(&cs) >= 1);
    T("sched_yield", sched_yield() == 0);
    T("getpriority", (errno = 0, getpriority(PRIO_PROCESS, 0) != -1 || errno == 0));
    T("prctl PR_SET_NAME", prctl(PR_SET_NAME, "compat", 0, 0, 0) == 0 && prctl(PR_GET_NAME, buf, 0, 0, 0) == 0 && strcmp(buf, "compat") == 0);
    T("gethostname", gethostname(buf, sizeof buf) == 0);
    T("getuid etc.", getuid() >= 0 && getgid() >= 0 && geteuid() >= 0 && getppid() >= 0 && getpgrp() >= 0 && getsid(0) >= 0);

    void *m = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    T("mmap", m != MAP_FAILED);
    T("madvise", madvise(m, 1 << 20, MADV_DONTNEED) == 0);
    T("mlock", mlock(m, 4096) == 0);
    unsigned char vec[256];
    T("mincore", mincore(m, 4096, vec) == 0);
    T("mprotect", mprotect(m, 4096, PROT_READ) == 0);
    T("munmap", munmap(m, 1 << 20) == 0);
    int fm = open("/tmp/cmp/b.txt", O_RDWR);
    void *fmap = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fm, 0);
    T("mmap file shared", fmap != MAP_FAILED);
    if (fmap != MAP_FAILED) { ((char *)fmap)[0] = 'Z'; T("msync", msync(fmap, 4096, MS_SYNC) == 0); }

    int sv[2];
    T("socketpair", socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    T("socketpair io", write(sv[0], "hi", 2) == 2 && read(sv[1], buf, 2) == 2);
    int one_i = 1;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    T("setsockopt REUSEADDR", setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one_i, sizeof one_i) == 0);
    socklen_t sl = sizeof one_i;
    T("getsockopt", getsockopt(ls, SOL_SOCKET, SO_TYPE, &one_i, &sl) == 0 && one_i == SOCK_STREAM);

    sigset_t ss; sigemptyset(&ss); sigaddset(&ss, SIGUSR1);
    sigprocmask(SIG_BLOCK, &ss, NULL);
    int sfd = signalfd(-1, &ss, SFD_NONBLOCK);
    T("signalfd", sfd >= 0);
    kill(getpid(), SIGUSR1);
    struct signalfd_siginfo si2;
    T("signalfd read", read(sfd, &si2, sizeof si2) == sizeof si2 && si2.ssi_signo == SIGUSR1);
    stack_t alt = {.ss_sp = malloc(65536), .ss_size = 65536};
    T("sigaltstack", sigaltstack(&alt, NULL) == 0);
    struct itimerval itv = {{0, 0}, {1, 0}};
    T("setitimer/getitimer", setitimer(ITIMER_REAL, &itv, NULL) == 0 && getitimer(ITIMER_REAL, &itv) == 0);
    setitimer(ITIMER_REAL, &(struct itimerval){{0, 0}, {0, 0}}, NULL);

    int in = inotify_init1(IN_NONBLOCK);
    T("inotify_init1", in >= 0);
    if (in >= 0) {
        struct pollfd ip = {in, POLLIN, 0};
        int wd = inotify_add_watch(in, "/tmp/cmp", IN_CREATE | IN_DELETE | IN_MODIFY | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE);
        T("inotify_add_watch", wd >= 0);
        T("inotify read with no event: EAGAIN", read(in, buf, sizeof buf) < 0 && errno == EAGAIN);
        T("inotify not readable yet", poll(&ip, 1, 0) == 0);
        int nfd = open("/tmp/cmp/new", O_CREAT | O_WRONLY, 0644);
        T("inotify poll: readable after a create", poll(&ip, 1, 0) == 1 && (ip.revents & POLLIN));
        ssize_t got = read(in, buf, sizeof buf);
        struct inotify_event *ev = (struct inotify_event *)buf;
        T("inotify IN_CREATE with the name", got > 0 && ev->wd == wd && (ev->mask & IN_CREATE) && strcmp(ev->name, "new") == 0 && ev->len % 16 == 0);
        write(nfd, "x", 1);
        close(nfd);
        got = read(in, buf, sizeof buf);
        int sawmod = 0, sawclose = 0;
        for (char *q = buf; q < buf + got;) {
            struct inotify_event *e2 = (struct inotify_event *)q;
            if (e2->mask & IN_MODIFY) sawmod = 1;
            if (e2->mask & IN_CLOSE_WRITE) sawclose = 1;
            q += sizeof *e2 + e2->len;
        }
        T("inotify IN_MODIFY and IN_CLOSE_WRITE", got > 0 && sawmod && sawclose);
        rename("/tmp/cmp/new", "/tmp/cmp/new2");
        got = read(in, buf, sizeof buf);
        struct inotify_event *e3 = (struct inotify_event *)buf;
        struct inotify_event *e4 = (struct inotify_event *)(buf + sizeof *e3 + e3->len);
        T("inotify IN_MOVED_FROM / IN_MOVED_TO share a cookie", got > 0 && (e3->mask & IN_MOVED_FROM) && (e4->mask & IN_MOVED_TO) && e3->cookie == e4->cookie && e3->cookie != 0);
        unlink("/tmp/cmp/new2");
        got = read(in, buf, sizeof buf);
        T("inotify IN_DELETE", got > 0 && (((struct inotify_event *)buf)->mask & IN_DELETE) && strcmp(((struct inotify_event *)buf)->name, "new2") == 0);
        T("inotify_rm_watch", inotify_rm_watch(in, wd) == 0);
        got = read(in, buf, sizeof buf);
        T("inotify IN_IGNORED after rm_watch", got > 0 && (((struct inotify_event *)buf)->mask & IN_IGNORED));
        close(in);
    }
    T("mknodat regular file", syscall(SYS_mknodat, AT_FDCWD, "/tmp/cmp/mk", S_IFREG | 0644, 0) == 0 && access("/tmp/cmp/mk", F_OK) == 0);
    unlink("/tmp/cmp/mk");
    {
        struct { unsigned long long flags, mode, resolve; } how = {O_RDONLY, 0, 0};
        int ofd = syscall(SYS_openat2, AT_FDCWD, "/bin/compat", &how, sizeof how);
        T("openat2", ofd >= 0);
        if (ofd >= 0) close(ofd);
    }
    {
        pid_t k = fork();
        if (k == 0) { usleep(200000); _exit(0); }
        int pfd = syscall(SYS_pidfd_open, k, 0);
        T("pidfd_open", pfd >= 0);
        T("pidfd_send_signal (0)", pfd >= 0 && syscall(SYS_pidfd_send_signal, pfd, 0, NULL, 0) == 0);
        int st2; waitpid(k, &st2, 0);
        if (pfd >= 0) close(pfd);
    }
    {
        int ep = epoll_create1(0);
        struct epoll_event ev[2];
        struct timespec zero = {0, 0};
        T("epoll_pwait2", ep >= 0 && syscall(SYS_epoll_pwait2, ep, ev, 2, &zero, NULL, 0) == 0);
        if (ep >= 0) close(ep);
    }
    {
        char src[16] = "process_vm data", dst[16] = {0};
        struct iovec l = {dst, sizeof src}, r = {src, sizeof src};
        T("process_vm_readv (own memory)", process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)sizeof src && memcmp(src, dst, sizeof src) == 0);
        char w[8] = "WRITTEN";
        struct iovec l2 = {w, sizeof w}, r2 = {dst, sizeof w};
        T("process_vm_writev (own memory)", process_vm_writev(getpid(), &l2, 1, &r2, 1, 0) == (ssize_t)sizeof w && memcmp(dst, "WRITTEN", 8) == 0);
    }
    {
        int pa[2], pb[2];
        if (pipe(pa) == 0 && pipe(pb) == 0) {
            struct iovec vv = {(void *)"vmsplice", 8};
            T("vmsplice into a pipe", vmsplice(pa[1], &vv, 1, 0) == 8);
            T("tee keeps the data in the first pipe", tee(pa[0], pb[1], 8, 0) == 8);
            char x[8], y[8];
            T("tee: both pipes hold the data", read(pa[0], x, 8) == 8 && read(pb[0], y, 8) == 8 && memcmp(x, "vmsplice", 8) == 0 && memcmp(y, "vmsplice", 8) == 0);
        }
    }
    {
        pid_t xc = fork();
        if (xc == 0) {
            int hf = open("/bin/hello", O_RDONLY);
            char *av[] = {"hello", NULL}, *ev[] = {NULL};
            syscall(SYS_execveat, hf, "", av, ev, AT_EMPTY_PATH);
            _exit(99);
        }
        int xs = 0;
        waitpid(xc, &xs, 0);
        T("execveat (fexecve) runs the program", WIFEXITED(xs) && WEXITSTATUS(xs) == 7);
    }
    {
        union sigval sv; sv.sival_int = 42;
        sigqueue(getpid(), SIGUSR1, sv);
        struct signalfd_siginfo q2;
        T("sigqueue (rt_sigqueueinfo) reaches signalfd", read(sfd, &q2, sizeof q2) == sizeof q2 && q2.ssi_signo == SIGUSR1);
    }
    T("mount without a namespace: EPERM", mount("none", "/mnt", "tmpfs", 0, NULL) == -1 && errno == EPERM);
    T("unshare(CLONE_NEWNS): EPERM", unshare(CLONE_NEWNS) == -1 && errno == EPERM);
    T("personality", personality(0xffffffff) >= 0);
    {
        int sid = semget(IPC_PRIVATE, 2, IPC_CREAT | 0600);
        T("semget", sid >= 0);
        union semun { int val; unsigned short *array; } su;
        su.val = 1;
        T("semctl SETVAL / GETVAL", semctl(sid, 0, SETVAL, su) == 0 && semctl(sid, 0, GETVAL) == 1);
        struct sembuf down = {0, -1, 0}, up = {0, 1, 0}, nb = {0, -1, IPC_NOWAIT};
        T("semop down", semop(sid, &down, 1) == 0 && semctl(sid, 0, GETVAL) == 0);
        T("semop IPC_NOWAIT on zero: EAGAIN", semop(sid, &nb, 1) == -1 && errno == EAGAIN);
        struct timespec to = {0, 50 * 1000000};
        T("semtimedop times out: EAGAIN", semtimedop(sid, &down, 1, &to) == -1 && errno == EAGAIN);
        pid_t sc = fork();
        if (sc == 0) { usleep(150000); semop(sid, &up, 1); _exit(0); }
        T("semop blocks until another process posts", semop(sid, &down, 1) == 0);
        waitpid(sc, NULL, 0);
        unsigned short all[2] = {0, 0};
        su.array = all;
        T("semctl GETALL", semctl(sid, 0, GETALL, su) == 0 && all[0] == 0 && all[1] == 0);
        T("semctl IPC_RMID", semctl(sid, 0, IPC_RMID) == 0);
        T("semop on a removed set fails", semop(sid, &up, 1) == -1);
    }
    {
        int qid = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
        T("msgget", qid >= 0);
        struct { long t; char d[8]; } m1 = {2, "bbbb"}, m2 = {1, "aaaa"}, rx;
        T("msgsnd two messages", msgsnd(qid, &m1, 5, 0) == 0 && msgsnd(qid, &m2, 5, 0) == 0);
        T("msgrcv by type 1 skips the older message", msgrcv(qid, &rx, 8, 1, 0) == 5 && rx.t == 1 && strcmp(rx.d, "aaaa") == 0);
        T("msgrcv type 0 takes the oldest", msgrcv(qid, &rx, 8, 0, 0) == 5 && rx.t == 2 && strcmp(rx.d, "bbbb") == 0);
        T("msgrcv IPC_NOWAIT on an empty queue: ENOMSG", msgrcv(qid, &rx, 8, 0, IPC_NOWAIT) == -1 && errno == ENOMSG);
        struct msqid_ds ms;
        T("msgctl IPC_STAT", msgctl(qid, IPC_STAT, &ms) == 0 && ms.msg_qnum == 0);
        T("msgctl IPC_RMID", msgctl(qid, IPC_RMID, NULL) == 0);
    }
    {
        aio_context_t ctx = 0;
        T("io_setup", syscall(SYS_io_setup, 8, &ctx) == 0 && ctx != 0);
        int af = open("/tmp/cmp/aio", O_CREAT | O_RDWR, 0644);
        char wb[8] = "aio-data", rb[8] = {0};
        struct iocb w = {0}, r = {0}, *ps[2];
        w.aio_data = 11; w.aio_lio_opcode = IOCB_CMD_PWRITE; w.aio_fildes = af; w.aio_buf = (unsigned long)wb; w.aio_nbytes = 8; w.aio_offset = 0;
        ps[0] = &w;
        T("io_submit pwrite", syscall(SYS_io_submit, ctx, 1, ps) == 1);
        struct io_event evs[2];
        T("io_getevents returns the write", syscall(SYS_io_getevents, ctx, 1, 2, evs, NULL) == 1 && evs[0].data == 11 && evs[0].res == 8);
        r.aio_data = 12; r.aio_lio_opcode = IOCB_CMD_PREAD; r.aio_fildes = af; r.aio_buf = (unsigned long)rb; r.aio_nbytes = 8; r.aio_offset = 0;
        ps[0] = &r;
        T("io_submit pread + io_getevents", syscall(SYS_io_submit, ctx, 1, ps) == 1 && syscall(SYS_io_getevents, ctx, 1, 2, evs, NULL) == 1 && evs[0].res == 8 && memcmp(rb, "aio-data", 8) == 0);
        T("io_destroy", syscall(SYS_io_destroy, ctx) == 0);
        close(af);
        unlink("/tmp/cmp/aio");
    }
    {
        long attr[8] = {0, 4, 16, 0, 0, 0, 0, 0};
        int mq = syscall(SYS_mq_open, "/cmpq", O_CREAT | O_RDWR | O_EXCL, 0600, attr);
        T("mq_open create", mq >= 0);
        T("mq_open O_EXCL again: EEXIST", syscall(SYS_mq_open, "/cmpq", O_CREAT | O_RDWR | O_EXCL, 0600, attr) == -1 && errno == EEXIST);
        T("mq_timedsend low priority", syscall(SYS_mq_timedsend, mq, "low", 4, 1, NULL) == 0);
        T("mq_timedsend high priority", syscall(SYS_mq_timedsend, mq, "high", 5, 9, NULL) == 0);
        char mb[16]; unsigned pr = 0;
        T("mq_timedreceive takes the highest priority first", syscall(SYS_mq_timedreceive, mq, mb, 16, &pr, NULL) == 5 && pr == 9 && strcmp(mb, "high") == 0);
        long got[8] = {0};
        T("mq_getsetattr", syscall(SYS_mq_getsetattr, mq, NULL, got) == 0 && got[1] == 4 && got[2] == 16 && got[3] == 1);
        T("mq_timedreceive with a too small buffer: EMSGSIZE", syscall(SYS_mq_timedreceive, mq, mb, 4, &pr, NULL) == -1 && errno == EMSGSIZE);
        T("mq_timedreceive the second", syscall(SYS_mq_timedreceive, mq, mb, 16, &pr, NULL) == 4 && strcmp(mb, "low") == 0);
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 50000000; if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
        T("mq_timedreceive on an empty queue times out", syscall(SYS_mq_timedreceive, mq, mb, 16, &pr, &ts) == -1 && errno == ETIMEDOUT);
        T("mq_unlink", syscall(SYS_mq_unlink, "/cmpq") == 0);
        close(mq);
    }
    {
        int df = open("/tmp/cmp", O_RDONLY | O_DIRECTORY);
        char db[1024];
        long n = syscall(SYS_getdents, df, db, sizeof db);
        int found = 0;
        for (long o = 0; n > 0 && o < n;) {
            unsigned short rl = *(unsigned short *)(db + o + 16);
            if (strcmp(db + o + 18, ".") == 0 || strcmp(db + o + 18, "..") == 0) found = 1;
            o += rl;
        }
        T("getdents (old format) lists entries", n > 0 && found);
        close(df);
    }
    {
        struct { unsigned sq, cq, flags, cpu, idle, feat, wq, res[3]; unsigned sqo[10], cqo[10]; char x[64]; } p;
        memset(&p, 0, sizeof p);
        int ur = syscall(SYS_io_uring_setup, 4, &p);
        T("io_uring_setup", ur >= 0 && p.sq == 4 && (p.feat & 1));
        if (ur >= 0) {
            unsigned cqsz = p.cqo[5] + p.cq * 16;
            unsigned rsz = cqsz > p.sqo[6] + p.sq * 4 ? cqsz : p.sqo[6] + p.sq * 4;
            char *ring = mmap(0, rsz, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, ur, 0);
            char *sqes = mmap(0, p.sq * 64, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, ur, 0x10000000);
            T("io_uring mmap rings", ring != MAP_FAILED && sqes != MAP_FAILED);
            if (ring != MAP_FAILED && sqes != MAP_FAILED) {
                int tf = open("/tmp/cmp/ur", O_CREAT | O_RDWR, 0644);
                char wb[6] = "uring", rb[6] = {0};
                unsigned *sqh = (unsigned *)(ring + p.sqo[0]), *sqt = (unsigned *)(ring + p.sqo[1]), *sqa = (unsigned *)(ring + p.sqo[6]);
                unsigned *cqh = (unsigned *)(ring + p.cqo[0]), *cqt = (unsigned *)(ring + p.cqo[1]);
                char *cqes = ring + p.cqo[5];
                memset(sqes, 0, 128);
                /* sqe 0: WRITE, sqe 1: READ */
                sqes[0] = 23; *(int *)(sqes + 4) = tf; *(unsigned long *)(sqes + 8) = 0; *(unsigned long *)(sqes + 16) = (unsigned long)wb; *(unsigned *)(sqes + 24) = 5; *(unsigned long *)(sqes + 32) = 77;
                sqes[64] = 22; *(int *)(sqes + 68) = tf; *(unsigned long *)(sqes + 72) = 0; *(unsigned long *)(sqes + 80) = (unsigned long)rb; *(unsigned *)(sqes + 88) = 5; *(unsigned long *)(sqes + 96) = 78;
                sqa[0] = 0; sqa[1] = 1; *sqt = *sqh + 2;
                T("io_uring_enter submits two", syscall(SYS_io_uring_enter, ur, 2, 0, 0, NULL, 0) == 2);
                T("io_uring completions", *cqt - *cqh == 2 && *(unsigned long *)cqes == 77 && *(int *)(cqes + 8) == 5 && *(unsigned long *)(cqes + 16) == 78 && *(int *)(cqes + 24) == 5);
                T("io_uring read the data back", memcmp(rb, "uring", 5) == 0);
                close(tf);
                unlink("/tmp/cmp/ur");
            }
            close(ur);
        }
    }
    {
        int xf = open("/tmp/cmp/xa", O_CREAT | O_RDWR, 0644);
        char xb[16] = {0}, xl[64] = {0};
        T("setxattr", setxattr("/tmp/cmp/xa", "user.k", "val", 3, 0) == 0);
        T("getxattr", getxattr("/tmp/cmp/xa", "user.k", xb, sizeof xb) == 3 && memcmp(xb, "val", 3) == 0);
        T("getxattr size query", getxattr("/tmp/cmp/xa", "user.k", NULL, 0) == 3);
        T("XATTR_CREATE on an existing name: EEXIST", setxattr("/tmp/cmp/xa", "user.k", "x", 1, XATTR_CREATE) == -1 && errno == EEXIST);
        T("fsetxattr + flistxattr", fsetxattr(xf, "user.j", "1", 1, 0) == 0 && flistxattr(xf, xl, sizeof xl) == 14);
        T("getxattr of a missing name: ENODATA", getxattr("/tmp/cmp/xa", "user.none", xb, sizeof xb) == -1 && errno == ENODATA);
        T("getxattr with a small buffer: ERANGE", getxattr("/tmp/cmp/xa", "user.k", xb, 1) == -1 && errno == ERANGE);
        T("removexattr", removexattr("/tmp/cmp/xa", "user.k") == 0 && getxattr("/tmp/cmp/xa", "user.k", xb, 16) == -1);
        close(xf);
        unlink("/tmp/cmp/xa");
    }
    {
        T("ptrace is refused: EPERM", syscall(SYS_ptrace, 0, 0, 0, 0) == -1 && errno == EPERM);
        T("bpf is refused: EPERM", syscall(SYS_bpf, 0, 0, 0) == -1 && errno == EPERM);
        T("restart_syscall: EINTR", syscall(SYS_restart_syscall) == -1 && errno == EINTR);
    }
    {
        long attr[8] = {0, 4, 16, 0, 0, 0, 0, 0};
        int mq = syscall(SYS_mq_open, "/cmpn", O_CREAT | O_RDWR, 0600, attr);
        struct { long v; int signo; int notify; char pad[48]; } ev = {0, SIGUSR2, 0};
        sigset_t m, old;
        sigemptyset(&m); sigaddset(&m, SIGUSR2);
        sigprocmask(SIG_BLOCK, &m, &old);
        T("mq_notify registers", syscall(SYS_mq_notify, mq, &ev) == 0);
        T("mq_notify twice: EBUSY", syscall(SYS_mq_notify, mq, &ev) == -1 && errno == EBUSY);
        syscall(SYS_mq_timedsend, mq, "n", 2, 1, NULL);
        siginfo_t si; struct timespec z = {1, 0};
        T("mq_notify raises the signal on the first message", sigtimedwait(&m, &si, &z) == SIGUSR2);
        sigprocmask(SIG_SETMASK, &old, NULL);
        syscall(SYS_mq_unlink, "/cmpn");
        close(mq);
    }
    {
        struct { unsigned short len; void *f; } fp = {1, NULL};
        unsigned long insn = 0x0006000000007fffUL;   /* BPF_RET | BPF_K: SECCOMP_RET_ALLOW */
        fp.f = &insn;
        int act = 0x7fff0000;
        unsigned short sz[3] = {0};
        T("seccomp GET_ACTION_AVAIL (allow)", syscall(SYS_seccomp, 2, 0, &act) == 0);
        T("seccomp GET_NOTIF_SIZES", syscall(SYS_seccomp, 3, 0, sz) == 0 && sz[2] == 64);
        T("PR_SET_NO_NEW_PRIVS", prctl(38, 1, 0, 0, 0) == 0 && prctl(39, 0, 0, 0, 0) == 1);
        T("seccomp SET_MODE_FILTER is accepted", syscall(SYS_seccomp, 1, 0, &fp) == 0);
        T("PR_GET_SECCOMP reports filter mode", prctl(21, 0, 0, 0, 0) == 2);
        T("seccomp with a bad operation: EINVAL", syscall(SYS_seccomp, 99, 0, NULL) == -1 && errno == EINVAL);
        int d1 = open("/tmp/cmp/aio", O_CREAT | O_RDWR, 0644), d2 = dup(d1), d3 = open("/tmp/cmp/aio", O_RDWR);
        pid_t me = getpid();
        T("kcmp KCMP_FILE: a dup is the same file", syscall(SYS_kcmp, me, me, 0, d1, d2) == 0);
        T("kcmp KCMP_FILE: another open is not", syscall(SYS_kcmp, me, me, 0, d1, d3) != 0);
        int pf = syscall(SYS_pidfd_open, me, 0);
        int gf = syscall(SYS_pidfd_getfd, pf, d1, 0);
        T("pidfd_getfd duplicates a descriptor", gf >= 0 && syscall(SYS_kcmp, me, me, 0, d1, gf) == 0);
        close(gf); close(pf); close(d1); close(d2); close(d3);
        unlink("/tmp/cmp/aio");
        int ms = syscall(447, 0);
        T("memfd_secret gives a file", ms >= 0 && write(ms, "s", 1) == 1);
        if (ms >= 0) close(ms);
        unsigned fv = 7;
        struct { unsigned long val; unsigned long uaddr; unsigned flags; unsigned pad; } w = {5, (unsigned long)&fv, 2, 0};
        T("futex_waitv with a different value: EAGAIN", syscall(449, &w, 1, 0, NULL, CLOCK_MONOTONIC) == -1 && errno == EAGAIN);
    }
    pid_t c = fork();
    if (c == 0) _exit(3);
    int status = 0;
    T("fork/waitpid", waitpid(c, &status, 0) == c && WIFEXITED(status) && WEXITSTATUS(status) == 3);
    T("getrandom GRND_NONBLOCK", getrandom(rnd, 4, GRND_NONBLOCK) == 4);
    printf("compat: done %d failures\n", bad);
    return 0;
}
