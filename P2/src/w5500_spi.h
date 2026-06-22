/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * SPI Abstraction Layer - Header
 *
 * Provides low-level SPI communication and GPIO control for the W5500.
 * Uses SPI-A peripheral on the F28335.
 ***********************************************************************/
#ifndef W5500_SPI_H
#define W5500_SPI_H

/*---------------------------------------------------------------------
 * Platform-dependent type definitions
 *---------------------------------------------------------------------*/
#ifndef MATLAB_MEX_FILE
    /* Target build: use TI C2000 headers */
    #include "DSP2833x_Device.h"
    #include "DSP2833x_Examples.h"
#else
    /* Simulation build: provide portable type definitions */
    typedef unsigned short  Uint16;
    typedef unsigned long   Uint32;
    typedef short           int16;
    typedef long            int32;
    #define EALLOW
    #define EDIS
    #define DELAY_US(x)
#endif

/*---------------------------------------------------------------------
 * Function Prototypes
 *---------------------------------------------------------------------*/

/**
 * @brief Initialize GPIO pins for SPI-A and W5500 control signals.
 *
 * Configures:
 *   GPIO54 -> SPISIMOA (MOSI)
 *   GPIO55 -> SPISOMIA (MISO)
 *   GPIO56 -> SPICLKA  (SCLK)
 *   GPIO57 -> Manual CS output (active LOW)
 *   GPIO63 -> W5500 Reset output (active LOW)
 *   GPIO62 -> W5500 Interrupt input (optional)
 */
void W5500_GPIO_Init(void);

/**
 * @brief Initialize SPI-A peripheral in Master mode.
 *
 * Configures SPI Mode 0 (CPOL=0, CPHA=0), 8-bit character length,
 * FIFO enabled, baud rate set by W5500_SPI_BAUDRATE in config.
 */
void W5500_SPI_Init(void);

/**
 * @brief Transfer one byte over SPI (full-duplex).
 *
 * @param tx_data  Byte to transmit (0x00-0xFF)
 * @return         Byte received from slave
 *
 * @note The F28335 SPI TXBUF is LEFT-JUSTIFIED for 8-bit mode.
 *       This function handles the shift internally.
 */
Uint16 W5500_SPI_TransferByte(Uint16 tx_data);

/**
 * @brief Assert W5500 chip select (drive CS LOW).
 */
void W5500_CS_Select(void);

/**
 * @brief Deassert W5500 chip select (drive CS HIGH).
 */
void W5500_CS_Deselect(void);

/**
 * @brief Perform hardware reset of the W5500.
 *
 * Pulses the RST pin LOW for W5500_RESET_HOLD_US, then waits
 * W5500_RESET_DELAY_US for the PLL to lock.
 */
void W5500_HardReset(void);

#endif /* W5500_SPI_H */
