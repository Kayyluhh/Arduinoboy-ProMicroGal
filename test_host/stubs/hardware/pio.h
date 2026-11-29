#pragma once
// Stand-in for the PIO claim state, so the PIO-USB block choice can be tested.
#define NUM_PIOS 3
#define NUM_PIO_STATE_MACHINES 4
typedef int PIO;
typedef unsigned int uint;
extern bool g_smClaimed[NUM_PIOS][NUM_PIO_STATE_MACHINES];
inline PIO pio_get_instance(unsigned n) { return (PIO)n; }
inline bool pio_sm_is_claimed(PIO pio, unsigned sm) { return g_smClaimed[pio][sm]; }
