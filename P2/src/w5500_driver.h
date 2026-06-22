/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * W5500 Register-Level Driver - Header
 *
 * Provides register read/write access to the W5500 Ethernet controller
 * using the 3-phase SPI protocol (Address + Control + Data).
 ***********************************************************************/
#ifndef W5500_DRIVER_H
#define W5500_DRIVER_H

#include "w5500_spi.h"

/*=====================================================================
 * W5500 Common Register Addresses (Block Select = 00000)
 *=====================================================================*/
#define W5500_MR            0x0000  /* Mode Register (1 byte) */
#define W5500_GAR           0x0001  /* Gateway IP Address (4 bytes) */
#define W5500_SUBR          0x0005  /* Subnet Mask (4 bytes) */
#define W5500_SHAR          0x0009  /* Source MAC Address (6 bytes) */
#define W5500_SIPR          0x000F  /* Source IP Address (4 bytes) */
#define W5500_IR            0x0015  /* Interrupt Register */
#define W5500_IMR           0x0016  /* Interrupt Mask Register */
#define W5500_RTR           0x0019  /* Retry Time (2 bytes) */
#define W5500_RCR           0x001B  /* Retry Count */
#define W5500_PHYCFGR       0x002E  /* PHY Configuration Register */
#define W5500_VERSIONR      0x0039  /* Chip Version (read-only, = 0x04) */

/*=====================================================================
 * W5500 Socket Register Offsets (within each Socket Register Block)
 *=====================================================================*/
#define Sn_MR               0x0000  /* Socket Mode Register */
#define Sn_CR               0x0001  /* Socket Command Register */
#define Sn_IR               0x0002  /* Socket Interrupt Register */
#define Sn_SR               0x0003  /* Socket Status Register */
#define Sn_PORT             0x0004  /* Source Port (2 bytes) */
#define Sn_DHAR             0x0006  /* Dest MAC Address (6 bytes) */
#define Sn_DIPR             0x000C  /* Dest IP Address (4 bytes) */
#define Sn_DPORT            0x0010  /* Dest Port (2 bytes) */
#define Sn_MSSR             0x0012  /* Max Segment Size (2 bytes) */
#define Sn_PROTO            0x0014  /* IP Protocol (RAW mode) */
#define Sn_TOS              0x0015  /* Type of Service */
#define Sn_TTL              0x0016  /* Time to Live */
#define Sn_RXBUF_SIZE       0x001E  /* RX Buffer Size (KB) */
#define Sn_TXBUF_SIZE       0x001F  /* TX Buffer Size (KB) */
#define Sn_TX_FSR           0x0020  /* TX Free Size (2 bytes) */
#define Sn_TX_RD            0x0022  /* TX Read Pointer (2 bytes) */
#define Sn_TX_WR            0x0024  /* TX Write Pointer (2 bytes) */
#define Sn_RX_RSR           0x0026  /* RX Received Size (2 bytes) */
#define Sn_RX_RD            0x0028  /* RX Read Pointer (2 bytes) */
#define Sn_RX_WR            0x002A  /* RX Write Pointer (2 bytes) */
#define Sn_IMR              0x002C  /* Socket Interrupt Mask */
#define Sn_FRAG             0x002D  /* Fragment Offset (2 bytes) */
#define Sn_KPALVTR          0x002F  /* Keep-Alive Timer */

/*=====================================================================
 * Block Select Byte (BSB) Macros for SPI Control Phase
 *
 * Control byte format:
 *   [BSB4 BSB3 BSB2 BSB1 BSB0 | RWB | OM1 OM0]
 *   BSB = Block Select (5 bits, shifted left by 3)
 *   RWB = Read(0) / Write(1)
 *   OM  = Operation Mode (00 = Variable Data Mode)
 *=====================================================================*/
#define W5500_COMMON_REG        (0x00 << 3)             /* BSB=00000 */
#define W5500_SOCKET_REG(s)     (((s)*4 + 1) << 3)      /* Socket n register */
#define W5500_TX_BUF(s)         (((s)*4 + 2) << 3)      /* Socket n TX buffer */
#define W5500_RX_BUF(s)         (((s)*4 + 3) << 3)      /* Socket n RX buffer */

/* Read/Write command bits (combined with OM=00 for VDM mode) */
#define W5500_WRITE_CMD         0x04    /* RWB=1, OM=00 */
#define W5500_READ_CMD          0x00    /* RWB=0, OM=00 */

/*=====================================================================
 * Socket Command Values (written to Sn_CR)
 *=====================================================================*/
#define SOCK_CMD_OPEN           0x01
#define SOCK_CMD_LISTEN         0x10
#define SOCK_CMD_CONNECT        0x04
#define SOCK_CMD_DISCONNECT     0x08
#define SOCK_CMD_CLOSE          0x10
#define SOCK_CMD_SEND           0x20
#define SOCK_CMD_SEND_MAC       0x21
#define SOCK_CMD_SEND_KEEP      0x22
#define SOCK_CMD_RECV           0x40

/*=====================================================================
 * Socket Status Values (read from Sn_SR)
 *=====================================================================*/
#define SOCK_CLOSED             0x00
#define SOCK_INIT               0x13
#define SOCK_LISTEN             0x14
#define SOCK_SYNSENT            0x15
#define SOCK_SYNRECV            0x16
#define SOCK_ESTABLISHED        0x17
#define SOCK_FIN_WAIT           0x18
#define SOCK_CLOSING            0x1A
#define SOCK_TIME_WAIT          0x1B
#define SOCK_CLOSE_WAIT         0x1C
#define SOCK_LAST_ACK           0x1D
#define SOCK_UDP                0x22
#define SOCK_MACRAW             0x42

/*=====================================================================
 * Socket Mode Values (written to Sn_MR)
 *=====================================================================*/
#define SOCK_MODE_CLOSED        0x00
#define SOCK_MODE_TCP           0x01
#define SOCK_MODE_UDP           0x02
#define SOCK_MODE_MACRAW        0x04

/*=====================================================================
 * Socket Interrupt Bit Masks (Sn_IR)
 *=====================================================================*/
#define SOCK_IR_SEND_OK         0x10
#define SOCK_IR_TIMEOUT         0x08
#define SOCK_IR_RECV            0x04
#define SOCK_IR_DISCON          0x02
#define SOCK_IR_CON             0x01

/*=====================================================================
 * Function Prototypes
 *=====================================================================*/

/** @brief Write N bytes to the W5500. */
void W5500_WriteBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len);

/** @brief Read N bytes from the W5500. */
void W5500_ReadBytes(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len);

/** @brief Write a single byte to the W5500. */
void W5500_WriteByte(Uint16 addr, Uint16 ctrl_byte, Uint16 value);

/** @brief Read a single byte from the W5500. */
Uint16 W5500_ReadByte(Uint16 addr, Uint16 ctrl_byte);

/** @brief Write a 16-bit word (big-endian: MSB first). */
void W5500_WriteWord(Uint16 addr, Uint16 ctrl_byte, Uint16 value);

/** @brief Read a 16-bit word (big-endian: MSB first). */
Uint16 W5500_ReadWord(Uint16 addr, Uint16 ctrl_byte);

/** @brief Verify SPI communication (Version Register should = 0x04). */
Uint16 W5500_VerifyChip(void);

/** @brief Full W5500 init: reset, verify, configure network & buffers. */
void W5500_Init(void);

#endif /* W5500_DRIVER_H */
