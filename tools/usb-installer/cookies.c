// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cookies.h"
#include "../../src/data_path_errors.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

#include <sqlite3.h>

// The browser may have these files open: change rows under SQLite's own locks, never
// delete or replace the files. secure_delete zeroes the removed values.
static int run(const char *dir, const char *file, const char *sql)
{
    char path[512];
    struct stat st;
    int n = snprintf(path, sizeof path, "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof path) return -1;
    errno = 0;
    if (lstat(path, &st) != 0) return data_path_absent_error(errno) ? 0 : -1;
    if (!S_ISREG(st.st_mode)) return -1;
    sqlite3 *db = NULL;
    int removed = -1;
    if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOFOLLOW, NULL) == SQLITE_OK) {
        sqlite3_busy_timeout(db, 2000);
        sqlite3_exec(db, "PRAGMA secure_delete=ON", NULL, NULL, NULL);
        if (sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK) removed = sqlite3_changes(db);
    }
    sqlite3_close(db);
    return removed;
}

#define SITE(d) "domain = '" d "' COLLATE NOCASE OR domain LIKE '%." d "'"

int cookies_clear_discord(const char *dir)
{
    int cookies = run(dir, "NKCookie.jar.db", "DELETE FROM Cookie WHERE " SITE("discord.com")
                      " OR " SITE("discordapp.com") " OR " SITE("discord.gg"));
    int page = run(dir, "local/https_discord.com_0.localstorage", "DELETE FROM ItemTable");
    return cookies < 0 || page < 0 ? -1 : cookies + page;
}
