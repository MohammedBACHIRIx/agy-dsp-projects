/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * SPI Abstraction Layer - Implementation
 *
 * Low-level SPI and GPIO functions for F28335 <-> W5500 communication.
 ***********************************************************************/
#include "w5500_spi.h"
#include "w5500_config.h"

#ifndef MATLAB_MEX_FILE
/*=====================================================================
 * TARGET BUILD — Real Hardware Implementation
 *=====================================================================*/

/*---------------------------------------------------------------------
 * W5500_GPIO_Init
 * Configure all GPIO pins for SPI-A and W5500 control.
 *---------------------------------------------------------------------*/
void W5500_GPIO_Init(void)
{
    EALLOW;

    /*--- SPI-A Functional Pins (MUX value = 1) ---*/

    /* GPIO54 = SPISIMOA (Master Out / Slave In) */
    GpioCtrlRegs.GPBMUX2.bit.GPIO54 = 1;    /* SPI function */
    GpioCtrlRegs.GPBPUD.bit.GPIO54  = 0;    /* Enable pull-up */

    /* GPIO55 = SPISOMIA (Master In / Slave Out) */
    GpioCtrlRegs.GPBMUX2.bit.GPIO55 = 1;    /* SPI function */
    GpioCtrlRegs.GPBPUD.bit.GPIO55  = 0;    /* Enable pull-up */
    GpioCtrlRegs.GPBQSEL2.bit.GPIO55 = 3;   /* Async input qualification */

    /* GPIO56 = SPICLKA (SPI Clock) */
    GpioCtrlRegs.GPBMUX2.bit.GPIO56 = 1;    /* SPI function */
    GpioCtrlRegs.GPBPUD.bit.GPIO56  = 0;    /* Enable pull-up */

    /*--- Manual Chip Select on GPIO57 ---*/
    /* IMPORTANT: We use GPIO mode (MUX=0), NOT the hardware SPISTE,
     * because the W5500 requires CS held LOW for the entire multi-byte
     * SPI frame (address + control + data). Hardware SPISTE toggles
     * per byte which would break the W5500 protocol. */
    GpioCtrlRegs.GPBMUX2.bit.GPIO57 = 0;    /* GPIO mode */
    GpioCtrlRegs.GPBDIR.bit.GPIO57  = 1;    /* Output */
    GpioDataRegs.GPBSET.bit.GPIO57  = 1;    /* Default HIGH (deselected) */

    /*--- W5500 Hardware Reset on GPIO63 ---*/
    GpioCtrlRegs.GPBMUX2.bit.GPIO63 = 0;    /* GPIO mode */
    GpioCtrlRegs.GPBDIR.bit.GPIO63  = 1;    /* Output */
    GpioDataRegs.GPBSET.bit.GPIO63  = 1;    /* Default HIGH (not in reset) */

    /*--- W5500 Interrupt on GPIO62 (optional, active LOW) ---*/
    GpioCtrlRegs.GPBMUX2.bit.GPIO62 = 0;    /* GPIO mode */
    GpioCtrlRegs.GPBDIR.bit.GPIO62  = 0;    /* Input */
    GpioCtrlRegs.GPBPUD.bit.GPIO62  = 0;    /* Enable pull-up */

    EDIS;
}

/*---------------------------------------------------------------------
 * W5500_SPI_Init
 * Initialize SPI-A: Master, Mode 0, 8-bit, FIFO enabled.
 *---------------------------------------------------------------------*/
void W5500_SPI_Init(void)
{
    /* Step 1: Put SPI in reset to allow configuration */
    SpiaRegs.SPICCR.all = 0x0000;

    /* Step 2: Configure operation control register
     * Bit 0: SPIINTENA = 0 (interrupt disabled)
     * Bit 1: TALK      = 1 (enable transmission)
     * Bit 2: MASTER    = 1 (master mode)
     * Bit 3: CLK_PHASE = 0 (normal phase, CPHA=0)
     */
    SpiaRegs.SPICTL.all = 0x0006;

    /* Step 3: Set baud rate from configuration */
    SpiaRegs.SPIBRR = W5500_SPI_BAUDRATE;

    /* Step 4: Configure character length and clock polarity
     * SPICHAR = 7 means 8-bit characters (N-1 encoding)
     * CLKPOLARITY = 0 means clock idle LOW (CPOL=0)
     * Combined with CPHA=0 above => SPI Mode 0
     */
    SpiaRegs.SPICCR.bit.SPICHAR = 7;
    SpiaRegs.SPICCR.bit.CLKPOLARITY = 0;

    /* Step 5: Configure SPI FIFO for smoother operation */
    SpiaRegs.SPIFFTX.all = 0xE040;  /* Enable FIFO, clear TX FIFO */
    SpiaRegs.SPIFFRX.all = 0x2044;  /* Clear RX FIFO */
    SpiaRegs.SPIFFCT.all = 0x0000;  /* No FIFO transmit delay */

    /* Step 6: Release SPI from reset */
    SpiaRegs.SPICCR.bit.SPISWRESET = 1;

    /* Step 7: Release FIFO from reset */
    SpiaRegs.SPIFFTX.bit.TXFIFO = 1;
    SpiaRegs.SPIFFRX.bit.RXFIFORESET = 1;
}

/*---------------------------------------------------------------------
 * W5500_SPI_TransferByte
 * Send one byte and simultaneously receive one byte.
 *
 * CRITICAL: The F28335 SPI transmit buffer is LEFT-JUSTIFIED.
 * For 8-bit transfers, the data byte must be in bits [15:8].
 * We shift tx_data left by 8 bits before writing to SPITXBUF.
 *---------------------------------------------------------------------*/
Uint16 W5500_SPI_TransferByte(Uint16 tx_data)
{
    /* Left-justify the 8-bit data into the 16-bit transmit buffer */
    SpiaRegs.SPITXBUF = (tx_data << 8);

    /* Wait for receive FIFO to have data (transfer complete) */
    while (SpiaRegs.SPIFFRX.bit.RXFFST == 0) { }

    /* Read received byte (right-justify: mask to lower 8 bits) */
    return (SpiaRegs.SPIRXBUF & 0x00FF);
}

/*---------------------------------------------------------------------
 * W5500_CS_Select / W5500_CS_Deselect
 * Manual chip select control using GPIO57.
 *---------------------------------------------------------------------*/
void W5500_CS_Select(void)
{
    GpioDataRegs.GPBCLEAR.bit.GPIO57 = 1;   /* Drive CS LOW (active) */
}

void W5500_CS_Deselect(void)
{
    GpioDataRegs.GPBSET.bit.GPIO57 = 1;     /* Drive CS HIGH (inactive) */
}

/*---------------------------------------------------------------------
 * W5500_HardReset
 * Pulse the W5500 reset pin to perform a full hardware reset.
 *---------------------------------------------------------------------*/
void W5500_HardReset(void)
{
    /* Assert reset (active LOW) */
    GpioDataRegs.GPBCLEAR.bit.GPIO63 = 1;

    /* Hold reset for specified duration */
    DELAY_US(W5500_RESET_HOLD_US);

    /* Release reset */
    GpioDataRegs.GPBSET.bit.GPIO63 = 1;

    /* Wait for W5500 PLL to lock and internal init to complete */
    DELAY_US(W5500_RESET_DELAY_US);
}

#else
/*=====================================================================
 * SIMULATION BUILD — Stubs for MATLAB/Simulink Desktop Simulation
 *=====================================================================*/

void W5500_GPIO_Init(void) { /* No hardware in simulation */ }
void W5500_SPI_Init(void)  { /* No hardware in simulation */ }

Uint16 W5500_SPI_TransferByte(Uint16 tx_data)
{
    /* Return 0x04 so that W5500_VerifyChip() passes in simulation */
    (void)tx_data;
    return 0x04;
}

void W5500_CS_Select(void)   { /* No hardware in simulation */ }
void W5500_CS_Deselect(void) { /* No hardware in simulation */ }
void W5500_HardReset(void)   { /* No hardware in simulation */ }

#endif /* MATLAB_MEX_FILE */
