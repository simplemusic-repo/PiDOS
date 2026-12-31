/* pi5.h -- what the board of a Raspberry Pi 5 and 500 needs and the others do not (pi5.cpp) */
#ifndef _pi5_h
#define _pi5_h
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* the radio: its power switches, its pins, and this board's own addresses (0: not known) */
void pi5_wlan_power(int on);
void pi5_wlan_pins(void);
const uint8_t *pi5_wlan_mac(void);
void pi5_bt_power(int on);
void pi5_bt_pins(void);
const uint8_t *pi5_bt_addr(void);		/* the lowest byte first */
#define PI5_SDIO	0x1001100000ull		/* the controller WLAN hangs on */
#define PI5_BT_UART	0x107D50C000ull
#ifdef __cplusplus
}
void Pi5CardPower (void);			// before the SD card is started
void Pi5Fan (unsigned nTemperature);		// once a second
#endif
#endif
