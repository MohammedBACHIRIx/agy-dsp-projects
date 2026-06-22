# W5500 + TMS320F28335 DSP — Complete Ethernet Interface Guide

> [!NOTE]
> This guide covers **everything** from hardware wiring to a working Simulink model with Transmit and Receive blocks using the WIZnet W5500 hardwired TCP/IP Ethernet controller and TI's TMS320F28335 C2000 DSP.

---

## Table of Contents

1. [Architecture Overview](#1-architecture-overview)
2. [Hardware Connections](#2-hardware-connections)
3. [F28335 SPI Peripheral Setup](#3-f28335-spi-peripheral-setup)
4. [W5500 SPI Protocol Deep-Dive](#4-w5500-spi-protocol-deep-dive)
5. [Low-Level C Driver (Bare-Metal)](#5-low-level-c-driver-bare-metal)
6. [W5500 Network Initialization Sequence](#6-w5500-network-initialization-sequence)
7. [TCP Communication (Send & Receive)](#7-tcp-communication-send--receive)
8. [UDP Communication (Send & Receive)](#8-udp-communication-send--receive)
9. [Simulink Integration — Overview](#9-simulink-integration--overview)
10. [Simulink — C Caller Blocks for Transmit & Receive](#10-simulink--c-caller-blocks-for-transmit--receive)
11. [Simulink — Full Model Architecture](#11-simulink--full-model-architecture)
12. [Testing & Debugging Checklist](#12-testing--debugging-checklist)
13. [Common Pitfalls & Solutions](#13-common-pitfalls--solutions)

---

## 1. Architecture Overview

```mermaid
graph LR
    subgraph DSP["TMS320F28335 DSP"]
        SPI["SPI-A Module"]
        GPIO["GPIO Pins"]
        CPU["C28x CPU"]
    end
    subgraph ETH["W5500 Module"]
        SPISLV["SPI Slave Interface"]
        TCPIP["Hardwired TCP/IP Stack"]
        MAC["10/100 Ethernet MAC"]
        PHY["Integrated PHY"]
    end
    subgraph NET["Network"]
        RJ45["RJ45 / Switch / PC"]
    end

    CPU --> SPI
    CPU --> GPIO
    SPI -->|MOSI / MISO / SCLK| SPISLV
    GPIO -->|CS, RST| SPISLV
    SPISLV --> TCPIP --> MAC --> PHY --> RJ45
```

**Why W5500?**
- Hardwired TCP/IP stack → no software TCP/IP stack needed on the DSP
- 8 independent sockets (TCP/UDP/RAW)
- 32 KB internal TX/RX buffer memory
- SPI interface up to 80 MHz
- 3.3 V compatible → direct connection to F28335

**Why F28335?**
- High-performance 32-bit DSP at 150 MHz
- SPI-A peripheral available for external device communication
- Widely used in industrial motor control, power electronics, and real-time systems

---

## 2. Hardware Connections

### 2.1 Pin Mapping Table

| W5500 Pin | Direction | F28335 Signal | F28335 GPIO | Notes |
|-----------|-----------|---------------|-------------|-------|
| **SCLK** | Input | SPICLKA | **GPIO56** | SPI clock |
| **MOSI** | Input | SPISIMOA | **GPIO54** | Master-Out Slave-In |
| **MISO** | Output | SPISOMIA | **GPIO55** | Master-In Slave-Out |
| **SCSn** | Input | Manual GPIO CS | **GPIO57** | Chip Select (active LOW) |
| **RSTn** | Input | GPIO Output | **GPIO63** | Hardware Reset (active LOW) |
| **INTn** | Output | GPIO Input (opt.) | **GPIO62** | Interrupt (optional) |
| **VCC** | — | 3.3V supply | — | 3.3V **only** |
| **GND** | — | Common ground | — | **Must share ground** |

> [!IMPORTANT]
> **Do NOT use the hardware SPISTE pin (GPIO57 in STE mode) for chip select.** The W5500's variable-length SPI frames require manual CS control — you must hold CS LOW for the entire multi-byte transaction. Use GPIO57 (or any spare GPIO) configured as a standard digital output instead.

### 2.2 Wiring Schematic (Text Diagram)

```
  TMS320F28335                        W5500 Module
  ┌──────────────┐                   ┌──────────────┐
  │         GPIO54├──── MOSI ────────┤MOSI          │
  │         GPIO55├──── MISO ────────┤MISO          │
  │         GPIO56├──── SCLK ────────┤SCLK          │
  │         GPIO57├──── CS ──────────┤SCSn          │
  │         GPIO63├──── RST ─────────┤RSTn          │
  │         GPIO62├──── INT ─────────┤INTn (opt.)   │
  │           3.3V├──────────────────┤VCC           │
  │            GND├──────────────────┤GND           │
  └──────────────┘                   └──────────────┘
                                         │
                                    ┌────┴────┐
                                    │  RJ45   │
                                    │ Ethernet│
                                    └─────────┘
```

### 2.3 Decoupling

- Place **100 nF** ceramic capacitors close to the W5500 VCC pin
- Place **10 µF** electrolytic on the 3.3V rail
- Keep SPI trace lengths **< 10 cm** for reliable communication at higher speeds

---

## 3. F28335 SPI Peripheral Setup

### 3.1 GPIO Mux Configuration

```c
//-------------------------------------------------------------
// GPIO Configuration for SPI-A + W5500 control signals
//-------------------------------------------------------------
void W5500_GPIO_Init(void)
{
    EALLOW;

    //--- SPI-A Functional Pins (MUX = 01) ---
    // GPIO54 = SPISIMOA (MOSI)
    GpioCtrlRegs.GPBMUX2.bit.GPIO54 = 1;
    GpioCtrlRegs.GPBPUD.bit.GPIO54  = 0;   // Enable pull-up

    // GPIO55 = SPISOMIA (MISO)
    GpioCtrlRegs.GPBMUX2.bit.GPIO55 = 1;
    GpioCtrlRegs.GPBPUD.bit.GPIO55  = 0;   // Enable pull-up
    GpioCtrlRegs.GPBQSEL2.bit.GPIO55 = 3;  // Async input

    // GPIO56 = SPICLKA (SCLK)
    GpioCtrlRegs.GPBMUX2.bit.GPIO56 = 1;
    GpioCtrlRegs.GPBPUD.bit.GPIO56  = 0;   // Enable pull-up

    //--- Manual Chip Select on GPIO57 ---
    GpioCtrlRegs.GPBMUX2.bit.GPIO57 = 0;   // GPIO mode (NOT STE)
    GpioCtrlRegs.GPBDIR.bit.GPIO57  = 1;   // Output
    GpioDataRegs.GPBSET.bit.GPIO57  = 1;   // Default HIGH (deselected)

    //--- W5500 Reset on GPIO63 ---
    GpioCtrlRegs.GPBMUX2.bit.GPIO63 = 0;   // GPIO mode
    GpioCtrlRegs.GPBDIR.bit.GPIO63  = 1;   // Output
    GpioDataRegs.GPBSET.bit.GPIO63  = 1;   // Default HIGH (not in reset)

    //--- W5500 Interrupt on GPIO62 (optional) ---
    GpioCtrlRegs.GPBMUX2.bit.GPIO62 = 0;   // GPIO mode
    GpioCtrlRegs.GPBDIR.bit.GPIO62  = 0;   // Input
    GpioCtrlRegs.GPBPUD.bit.GPIO62  = 0;   // Enable pull-up

    EDIS;
}
```

### 3.2 SPI-A Register Configuration

The W5500 supports **SPI Mode 0** (CPOL=0, CPHA=0) and **Mode 3** (CPOL=1, CPHA=1). We will use **Mode 0**.

```c
//-------------------------------------------------------------
// SPI-A Initialization: Master, Mode 0, 8-bit, ~5 MHz
//-------------------------------------------------------------
void SPI_Init(void)
{
    // Step 1: Put SPI in reset
    SpiaRegs.SPICCR.all = 0x0000;

    // Step 2: Configure operation control
    // Master mode, normal phase (CPHA=0), enable talk, no interrupts
    SpiaRegs.SPICTL.all = 0x0006;
    //  bit 1 = TALK = 1        (enable transmission)
    //  bit 2 = MASTER = 1      (master mode)
    //  bit 0 = SPIINTENA = 0   (no interrupt)

    // Step 3: Set baud rate
    // SPI Clock = LSPCLK / (SPIBRR + 1)
    // LSPCLK = 150MHz/4 = 37.5 MHz (typical)
    // For ~5 MHz: SPIBRR = 37.5/5 - 1 ≈ 6
    SpiaRegs.SPIBRR = 0x0006;

    // Step 4: Configure character length & clock polarity
    // 8-bit character, CPOL=0 (clock idle LOW)
    SpiaRegs.SPICCR.bit.SPICHAR = 7;       // 8-bit (SPICHAR = N-1)
    SpiaRegs.SPICCR.bit.CLKPOLARITY = 0;   // CPOL = 0

    // Step 5: Configure FIFO (optional, recommended)
    SpiaRegs.SPIFFTX.all = 0xE040;  // Enable FIFO, reset TX FIFO
    SpiaRegs.SPIFFRX.all = 0x2044;  // Reset RX FIFO
    SpiaRegs.SPIFFCT.all = 0x0000;  // No FIFO delay

    // Step 6: Release SPI from reset
    SpiaRegs.SPICCR.bit.SPISWRESET = 1;

    // Step 7: Release FIFO from reset
    SpiaRegs.SPIFFTX.bit.TXFIFO = 1;
    SpiaRegs.SPIFFRX.bit.RXFIFORESET = 1;
}
```

> [!TIP]
> Start with a low baud rate (~1-5 MHz) during bring-up. Once communication is verified, you can increase to 10-20 MHz. The F28335's LSPCLK limits the maximum achievable SPI rate.

### 3.3 SPI Byte Transfer Function

```c
//-------------------------------------------------------------
// Transfer 1 byte (send + receive simultaneously)
//-------------------------------------------------------------
Uint16 SPI_TransferByte(Uint16 tx_data)
{
    // F28335 SPI is 16-bit oriented; data must be left-justified
    SpiaRegs.SPITXBUF = (tx_data << 8);

    // Wait for transfer complete
    while (SpiaRegs.SPIFFRX.bit.RXFFST == 0) { }

    // Read received byte (right-justify the result)
    return (SpiaRegs.SPIRXBUF & 0x00FF);
}
```

> [!WARNING]
> The F28335 SPI transmit buffer is **left-justified**. For 8-bit transfers, you MUST shift your data left by 8 bits (`tx_data << 8`), otherwise you will send the wrong byte. This is the **#1 most common mistake** when interfacing the F28335 SPI.

---

## 4. W5500 SPI Protocol Deep-Dive

Every SPI transaction to/from the W5500 consists of three phases:

```
 ┌────────────────┬──────────────┬─────────────────┐
 │  Address Phase │ Control Phase│   Data Phase     │
 │   (16 bits)    │   (8 bits)   │  (N bytes, N≥1)  │
 └────────────────┴──────────────┴─────────────────┘
       MSB first       BSB+RW+OM      Read or Write
```

### 4.1 Address Phase (16 bits)
- The offset address within the selected block
- Sent MSB first (high byte, then low byte)

### 4.2 Control Phase (8 bits)

| Bits 7–3 | Bit 2 | Bits 1–0 |
|----------|-------|----------|
| **BSB[4:0]** (Block Select) | **RWB** (0=Read, 1=Write) | **OM[1:0]** (Operation Mode) |

**Block Select (BSB) Values:**

| BSB | Block |
|-----|-------|
| `00000` | Common Registers |
| `00001` | Socket 0 Registers |
| `00010` | Socket 0 TX Buffer |
| `00011` | Socket 0 RX Buffer |
| `00101` | Socket 1 Registers |
| `00110` | Socket 1 TX Buffer |
| `00111` | Socket 1 RX Buffer |
| ... | (pattern: Socket n → `n*4 + 1/2/3`) |

**Operation Mode (OM):**

| OM | Mode |
|----|------|
| `00` | Variable Length Data Mode (VDM) — **recommended** |
| `01` | Fixed 1 byte |
| `10` | Fixed 2 bytes |
| `11` | Fixed 4 bytes |

### 4.3 Helper Macros

```c
// Block Select helpers
#define W5500_COMMON_REG       (0x00 << 3)    // BSB = 00000
#define W5500_SOCKET_REG(s)    (((s)*4 + 1) << 3)
#define W5500_TX_BUF(s)        (((s)*4 + 2) << 3)
#define W5500_RX_BUF(s)        (((s)*4 + 3) << 3)

// Read/Write + VDM mode
#define W5500_WRITE            0x04   // RWB=1, OM=00
#define W5500_READ             0x00   // RWB=0, OM=00
```

---

## 5. Low-Level C Driver (Bare-Metal)

### 5.1 Chip Select Control

```c
#define W5500_CS_LOW()    GpioDataRegs.GPBCLEAR.bit.GPIO57 = 1
#define W5500_CS_HIGH()   GpioDataRegs.GPBSET.bit.GPIO57   = 1
#define W5500_RST_LOW()   GpioDataRegs.GPBCLEAR.bit.GPIO63 = 1
#define W5500_RST_HIGH()  GpioDataRegs.GPBSET.bit.GPIO63   = 1
```

### 5.2 W5500 Read / Write Functions

```c
//-------------------------------------------------------------
// Write N bytes to W5500
//-------------------------------------------------------------
void W5500_Write(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    Uint16 i;

    W5500_CS_LOW();

    // Address Phase (16 bits, MSB first)
    SPI_TransferByte((addr >> 8) & 0xFF);   // Address high byte
    SPI_TransferByte(addr & 0xFF);           // Address low byte

    // Control Phase (8 bits)
    SPI_TransferByte(ctrl_byte | W5500_WRITE);

    // Data Phase
    for (i = 0; i < len; i++) {
        SPI_TransferByte(data[i]);
    }

    W5500_CS_HIGH();
}

//-------------------------------------------------------------
// Read N bytes from W5500
//-------------------------------------------------------------
void W5500_Read(Uint16 addr, Uint16 ctrl_byte, Uint16 *data, Uint16 len)
{
    Uint16 i;

    W5500_CS_LOW();

    // Address Phase
    SPI_TransferByte((addr >> 8) & 0xFF);
    SPI_TransferByte(addr & 0xFF);

    // Control Phase
    SPI_TransferByte(ctrl_byte | W5500_READ);

    // Data Phase
    for (i = 0; i < len; i++) {
        data[i] = SPI_TransferByte(0x00);   // Send dummy, read back
    }

    W5500_CS_HIGH();
}

//-------------------------------------------------------------
// Write a single byte (convenience)
//-------------------------------------------------------------
void W5500_WriteByte(Uint16 addr, Uint16 ctrl_byte, Uint16 value)
{
    Uint16 data = value;
    W5500_Write(addr, ctrl_byte, &data, 1);
}

//-------------------------------------------------------------
// Read a single byte (convenience)
//-------------------------------------------------------------
Uint16 W5500_ReadByte(Uint16 addr, Uint16 ctrl_byte)
{
    Uint16 data;
    W5500_Read(addr, ctrl_byte, &data, 1);
    return data;
}
```

### 5.3 Hardware Reset

```c
void W5500_HardReset(void)
{
    W5500_RST_LOW();
    DELAY_US(500);      // Hold reset for 500 µs
    W5500_RST_HIGH();
    DELAY_US(1600);     // Wait >1 ms for W5500 PLL to lock
}
```

### 5.4 Verify Communication

```c
//-------------------------------------------------------------
// Read the W5500 Version Register (should return 0x04)
//-------------------------------------------------------------
Uint16 W5500_VerifyConnection(void)
{
    // Version register at offset 0x0039 in Common Register block
    Uint16 version = W5500_ReadByte(0x0039, W5500_COMMON_REG);
    return (version == 0x04) ? 1 : 0;   // 1 = success
}
```

> [!CAUTION]
> If `W5500_VerifyConnection()` does not return `0x04`, **do NOT proceed** with network configuration. Debug your SPI bus first — check wiring, clock polarity, GPIO muxing, and CS timing.

---

## 6. W5500 Network Initialization Sequence

### 6.1 Register Address Reference (Common Block, BSB = 00000)

| Register | Address | Size | Description |
|----------|---------|------|-------------|
| MR | 0x0000 | 1B | Mode Register (global config) |
| GAR | 0x0001–0x0004 | 4B | Gateway IP Address |
| SUBR | 0x0005–0x0008 | 4B | Subnet Mask |
| SHAR | 0x0009–0x000E | 6B | Source MAC Address |
| SIPR | 0x000F–0x0012 | 4B | Source IP Address |
| VERSIONR | 0x0039 | 1B | Chip Version (read-only = 0x04) |

### 6.2 Full Initialization Code

```c
void W5500_NetworkInit(void)
{
    Uint16 mac[6]  = {0x00, 0x08, 0xDC, 0x01, 0x02, 0x03};  // MAC address
    Uint16 ip[4]   = {192, 168, 1, 100};                      // Source IP
    Uint16 gw[4]   = {192, 168, 1, 1};                        // Gateway
    Uint16 sub[4]  = {255, 255, 255, 0};                      // Subnet mask

    // Step 1: Hardware reset
    W5500_HardReset();

    // Step 2: Software reset (optional, but recommended)
    W5500_WriteByte(0x0000, W5500_COMMON_REG, 0x80);  // MR bit 7 = RST
    DELAY_US(1600);

    // Step 3: Verify chip
    if (!W5500_VerifyConnection()) {
        // ERROR: SPI communication failed — halt or retry
        while(1) {}
    }

    // Step 4: Set Gateway Address (GAR: 0x0001–0x0004)
    W5500_Write(0x0001, W5500_COMMON_REG, gw, 4);

    // Step 5: Set Subnet Mask (SUBR: 0x0005–0x0008)
    W5500_Write(0x0005, W5500_COMMON_REG, sub, 4);

    // Step 6: Set MAC Address (SHAR: 0x0009–0x000E)
    W5500_Write(0x0009, W5500_COMMON_REG, mac, 6);

    // Step 7: Set Source IP Address (SIPR: 0x000F–0x0012)
    W5500_Write(0x000F, W5500_COMMON_REG, ip, 4);

    // Step 8: Configure socket buffer sizes
    // Give Socket 0: 16KB TX + 16KB RX (use all memory for one socket)
    W5500_WriteByte(0x001E, W5500_SOCKET_REG(0), 16);  // Sn_TXBUF_SIZE
    W5500_WriteByte(0x001F, W5500_SOCKET_REG(0), 16);  // Sn_RXBUF_SIZE

    // Set all other sockets to 0
    Uint16 i;
    for (i = 1; i < 8; i++) {
        W5500_WriteByte(0x001E, W5500_SOCKET_REG(i), 0);
        W5500_WriteByte(0x001F, W5500_SOCKET_REG(i), 0);
    }
}
```

---

## 7. TCP Communication (Send & Receive)

### 7.1 Socket Register Map (per socket, BSB = Socket n Register)

| Register | Offset | Description |
|----------|--------|-------------|
| Sn_MR | 0x0000 | Socket Mode (TCP=0x01, UDP=0x02) |
| Sn_CR | 0x0001 | Socket Command Register |
| Sn_SR | 0x0003 | Socket Status Register |
| Sn_PORT | 0x0004 | Source Port (2 bytes) |
| Sn_DIPR | 0x000C | Destination IP (4 bytes) |
| Sn_DPORT | 0x0010 | Destination Port (2 bytes) |
| Sn_TX_FSR | 0x0020 | TX Free Size (2 bytes) |
| Sn_TX_WR | 0x0024 | TX Write Pointer (2 bytes) |
| Sn_RX_RSR | 0x0026 | RX Received Size (2 bytes) |
| Sn_RX_RD | 0x0028 | RX Read Pointer (2 bytes) |

### 7.2 Socket Commands (written to Sn_CR)

| Value | Command | Description |
|-------|---------|-------------|
| 0x01 | OPEN | Open socket in specified mode |
| 0x04 | CONNECT | Initiate TCP connection (client) |
| 0x08 | CLOSE | Close socket |
| 0x10 | LISTEN | Listen for TCP connection (server) |
| 0x20 | SEND | Send data from TX buffer |
| 0x40 | RECV | Complete receiving (advance RX read pointer) |

### 7.3 Socket Status Values (read from Sn_SR)

| Value | Status | Description |
|-------|--------|-------------|
| 0x00 | SOCK_CLOSED | Socket is closed |
| 0x13 | SOCK_INIT | Socket initialized (after OPEN) |
| 0x14 | SOCK_LISTEN | Listening (TCP server) |
| 0x17 | SOCK_ESTABLISHED | TCP connection established |
| 0x1C | SOCK_CLOSE_WAIT | Peer requested close |
| 0x22 | SOCK_UDP | UDP socket open |

### 7.4 TCP Client — Connect & Send

```c
#define SOCKET_NUM  0

//-------------------------------------------------------------
// Open Socket 0 as TCP Client and connect to a server
//-------------------------------------------------------------
int W5500_TCP_ClientConnect(Uint16 *dest_ip, Uint16 dest_port, Uint16 src_port)
{
    Uint16 port_h, port_l;

    // 1. Set socket mode to TCP
    W5500_WriteByte(0x0000, W5500_SOCKET_REG(SOCKET_NUM), 0x01);

    // 2. Set source port
    port_h = (src_port >> 8) & 0xFF;
    port_l = src_port & 0xFF;
    W5500_WriteByte(0x0004, W5500_SOCKET_REG(SOCKET_NUM), port_h);
    W5500_WriteByte(0x0005, W5500_SOCKET_REG(SOCKET_NUM), port_l);

    // 3. Open socket
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(SOCKET_NUM), 0x01);  // OPEN
    DELAY_US(1000);

    // Wait for SOCK_INIT
    while (W5500_ReadByte(0x0003, W5500_SOCKET_REG(SOCKET_NUM)) != 0x13) {}

    // 4. Set destination IP
    W5500_Write(0x000C, W5500_SOCKET_REG(SOCKET_NUM), dest_ip, 4);

    // 5. Set destination port
    port_h = (dest_port >> 8) & 0xFF;
    port_l = dest_port & 0xFF;
    W5500_WriteByte(0x0010, W5500_SOCKET_REG(SOCKET_NUM), port_h);
    W5500_WriteByte(0x0011, W5500_SOCKET_REG(SOCKET_NUM), port_l);

    // 6. Issue CONNECT command
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(SOCKET_NUM), 0x04);

    // 7. Wait for connection established
    Uint16 status;
    do {
        status = W5500_ReadByte(0x0003, W5500_SOCKET_REG(SOCKET_NUM));
        if (status == 0x00) return -1;  // Connection failed
    } while (status != 0x17);           // SOCK_ESTABLISHED

    return 0;  // Success
}
```

### 7.5 TCP Send Data

```c
int W5500_TCP_Send(Uint16 sn, Uint16 *data, Uint16 len)
{
    Uint16 free_size_h, free_size_l;
    Uint16 free_size;
    Uint16 wr_ptr_h, wr_ptr_l;
    Uint16 wr_ptr;
    Uint16 offset;

    // 1. Wait for free TX buffer space
    do {
        free_size_h = W5500_ReadByte(0x0020, W5500_SOCKET_REG(sn));
        free_size_l = W5500_ReadByte(0x0021, W5500_SOCKET_REG(sn));
        free_size = (free_size_h << 8) | free_size_l;
    } while (free_size < len);

    // 2. Read TX write pointer
    wr_ptr_h = W5500_ReadByte(0x0024, W5500_SOCKET_REG(sn));
    wr_ptr_l = W5500_ReadByte(0x0025, W5500_SOCKET_REG(sn));
    wr_ptr = (wr_ptr_h << 8) | wr_ptr_l;

    // 3. Write data to TX buffer at offset = wr_ptr
    offset = wr_ptr;
    W5500_Write(offset, W5500_TX_BUF(sn), data, len);

    // 4. Update TX write pointer
    wr_ptr += len;
    W5500_WriteByte(0x0024, W5500_SOCKET_REG(sn), (wr_ptr >> 8) & 0xFF);
    W5500_WriteByte(0x0025, W5500_SOCKET_REG(sn), wr_ptr & 0xFF);

    // 5. Issue SEND command
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(sn), 0x20);

    // 6. Wait for send complete (Sn_IR SEND_OK bit)
    while ((W5500_ReadByte(0x0002, W5500_SOCKET_REG(sn)) & 0x10) == 0) {}
    // Clear SEND_OK interrupt
    W5500_WriteByte(0x0002, W5500_SOCKET_REG(sn), 0x10);

    return len;
}
```

### 7.6 TCP Receive Data

```c
int W5500_TCP_Recv(Uint16 sn, Uint16 *buf, Uint16 max_len)
{
    Uint16 rx_size_h, rx_size_l;
    Uint16 rx_size;
    Uint16 rd_ptr_h, rd_ptr_l;
    Uint16 rd_ptr;
    Uint16 read_len;
    Uint16 offset;

    // 1. Check received data size
    rx_size_h = W5500_ReadByte(0x0026, W5500_SOCKET_REG(sn));
    rx_size_l = W5500_ReadByte(0x0027, W5500_SOCKET_REG(sn));
    rx_size = (rx_size_h << 8) | rx_size_l;

    if (rx_size == 0) return 0;  // No data available

    // 2. Limit to buffer size
    read_len = (rx_size > max_len) ? max_len : rx_size;

    // 3. Read RX read pointer
    rd_ptr_h = W5500_ReadByte(0x0028, W5500_SOCKET_REG(sn));
    rd_ptr_l = W5500_ReadByte(0x0029, W5500_SOCKET_REG(sn));
    rd_ptr = (rd_ptr_h << 8) | rd_ptr_l;

    // 4. Read data from RX buffer
    offset = rd_ptr;
    W5500_Read(offset, W5500_RX_BUF(sn), buf, read_len);

    // 5. Update RX read pointer
    rd_ptr += read_len;
    W5500_WriteByte(0x0028, W5500_SOCKET_REG(sn), (rd_ptr >> 8) & 0xFF);
    W5500_WriteByte(0x0029, W5500_SOCKET_REG(sn), rd_ptr & 0xFF);

    // 6. Issue RECV command
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(sn), 0x40);

    return read_len;
}
```

---

## 8. UDP Communication (Send & Receive)

### 8.1 UDP Socket Open

```c
int W5500_UDP_Open(Uint16 sn, Uint16 src_port)
{
    // 1. Set socket mode to UDP
    W5500_WriteByte(0x0000, W5500_SOCKET_REG(sn), 0x02);

    // 2. Set source port
    W5500_WriteByte(0x0004, W5500_SOCKET_REG(sn), (src_port >> 8) & 0xFF);
    W5500_WriteByte(0x0005, W5500_SOCKET_REG(sn), src_port & 0xFF);

    // 3. Open
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(sn), 0x01);
    DELAY_US(1000);

    // 4. Verify
    if (W5500_ReadByte(0x0003, W5500_SOCKET_REG(sn)) != 0x22) return -1;

    return 0;
}
```

### 8.2 UDP Send

```c
int W5500_UDP_SendTo(Uint16 sn, Uint16 *dest_ip, Uint16 dest_port,
                      Uint16 *data, Uint16 len)
{
    Uint16 wr_ptr_h, wr_ptr_l, wr_ptr;

    // 1. Set destination IP and port
    W5500_Write(0x000C, W5500_SOCKET_REG(sn), dest_ip, 4);
    W5500_WriteByte(0x0010, W5500_SOCKET_REG(sn), (dest_port >> 8) & 0xFF);
    W5500_WriteByte(0x0011, W5500_SOCKET_REG(sn), dest_port & 0xFF);

    // 2. Get TX write pointer
    wr_ptr_h = W5500_ReadByte(0x0024, W5500_SOCKET_REG(sn));
    wr_ptr_l = W5500_ReadByte(0x0025, W5500_SOCKET_REG(sn));
    wr_ptr = (wr_ptr_h << 8) | wr_ptr_l;

    // 3. Write data to TX buffer
    W5500_Write(wr_ptr, W5500_TX_BUF(sn), data, len);

    // 4. Update write pointer
    wr_ptr += len;
    W5500_WriteByte(0x0024, W5500_SOCKET_REG(sn), (wr_ptr >> 8) & 0xFF);
    W5500_WriteByte(0x0025, W5500_SOCKET_REG(sn), wr_ptr & 0xFF);

    // 5. SEND command
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(sn), 0x20);

    // 6. Wait for SEND_OK
    while ((W5500_ReadByte(0x0002, W5500_SOCKET_REG(sn)) & 0x10) == 0) {}
    W5500_WriteByte(0x0002, W5500_SOCKET_REG(sn), 0x10);

    return len;
}
```

### 8.3 UDP Receive

```c
int W5500_UDP_RecvFrom(Uint16 sn, Uint16 *buf, Uint16 max_len,
                        Uint16 *src_ip, Uint16 *src_port)
{
    Uint16 rx_size_h, rx_size_l, rx_size;
    Uint16 rd_ptr_h, rd_ptr_l, rd_ptr;
    Uint16 header[8];
    Uint16 data_len;

    // 1. Check for received data
    rx_size_h = W5500_ReadByte(0x0026, W5500_SOCKET_REG(sn));
    rx_size_l = W5500_ReadByte(0x0027, W5500_SOCKET_REG(sn));
    rx_size = (rx_size_h << 8) | rx_size_l;

    if (rx_size == 0) return 0;

    // 2. Get RX read pointer
    rd_ptr_h = W5500_ReadByte(0x0028, W5500_SOCKET_REG(sn));
    rd_ptr_l = W5500_ReadByte(0x0029, W5500_SOCKET_REG(sn));
    rd_ptr = (rd_ptr_h << 8) | rd_ptr_l;

    // 3. Read 8-byte UDP header from RX buffer
    //    [IP0 IP1 IP2 IP3 PORT_H PORT_L LEN_H LEN_L]
    W5500_Read(rd_ptr, W5500_RX_BUF(sn), header, 8);
    rd_ptr += 8;

    src_ip[0] = header[0];
    src_ip[1] = header[1];
    src_ip[2] = header[2];
    src_ip[3] = header[3];
    *src_port = (header[4] << 8) | header[5];
    data_len  = (header[6] << 8) | header[7];

    // 4. Read actual data
    if (data_len > max_len) data_len = max_len;
    W5500_Read(rd_ptr, W5500_RX_BUF(sn), buf, data_len);
    rd_ptr += data_len;

    // 5. Update RX read pointer
    W5500_WriteByte(0x0028, W5500_SOCKET_REG(sn), (rd_ptr >> 8) & 0xFF);
    W5500_WriteByte(0x0029, W5500_SOCKET_REG(sn), rd_ptr & 0xFF);

    // 6. Issue RECV command
    W5500_WriteByte(0x0001, W5500_SOCKET_REG(sn), 0x40);

    return data_len;
}
```

---

## 9. Simulink Integration — Overview

### 9.1 Why Custom Code in Simulink?

The standard **C2000 Support Package** for Simulink provides GPIO and SPI blocks, but:
- ❌ No native "W5500" or "Ethernet" block exists for the F28335
- ❌ Standard SPI blocks can't handle the W5500's variable-length multi-byte frames with manual CS
- ✅ **Solution:** Use the **C Caller** block to call our bare-metal C driver functions

### 9.2 Prerequisites

| Requirement | Version |
|-------------|---------|
| MATLAB + Simulink | R2020a or later |
| Embedded Coder | Required |
| C2000 Support Package | For TMS320F28335 target |
| C/C++ Compiler | TI C2000 CGT v20+ (or CCS) |

### 9.3 Workflow

```mermaid
flowchart TD
    A["Write W5500 C Driver<br>(w5500_driver.c / .h)"] --> B["Add to Simulink<br>Custom Code Settings"]
    B --> C["Create C Caller Blocks<br>for Transmit & Receive"]
    C --> D["Build Simulink Model<br>with Init, Tx, Rx subsystems"]
    D --> E["Configure C2000<br>Hardware Settings"]
    E --> F["Generate Code &<br>Deploy to F28335"]
```

---

## 10. Simulink — C Caller Blocks for Transmit & Receive

### 10.1 Step 1: Prepare the Driver Files

Create two files that wrap our driver functions with Simulink-friendly interfaces:

**File: `w5500_simulink.h`**
```c
#ifndef W5500_SIMULINK_H
#define W5500_SIMULINK_H

#ifndef MATLAB_MEX_FILE
    // Target build: include TI headers
    #include "DSP2833x_Device.h"
    #include "DSP2833x_Examples.h"
#else
    // Simulation build: stubs
    typedef unsigned short Uint16;
    typedef short int16;
#endif

/*--- Initialization (called once at model start) ---*/
void W5500_Simulink_Init(void);

/*--- UDP Transmit: send a float array as bytes ---*/
// Inputs:  data[4] (float array), len (number of floats)
// Returns: bytes sent (0 if error)
int16 W5500_Simulink_UDP_Send(const float *data, int16 len);

/*--- UDP Receive: read bytes into a float array ---*/
// Outputs: data[4] (float array)
// Returns: number of floats received (0 if none)
int16 W5500_Simulink_UDP_Recv(float *data, int16 max_len);

/*--- TCP Transmit ---*/
int16 W5500_Simulink_TCP_Send(const float *data, int16 len);

/*--- TCP Receive ---*/
int16 W5500_Simulink_TCP_Recv(float *data, int16 max_len);

#endif
```

**File: `w5500_simulink.c`**
```c
#include "w5500_simulink.h"

#ifndef MATLAB_MEX_FILE
// ============================================
// TARGET BUILD — real hardware implementation
// ============================================

// Include the low-level driver from Sections 3–8
#include "w5500_driver.h"

#define ETH_SOCKET   0
#define LOCAL_PORT    5000
#define REMOTE_PORT   5000

static Uint16 remote_ip[4] = {192, 168, 1, 10};  // PC/server IP
static Uint16 init_done = 0;

void W5500_Simulink_Init(void)
{
    if (init_done) return;

    W5500_GPIO_Init();
    SPI_Init();
    W5500_NetworkInit();

    // Open UDP socket on Socket 0
    W5500_UDP_Open(ETH_SOCKET, LOCAL_PORT);

    init_done = 1;
}

int16 W5500_Simulink_UDP_Send(const float *data, int16 len)
{
    Uint16 byte_buf[64];
    Uint16 byte_len = len * sizeof(float);
    Uint16 i;
    Uint16 *src = (Uint16 *)data;

    // Convert float array to byte array
    for (i = 0; i < byte_len; i++) {
        byte_buf[i] = ((Uint16 *)data)[i];
    }

    return W5500_UDP_SendTo(ETH_SOCKET, remote_ip, REMOTE_PORT,
                             byte_buf, byte_len);
}

int16 W5500_Simulink_UDP_Recv(float *data, int16 max_len)
{
    Uint16 byte_buf[64];
    Uint16 src_ip[4];
    Uint16 src_port;
    Uint16 byte_len;

    byte_len = W5500_UDP_RecvFrom(ETH_SOCKET, byte_buf,
                                   max_len * sizeof(float),
                                   src_ip, &src_port);

    if (byte_len == 0) return 0;

    // Copy received bytes into float output
    memcpy(data, byte_buf, byte_len);
    return byte_len / sizeof(float);
}

int16 W5500_Simulink_TCP_Send(const float *data, int16 len)
{
    Uint16 byte_buf[64];
    Uint16 byte_len = len * sizeof(float);
    memcpy(byte_buf, data, byte_len);
    return W5500_TCP_Send(ETH_SOCKET, byte_buf, byte_len);
}

int16 W5500_Simulink_TCP_Recv(float *data, int16 max_len)
{
    Uint16 byte_buf[64];
    Uint16 byte_len;
    byte_len = W5500_TCP_Recv(ETH_SOCKET, byte_buf,
                               max_len * sizeof(float));
    if (byte_len == 0) return 0;
    memcpy(data, byte_buf, byte_len);
    return byte_len / sizeof(float);
}

#else
// ============================================
// SIMULATION BUILD — stubs for host PC
// ============================================

void W5500_Simulink_Init(void) { }

int16 W5500_Simulink_UDP_Send(const float *data, int16 len)
{
    return len * sizeof(float);  // Pretend success
}

int16 W5500_Simulink_UDP_Recv(float *data, int16 max_len)
{
    int16 i;
    for (i = 0; i < max_len; i++) data[i] = 0.0f;
    return 0;  // No data in simulation
}

int16 W5500_Simulink_TCP_Send(const float *data, int16 len)
{
    return len * sizeof(float);
}

int16 W5500_Simulink_TCP_Recv(float *data, int16 max_len)
{
    int16 i;
    for (i = 0; i < max_len; i++) data[i] = 0.0f;
    return 0;
}

#endif
```

> [!IMPORTANT]
> The `#ifndef MATLAB_MEX_FILE` guard is **critical**. It ensures that TI-specific register code is only compiled when deploying to the target, not during Simulink desktop simulation.

### 10.2 Step 2: Add Custom Code to Simulink Model

1. Open your Simulink model
2. Go to **Modeling → Model Settings → Code Generation → Custom Code**
3. Fill in the following:

| Field | Value |
|-------|-------|
| **Include headers** | `#include "w5500_simulink.h"` |
| **Source files** | `w5500_simulink.c w5500_driver.c` |
| **Include directories** | Path to your `.h` files (e.g., `./src`) |
| **Initialize function** | `W5500_Simulink_Init();` |

### 10.3 Step 3: Create the "Ethernet Transmit" C Caller Block

1. Add a **C Caller** block from the Simulink Library Browser
2. Double-click → set **Function name** to: `W5500_Simulink_UDP_Send`
3. Configure ports:

```
Input Port 1:   data    → float* (array of floats to send)
Input Port 2:   len     → int16  (number of floats)
Output Port 1:  return  → int16  (bytes sent)
```

4. The block diagram looks like:

```
  ┌─────────────────────────────────────────┐
  │          Ethernet UDP Transmit          │
  │            (C Caller Block)             │
  │                                         │
  │  ┌──────┐                  ┌─────────┐  │
──┤► │ data │  W5500_Simulink  │ bytes   │ ├──►
  │  │(float)│  _UDP_Send()    │  sent   │  │
  │  └──────┘                  │ (int16) │  │
  │  ┌──────┐                  └─────────┘  │
──┤► │ len  │                               │
  │  │(int16)│                              │
  │  └──────┘                               │
  └─────────────────────────────────────────┘
```

### 10.4 Step 4: Create the "Ethernet Receive" C Caller Block

1. Add another **C Caller** block
2. Set **Function name** to: `W5500_Simulink_UDP_Recv`
3. Configure ports:

```
Input Port 1:   max_len → int16   (max floats to receive)
Output Port 1:  data    → float*  (received float array)
Output Port 2:  return  → int16   (number of floats received)
```

```
  ┌─────────────────────────────────────────┐
  │           Ethernet UDP Receive          │
  │            (C Caller Block)             │
  │                                         │
  │  ┌─────────┐              ┌──────────┐  │
──┤► │ max_len │  W5500_Sim   │  data    │ ├──►
  │  │ (int16) │  _UDP_Recv() │ (float[])│  │
  │  └─────────┘              ├──────────┤  │
  │                           │  count   │ ├──►
  │                           │ (int16)  │  │
  │                           └──────────┘  │
  └─────────────────────────────────────────┘
```

---

## 11. Simulink — Full Model Architecture

### 11.1 Complete Model Block Diagram

```mermaid
flowchart LR
    subgraph INIT["Initialization (runs once)"]
        I1["Model Initialize<br>Function:<br>W5500_Simulink_Init()"]
    end

    subgraph TX["Transmit Path"]
        SRC["Signal Source<br>(Sine, Sensor, etc.)"]
        MUX["Mux<br>(pack signals)"]
        LEN["Constant<br>len = 4"]
        TXBLK["C Caller:<br>W5500_Simulink<br>_UDP_Send"]
        TXSTAT["Display:<br>Bytes Sent"]
    end

    subgraph RX["Receive Path"]
        MAXLEN["Constant<br>max_len = 4"]
        RXBLK["C Caller:<br>W5500_Simulink<br>_UDP_Recv"]
        DEMUX["Demux<br>(unpack signals)"]
        SCOPE["Scope /<br>Display"]
        RXCNT["Display:<br>Floats Recv'd"]
    end

    SRC --> MUX --> TXBLK
    LEN --> TXBLK
    TXBLK --> TXSTAT

    MAXLEN --> RXBLK
    RXBLK -->|data| DEMUX --> SCOPE
    RXBLK -->|count| RXCNT

    INIT -.->|"called at t=0"| TX
    INIT -.->|"called at t=0"| RX
```

### 11.2 Hardware Configuration in Simulink

Navigate to **Modeling → Model Settings → Hardware Implementation**:

| Setting | Value |
|---------|-------|
| Hardware board | TI Delfino F28335 |
| Device vendor | Texas Instruments |
| Device type | C2000 |
| System clock | 150 MHz |
| LSPCLK divider | /4 (37.5 MHz) |

Under **Peripherals → SPI_A**:
| Setting | Value |
|---------|-------|
| Enable | Checked |
| Mode | Master |
| Clock polarity | 0 (idle LOW) |
| Clock phase | 0 |
| Bit rate | ~5 MHz |

### 11.3 Model Sample Time

Set the model **Fixed-step size** (in solver settings) to match your desired Ethernet update rate:

| Application | Recommended Sample Time |
|-------------|------------------------|
| Slow monitoring (temp, voltage) | 10–100 ms (0.01–0.1 s) |
| Motor control telemetry | 1–10 ms (0.001–0.01 s) |
| Real-time streaming | 1 ms (0.001 s) |

> [!TIP]
> For UDP, a 1 ms sample time is achievable with the W5500 at 5 MHz SPI. For TCP, account for handshake overhead — 10 ms is a safer starting point.

---

## 12. Testing & Debugging Checklist

### 12.1 Hardware Verification

| # | Check | How to Verify | ✓ |
|---|-------|---------------|---|
| 1 | 3.3V power on W5500 | Multimeter on VCC/GND | ☐ |
| 2 | SCLK signal present | Oscilloscope on GPIO56 | ☐ |
| 3 | CS toggles correctly | Scope on GPIO57 (LOW during xfer) | ☐ |
| 4 | MOSI data visible | Scope / Logic analyzer | ☐ |
| 5 | Version register = 0x04 | `W5500_VerifyConnection()` | ☐ |
| 6 | Ethernet link LED on | Physical check on W5500 module | ☐ |

### 12.2 Software Verification

| # | Check | How to Verify | ✓ |
|---|-------|---------------|---|
| 7 | Ping DSP from PC | `ping 192.168.1.100` | ☐ |
| 8 | UDP loopback | Send from PC → DSP → echo back | ☐ |
| 9 | TCP connection | `telnet 192.168.1.100 5000` | ☐ |
| 10 | Simulink code gen | Build model without errors | ☐ |
| 11 | Deploy & run | Flash to F28335, verify LED/serial | ☐ |

### 12.3 PC-Side Test Script (Python)

```python
import socket
import struct
import time

# UDP Test — Send 4 floats to the DSP and receive back
DSP_IP = "192.168.1.100"
DSP_PORT = 5000
LOCAL_PORT = 5000

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("0.0.0.0", LOCAL_PORT))
sock.settimeout(2.0)

# Send 4 floats
data = struct.pack("4f", 1.0, 2.5, 3.14, 42.0)
sock.sendto(data, (DSP_IP, DSP_PORT))
print(f"Sent: {struct.unpack('4f', data)}")

# Receive response
try:
    resp, addr = sock.recvfrom(1024)
    values = struct.unpack(f"{len(resp)//4}f", resp)
    print(f"Received from {addr}: {values}")
except socket.timeout:
    print("No response — check DSP connection")

sock.close()
```

---

## 13. Common Pitfalls & Solutions

| # | Pitfall | Symptom | Solution |
|---|---------|---------|----------|
| 1 | **Left-justify not applied** | SPI sends wrong bytes | Always do `SPITXBUF = data << 8` for 8-bit mode |
| 2 | **CS not held low** | W5500 ignores commands | Use manual GPIO CS, hold LOW for entire frame |
| 3 | **Wrong GPIO MUX** | No SPI signals on pins | Verify `GPBMUX2` bits set to `01` for SPI pins |
| 4 | **FIFO not reset** | SPI hangs on first transfer | Reset both TX and RX FIFO after SPI init |
| 5 | **No common ground** | Erratic SPI behavior | Always connect GND between DSP board and W5500 |
| 6 | **TX buffer overrun** | Data corruption | Check `Sn_TX_FSR` before writing to TX buffer |
| 7 | **Version reg ≠ 0x04** | All communication fails | Debug SPI wiring, clock polarity, MOSI/MISO swap |
| 8 | **MATLAB_MEX_FILE guard missing** | Simulink simulation crashes | Wrap target code in `#ifndef MATLAB_MEX_FILE` |
| 9 | **Buffer size > 16KB** | Socket silently fails | Total TX buffers ≤ 16KB, total RX buffers ≤ 16KB |
| 10 | **Wrong byte order** | IP/port values garbled | W5500 is big-endian; send MSB first |

---

## Quick Reference Card

```
╔══════════════════════════════════════════════════════════╗
║               W5500 + F28335 Quick Reference             ║
╠══════════════════════════════════════════════════════════╣
║                                                          ║
║  SPI Pins:  MOSI=GPIO54  MISO=GPIO55  SCLK=GPIO56      ║
║             CS=GPIO57    RST=GPIO63                      ║
║                                                          ║
║  SPI Config: Mode 0, 8-bit, Master, ~5 MHz              ║
║  SPICCR = 0x0047→0x00C7   SPICTL = 0x0006               ║
║  TXBUF = data << 8        RXBUF & 0xFF                   ║
║                                                          ║
║  W5500 Frame: [ADDR_H][ADDR_L][CTRL][DATA...]           ║
║  CTRL = (BSB<<3) | (RW<<2) | OM                         ║
║  Write=0x04  Read=0x00  VDM=0x00                         ║
║                                                          ║
║  Version Reg: Addr=0x0039  BSB=0x00  Expected=0x04       ║
║                                                          ║
║  Socket Commands: OPEN=0x01 CONNECT=0x04 LISTEN=0x10     ║
║                   SEND=0x20 RECV=0x40   CLOSE=0x08       ║
║                                                          ║
║  Simulink: C Caller → w5500_simulink.c/h                 ║
║            Guard with #ifndef MATLAB_MEX_FILE             ║
╚══════════════════════════════════════════════════════════╝
```

> [!NOTE]
> For production use, consider integrating the official [WIZnet ioLibrary_Driver](https://github.com/Wiznet/ioLibrary_Driver) instead of writing the driver from scratch. It provides a well-tested, portable API for the W5500 that can be adapted to the F28335 by implementing the SPI read/write callback functions shown in Section 5.
