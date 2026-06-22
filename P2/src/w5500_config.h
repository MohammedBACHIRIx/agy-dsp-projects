/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Configuration Header
 *
 * All user-configurable settings for the W5500 Ethernet module:
 * network parameters, GPIO pin assignments, and SPI baud rate.
 * Edit these values to match your hardware setup.
 ***********************************************************************/
#ifndef W5500_CONFIG_H
#define W5500_CONFIG_H

/*=====================================================================
 * Network Configuration
 *=====================================================================*/

/* Source MAC Address (must be unique on your local network) */
#define W5500_MAC_0     0x00
#define W5500_MAC_1     0x08
#define W5500_MAC_2     0xDC
#define W5500_MAC_3     0x01
#define W5500_MAC_4     0x02
#define W5500_MAC_5     0x03

/* Source IP Address (DSP board's IP) */
#define W5500_IP_0      192
#define W5500_IP_1      168
#define W5500_IP_2      1
#define W5500_IP_3      100

/* Gateway IP Address */
#define W5500_GW_0      192
#define W5500_GW_1      168
#define W5500_GW_2      1
#define W5500_GW_3      1

/* Subnet Mask */
#define W5500_SUB_0     255
#define W5500_SUB_1     255
#define W5500_SUB_2     255
#define W5500_SUB_3     0

/* Remote (PC / Server) IP Address */
#define W5500_REMOTE_IP_0   192
#define W5500_REMOTE_IP_1   168
#define W5500_REMOTE_IP_2   1
#define W5500_REMOTE_IP_3   10

/*=====================================================================
 * Port Configuration
 *=====================================================================*/
#define W5500_LOCAL_PORT    5000
#define W5500_REMOTE_PORT   5000

/*=====================================================================
 * Socket Configuration
 *=====================================================================*/
#define W5500_SOCKET_NUM    0       /* Primary socket number (0-7) */
#define W5500_TX_BUF_KB     2       /* TX buffer size in KB per socket */
#define W5500_RX_BUF_KB     2       /* RX buffer size in KB per socket */
#define W5500_NUM_SOCKETS   8       /* Total number of W5500 sockets */

/*=====================================================================
 * SPI Configuration
 *=====================================================================*/
/* SPI Baud Rate Register value
 * SPI Clock = LSPCLK / (SPIBRR + 1)
 * LSPCLK = 150MHz / 4 = 37.5 MHz (default F28335 config)
 *
 * SPIBRR = 6  -> SPI Clock = 37.5 / 7  = ~5.36 MHz  (safe start)
 * SPIBRR = 3  -> SPI Clock = 37.5 / 4  = ~9.38 MHz
 * SPIBRR = 1  -> SPI Clock = 37.5 / 2  = ~18.75 MHz (fast)
 */
#define W5500_SPI_BAUDRATE  6

/*=====================================================================
 * GPIO Pin Assignments
 *=====================================================================*/
#define W5500_CS_GPIO       57      /* Chip Select (manual, active LOW) */
#define W5500_RST_GPIO      63      /* Hardware Reset (active LOW) */
#define W5500_INT_GPIO      62      /* Interrupt input (optional) */

/* SPI-A pins (directly muxed, not user-configurable):
 * GPIO54 = SPISIMOA (MOSI)
 * GPIO55 = SPISOMIA (MISO)
 * GPIO56 = SPICLKA  (SCLK)
 */

/*=====================================================================
 * Timing Constants
 *=====================================================================*/
#define W5500_RESET_HOLD_US     500     /* Reset pulse width (us) */
#define W5500_RESET_DELAY_US    1600    /* Delay after reset release (us) */
#define W5500_INIT_DELAY_US     1000    /* Delay after socket open (us) */

#endif /* W5500_CONFIG_H */
