/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Socket-Level API - Header
 *
 * Provides TCP and UDP socket operations built on top of the
 * W5500 register-level driver. Supports connect, listen, send,
 * receive, and close for both TCP and UDP protocols.
 ***********************************************************************/
#ifndef W5500_SOCKET_H
#define W5500_SOCKET_H

#include "w5500_driver.h"

/*=====================================================================
 * TCP Socket Functions
 *=====================================================================*/

/**
 * @brief Open a socket in TCP mode.
 * @param sn        Socket number (0-7)
 * @param src_port  Local source port number
 * @return 0 on success, -1 on failure
 */
int16 W5500_Socket_TCP_Open(Uint16 sn, Uint16 src_port);

/**
 * @brief Initiate a TCP connection to a remote host (client mode).
 * @param sn        Socket number (must be opened first)
 * @param dest_ip   Destination IP address (4-byte array)
 * @param dest_port Destination port number
 * @return 0 on success, -1 on failure/timeout
 */
int16 W5500_Socket_TCP_Connect(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port);

/**
 * @brief Listen for incoming TCP connections (server mode).
 * @param sn  Socket number (must be opened first)
 * @return 0 on success, -1 on failure
 */
int16 W5500_Socket_TCP_Listen(Uint16 sn);

/**
 * @brief Send data over an established TCP connection.
 * @param sn    Socket number
 * @param data  Pointer to data byte array
 * @param len   Number of bytes to send
 * @return Number of bytes sent, or -1 on error
 */
int16 W5500_Socket_TCP_Send(Uint16 sn, Uint16 *data, Uint16 len);

/**
 * @brief Receive data from an established TCP connection.
 * @param sn       Socket number
 * @param buf      Pointer to receive buffer
 * @param max_len  Maximum number of bytes to receive
 * @return Number of bytes received (0 if no data), or -1 on error
 */
int16 W5500_Socket_TCP_Recv(Uint16 sn, Uint16 *buf, Uint16 max_len);

/**
 * @brief Close a TCP socket.
 * @param sn  Socket number
 * @return 0 on success
 */
int16 W5500_Socket_TCP_Close(Uint16 sn);

/*=====================================================================
 * UDP Socket Functions
 *=====================================================================*/

/**
 * @brief Open a socket in UDP mode.
 * @param sn        Socket number (0-7)
 * @param src_port  Local source port number
 * @return 0 on success, -1 on failure
 */
int16 W5500_Socket_UDP_Open(Uint16 sn, Uint16 src_port);

/**
 * @brief Send a UDP datagram to a specific destination.
 * @param sn         Socket number
 * @param dest_ip    Destination IP address (4-byte array)
 * @param dest_port  Destination port number
 * @param data       Pointer to data byte array
 * @param len        Number of bytes to send
 * @return Number of bytes sent, or -1 on error
 */
int16 W5500_Socket_UDP_SendTo(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port,
                               Uint16 *data, Uint16 len);

/**
 * @brief Receive a UDP datagram with sender information.
 * @param sn        Socket number
 * @param buf       Pointer to receive buffer
 * @param max_len   Maximum number of bytes to receive
 * @param src_ip    Output: sender's IP address (4-byte array)
 * @param src_port  Output: pointer to store sender's port
 * @return Number of data bytes received (0 if no data)
 */
int16 W5500_Socket_UDP_RecvFrom(Uint16 sn, Uint16 *buf, Uint16 max_len,
                                 Uint16 *src_ip, Uint16 *src_port);

/**
 * @brief Close a UDP socket.
 * @param sn  Socket number
 * @return 0 on success
 */
int16 W5500_Socket_UDP_Close(Uint16 sn);

/*=====================================================================
 * Utility Functions
 *=====================================================================*/

/**
 * @brief Get the current status of a socket.
 * @param sn  Socket number
 * @return Socket status value (see SOCK_* defines in w5500_driver.h)
 */
Uint16 W5500_Socket_GetStatus(Uint16 sn);

#endif /* W5500_SOCKET_H */
