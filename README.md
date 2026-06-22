# DSP & Simulink Project Workspace (`agy`)

This repository contains multiple projects focused on Digital Signal Processing (DSP), Simulink model-based design, and Embedded Coder integration, primarily targeting the **TI TMS320F28335 (Delfino)** microcontroller.

## Projects Overview

### [P2: W5500 Ethernet Interface via SPI](./P2)
A complete bare-metal driver and Simulink integration for the **WIZnet W5500** Ethernet module.
- Features a register-level SPI driver and Socket API (TCP/UDP).
- Includes Simulink block wrappers (`w5500_simulink.c/h`) and auto-generation scripts.
- Contains standalone PC-side Python testing tools.

### P1 & P3
*(Other DSP exploration and subsystem tests. See individual directories for details.)*

## Prerequisites
- **MATLAB & Simulink (R2020a+)** with Embedded Coder
- **C2000 Microcontroller Blockset** (Hardware Support Package for F28335)
- **Code Composer Studio (v10+)** for bare-metal debugging

## Repository Initialization
This repository is configured as a central workspace for all `agy` coursework/projects. 
