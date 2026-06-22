/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Standalone Bare-Metal Test Program (UDP Echo)
 *
 * This is a standalone test (no Simulink) that initializes the W5500
 * and runs a UDP echo server. Any UDP packet received on port 5000
 * is echoed back to the sender. Use this to verify hardware wiring
 * and SPI communication before moving to Simulink.
 *
 * Test from PC:
 *   python scripts/test_udp_pc.py
 *   or:  echo "hello" | nc -u 192.168.1.100 5000
 ***********************************************************************/

#include "DSP2833x_Device.h"
#include "DSP2833x_Examples.h"
#include "w5500_config.h"
#include "w5500_spi.h"
#include "w5500_driver.h"
#include "w5500_socket.h"

/*---------------------------------------------------------------------
 * main
 * Entry point: initialize system, configure W5500, run UDP echo loop.
 *---------------------------------------------------------------------*/
void main(void)
{
    Uint16 rx_buf[64];
    Uint16 src_ip[4];
    Uint16 src_port_val;
    int16  rx_len;

    /*=== System Initialization ===*/

    /* Initialize system control: PLL, WatchDog, peripheral clocks */
    InitSysCtrl();

    /* Disable CPU interrupts */
    DINT;

    /* Initialize PIE control registers */
    InitPieCtrl();

    /* Clear all CPU interrupt flags */
    IER = 0x0000;
    IFR = 0x0000;

    /* Initialize PIE vector table with default ISR pointers */
    InitPieVectTable();

    /*=== W5500 Hardware Initialization ===*/

    /* Configure GPIO pins for SPI-A and W5500 control */
    W5500_GPIO_Init();

    /* Initialize SPI-A peripheral (Master, Mode 0, 8-bit, ~5MHz) */
    W5500_SPI_Init();

    /* Initialize W5500: reset, verify, configure network */
    W5500_Init();

    /* Verify SPI communication by reading version register */
    if (!W5500_VerifyChip()) {
        /* FATAL: SPI communication failed.
         * Check: wiring, GPIO mux, power, ground, clock polarity.
         * Halt here — blinking an LED would be useful for debug. */
        while (1) { }
    }

    /*=== Open UDP Socket ===*/

    if (W5500_Socket_UDP_Open(0, W5500_LOCAL_PORT) != 0) {
        /* Failed to open UDP socket — halt */
        while (1) { }
    }

    /*=== Main Loop: UDP Echo Server ===*/

    for (;;) {
        /* Try to receive a UDP packet (non-blocking) */
        rx_len = W5500_Socket_UDP_RecvFrom(0, rx_buf, 64,
                                            src_ip, &src_port_val);

        if (rx_len > 0) {
            /* Echo the received data back to the sender */
            W5500_Socket_UDP_SendTo(0, src_ip, src_port_val,
                                     rx_buf, (Uint16)rx_len);
        }

        /* Small delay to avoid hammering the SPI bus */
        DELAY_US(100);
    }
}
