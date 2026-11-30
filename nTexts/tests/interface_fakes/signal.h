#ifndef NTEXTS_INTERFACE_TEST_SIGNAL_H
#define NTEXTS_INTERFACE_TEST_SIGNAL_H

#define SIGSEGV 11
#define SIGABRT 6
#define SIGBUS 7
#define SIGILL 4
#define SIGFPE 8
#define SIG_DFL ((void (*)(int))0)

void (*signal(int sig, void (*handler)(int)))(int);

#endif
