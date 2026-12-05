#ifndef ASTRAL_PS5_SIGNAL_H
#define ASTRAL_PS5_SIGNAL_H

// Install process handlers and a signal stack for the calling thread.
int ps5_signal_install(void);
int ps5_signal_thread_init(void);

#endif
