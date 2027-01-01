#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <tam.h>
#include <tam_tty.h>
#include <tam_tui.h>

#define FAIL_AFTER_MS 2500
#define CAP_SIZE 262144

typedef struct {
    int master;
    pid_t pid;
    char *cap;
    size_t len;
    size_t seen;
} session_t;

static long long now_ms(void)
{
    struct timespec ts;

    assert(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void fail_session(const session_t *s, const char *what)
{
    fprintf(stderr, "test_pty: %s (len=%zu seen=%zu)\n", what, s->len, s->seen);
    if (s->len > s->seen) {
        size_t n = s->len - s->seen;
        size_t start = n > 300 ? s->len - 300 : s->seen;

        fprintf(stderr, "test_pty: tail: ");
        for (size_t i = start; i < s->len; i++) {
            unsigned char c = (unsigned char)s->cap[i];

            if (c >= 0x20 && c <= 0x7e)
                fputc(c, stderr);
            else
                fprintf(stderr, "\\x%02x", c);
        }
        fputc('\n', stderr);
    }
    kill(s->pid, SIGKILL);
    (void)waitpid(s->pid, NULL, 0);
    exit(1);
}

static bool read_more(session_t *s, long long deadline, const char *what)
{
    struct pollfd pfd = { .fd = s->master, .events = POLLIN };

    for (;;) {
        long long left = deadline - now_ms();
        int r = left > 0 ? poll(&pfd, 1, (int)left) : 0;

        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            fail_session(s, what);
        if (s->len + 1 >= CAP_SIZE)
            fail_session(s, "output exceeded CAP_SIZE");
        ssize_t n = read(s->master, s->cap + s->len, CAP_SIZE - 1 - s->len);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        s->len += (size_t)n;
        s->cap[s->len] = '\0';
        return true;
    }
}

static void wait_for_at(session_t *s, const char *needle, int line)
{
    char what[256];
    long long deadline = now_ms() + FAIL_AFTER_MS;

    snprintf(what, sizeof(what), "line %d: \"%s\" did not appear", line, needle);
    for (;;) {
        const char *hit = memmem(s->cap + s->seen, s->len - s->seen,
                                 needle, strlen(needle));
        if (hit) {
            s->seen = (size_t)(hit - s->cap) + strlen(needle);
            return;
        }
        if (!read_more(s, deadline, what))
            fail_session(s, what);
    }
}
#define wait_for(s, needle) wait_for_at((s), (needle), __LINE__)

static void send_str(const session_t *s, const char *str)
{
    size_t len = strlen(str);
    size_t off = 0;

    while (off < len) {
        ssize_t n = write(s->master, str + off, len - off);

        assert(n > 0);
        off += (size_t)n;
    }
}

static bool raw_mode(int fd)
{
    struct termios t;

    assert(tcgetattr(fd, &t) == 0);
    return (t.c_lflag & (ICANON | ECHO)) == 0;
}

static session_t start_pty(const char *bin, const char *term,
                           const char *locale, const char *no_color,
                           const char *xdg_cfg, const char *xdg_rt)
{
    session_t s = { .master = -1 };
    struct winsize ws = { .ws_row = 24, .ws_col = 80 };

    s.pid = forkpty(&s.master, NULL, NULL, &ws);
    assert(s.pid >= 0);
    if (s.pid == 0) {
        setenv("TERM", term, 1);
        setenv("LC_ALL", locale, 1);
        if (no_color)
            setenv("NO_COLOR", no_color, 1);
        else
            unsetenv("NO_COLOR");
        setenv("XDG_CONFIG_HOME", xdg_cfg, 1);
        setenv("XDG_RUNTIME_DIR", xdg_rt, 1);
        char *const argv[] = { (char *)bin, "--demo", NULL };
        execv(bin, argv);
        _exit(127);
    }
    s.cap = calloc(1, CAP_SIZE);
    assert(s.cap != NULL);
    return s;
}

static void finish_pty(session_t *s)
{
    long long deadline = now_ms() + FAIL_AFTER_MS;

    while (read_more(s, deadline, "program did not exit")) {}
    int status = 0;
    assert(waitpid(s->pid, &status, 0) == s->pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(strstr(s->cap, "\033[?1049l") != NULL);
    assert(strstr(s->cap, "\033[?25h") != NULL);
    free(s->cap);
    close(s->master);
}

static void rm_tree(const char *path)
{
    char cmd[512];

    snprintf(cmd, sizeof(cmd), "rm -rf -- '%s'", path);
    assert(system(cmd) == 0);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    const char *bin = argv[1];
    char root[] = "/tmp/td_pty_XXXXXX";
    assert(mkdtemp(root) != NULL);

    char *cfg = tam_path_join(root, "config");
    char *rt = tam_path_join(root, "runtime");
    char *kdir = tam_path_join(cfg, "tamlinux/keys");
    char *kfile = tam_path_join(kdir, "tam-grid.keys");
    assert(tam_fs_mkdir_p(kdir, 0755) && tam_fs_mkdir_p(rt, 0700));
    assert(setenv("XDG_RUNTIME_DIR", rt, 1) == 0);

    /* 1. xterm-256color (tam-last): modes, keyboard, mouse, pause, live reload, Meta+G */
    session_t s = start_pty(bin, "xterm-256color", "en_US.UTF-8", NULL, cfg, rt);
    wait_for(&s, "Alice");
    assert(strstr(s.cap, "\033[?1049h") != NULL);
    assert(strstr(s.cap, "\033[?2004h") != NULL);
    assert(strstr(s.cap, "\033[?1006h") != NULL);
    assert(raw_mode(s.master));

    /* Keyboard nav, edit, undo, search */
    send_str(&s, "j");
    wait_for(&s, "\x1b[4;1H\x1b[0;7mBob");
    send_str(&s, "e\033[H\013Zelda\r");
    wait_for(&s, "Zelda");
    send_str(&s, "U");
    wait_for(&s, "Bob");

    /* Ctrl+E Commands menu -> Describe -> q */
    send_str(&s, "\005Describe\r");
    wait_for(&s, "describe");
    send_str(&s, "q");
    wait_for(&s, "sheet clo");

    /* Mouse wheel down and right-click context menu */
    send_str(&s, "\033[<65;5;4M");
    wait_for(&s, "Eve");
    send_str(&s, "\033[<2;5;4M\033[<2;5;4m");
    wait_for(&s, "Dive into");
    send_str(&s, "\033");
    wait_for(&s, "2024-01-15");

    /* SIGWINCH resize */
    struct winsize ws = { .ws_row = 18, .ws_col = 60 };
    assert(ioctl(s.master, TIOCSWINSZ, &ws) == 0);
    send_str(&s, "\f"); /* Ctrl+L */
    wait_for(&s, "Alice");

    /* Ctrl+P Pause (SIGTSTP) + SIGCONT */
    send_str(&s, "\020");
    int st = 0;
    assert(waitpid(s.pid, &st, WUNTRACED) == s.pid && WIFSTOPPED(st));
    assert(!raw_mode(s.master));
    assert(kill(s.pid, SIGCONT) == 0);
    wait_for(&s, "\033[?1049h");
    wait_for(&s, "Alice");
    assert(raw_mode(s.master));

    /* Live key reload via tam_tui_keys_signal */
    static const char USER_KEYS[] =
        "bind tam-grid.default F6 show-options\n";
    assert(tam_fs_write_atomic(kfile, USER_KEYS, sizeof(USER_KEYS) - 1, 0, 0644) == 0);
    assert(tam_tui_keys_signal("tam-grid") == 0);
    wait_for(&s, "aded keys");
    send_str(&s, "\033[17~"); /* F6 -> Options sheet */
    wait_for(&s, "options");
    send_str(&s, "q");
    wait_for(&s, "sheet clo");

    /* Meta+G guide watch pipe */
    if (tam_tty_guide_request(s.master)) {
        wait_for(&s, "Guide");
        send_str(&s, "\033");
        wait_for(&s, "2024-01-15");
    }

    send_str(&s, ",q");
    finish_pty(&s);

    /* 2. Kernel console (TERM=linux): 8-color only, keyboard-only */
    s = start_pty(bin, "linux", "en_US.UTF-8", NULL, cfg, rt);
    wait_for(&s, "Alice");
    assert(strstr(s.cap, "38;5;") == NULL && strstr(s.cap, "48;5;") == NULL);
    send_str(&s, "j");
    wait_for(&s, "\x1b[4;1H\x1b[0;7mBob");
    send_str(&s, "g");
    wait_for(&s, "Guide");
    send_str(&s, "q"); /* closes Guide without quitting app */
    wait_for(&s, "2024-01-15");
    send_str(&s, "q"); /* quits app */
    finish_pty(&s);

    /* 3. NO_COLOR + LC_ALL=C: pure ASCII, no color escapes */
    s = start_pty(bin, "xterm-256color", "C", "1", cfg, rt);
    wait_for(&s, "Alice");
    for (size_t i = 0; i < s.len; i++)
        assert((unsigned char)s.cap[i] < 0x80);
    send_str(&s, "q");
    finish_pty(&s);

    free(kfile);
    free(kdir);
    free(rt);
    free(cfg);
    rm_tree(root);
    puts("test_pty: all passed");
    return 0;
}
