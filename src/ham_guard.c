/*
 * ham_guard.c - ask the High Availability Manager to start vehicle_speed and
 * restart it whenever it dies. Needs `ham` already running.
 *
 * Usage: ham_guard "/abs/path/vehicle_speed -p 10"
 *
 * STATUS: runs on QNX SDP 8.0 (QEMU x86_64).
 */
#include <stdio.h>
#include <stdlib.h>
#define GUARD_HAM
#include "../kit/guard.h"

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s \"/abs/path/vehicle_speed [args]\"\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (guard_restart_on_death("vehicle_speed", argv[1]) == -1) {
        perror("guard_restart_on_death");
        return EXIT_FAILURE;
    }
    printf("ham_guard: watching vehicle_speed\n");
    return EXIT_SUCCESS;
}
