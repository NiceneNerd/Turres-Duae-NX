/* One memory card image and one settings file per account (2026-11-26).
 *
 * The Switch's own save data is per title, not per user: every account on the console shares one
 * save for a game, so a forwarder cannot give the accounts separate progress. This port keeps its
 * memory card as a plain file, so it can: the file is named after the account's UID.
 *
 * The player's existing save lives in the shared card_a.raw. The first account to launch adopts it
 * (the progress follows the player); a later account gets its own card, so the accounts have
 * separate progress. The claim is recorded in card_a.owner, so a second account never steals the
 * first one's save. The settings file is seeded from the shared settings.ini the same way.
 *
 * Portable: the platform layer supplies the account's UID (Switch: the account service) and the
 * base directory; with no UID nothing happens and the shared files are used, as before. */
#include <stdio.h>
#include <string.h>

#include "runtime.h"

static int account_file_exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int account_copy_file(const char* from, const char* to) {
    FILE* a = fopen(from, "rb");
    if (!a) return 0;
    FILE* b = fopen(to, "wb");
    if (!b) {
        fclose(a);
        return 0;
    }
    static char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, a)) > 0) {
        if (fwrite(buf, 1, n, b) != n) {
            fclose(a);
            fclose(b);
            return 0;
        }
    }
    fclose(a);
    fclose(b);
    return 1;
}

void account_files_prepare(const char* base_dir, const char* uid_hex, const char* nickname) {
    if (!base_dir || !uid_hex || !uid_hex[0]) return;
    char acc[512], legacy[512], owner[512], sacc[512], shared[512];
    snprintf(acc, sizeof acc, "%s/saves/card_%s.raw", base_dir, uid_hex);
    snprintf(legacy, sizeof legacy, "%s/saves/card_a.raw", base_dir);
    snprintf(owner, sizeof owner, "%s/saves/card_a.owner", base_dir);
    if (!account_file_exists(acc) && account_file_exists(legacy)) {
        char who[64] = "";
        FILE* f = fopen(owner, "r");
        if (f) {
            if (fgets(who, sizeof who, f)) who[strcspn(who, "\r\n")] = 0;
            fclose(f);
        }
        if (!who[0] || strcmp(who, uid_hex) == 0) {
            /* the shared card is unclaimed, or it was ours and our own file is gone */
            if (account_copy_file(legacy, acc)) {
                f = fopen(owner, "w");
                if (f) {
                    fprintf(f, "%s\n", uid_hex);
                    fclose(f);
                }
                rt_log("[card] account '%s' adopted the shared save file as %s", nickname && nickname[0] ? nickname : "?",
                       acc);
            }
        } else {
            rt_log("[card] the shared save file belongs to account %s: this account starts its own", who);
        }
    }
    /* the settings: each account gets its own file, seeded with the shared one */
    snprintf(sacc, sizeof sacc, "%s/settings_%s.ini", base_dir, uid_hex);
    snprintf(shared, sizeof shared, "%s/settings.ini", base_dir);
    if (!account_file_exists(sacc) && account_file_exists(shared)) {
        if (account_copy_file(shared, sacc))
            rt_log("[settings] account '%s' seeded %s from the shared settings",
                   nickname && nickname[0] ? nickname : "?", sacc);
    }
}
