/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Simulink Interface Layer - Header
 *
 * Simplified transmit/receive functions designed to be called from
 * Simulink C Caller blocks. Bridges Simulink's float-based signals
 * with the W5500's byte-level SPI communication.
 *
 * Usage in Simulink:
 *   1. Add this header to Custom Code > Include headers
 *   2. Add all .c files to Custom Code > Source files
 *   3. Set W5500_Simulink_Init() as the Initialize function
 *   4. Use C Caller blocks for Send/Recv functions
 ***********************************************************************/
#ifndef W5500_SIMULINK_H
#define W5500_SIMULINK_H

#include "w5500_socket.h"

/*=====================================================================
 * Simulink Interface Functions
 *=====================================================================*/

/**
 * @brief Initialize W5500 hardware and open a UDP socket.
 *
 * Call once at model startup. Set as "Initialize function" in
 * Simulink Custom Code settings.
 */
void W5500_Simulink_Init(void);

/**
 * @brief Send an array of floats via UDP.
 *
 * C Caller block config:
 *   Input 1:  data (const float*, size = num_floats)
 *   Input 2:  num_floats (int16)
 *   Output:   return value (int16) — floats sent
 */
int16 W5500_Simulink_UDP_Send(const float *data, int16 num_floats);

/**
 * @brief Receive an array of floats via UDP (non-blocking).
 *
 * C Caller block config:
 *   Input 1:  max_floats (int16)
 *   Output 1: data (float*, size = max_floats)
 *   Output 2: return value (int16) — floats received
 */
int16 W5500_Simulink_UDP_Recv(float *data, int16 max_floats);

/**
 * @brief Send an array of floats via TCP.
 */
int16 W5500_Simulink_TCP_Send(const float *data, int16 num_floats);

/**
 * @brief Receive an array of floats via TCP (non-blocking).
 */
int16 W5500_Simulink_TCP_Recv(float *data, int16 max_floats);

#endif /* W5500_SIMULINK_H */
