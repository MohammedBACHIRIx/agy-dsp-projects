# W5500 Ethernet Interface for TMS320F28335 DSP

Complete driver and Simulink integration for connecting a **WIZnet W5500** Ethernet controller to a **TI TMS320F28335** C2000 DSP via SPI.

## Features

- Full bare-metal SPI driver for the W5500
- TCP and UDP socket API (connect, listen, send, receive, close)
- Simulink integration via C Caller / MATLAB Function blocks
- `#ifndef MATLAB_MEX_FILE` guards for seamless simulation + deployment
- PC-side Python test tool for debugging
- Configurable network settings in a single header file

## Project Structure

```
P2/
├── src/                          # C source files (driver + Simulink interface)
│   ├── w5500_config.h            # Network config (IP, MAC, ports, GPIO, SPI speed)
│   ├── w5500_spi.h               # SPI abstraction layer header
│   ├── w5500_spi.c               # SPI + GPIO register-level implementation
│   ├── w5500_driver.h            # W5500 register definitions & read/write API
│   ├── w5500_driver.c            # W5500 SPI protocol & network initialization
│   ├── w5500_socket.h            # Socket-level API (TCP + UDP)
│   ├── w5500_socket.c            # Socket operations implementation
│   ├── w5500_simulink.h          # Simulink C Caller interface header
│   ├── w5500_simulink.c          # Simulink float<->byte wrappers
│   └── main.c                    # Standalone bare-metal UDP echo test
├── scripts/
│   ├── setup_simulink_model.m    # MATLAB script to create Simulink model
│   └── test_udp_pc.py            # Python UDP test tool for PC
└── README.md                     # This file
```

## Layer Architecture

```
┌─────────────────────────────────────────┐
│           Simulink Model                │  (C Caller blocks)
├─────────────────────────────────────────┤
│         w5500_simulink.c/h              │  (float <-> byte conversion)
├─────────────────────────────────────────┤
│          w5500_socket.c/h               │  (TCP/UDP open/send/recv/close)
├─────────────────────────────────────────┤
│          w5500_driver.c/h               │  (register read/write, 3-phase SPI)
├─────────────────────────────────────────┤
│           w5500_spi.c/h                 │  (SPI-A peripheral, GPIO, CS, RST)
├─────────────────────────────────────────┤
│         w5500_config.h                  │  (all user-configurable parameters)
└─────────────────────────────────────────┘
```

## Prerequisites

| Tool | Version | Purpose |
|------|---------|---------|
| **Code Composer Studio** | v10+ | Bare-metal build & debug |
| **MATLAB + Simulink** | R2020a+ | Model-based design |
| **Embedded Coder** | Required | Code generation for C2000 |
| **C2000 Support Package** | Required | F28335 hardware target |
| **Python** | 3.6+ | PC-side test scripts |

## Hardware Connections

| W5500 Pin | F28335 GPIO | Function |
|-----------|-------------|----------|
| SCLK | GPIO56 | SPI Clock |
| MOSI | GPIO54 | SPI Data Out |
| MISO | GPIO55 | SPI Data In |
| SCSn | GPIO57 | Chip Select (manual GPIO) |
| RSTn | GPIO63 | Hardware Reset |
| INTn | GPIO62 | Interrupt (optional) |
| VCC | 3.3V | Power |
| GND | GND | Common ground |

> **Important:** Use GPIO57 as a manual chip select (GPIO mode), NOT as hardware SPISTE. The W5500 needs CS held LOW for the entire multi-byte SPI frame.

## Quick Start

### 1. Configure Network Settings

Edit `src/w5500_config.h` to match your network:

```c
#define W5500_IP_0  192   // DSP IP address
#define W5500_IP_1  168
#define W5500_IP_2  1
#define W5500_IP_3  100

#define W5500_REMOTE_IP_0  192   // PC IP address
#define W5500_REMOTE_IP_1  168
#define W5500_REMOTE_IP_2  1
#define W5500_REMOTE_IP_3  10
```

### 2. Bare-Metal Test (No Simulink)

1. Create a CCS project for F28335
2. Add all `.c` and `.h` files from `src/` to the project
3. Build and flash `main.c` (UDP echo server)
4. Connect Ethernet cable between W5500 module and PC
5. Set your PC's IP to `192.168.1.10`
6. Test: `python scripts/test_udp_pc.py`

### 3. Simulink Workflow

1. Open MATLAB and navigate to the project root
2. Run: `setup_simulink_model`
3. Follow the printed instructions to configure C Caller blocks
4. Build the model (Ctrl+B)
5. Deploy to F28335 hardware

### 4. PC-Side Testing

```bash
cd scripts
python test_udp_pc.py
```

The test tool provides:
- Connectivity test (simple ping)
- Echo test (send 4 floats, verify round-trip)
- Burst test (10 rapid packets, check loss)
- Sine wave streaming (5 seconds)
- Custom data sending
- Passive listening mode

## Troubleshooting

| Problem | Likely Cause | Solution |
|---------|-------------|----------|
| Version register ≠ 0x04 | SPI wiring issue | Check MOSI/MISO/SCLK/CS connections |
| DSP halts at `while(1)` in init | SPI communication failure | Verify GPIO mux (GPBMUX2), clock polarity |
| No ping response | Network misconfiguration | Check IP, subnet mask, gateway, cable |
| TX sends but no echo | UDP socket not open | Verify socket status = `SOCK_UDP (0x22)` |
| Data corruption | Byte order mismatch | W5500 is big-endian; verify MSB-first |
| SPI sends wrong bytes | Left-justify missing | Ensure `SPITXBUF = data << 8` for 8-bit mode |
| Simulink build fails | Missing MEX guard | Wrap target code in `#ifndef MATLAB_MEX_FILE` |
| CS timing issue | Using hardware SPISTE | Switch to manual GPIO for chip select |

## License

MIT License. Free to use for academic and commercial projects.
