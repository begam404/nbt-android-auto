/* Syntax-check stand-in for the QNX <spawn.h> (tests/host/check_plugin.sh only; never on the head unit). */
#ifndef REQ091_STUB_SPAWN_H
#define REQ091_STUB_SPAWN_H
#include <signal.h>
#include <sys/types.h>
struct inheritance {
    unsigned flags;
    pid_t pgroup;
    sigset_t sigdefault;
    sigset_t sigmask;
};
#define SPAWN_SETGROUP 0x01
#define SPAWN_SETSIGDEF 0x02
#define SPAWN_SETSIGMASK 0x04
#define SPAWN_NOZOMBIE 0x08
#define SPAWN_NEWPGROUP 0x10
pid_t spawn(const char*, int, const int*, const struct inheritance*, char* const*, char* const*);
#endif
