# TI C2000 DSP & NI LabVIEW Debug Session Integration Guide

This guide details the integration pathways, architecture, and step-by-step implementation for linking Texas Instruments (TI) C2000 Real-Time Microcontrollers (DSPs) with National Instruments (NI) LabVIEW. This integration enables automated testing, real-time telemetry, hardware-in-the-loop (HIL) simulation, and automated debug sessions.

---

## 1. Integration Architecture Overview

To interface LabVIEW with a C2000 DSP, two primary approaches are utilized based on the required speed, latency, and access depth:

1. **Control-Plane Integration (JTAG / CCS DSS)**: Direct memory access, processor control (Halt, Run, Step), and flash programming using Code Composer Studio (CCS) Debug Server Scripting (DSS) triggered by LabVIEW.
2. **Data-Plane Integration (SCI/UART, CAN, Modbus)**: High-speed, real-time data streaming and parameter tuning during runtime.

```mermaid
graph TD
    subgraph host ["NI LabVIEW Host (Windows PC)"]
        LV_App["LabVIEW Application / UI"]
        
        subgraph control ["Control Plane"]
            LV_DSS["Command Line / CLI / ActiveX"] -->|"Trigger Script"| CCS_DSS["CCS Debug Server Scripting"]
            CCS_DSS -->|"Java / scripting API"| CCS_IDE["CCS Debug Engine"]
        end
        
        subgraph data ["Data Plane"]
            LV_VISA["NI-VISA / Serial Driver"]
            LV_XNET["NI-XNET / CAN Driver"]
        end
    end

    subgraph hardware ["Hardware Interface"]
        XDS_Probe["XDS110 / XDS200 JTAG Probe"]
        NI_USB_CAN["NI USB-8502 CAN / Serial Tool"]
    end

    subgraph target ["TI C2000 Target (e.g., F28379D)"]
        JTAG_Port["JTAG Tap Controller"]
        SCI_Periph["SCI / UART Peripheral"]
        CAN_Periph["DCAN / MCAN Peripheral"]
        
        C28x_Core["C28x / CLA CPU Cores Engine"]
    end

    %% Connections
    CCS_IDE -->|"JTAG Protocol"| XDS_Probe
    XDS_Probe -->|"Physical Debug Jumper"| JTAG_Port
    JTAG_Port -->|"Registers / Memory Bus Access"| C28x_Core

    LV_VISA -->|"RS-232 / FTDI USB"| SCI_Periph
    LV_XNET -->|"CAN Bus physical lines"| CAN_Periph
    
    SCI_Periph -->|"Rx/Tx ISR / Buffers"| C28x_Core
    CAN_Periph -->|"Mailbox Interrupts"| C28x_Core
```

---

## 2. JTAG-Based Debugging via CCS Debug Server Scripting (DSS)

Debug Server Scripting (DSS) is a Java-based API provided by TI within CCS. It allows external applications to automate CCS debugging activities (load code, halt CPU, read/write memory, extract profiles). LabVIEW can execute DSS scripts via command-line execution or through ActiveX/Java interface nodes.

### Step 1: Write a CCS DSS Script (`debug_session.js`)
Save the following Javascript file in your workspace to automate the DSP target connection.

```javascript
// Import CCS DSS Packages
importPackage(Packages.com.ti.ccstudio.scripting.environment);
importPackage(Packages.com.ti.debug.engine.scripting);

// 1. Initialize Scripting Environment
var script = ScriptingEnvironment.instance();

// Create a log file to capture debug output
script.traceWrite("Initializing C2000 Debug Session...");
script.traceBegin("dss_log.xml", "defaultStyle.xsl");
script.traceSetConsoleLevel(TraceLevel.INFO);

// 2. Open Debug Server
var debugServer = script.getServer("DebugServer.1");
debugServer.setConfig("C2000_TargetConfiguration.ccxml"); // Path to target config

// 3. Open Debug Session
var debugSession = debugServer.openSession(".*");

script.traceWrite("Connecting to C28x Core...");
debugSession.target.connect();

// 4. Load Program (optional)
// debugSession.memory.loadProgram("C2000_Firmware.out");

// 5. Read/Write Operations (Example: Read a global variable 'gui_telemetry_word')
script.traceWrite("Reading memory address...");
var varAddress = debugSession.symbol.getAddress("gui_telemetry_word");
var value = debugSession.memory.readWord(0, varAddress);
script.traceWrite("Variable Value: " + value);

// 6. Disconnect
debugSession.target.disconnect();
debugServer.stop();
script.traceEnd();
```

### Step 2: Triggering DSS from LabVIEW
To execute the script from LabVIEW:
1. Use the **System Exec.vi** located in the *Connectivity -> Libraries & Executables* palette.
2. Formulate the CLI execution command:
   ```cmd
   "C:\ti\ccsXXXX\ccs\ccs_base\scripting\bin\dss.bat" "C:\path\to\debug_session.js"
   ```
3. Read the Standard Output (`stdout`) and Standard Error (`stderr`) pins inside LabVIEW to verify execution or parse target memory dumps.

> [!TIP]
> Keep debug scripts focused. Continuous, high-speed memory reading (e.g., >10 Hz) is not recommended via DSS JTAG scripting due to CLI process invocation overhead. Use DSS primarily for **setup, flashing, test automation orchestration, and diagnostics post-crash**.

---

## 3. High-Speed Telemetry (Data-Plane) Integration

For real-time control, monitoring, and debugging during full execution, utilize serial or CAN communication.

### Option A: Serial Communication (SCI/UART)
C2000 microcontrollers feature Serial Communications Interface (SCI) modules. LabVIEW interfaces with these via **NI-VISA**.

#### C2000 Core Configuration (SCI Setup)
```c
#include "F28x_Project.h"

void init_sci_gpio(void) {
    EALLOW;
    GpioCtrlRegs.GPAMUX2.bit.GPIO28 = 1; // SCIRXDA
    GpioCtrlRegs.GPAPUD.bit.GPIO28 = 0;  // Enable pull-up
    GpioCtrlRegs.GPADIR.bit.GPIO28 = 0;  // Input
    
    GpioCtrlRegs.GPAMUX2.bit.GPIO29 = 1; // SCITXDA
    GpioCtrlRegs.GPAPUD.bit.GPIO29 = 0;  // Enable pull-up
    GpioCtrlRegs.GPADIR.bit.GPIO29 = 1;  // Output
    EDIS;
}

void init_sci_parameters(void) {
    SciaRegs.SCICCR.all = 0x0007;   // 1 stop bit, No loopback, No parity, 8 char bits
    SciaRegs.SCICTL1.all = 0x0003;  // enable TX, RX, internal SCICLK
    SciaRegs.SCICTL2.all = 0x0003;  // enable RX/TX interrupts
    
    // Baud Rate Calculation (assuming LSPCLK = 50 MHz, Baud = 115200)
    // BRR = (LSPCLK / (Baud * 8)) - 1 = (50MHz / 921600) - 1 = 53.25 -> 53 (0x0035)
    SciaRegs.SCIHBAUD.all = 0x0000;
    SciaRegs.SCILBAUD.all = 0x0035;
    
    SciaRegs.SCICTL1.bit.SWRESET = 1; // Relinquish SCI from Reset
}
```

#### LabVIEW VISA Implementation Block Diagram
1. **VISA Configure Serial Port**: Set matching Baud Rate (e.g., `115200`), Data Bits (`8`), Parity (`None`), and Stop Bits (`1`).
2. **VISA Write**: Pack configuration structures (typically as custom binary structs or JSON strings).
3. **VISA Read**: Retrieve the streamed target variables. Always implement a packet framing sequence (e.g., `0xAA 0x55` header and checksum verification) to prevent buffer alignment drift.

```
+------------------+     Binary Stream     +---------------+
|  TI C2000 DSP    | --------------------> |  NI LabVIEW   |
|  [Header] [Data] |                       |  [Checksum]   |
+------------------+                       +---------------+
```

---

## 4. Hardware-in-the-Loop (HIL) Integration (CAN / NI-XNET)

For latency-critical operations and production-grade validation, Controller Area Network (CAN) is preferred. LabVIEW interfaces using **NI-XNET** cards (PCIe, PXI, or USB).

### Recommended Protocol Stack
* **Raw CAN / Custom Frame Packets**: Lowest latency, requires manual byte packing on both sides.
* **XCP on CAN (Universal Measurement and Calibration Protocol)**: Standardized debug/telemetry protocol. C2000 has reference libraries, and LabVIEW provides the ECU Measurement and Calibration Toolkit (supporting ASAM MCD-1 MC standard/A2L files).

---

## 5. Debugging & Integration Troubleshooting Checklist

> [!WARNING]
> Always verify matching ground loops. When debugging a high-voltage C2000 motor control board, ensure JTAG emulator and serial lines are **galvanically isolated** to prevent damage to the host PC and instrumentation hardware.

| Problem | Potential Cause | Troubleshooting Action |
| :--- | :--- | :--- |
| **DSS Script Timeout** | JTAG connection already claimed by CCS GUI. | Ensure the target configuration (`.ccxml`) is disconnected in the CCS IDE before launching the LabVIEW DSS runner. |
| **Buffer Overflow in VISA** | LabVIEW loop time is slower than DSP serial transmission rate. | 1. Increase serial baud rate.<br>2. Restructure LabVIEW architecture using a **Queued Message Handler (QMH)** or Producer/Consumer pattern.<br>3. Move LabVIEW VISA read into a separate parallel thread. |
| **Float Multi-byte Alignment** | Endianness mismatch or floating-point formatting. | C2000 `float` values are 32-bit (IEEE 754). Ensure LabVIEW parses these using **Type Cast** (String/Byte Array to Single Precision Float) and handles big-endian to little-endian transposition if necessary. |
| **Target Resetting Randomly** | Watchdog Timer (WDT) not disabled during JTAG halts. | Configure the C2000 watchdog configuration register `WDCR` to be disabled or configure emulation halt mode to suspend the watchdog (`FREE` and `SOFT` bits in `SCICCR`/peripheral config registers). |

---

## 6. Real-Time Variable Inspection Template

For fast real-time debugging without interrupting the CPU core (useful for power electronics control loops), configure Code Composer Studio with LabVIEW via **DSS Express Run**:

1. Write target memory directly using memory offset mapping:
   ```javascript
   // Modify variable dynamically from LabVIEW in real-time
   debugSession.memory.writeWord(0, varAddress, newValue);
   ```
2. Enable target **Silicon Real-Time Mode** in the C2000 compiler configuration to allow memory reads/writes via JTAG while the controller continues execution in the background.
