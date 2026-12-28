// SPDX-License-Identifier: AGPL-3.0-or-later
// Host tests for the title registration in main.c: AppInstUtil is made up, and the console's
// folders live in a temporary one.
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// The process list is FreeBSD's: here it is made up too.
struct kinfo_proc { int ki_structsize; char ki_tdname[17]; char ki_comm[20]; };
#define CTL_KERN 1
#define KERN_PROC 14
#define KERN_PROC_PROC 8

static struct kinfo_proc procs[2];
static int no_list /* 1 at once, 2 only the second call fails */, short_list /* 1 ends too early, 2 only the first entry */, bad_chmod;
static int swap; // sce_sys becomes a link to somebody else's folder while it is being filled
static int appear_listed; // and registers the title
static const char *appear; // a mount.lnk someone else writes while ours is being prepared

static int fake_sysctl(const int *mib, unsigned n, void *out, size_t *len, const void *in, size_t in_len)
{
    if (no_list == 1 || (no_list == 2 && out) || n != 4 || mib[2] != KERN_PROC_PROC || in || in_len) return -1;
    if (out) memcpy(out, procs, sizeof procs);
    *len = !out || !short_list ? sizeof procs : short_list == 1 ? sizeof procs - 1 : (size_t)procs[0].ki_structsize;
    return 0;
}

static DIR *fake_opendir(const char *path);
static int fake_fchmod(int fd, mode_t mode) { return bad_chmod ? -1 : fchmod(fd, mode); }

#define sysctl(...) fake_sysctl(__VA_ARGS__)
#define opendir(path) fake_opendir(path)
#define fchmod(fd, mode) fake_fchmod(fd, mode)
#define ROOT "."
#define REGISTER_WAIT_MS 300
#define main installer_main
#include "main.c"
#undef main
#undef opendir
#undef fchmod

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "test_register:%d: failed: %s\n", __LINE__, #c); exit(1); } } while (0)
#define SKIPPED_LINE "Launcher/ShadowMount will pick up Dcord from /data/homebrew"

static int init_rc, all_rc, title_rc, listed, inits, alls, titles;
static void (*meddle)(void); // what happens to the folder during AppInstallAll

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    CHECK(f && fputs(text, f) >= 0 && fclose(f) == 0);
}

static int is(const char *path, const char *text)
{
    char got[128];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(got, 1, sizeof got, f);
    fclose(f);
    return n == strlen(text) && !memcmp(got, text, n);
}

static int there(const char *path)
{
    struct stat st;
    return lstat(path, &st) == 0;
}

static void move_sce_sys(void)
{
    CHECK(rename(APP "/sce_sys", "./user/moved") == 0 && symlink("../../moved", APP "/sce_sys") == 0);
}

static DIR *fake_opendir(const char *path)
{
    if (swap && !strcmp(path, "." INSTALL "/sce_sys")) {
        CHECK(rename(APP "/sce_sys", "./user/moved") == 0 && mkdir("./user/unrelated", 0700) == 0);
        CHECK(symlink("../../unrelated", APP "/sce_sys") == 0);
    }
    if (appear && !strcmp(path, "." INSTALL "/sce_sys")) {
        put(APP "/mount.lnk", appear);
        if (appear_listed) CHECK(mkdir(APPMETA, 0700) == 0);
    }
    return opendir(path);
}

static int mode_of(const char *path)
{
    struct stat st;
    return lstat(path, &st) == 0 ? (int)(st.st_mode & 07777) : -1;
}

static void replace_link(void)
{
    put("./user/theirs", "theirs"); // made while ours is there: another inode for sure
    CHECK(rename("./user/theirs", APP "/mount.lnk") == 0);
}

static int fake_init(void) { inits++; return init_rc; }

static int fake_all(void *unused)
{
    CHECK(!unused);
    // Everything is in place before the system scans.
    CHECK(is(APP "/mount.lnk", "/data/homebrew/PPSA99072"));
    CHECK(there(APP "/sce_sys/param.json") && there(APP "/sce_sys/icon0.png"));
    alls++;
    if (meddle) meddle();
    if (listed == 1) CHECK(mkdir(APPMETA, 0700) == 0);
    if (listed == 2 && fork() == 0) { // the console lists it a moment after the call returns
        usleep(150000);
        _exit(mkdir(APPMETA, 0700) != 0);
    }
    return all_rc;
}

static int fake_title(const char *title, const char *dir, void *unused)
{
    CHECK(!strcmp(title, "PPSA99072") && !strcmp(dir, "/data/homebrew/") && !unused);
    titles++;
    return title_rc;
}

// A console without the title: only the installed app, and the old function is gone.
static void reset(void)
{
    CHECK(remove_tree("./user") == 0);
    CHECK(mkdir("./user", 0700) == 0 && mkdir("./user/app", 0700) == 0 && mkdir("./user/appmeta", 0700) == 0);
    init_rc = all_rc = title_rc = listed = inits = alls = titles = 0;
    appinst_initialize = fake_init;
    appinst_title_dir = NULL;
    appinst_all = fake_all;
    last_cause[0] = 0;
    memset(procs, 0, sizeof procs);
    procs[0].ki_structsize = procs[1].ki_structsize = (int)sizeof *procs;
    strcpy(procs[0].ki_comm, "payload.elf");
    strcpy(procs[1].ki_comm, "shadow");
    no_list = short_list = bad_chmod = swap = appear_listed = 0;
    appear = NULL;
    meddle = NULL;
}

static void skipped(void)
{
    CHECK(register_app() == UI_SKIPPED);
    CHECK(!strcmp(last_cause, SKIPPED_LINE));
}

int main(void)
{
    char dir[] = "/tmp/dcord-register.XXXXXX";
    CHECK(mkdtemp(dir) && chdir(dir) == 0);
    CHECK(mkdir("./data", 0700) == 0 && mkdir("./data/homebrew", 0700) == 0);
    CHECK(mkdir("." INSTALL, 0700) == 0 && mkdir("." INSTALL "/sce_sys", 0700) == 0);
    put("." INSTALL "/sce_sys/param.json", "new param");
    put("." INSTALL "/sce_sys/icon0.png", "icon");

    reset(); // the old function, as before
    appinst_title_dir = fake_title;
    CHECK(register_app() == UI_DONE && titles == 1 && !alls && !there(APP));
    title_rc = -1;
    CHECK(register_app() == UI_FAILED && !alls && !there(APP));

    reset(); // nothing to call: nothing made
    appinst_all = NULL;
    skipped();
    CHECK(!inits && !there(APP));

    reset();
    listed = 1;
    CHECK(register_app() == UI_DONE && inits == 1 && alls == 1);
    CHECK(is(APP "/sce_sys/param.json", "new param") && is(APP "/sce_sys/icon0.png", "icon"));
    CHECK(is(APP "/mount.lnk", "/data/homebrew/PPSA99072"));

    reset();
    listed = 2;
    CHECK(register_app() == UI_DONE && there(APP "/mount.lnk"));
    CHECK(wait(NULL) > 0);

    reset(); // taken, but not listed in time: the console may still be at it, so the folder stays
    skipped();
    CHECK(alls == 1 && is(APP "/mount.lnk", "/data/homebrew/PPSA99072") && there(APP "/sce_sys/param.json"));

    reset();
    init_rc = -1;
    skipped();
    CHECK(inits == 1 && !alls && !there(APP));

    reset();
    all_rc = -1;
    skipped();
    CHECK(alls == 1 && !there(APP) && there("./user/app"));

    reset(); // listed despite an error: the folder must stay
    all_rc = -1;
    listed = 1;
    CHECK(register_app() == UI_DONE && there(APP "/mount.lnk"));

    reset(); // someone else's mount.lnk
    CHECK(mkdir(APP, 0700) == 0);
    put(APP "/mount.lnk", "/data/homebrew/PPSA99072-other");
    skipped();
    CHECK(!inits && is(APP "/mount.lnk", "/data/homebrew/PPSA99072-other") && !there(APP "/sce_sys"));

    reset(); // ours, from a launcher, with files of its own: kept after a failure
    CHECK(mkdir(APP, 0700) == 0 && mkdir(APP "/sce_sys", 0700) == 0);
    put(APP "/mount.lnk", "/data/homebrew/PPSA99072");
    put(APP "/sce_sys/param.json", "their param");
    put(APP "/other", "x");
    CHECK(chmod(APP "/sce_sys/param.json", 0600) == 0 && chmod(APP, 0750) == 0);
    all_rc = -1;
    skipped();
    CHECK(alls == 1 && is(APP "/mount.lnk", "/data/homebrew/PPSA99072") && is(APP "/other", "x"));
    CHECK(is(APP "/sce_sys/param.json", "their param") && !there(APP "/sce_sys/icon0.png"));
    CHECK(mode_of(APP "/sce_sys/param.json") == 0600 && mode_of(APP) == 0750);

    reset(); // neither link is followed
    CHECK(mkdir("./user/elsewhere", 0700) == 0 && symlink("../elsewhere", APP) == 0);
    skipped();
    CHECK(!inits && !there("./user/elsewhere/sce_sys"));
    reset();
    put("./user/target", "/data/homebrew/PPSA99072");
    CHECK(mkdir(APP, 0700) == 0 && symlink("../../target", APP "/mount.lnk") == 0);
    skipped();
    CHECK(!inits && there(APP "/mount.lnk") && !there(APP "/sce_sys"));

    reset(); // the installed metadata is unreadable: the new folders go again
    CHECK(rename("." INSTALL "/sce_sys", "./data/away") == 0);
    skipped();
    CHECK(!inits && !there(APP));
    CHECK(rename("./data/away", "." INSTALL "/sce_sys") == 0);

    reset(); // another mount.lnk turns up after the first look: it stays, ours goes
    appear = "/data/homebrew/OTHER";
    skipped();
    CHECK(!inits && is(APP "/mount.lnk", "/data/homebrew/OTHER") && !there(APP "/sce_sys"));
    reset(); // the same, but whoever wrote it registered the title too: nothing is removed under it
    appear = "/data/homebrew/OTHER";
    appear_listed = 1;
    CHECK(register_app() == UI_DONE && !inits && there(APP "/sce_sys/param.json"));
    reset(); // one like ours turns up: fine
    appear = "/data/homebrew/PPSA99072";
    listed = 1;
    CHECK(register_app() == UI_DONE && alls == 1);

    reset(); // a file someone put in place of ours is theirs
    meddle = replace_link;
    all_rc = -1;
    skipped();
    CHECK(is(APP "/mount.lnk", "theirs") && !there(APP "/sce_sys"));

    reset(); // our folder moved away and a link in its place: our files go, the link and the folder stay
    meddle = move_sce_sys;
    all_rc = -1;
    skipped();
    CHECK(there("./user/moved") && !there("./user/moved/icon0.png") && !there("./user/moved/param.json"));
    CHECK(there(APP "/sce_sys") && !there(APP "/mount.lnk"));

    reset(); // the same while the files are being written: nothing lands behind the link, nothing is called
    swap = 1;
    skipped();
    CHECK(!inits && !there("./user/unrelated/icon0.png") && !there("./user/unrelated/param.json"));
    CHECK(there("./user/moved") && !there("./user/moved/icon0.png") && !there("./user/moved/param.json"));

    reset(); // the umask does not decide the modes
    mode_t mask = umask(0077);
    listed = 1;
    CHECK(register_app() == UI_DONE);
    CHECK(mode_of(APP) == 0777 && mode_of(APP "/sce_sys") == 0777 && mode_of(APP "/mount.lnk") == 0777);
    CHECK(mode_of(APP "/sce_sys/param.json") == 0777 && mode_of(APP "/sce_sys/icon0.png") == 0777);
    umask(mask);
    reset();
    bad_chmod = 1;
    skipped();
    CHECK(!inits && !there(APP));

    reset(); // ShadowMount runs: nothing made, nothing called
    strcpy(procs[1].ki_comm, "ShadowMountPlus");
    skipped();
    CHECK(!inits && !alls && !there(APP));
    reset(); // by its thread name too
    strcpy(procs[1].ki_tdname, "shadowmount.elf");
    skipped();
    CHECK(!inits && !there(APP));
    reset(); // the old function stays as it was
    strcpy(procs[1].ki_comm, "ShadowMountPlus");
    appinst_title_dir = fake_title;
    CHECK(register_app() == UI_DONE && titles == 1);
    // No process list, or one that cannot be read to its end: ShadowMount may run, so nothing is tried.
    for (int i = 0; i < 4; i++) {
        reset();
        if (i < 2) no_list = i + 1;
        else short_list = i - 1;
        if (i == 3) procs[0].ki_structsize = (int)offsetof(struct kinfo_proc, ki_comm) + 10; // whole, but the name is cut
        skipped();
        CHECK(!inits && !alls && !there(APP));
    }
    reset(); // just long enough
    short_list = 2;
    procs[0].ki_structsize = (int)offsetof(struct kinfo_proc, ki_comm) + 11;
    listed = 1;
    CHECK(register_app() == UI_DONE && alls == 1);

    CHECK(chdir("/") == 0 && remove_tree(dir) == 0);
    puts("test_register: ok");
    return 0;
}
