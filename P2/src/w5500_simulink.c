/***********************************************************************
 * W5500 + TMS320F28335 Ethernet Project
 * Simulink Interface Layer - Implementation
 *
 * Wraps the socket API for easy use with Simulink C Caller blocks.
 * Uses #ifndef MATLAB_MEX_FILE to separate target code from
 * simulation stubs.
 ***********************************************************************/
#include "w5500_simulink.h"
#include "w5500_config.h"
#include <string.h>     /* For memcpy */

/* Maximum bytes per transfer (must accommodate max floats * 4) */
#define MAX_TRANSFER_BYTES  256

#ifndef MATLAB_MEX_FILE
/*=====================================================================
 * TARGET BUILD — Real Hardware Implementation
 *=====================================================================*/

/* Static state */
static Uint16 s_init_done = 0;
static Uint16 s_remote_ip[4] = {
    W5500_REMOTE_IP_0,
    W5500_REMOTE_IP_1,
    W5500_REMOTE_IP_2,
    W5500_REMOTE_IP_3
};

/*---------------------------------------------------------------------
 * W5500_Simulink_Init
 * One-time initialization of all hardware and networking.
 * Called automatically by Simulink at model start (t=0).
 *---------------------------------------------------------------------*/
void W5500_Simulink_Init(void)
{
    if (s_init_done) return;    /* Prevent double initialization */

    /* Step 1: Configure GPIO pins for SPI and control signals */
    W5500_GPIO_Init();

    /* Step 2: Initialize SPI-A peripheral */
    W5500_SPI_Init();

    /* Step 3: Initialize W5500 (reset, verify, configure network) */
    W5500_Init();

    /* Step 4: Open UDP socket for communication */
    W5500_Socket_UDP_Open(W5500_SOCKET_NUM, W5500_LOCAL_PORT);

    s_init_done = 1;
}

/*---------------------------------------------------------------------
 * W5500_Simulink_UDP_Send
 * Convert float array to bytes and send via UDP.
 *
 * On C2000: sizeof(float) = 2 * sizeof(Uint16) = 4 bytes
 * We copy the raw float memory into a Uint16 array for transmission.
 *---------------------------------------------------------------------*/
int16 W5500_Simulink_UDP_Send(const float *data, int16 num_floats)
{
    Uint16 byte_buf[MAX_TRANSFER_BYTES];
    Uint16 word_len;
    Uint16 i;
    const Uint16 *src;
    int16 result;

    if (num_floats <= 0) return 0;

    /* Each float = 2 Uint16 words on C2000 (32-bit float, 16-bit word) */
    word_len = (Uint16)num_floats * (sizeof(float) / sizeof(Uint16));

    /* Clamp to buffer size */
    if (word_len > MAX_TRANSFER_BYTES) {
        word_len = MAX_TRANSFER_BYTES;
    }

    /* Copy raw float bytes into Uint16 transmit buffer */
    src = (const Uint16 *)data;
    for (i = 0; i < word_len; i++) {
        byte_buf[i] = src[i];
    }

    /* Send via UDP */
    result = W5500_Socket_UDP_SendTo(W5500_SOCKET_NUM, s_remote_ip,
                                      W5500_REMOTE_PORT,
                                      byte_buf, word_len);

    if (result < 0) return 0;
    return num_floats;
}

/*---------------------------------------------------------------------
 * W5500_Simulink_UDP_Recv
 * Receive bytes via UDP and convert to float array.
 * Non-blocking: returns 0 immediately if no data available.
 *---------------------------------------------------------------------*/
int16 W5500_Simulink_UDP_Recv(float *data, int16 max_floats)
{
    Uint16 byte_buf[MAX_TRANSFER_BYTES];
    Uint16 src_ip[4];
    Uint16 src_port;
    Uint16 max_words;
    int16 recv_words;
    int16 num_floats;
    Uint16 i;
    Uint16 *dst;

    if (max_floats <= 0) return 0;

    max_words = (Uint16)max_floats * (sizeof(float) / sizeof(Uint16));
    if (max_words > MAX_TRANSFER_BYTES) {
        max_words = MAX_TRANSFER_BYTES;
    }

    /* Receive UDP datagram (non-blocking: returns 0 if no data) */
    recv_words = W5500_Socket_UDP_RecvFrom(W5500_SOCKET_NUM, byte_buf,
                                            max_words, src_ip, &src_port);

    if (recv_words <= 0) {
        /* No data — zero-fill output to keep Simulink signals clean */
        for (i = 0; i < (Uint16)max_floats; i++) {
            data[i] = 0.0f;
        }
        return 0;
    }

    /* Copy received words into float output array */
    num_floats = recv_words / (int16)(sizeof(float) / sizeof(Uint16));
    dst = (Uint16 *)data;
    for (i = 0; i < (Uint16)recv_words; i++) {
        dst[i] = byte_buf[i];
    }

    /* Zero-fill any remaining float slots */
    for (i = (Uint16)num_floats; i < (Uint16)max_floats; i++) {
        data[i] = 0.0f;
    }

    return num_floats;
}

/*---------------------------------------------------------------------
 * W5500_Simulink_TCP_Send
 * Convert float array to bytes and send via TCP.
 *---------------------------------------------------------------------*/
int16 W5500_Simulink_TCP_Send(const float *data, int16 num_floats)
{
    Uint16 byte_buf[MAX_TRANSFER_BYTES];
    Uint16 word_len;
    Uint16 i;
    const Uint16 *src;
    int16 result;

    if (num_floats <= 0) return 0;

    word_len = (Uint16)num_floats * (sizeof(float) / sizeof(Uint16));
    if (word_len > MAX_TRANSFER_BYTES) word_len = MAX_TRANSFER_BYTES;

    src = (const Uint16 *)data;
    for (i = 0; i < word_len; i++) {
        byte_buf[i] = src[i];
    }

    result = W5500_Socket_TCP_Send(W5500_SOCKET_NUM, byte_buf, word_len);
    if (result < 0) return 0;
    return num_floats;
}

/*---------------------------------------------------------------------
 * W5500_Simulink_TCP_Recv
 * Receive bytes via TCP and convert to float array.
 *---------------------------------------------------------------------*/
int16 W5500_Simulink_TCP_Recv(float *data, int16 max_floats)
{
    Uint16 byte_buf[MAX_TRANSFER_BYTES];
    Uint16 max_words;
    int16 recv_words;
    int16 num_floats;
    Uint16 i;
    Uint16 *dst;

    if (max_floats <= 0) return 0;

    max_words = (Uint16)max_floats * (sizeof(float) / sizeof(Uint16));
    if (max_words > MAX_TRANSFER_BYTES) max_words = MAX_TRANSFER_BYTES;

    recv_words = W5500_Socket_TCP_Recv(W5500_SOCKET_NUM, byte_buf, max_words);

    if (recv_words <= 0) {
        for (i = 0; i < (Uint16)max_floats; i++) data[i] = 0.0f;
        return 0;
    }

    num_floats = recv_words / (int16)(sizeof(float) / sizeof(Uint16));
    dst = (Uint16 *)data;
    for (i = 0; i < (Uint16)recv_words; i++) dst[i] = byte_buf[i];
    for (i = (Uint16)num_floats; i < (Uint16)max_floats; i++) data[i] = 0.0f;

    return num_floats;
}

#else
/*=====================================================================
 * SIMULATION BUILD — Desktop Stubs
 *=====================================================================*/

void W5500_Simulink_Init(void)
{
    /* Nothing to initialize in desktop simulation */
}

int16 W5500_Simulink_UDP_Send(const float *data, int16 num_floats)
{
    (void)data;
    return num_floats;  /* Pretend all floats were sent */
}

int16 W5500_Simulink_UDP_Recv(float *data, int16 max_floats)
{
    int16 i;
    for (i = 0; i < max_floats; i++) {
        data[i] = 0.0f;
    }
    return 0;   /* No data available in simulation */
}

int16 W5500_Simulink_TCP_Send(const float *data, int16 num_floats)
{
    (void)data;
    return num_floats;
}

int16 W5500_Simulink_TCP_Recv(float *data, int16 max_floats)
{
    int16 i;
    for (i = 0; i < max_floats; i++) {
        data[i] = 0.0f;
    }
    return 0;
}

#endif /* MATLAB_MEX_FILE */
