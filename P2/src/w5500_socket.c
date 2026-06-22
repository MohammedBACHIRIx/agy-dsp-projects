/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Socket-Level API - Implementation
 *
 * TCP and UDP socket operations using the W5500 register driver.
 ***********************************************************************/
#include "w5500_socket.h"
#include "w5500_config.h"

#ifndef MATLAB_MEX_FILE
/*=====================================================================
 * TARGET BUILD — Real Hardware Implementation
 *=====================================================================*/

/*=====================================================================
 * TCP Functions
 *=====================================================================*/

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Open
 * Configure and open a socket in TCP mode.
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Open(Uint16 sn, Uint16 src_port)
{
    /* Set socket mode to TCP */
    W5500_WriteByte(Sn_MR, W5500_SOCKET_REG(sn), SOCK_MODE_TCP);

    /* Set source port (big-endian) */
    W5500_WriteWord(Sn_PORT, W5500_SOCKET_REG(sn), src_port);

    /* Issue OPEN command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_OPEN);
    DELAY_US(W5500_INIT_DELAY_US);

    /* Verify socket reached SOCK_INIT state */
    if (W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn)) != SOCK_INIT) {
        return -1;  /* Failed to open */
    }

    return 0;
}

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Connect
 * Initiate a TCP connection to a remote server (client mode).
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Connect(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port)
{
    Uint16 status;

    /* Set destination IP address (4 bytes) */
    W5500_WriteBytes(Sn_DIPR, W5500_SOCKET_REG(sn), dest_ip, 4);

    /* Set destination port (big-endian) */
    W5500_WriteWord(Sn_DPORT, W5500_SOCKET_REG(sn), dest_port);

    /* Issue CONNECT command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_CONNECT);

    /* Wait for connection established or failure */
    do {
        status = W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn));
        if (status == SOCK_CLOSED) {
            return -1;  /* Connection refused or timeout */
        }
    } while (status != SOCK_ESTABLISHED);

    return 0;
}

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Listen
 * Put socket in listen mode for incoming connections (server mode).
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Listen(Uint16 sn)
{
    /* Issue LISTEN command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_LISTEN);
    DELAY_US(W5500_INIT_DELAY_US);

    /* Verify socket is now listening */
    if (W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn)) != SOCK_LISTEN) {
        return -1;
    }

    return 0;
}

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Send
 * Send data bytes over an established TCP connection.
 *
 * Flow:
 *   1. Wait for TX buffer free space >= data length
 *   2. Read TX write pointer
 *   3. Write data to TX buffer at write pointer offset
 *   4. Advance TX write pointer
 *   5. Issue SEND command
 *   6. Wait for SEND_OK interrupt
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Send(Uint16 sn, Uint16 *data, Uint16 len)
{
    Uint16 free_size;
    Uint16 wr_ptr;
    Uint16 ir_val;

    /* 1. Wait for sufficient free space in TX buffer */
    do {
        free_size = W5500_ReadWord(Sn_TX_FSR, W5500_SOCKET_REG(sn));
    } while (free_size < len);

    /* 2. Read current TX write pointer */
    wr_ptr = W5500_ReadWord(Sn_TX_WR, W5500_SOCKET_REG(sn));

    /* 3. Write data to TX buffer at the write pointer offset */
    W5500_WriteBytes(wr_ptr, W5500_TX_BUF(sn), data, len);

    /* 4. Advance the TX write pointer */
    wr_ptr += len;
    W5500_WriteWord(Sn_TX_WR, W5500_SOCKET_REG(sn), wr_ptr);

    /* 5. Issue SEND command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_SEND);

    /* 6. Wait for SEND_OK flag in Sn_IR */
    do {
        ir_val = W5500_ReadByte(Sn_IR, W5500_SOCKET_REG(sn));

        /* Check for timeout */
        if (ir_val & SOCK_IR_TIMEOUT) {
            W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), SOCK_IR_TIMEOUT);
            return -1;
        }
    } while ((ir_val & SOCK_IR_SEND_OK) == 0);

    /* Clear SEND_OK interrupt flag */
    W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), SOCK_IR_SEND_OK);

    return (int16)len;
}

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Recv
 * Receive data from an established TCP connection.
 *
 * Flow:
 *   1. Check RX received size
 *   2. Read RX read pointer
 *   3. Read data from RX buffer
 *   4. Advance RX read pointer
 *   5. Issue RECV command
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Recv(Uint16 sn, Uint16 *buf, Uint16 max_len)
{
    Uint16 rx_size;
    Uint16 rd_ptr;
    Uint16 read_len;

    /* 1. Check how many bytes are available */
    rx_size = W5500_ReadWord(Sn_RX_RSR, W5500_SOCKET_REG(sn));
    if (rx_size == 0) {
        return 0;   /* No data available */
    }

    /* Clamp to buffer size */
    read_len = (rx_size > max_len) ? max_len : rx_size;

    /* 2. Read current RX read pointer */
    rd_ptr = W5500_ReadWord(Sn_RX_RD, W5500_SOCKET_REG(sn));

    /* 3. Read data from RX buffer at the read pointer offset */
    W5500_ReadBytes(rd_ptr, W5500_RX_BUF(sn), buf, read_len);

    /* 4. Advance the RX read pointer */
    rd_ptr += read_len;
    W5500_WriteWord(Sn_RX_RD, W5500_SOCKET_REG(sn), rd_ptr);

    /* 5. Issue RECV command to update W5500 internal pointers */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_RECV);

    return (int16)read_len;
}

/*---------------------------------------------------------------------
 * W5500_Socket_TCP_Close
 * Gracefully close a TCP socket.
 *---------------------------------------------------------------------*/
int16 W5500_Socket_TCP_Close(Uint16 sn)
{
    Uint16 timeout = 10000;

    /* Issue DISCONNECT command for graceful close */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_DISCONNECT);

    /* Wait for socket to close with timeout */
    while (W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn)) != SOCK_CLOSED) {
        if (--timeout == 0) {
            /* Force close on timeout */
            W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_CLOSE);
            break;
        }
    }

    /* Clear all interrupt flags */
    W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), 0xFF);

    return 0;
}

/*=====================================================================
 * UDP Functions
 *=====================================================================*/

/*---------------------------------------------------------------------
 * W5500_Socket_UDP_Open
 * Configure and open a socket in UDP mode.
 *---------------------------------------------------------------------*/
int16 W5500_Socket_UDP_Open(Uint16 sn, Uint16 src_port)
{
    /* Set socket mode to UDP */
    W5500_WriteByte(Sn_MR, W5500_SOCKET_REG(sn), SOCK_MODE_UDP);

    /* Set source port */
    W5500_WriteWord(Sn_PORT, W5500_SOCKET_REG(sn), src_port);

    /* Issue OPEN command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_OPEN);
    DELAY_US(W5500_INIT_DELAY_US);

    /* Verify socket is in UDP mode */
    if (W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn)) != SOCK_UDP) {
        return -1;  /* Failed to open */
    }

    return 0;
}

/*---------------------------------------------------------------------
 * W5500_Socket_UDP_SendTo
 * Send a UDP datagram to a specific IP and port.
 *---------------------------------------------------------------------*/
int16 W5500_Socket_UDP_SendTo(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port,
                               Uint16 *data, Uint16 len)
{
    Uint16 wr_ptr;
    Uint16 ir_val;

    /* Set destination IP and port */
    W5500_WriteBytes(Sn_DIPR, W5500_SOCKET_REG(sn), dest_ip, 4);
    W5500_WriteWord(Sn_DPORT, W5500_SOCKET_REG(sn), dest_port);

    /* Get current TX write pointer */
    wr_ptr = W5500_ReadWord(Sn_TX_WR, W5500_SOCKET_REG(sn));

    /* Write data to TX buffer */
    W5500_WriteBytes(wr_ptr, W5500_TX_BUF(sn), data, len);

    /* Advance TX write pointer */
    wr_ptr += len;
    W5500_WriteWord(Sn_TX_WR, W5500_SOCKET_REG(sn), wr_ptr);

    /* Issue SEND command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_SEND);

    /* Wait for SEND_OK */
    do {
        ir_val = W5500_ReadByte(Sn_IR, W5500_SOCKET_REG(sn));
        if (ir_val & SOCK_IR_TIMEOUT) {
            W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), SOCK_IR_TIMEOUT);
            return -1;
        }
    } while ((ir_val & SOCK_IR_SEND_OK) == 0);

    /* Clear SEND_OK flag */
    W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), SOCK_IR_SEND_OK);

    return (int16)len;
}

/*---------------------------------------------------------------------
 * W5500_Socket_UDP_RecvFrom
 * Receive a UDP datagram. The W5500 prepends an 8-byte header:
 *   [IP0 IP1 IP2 IP3 PORT_H PORT_L LEN_H LEN_L]
 *---------------------------------------------------------------------*/
int16 W5500_Socket_UDP_RecvFrom(Uint16 sn, Uint16 *buf, Uint16 max_len,
                                 Uint16 *src_ip, Uint16 *src_port)
{
    Uint16 rx_size;
    Uint16 rd_ptr;
    Uint16 header[8];
    Uint16 data_len;

    /* Check if data is available */
    rx_size = W5500_ReadWord(Sn_RX_RSR, W5500_SOCKET_REG(sn));
    if (rx_size == 0) {
        return 0;   /* No data */
    }

    /* Read current RX read pointer */
    rd_ptr = W5500_ReadWord(Sn_RX_RD, W5500_SOCKET_REG(sn));

    /* Read 8-byte UDP header from RX buffer */
    W5500_ReadBytes(rd_ptr, W5500_RX_BUF(sn), header, 8);
    rd_ptr += 8;

    /* Parse header fields */
    src_ip[0] = header[0];                          /* Source IP byte 0 */
    src_ip[1] = header[1];                          /* Source IP byte 1 */
    src_ip[2] = header[2];                          /* Source IP byte 2 */
    src_ip[3] = header[3];                          /* Source IP byte 3 */
    *src_port = (header[4] << 8) | header[5];       /* Source port */
    data_len  = (header[6] << 8) | header[7];       /* Data length */

    /* Clamp to buffer size */
    if (data_len > max_len) {
        data_len = max_len;
    }

    /* Read actual payload data */
    W5500_ReadBytes(rd_ptr, W5500_RX_BUF(sn), buf, data_len);
    rd_ptr += data_len;

    /* Update RX read pointer */
    W5500_WriteWord(Sn_RX_RD, W5500_SOCKET_REG(sn), rd_ptr);

    /* Issue RECV command */
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_RECV);

    return (int16)data_len;
}

/*---------------------------------------------------------------------
 * W5500_Socket_UDP_Close
 * Close a UDP socket.
 *---------------------------------------------------------------------*/
int16 W5500_Socket_UDP_Close(Uint16 sn)
{
    W5500_WriteByte(Sn_CR, W5500_SOCKET_REG(sn), SOCK_CMD_CLOSE);

    /* Wait for closed state */
    while (W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn)) != SOCK_CLOSED) { }

    /* Clear all interrupt flags */
    W5500_WriteByte(Sn_IR, W5500_SOCKET_REG(sn), 0xFF);

    return 0;
}

/*=====================================================================
 * Utility Functions
 *=====================================================================*/

Uint16 W5500_Socket_GetStatus(Uint16 sn)
{
    return W5500_ReadByte(Sn_SR, W5500_SOCKET_REG(sn));
}

#else
/*=====================================================================
 * SIMULATION BUILD — Stubs
 *=====================================================================*/

int16 W5500_Socket_TCP_Open(Uint16 sn, Uint16 src_port)
{
    (void)sn; (void)src_port; return 0;
}

int16 W5500_Socket_TCP_Connect(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port)
{
    (void)sn; (void)dest_ip; (void)dest_port; return 0;
}

int16 W5500_Socket_TCP_Listen(Uint16 sn)
{
    (void)sn; return 0;
}

int16 W5500_Socket_TCP_Send(Uint16 sn, Uint16 *data, Uint16 len)
{
    (void)sn; (void)data; return (int16)len;
}

int16 W5500_Socket_TCP_Recv(Uint16 sn, Uint16 *buf, Uint16 max_len)
{
    Uint16 i;
    (void)sn;
    for (i = 0; i < max_len; i++) buf[i] = 0;
    return 0;
}

int16 W5500_Socket_TCP_Close(Uint16 sn)
{
    (void)sn; return 0;
}

int16 W5500_Socket_UDP_Open(Uint16 sn, Uint16 src_port)
{
    (void)sn; (void)src_port; return 0;
}

int16 W5500_Socket_UDP_SendTo(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port,
                               Uint16 *data, Uint16 len)
{
    (void)sn; (void)dest_ip; (void)dest_port; (void)data;
    return (int16)len;
}

int16 W5500_Socket_UDP_RecvFrom(Uint16 sn, Uint16 *buf, Uint16 max_len,
                                 Uint16 *src_ip, Uint16 *src_port)
{
    Uint16 i;
    (void)sn;
    for (i = 0; i < max_len; i++) buf[i] = 0;
    for (i = 0; i < 4; i++) src_ip[i] = 0;
    *src_port = 0;
    return 0;
}

int16 W5500_Socket_UDP_Close(Uint16 sn)
{
    (void)sn; return 0;
}

Uint16 W5500_Socket_GetStatus(Uint16 sn)
{
    (void)sn; return SOCK_CLOSED;
}

#endif /* MATLAB_MEX_FILE */
