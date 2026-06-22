/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * W5500 Register-Level Driver - Implementation
 *
 * Implements the 3-phase SPI protocol for reading/writing W5500
 * registers and buffers. Also handles chip initialization.
 ***********************************************************************/
#include "w5500_driver.h"
#include "w5500_config.h"

#ifndef MATLAB_MEX_FILE
/*=====================================================================
 * TARGET BUILD — Real Hardware Implementation
 *=====================================================================*/

/*---------------------------------------------------------------------
 * W5500_WriteBytes
 * Write N bytes to the W5500 using the 3-phase SPI protocol.
 *
 * SPI Frame: [ADDR_H][ADDR_L][CTRL | WRITE][DATA_0]...[DATA_N-1]
 *---------------------------------------------------------------------*/
void W5500_WriteBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    Uint16 i;

    W5500_CS_Select();

    /* Phase 1: Address (16 bits, MSB first) */
    W5500_SPI_TransferByte((addr >> 8) & 0xFF);     /* Address high byte */
    W5500_SPI_TransferByte(addr & 0xFF);             /* Address low byte  */

    /* Phase 2: Control (BSB + Write + VDM) */
    W5500_SPI_TransferByte(ctrl_byte | W5500_WRITE_CMD);

    /* Phase 3: Data */
    for (i = 0; i < len; i++) {
        W5500_SPI_TransferByte(data[i] & 0xFF);
    }

    W5500_CS_Deselect();
}

/*---------------------------------------------------------------------
 * W5500_ReadBytes
 * Read N bytes from the W5500 using the 3-phase SPI protocol.
 *
 * SPI Frame: [ADDR_H][ADDR_L][CTRL | READ][DUMMY_0]...[DUMMY_N-1]
 * Received:  [  x   ][  x   ][  x  ][DATA_0]...[DATA_N-1]
 *---------------------------------------------------------------------*/
void W5500_ReadBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    Uint16 i;

    W5500_CS_Select();

    /* Phase 1: Address (16 bits, MSB first) */
    W5500_SPI_TransferByte((addr >> 8) & 0xFF);
    W5500_SPI_TransferByte(addr & 0xFF);

    /* Phase 2: Control (BSB + Read + VDM) */
    W5500_SPI_TransferByte(ctrl_byte | W5500_READ_CMD);

    /* Phase 3: Data (send dummy 0x00, read response) */
    for (i = 0; i < len; i++) {
        data[i] = W5500_SPI_TransferByte(0x00);
    }

    W5500_CS_Deselect();
}

/*---------------------------------------------------------------------
 * Convenience wrappers for single byte and 16-bit word access
 *---------------------------------------------------------------------*/
void W5500_WriteByte(Uint16 addr, Uint16 ctrl_byte, Uint16 value)
{
    Uint16 data = value & 0xFF;
    W5500_WriteBytes(addr, ctrl_byte, &data, 1);
}

Uint16 W5500_ReadByte(Uint16 addr, Uint16 ctrl_byte)
{
    Uint16 data;
    W5500_ReadBytes(addr, ctrl_byte, &data, 1);
    return data;
}

void W5500_WriteWord(Uint16 addr, Uint16 ctrl_byte, Uint16 value)
{
    /* W5500 uses big-endian byte order: write MSB first */
    W5500_WriteByte(addr,     ctrl_byte, (value >> 8) & 0xFF);
    W5500_WriteByte(addr + 1, ctrl_byte, value & 0xFF);
}

Uint16 W5500_ReadWord(Uint16 addr, Uint16 ctrl_byte)
{
    Uint16 high_byte, low_byte;
    high_byte = W5500_ReadByte(addr,     ctrl_byte);
    low_byte  = W5500_ReadByte(addr + 1, ctrl_byte);
    return (high_byte << 8) | low_byte;
}

/*---------------------------------------------------------------------
 * W5500_VerifyChip
 * Read the Version Register to verify SPI communication.
 * The W5500 Version Register (0x0039) should always return 0x04.
 *---------------------------------------------------------------------*/
Uint16 W5500_VerifyChip(void)
{
    Uint16 version;
    version = W5500_ReadByte(W5500_VERSIONR, W5500_COMMON_REG);
    return (version == 0x04) ? 1 : 0;
}

/*---------------------------------------------------------------------
 * W5500_Init
 * Complete W5500 initialization sequence:
 *   1. Hardware reset
 *   2. Software reset
 *   3. Verify chip communication
 *   4. Configure network parameters (MAC, IP, GW, Subnet)
 *   5. Configure socket buffer allocation
 *---------------------------------------------------------------------*/
void W5500_Init(void)
{
    Uint16 i;

    /* Network configuration arrays from config defines */
    Uint16 mac[6] = {W5500_MAC_0, W5500_MAC_1, W5500_MAC_2,
                     W5500_MAC_3, W5500_MAC_4, W5500_MAC_5};
    Uint16 ip[4]  = {W5500_IP_0,  W5500_IP_1,  W5500_IP_2,  W5500_IP_3};
    Uint16 gw[4]  = {W5500_GW_0,  W5500_GW_1,  W5500_GW_2,  W5500_GW_3};
    Uint16 sub[4] = {W5500_SUB_0, W5500_SUB_1, W5500_SUB_2, W5500_SUB_3};

    /*--- Step 1: Hardware Reset ---*/
    W5500_HardReset();

    /*--- Step 2: Software Reset ---*/
    W5500_WriteByte(W5500_MR, W5500_COMMON_REG, 0x80);  /* Bit 7 = RST */
    DELAY_US(W5500_RESET_DELAY_US);

    /*--- Step 3: Verify Chip ---*/
    if (!W5500_VerifyChip()) {
        /* SPI communication failed!
         * Checklist:
         *   - Wiring: MOSI/MISO/SCLK/CS connected?
         *   - GPIO MUX: GPBMUX2 set correctly?
         *   - Clock polarity: SPI Mode 0 (CPOL=0, CPHA=0)?
         *   - Power: 3.3V on W5500 VCC?
         *   - Common ground between DSP and W5500?
         * Halt here — do NOT proceed with bad SPI. */
        while (1) { }
    }

    /*--- Step 4: Configure Network Parameters ---*/
    W5500_WriteBytes(W5500_GAR,  W5500_COMMON_REG, gw,  4);   /* Gateway */
    W5500_WriteBytes(W5500_SUBR, W5500_COMMON_REG, sub, 4);   /* Subnet */
    W5500_WriteBytes(W5500_SHAR, W5500_COMMON_REG, mac, 6);   /* MAC */
    W5500_WriteBytes(W5500_SIPR, W5500_COMMON_REG, ip,  4);   /* Source IP */

    /*--- Step 5: Configure Socket Buffer Sizes ---*/
    /* Allocate configured buffer sizes to the primary socket */
    W5500_WriteByte(Sn_TXBUF_SIZE, W5500_SOCKET_REG(W5500_SOCKET_NUM),
                    W5500_TX_BUF_KB);
    W5500_WriteByte(Sn_RXBUF_SIZE, W5500_SOCKET_REG(W5500_SOCKET_NUM),
                    W5500_RX_BUF_KB);

    /* Set all other sockets to 0KB to free buffer memory */
    for (i = 0; i < W5500_NUM_SOCKETS; i++) {
        if (i != W5500_SOCKET_NUM) {
            W5500_WriteByte(Sn_TXBUF_SIZE, W5500_SOCKET_REG(i), 0);
            W5500_WriteByte(Sn_RXBUF_SIZE, W5500_SOCKET_REG(i), 0);
        }
    }
}

#else
/*=====================================================================
 * SIMULATION BUILD — Stubs for MATLAB/Simulink Desktop
 *=====================================================================*/

void W5500_WriteBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    (void)addr; (void)ctrl_byte; (void)data; (void)len;
}

void W5500_ReadBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    Uint16 i;
    (void)addr; (void)ctrl_byte;
    for (i = 0; i < len; i++) data[i] = 0x00;
}

void W5500_WriteByte(Uint16 addr, Uint16 ctrl_byte, Uint16 value)
{
    (void)addr; (void)ctrl_byte; (void)value;
}

Uint16 W5500_ReadByte(Uint16 addr, Uint16 ctrl_byte)
{
    (void)addr; (void)ctrl_byte;
    return 0x00;
}

void W5500_WriteWord(Uint16 addr, Uint16 ctrl_byte, Uint16 value)
{
    (void)addr; (void)ctrl_byte; (void)value;
}

Uint16 W5500_ReadWord(Uint16 addr, Uint16 ctrl_byte)
{
    (void)addr; (void)ctrl_byte;
    return 0x0000;
}

Uint16 W5500_VerifyChip(void)
{
    return 1;   /* Always pass in simulation */
}

void W5500_Init(void)
{
    /* Nothing to initialize in simulation */
}

#endif /* MATLAB_MEX_FILE */
