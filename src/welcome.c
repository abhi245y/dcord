// SPDX-License-Identifier: AGPL-3.0-or-later
#include "welcome.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "log.h"
#include "prefs.h"
#include "update.h"

// pages: the newest set seen, 0 while a welcome is unfinished, -1 none yet.
// checked: the version whose system check was finished.
typedef struct {
    int pages;
    char checked[64];
} mark;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static mark now;
static char file[220], version[64];

static void parse(const char *line, void *ctx)
{
    mark *m = ctx;
    int pages;
    char junk;
    if (sscanf(line, "pages %d %c", &pages, &junk) == 1 && pages >= 0)
        m->pages = pages;
    else
        sscanf(line, "checked %63s", m->checked);
}

static int save(const mark *m)
{
    char text[128];
    int n = 0;
    if (m->pages >= 0)
        n = snprintf(text, sizeof text, "pages %d\n", m->pages);
    if (m->checked[0])
        n += snprintf(text + n, sizeof text - (size_t)n, "checked %s\n", m->checked);
    return prefs_save_file(file, text, (size_t)n);
}

void welcome_load(const char *data_dir, int32_t user, int known, const char *v)
{
    pthread_mutex_lock(&lock);
    now = (mark){.pages = -1};
    snprintf(version, sizeof version, "%s", v);
    snprintf(file, sizeof file, "%s/welcome-%08x", data_dir, (unsigned)user);
    if (user < 0) {
        file[0] = 0;
        pthread_mutex_unlock(&lock);
        return;
    }
    if (prefs_read_lines(open(file, O_RDONLY | O_NONBLOCK | O_NOFOLLOW), parse, &now) != 0)
        now = (mark){.pages = -1};
    const int fresh = now.pages < 0 && !now.checked[0] && !known;
    if (fresh) {
        // Saved at once: the sign-in and the settings made during the welcome would make the next
        // start look like an update.
        now.pages = 0;
        if (save(&now) == 0)
            prefs_set("overlay_menu", 0); // only here: a choice made later is the user's
    } else if (now.checked[0] && update_version_cmp(now.checked, version) > 0) {
        snprintf(now.checked, sizeof now.checked, "%s", version); // went back: the next update shows it again
        save(&now);
    }
    LOG("welcome: pages %d of %d, checked %s%s", now.pages, WELCOME_PAGES, now.checked[0] ? now.checked : "-",
        fresh ? ", new user" : "");
    pthread_mutex_unlock(&lock);
}

const char *welcome_kind(void)
{
    pthread_mutex_lock(&lock);
    const int pages = file[0] ? now.pages : WELCOME_PAGES;
    pthread_mutex_unlock(&lock);
    return pages == 0 ? "new" : pages < WELCOME_PAGES ? "upgrade" : "";
}

int welcome_check(void)
{
    pthread_mutex_lock(&lock);
    const int due = file[0] && (!now.checked[0] || update_version_cmp(version, now.checked) > 0);
    pthread_mutex_unlock(&lock);
    return due;
}

int welcome_seen(int pages, int check)
{
    pthread_mutex_lock(&lock);
    if (pages)
        now.pages = WELCOME_PAGES;
    if (check)
        snprintf(now.checked, sizeof now.checked, "%s", version);
    const int saved = file[0] ? save(&now) : -1; // seen for this run even if it cannot be saved
    pthread_mutex_unlock(&lock);
    return saved;
}
