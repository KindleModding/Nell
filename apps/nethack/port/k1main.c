/* NetHack on the Kindle 1: start-up and the system functions that sys/unix has on a normal computer.
 * Everything lives in the current folder; there is one player and one game at a time. */
#include "hack.h"
#include "dlb.h"
#include "k1dir.h"
#include "k1fb.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/syscall.h>

/* Linked in place of time() (--wrap): uClibc's needs a system call that the Kindle's kernel lacks.
 * Tests always have the same date, or the moon would change the messages. */
time_t __wrap_time(time_t *t)
{
    long tv[2] = { 1000000000, 0 };
#ifndef SIM
    syscall(__NR_gettimeofday, tv, 0);
#endif
    if (t) *t = tv[0];
    return tv[0];
}

/* likewise */
int __wrap_rename(const char *a, const char *b) { return syscall(__NR_rename, a, b); }

/* The usual ones look for a time zone, with a system call that is too new. UTC will do. */
#ifdef SIM
uid_t __wrap_getuid(void) { return 0; }      /* as on the Kindle: it is part of file names */
#endif
struct tm *__wrap_localtime(const time_t *t) { return gmtime(t); }
time_t __wrap_mktime(struct tm *t)
{
    int y = t->tm_year + 1900 - (t->tm_mon < 2), m = (t->tm_mon + 10) % 12;    /* March = 0 */
    long days = 365L * (y - 1970) + y / 4 - y / 100 + y / 400 - 477 + (153 * m + 2) / 5 + t->tm_mday - 1 + 59;
    return ((days * 24 + t->tm_hour) * 60 + t->tm_min) * 60 + t->tm_sec;
}

/* only a dramatic pause in shops, and the screen is slow enough */
unsigned int __wrap_sleep(unsigned int n) { (void) n; return 0; }

unsigned long sys_random_seed(void)
{
    unsigned int seed = 0;
    int fd;
#ifdef SIM
    if (getenv("NH_SEED")) return atol(getenv("NH_SEED"));
#endif
    fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, &seed, sizeof seed) != sizeof seed) seed = time((time_t *) 0) * (getpid() | 1);
    if (fd >= 0) close(fd);
    return seed;
}

void error(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt); vprintf(fmt, a); va_end(a);
    putchar('\n');
    exit(EXIT_FAILURE);
}

void gettty(void) {}
void settty(const char *s) { if (s) raw_print(s); }
void setftty(void) {}
void intron(void) {}
void introff(void) {}
void append_slash(char *s) { if (*s && s[strlen(s) - 1] != '/') strcat(s, "/"); }
boolean authorize_wizard_mode(void) { return sysopt.wizards && sysopt.wizards[0]; }
boolean check_user_string(char *s) { return s[0] == '*'; }
char *get_login_name(void) { static char none[2]; return none; }

void regularize(char *s) { for (; *s; s++) if (!isalnum((uchar) *s) && *s != '-' && *s != '_') *s = '_'; }

void sethanguphandler(void (*handler)(int))
{
    struct sigaction s;
    memset(&s, 0, sizeof s);
    s.sa_handler = handler;
    sigaction(SIGHUP, &s, 0);
    sigaction(SIGTERM, &s, 0);
}

/* start.sh ran "recover" on whatever an interrupted game left, so remains here are useless */
void getlock(void)
{
    int i, fd;

    program_state.preserve_locks = 0;
    Sprintf(lock, "0%s", plname);
    regularize(lock);
    for (i = 0; i <= MAXDUNGEON * MAXLEVEL + 1; i++) {
        set_levelfile_name(lock, i);
        (void) unlink(lock);
    }
    set_levelfile_name(lock, 0);
    fd = creat(lock, FCMASK);
    if (fd < 0 || write(fd, &hackpid, sizeof hackpid) != sizeof hackpid)
        error("Can't write %s here: %s", lock, strerror(errno));
    close(fd);
}

/* Saved games are save/0NAME. The name is all we need: NetHack finds the file from it. */
static void found_save(const char *name, void *arg)
{
    if (name[0] == '0' && name[1] && !index(name, '.')) (void) strncpy((char *) arg, name + 1, PL_NSIZ - 1);
}

int main(int argc, char **argv)
{
    int fd;
    boolean resuming = FALSE;

    setvbuf(stdout, 0, _IOLBF, 0);
#ifndef PC
    catch_faults();
#endif
    sys_early_init();
    hname = argv[0];
    hackpid = getpid();
    (void) umask(0);
    choose_windows(DEFAULT_WINDOW_SYS);
    initoptions();
    check_recordfile((char *) 0);   /* creates the list of scores */
    if (argc > 1 && !strcmp(argv[1], "-D")) wizard = TRUE;
    u.uhp = 1;                  /* prevent RIP on early quits */
    program_state.preserve_locks = 1;
    sethanguphandler((SIG_RET_TYPE) hangup);
    if (wizard) Strcpy(plname, "wizard");
    else dir_list("save", found_save, plname);  /* else the name from options.txt, or ask */
    init_nhwindows(&argc, argv);
    set_playmode();
    if (!*plname) askname();
    plnamesuffix();
    dlb_init();
    vision_init();
    display_gamewindows();
    getlock();

    if ((fd = restore_saved_game()) >= 0) {
        pline("Restoring save file...");
        if (dorecover(fd)) {
            resuming = TRUE;
            if (wizard) (void) delete_savefile();
        }
    }
    if (!resuming) {
        player_selection();
        newgame();
    }
    moveloop(resuming);
    return 0;
}
