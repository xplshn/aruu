#ifndef ARUU_REBOOT_H
#define ARUU_REBOOT_H

enum {
  REBOOT_HALT,
  REBOOT_POWEROFF,
  REBOOT_RESTART,
};

/* a backend per kernel: stop or restart the machine */
int machine_reboot(int how);

/* what init is sent to end the machine, so that it stops the services, ends every process and makes the root read-only
 * before the kernel is told: rats's signals, unless the build names another init's (ARUU_INIT_* in the environment of
 * genconfig.sh, as the paths are) */
#ifndef ARUU_INIT_HALT
#define ARUU_INIT_HALT SIGQUIT
#endif
#ifndef ARUU_INIT_POWEROFF
#define ARUU_INIT_POWEROFF SIGUSR1
#endif
#ifndef ARUU_INIT_RESTART
#define ARUU_INIT_RESTART SIGINT
#endif

/* asks init to end the machine as how says. 0, or -1 with errno when init could not be told */
int init_request(int how);

#endif
