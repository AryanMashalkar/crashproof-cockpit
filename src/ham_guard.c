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
#include <ha/ham.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s \"/abs/path/vehicle_speed [args]\"\n", argv[0]);
        return EXIT_FAILURE;
    }
    /* keep one connection open, else the handles below fail with EBADF */
    if (ham_connect(0) == -1) { perror("ham_connect"); return EXIT_FAILURE; }
    /* pid -1: not running yet, HAM launches it */
    ham_entity_t *ent = ham_attach("vehicle_speed", 0, -1, argv[1], 0);
    if (!ent) { perror("ham_attach"); return EXIT_FAILURE; }
    ham_condition_t *cond = ham_condition(ent, CONDDEATH, "death", HREARMAFTERRESTART);
    if (!cond) { perror("ham_condition"); return EXIT_FAILURE; }
    if (!ham_action_restart(cond, "restart", argv[1], HREARMAFTERRESTART)) {
        perror("ham_action_restart");
        return EXIT_FAILURE;
    }
    ham_disconnect(0);
    printf("ham_guard: watching vehicle_speed\n");
    return EXIT_SUCCESS;
}
