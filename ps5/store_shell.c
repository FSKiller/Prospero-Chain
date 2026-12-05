/* Clean install shell for the owner-built PS5 port. Contains no game code. */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <unistd.h>

typedef struct {
    char prefix[45];
    char message[3075];
} Notice;

extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

int main(void) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message,
             "Prospero Chain setup: build from your own Astral Chain files on a PC, "
             "then copy the private title into /data/homebrew/PPSA99813. "
             "See github.com/FSKiller/Prospero-Chain");
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "Prospero Chain: clean setup shell; private game build required\n");
    fflush(stderr);
    sleep(8);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
