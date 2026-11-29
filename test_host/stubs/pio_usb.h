#pragma once
#ifndef PIO_USB_STUB_DONE
#define PIO_USB_STUB_DONE
#include <cstdint>
typedef struct { uint8_t pin_dp, pio_tx_num, sm_tx, tx_ch, pio_rx_num, sm_rx, sm_eop; } pio_usb_configuration_t;
#define PIO_USB_DEFAULT_CONFIG {0, 0, 0, 0, 0, 1, 2}
#endif
