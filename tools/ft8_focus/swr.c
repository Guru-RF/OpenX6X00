// SPDX-License-Identifier: LGPL-2.1-or-later
#include "radio.c"

/* Run the GUI's trip on the stub radio without starting the radio thread. */
void fixture_swr_trip(void) {
    float swr = 4.0f;
    pthread_mutex_init(&control_mux, NULL);
    swr_trip_cb(&swr);
    pthread_mutex_destroy(&control_mux);
}
