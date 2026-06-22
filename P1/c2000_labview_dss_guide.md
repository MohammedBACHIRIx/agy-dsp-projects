# Definitive Guide: Linking TI C2000 JTAG Debug (DSS) with LabVIEW

> This guide takes you from zero to a working LabVIEW application that can
> flash, run, halt, read variables from, and write variables to a TI C2000
> DSP — all through the JTAG debug probe, with no firmware modifications required.

---

## Table of Contents

1. [How the System Works](#1-how-the-system-works)
2. [Prerequisites](#2-prerequisites)
3. [Create the Target Configuration File](#3-create-the-target-configuration-file)
4. [Write the DSS Automation Script](#4-write-the-dss-automation-script)
5. [Test from the Command Line](#5-test-from-the-command-line)
6. [Choose the LabVIEW Execution Strategy](#6-choose-the-labview-execution-strategy)
7. [Strategy A — System Exec (Simple)](#7-strategy-a--system-exec-simple)
8. [Strategy B — File-Based Exchange (Robust)](#8-strategy-b--file-based-exchange-robust)
9. [Strategy C — .NET Process (Non-Blocking)](#9-strategy-c--net-process-non-blocking)
10. [Parse DSS Output in LabVIEW](#10-parse-dss-output-in-labview)
11. [Design the LabVIEW Front Panel](#11-design-the-labview-front-panel)
12. [Wire the LabVIEW Block Diagram](#12-wire-the-labview-block-diagram)
13. [Read and Write Float Variables](#13-read-and-write-float-variables)
14. [Read Multiple Variables in One Call](#14-read-multiple-variables-in-one-call)
15. [Periodic Polling Architecture](#15-periodic-polling-architecture)
16. [Troubleshooting](#16-troubleshooting)
17. [DSS API Quick Reference](#17-dss-api-quick-reference)

---

## 1. How the System Works

### The Execution Chain

There are exactly five links in the chain. If any link breaks, the whole
thing fails — so understanding each link is critical.

```
 LABVIEW                     HOST PC                        HARDWARE
┌──────────┐  launch   ┌────────────┐  invoke   ┌────────────────┐
│          │ ────────▶ │  dss.bat   │ ────────▶ │  CCS Debug     │
│  System  │           │  (batch    │           │  Server        │
│  Exec.vi │           │   file)    │           │  Scripting     │
│          │ ◀──────── │            │ ◀──────── │  Engine (JVM)  │
│          │  stdout   │            │  print()  │                │
└──────────┘           └────────────┘           └───────┬────────┘
                                                        │
                                                        │ XDS Probe
                                                        │ Driver
                                                        │
                                                ┌───────▼────────┐
                                                │  XDS110/200    │
                                                │  USB Debug     │
                                                │  Probe         │
                                                └───────┬────────┘
                                                        │
                                                        │ JTAG
                                                        │ (4-wire)
                                                        │
                                                ┌───────▼────────┐
                                                │  TI C2000 MCU  │
                                                │  (F28379D,     │
                                                │   F28335, etc) │
                                                └────────────────┘
```

### What Each Link Does

| Link | Role | Technology |
|------|------|-----------|
| **LabVIEW** | Launches the script, captures output, displays results | System Exec.vi or .NET Process |
| **dss.bat** | Sets up Java classpath and environment variables, then launches the Rhino JS engine | Windows batch file, ships with CCS |
| **DSS Engine** | Executes your JavaScript, translates API calls into probe commands | Java (Rhino JS engine), CCS backend |
| **XDS Probe** | Converts USB commands into JTAG signals | Hardware (XDS110 on most LaunchPads) |
| **C2000 MCU** | Responds to JTAG commands: halts, runs, exposes memory bus | Silicon |

### Critical Constraint

**The JTAG bus is exclusive.** Only one client can use it at a time.
If Code Composer Studio's GUI is connected to the target, your DSS
script will fail with: `JTAG emulator is already in use.`

**Before running LabVIEW → always disconnect in CCS first (Alt+C).**

---

## 2. Prerequisites

### Software

| What | Version | Verify With |
|------|---------|------------|
| Code Composer Studio | 10.x or later (12+ recommended) | Open CCS → Help → About |
| C2000 device support | Must match your MCU | CCS → View → Resource Explorer → check C2000 is installed |
| Java Runtime (64-bit) | JRE 8 or 11 | Open CMD → `java -version` → must say "64-Bit" |
| LabVIEW | 2017 SP1 or later | Any edition (Base, Full, Professional) |

### Hardware

| What | Details |
|------|---------|
| C2000 board | Any: LaunchPad F28379D, F28335 ControlCard, custom board |
| Debug probe | XDS110 (built into LaunchPads) or external XDS200/XDS560 |
| USB cable | Connects probe to PC |

### Files You Must Prepare Before Starting

| File | How to Get It | Section |
|------|--------------|---------|
| `target.ccxml` | Generate in CCS GUI | Section 3 |
| `firmware.out` | Build your CCS project (Project → Build) | Your existing CCS project |
| `dss.bat` | Already installed with CCS | See path below |
| `c2000_dss_script.js` | You will write this | Section 4 |

### Locate `dss.bat` on Your System

The path follows this pattern:
```
[CCS INSTALL DIR]\ccs\ccs_base\scripting\bin\dss.bat
```

Common locations:
```
C:\ti\ccs1281\ccs\ccs_base\scripting\bin\dss.bat     (CCS 12.8.1)
C:\ti\ccs1400\ccs\ccs_base\scripting\bin\dss.bat     (CCS 14.0.0)
C:\ti\ccs\ccs_base\scripting\bin\dss.bat              (older installs)
```

**Verify it exists** — open CMD and run:
```cmd
dir "C:\ti\ccs*\ccs\ccs_base\scripting\bin\dss.bat"
```

---

## 3. Create the Target Configuration File

The `.ccxml` file tells DSS which probe type and which chip to connect to.

### Step-by-Step in CCS

1. Open Code Composer Studio.
2. **File → New → Target Configuration File**.
3. Name: `my_target.ccxml`. Click **Finish**.
4. In the configuration editor that opens:
   - **Connection**: select your probe
     - `Texas Instruments XDS110 USB Debug Probe` (for LaunchPads)
     - `Texas Instruments XDS200 USB Debug Probe` (for external probes)
   - **Board or Device**: select your exact C2000 variant
     - Example: `TMS320F28379D` or `TMS320F28335`
5. Click **Test Connection** (the green play icon) to verify the probe is detected.
6. Click **Save**.

### Where CCS Saves It

```
C:\Users\[username]\workspace_v[version]\.metadata\.plugins\
    org.eclipse.core.resources\[project]\my_target.ccxml
```

**Recommendation:** Copy the `.ccxml` file to your project directory so
you always know where it is:
```
D:\Drive\Study\ENSA\agy\my_target.ccxml
```

---

## 4. Write the DSS Automation Script

This is the JavaScript file that the DSS engine executes. It is the
single most important file in the integration.

### Design Philosophy

The script uses a **structured output protocol** — every line it prints
to stdout follows a strict format that LabVIEW can parse with simple
string operations. No XML, no JSON — just `KEY=VALUE` lines.

### Output Protocol Definition

| Line Format | Meaning | Example |
|------------|---------|---------|
| `STATUS=INIT` | Script started, parsing arguments | — |
| `STATUS=CONNECTED` | JTAG connection established | — |
| `STATUS=LOADED` | Binary loaded onto target | — |
| `STATUS=HALTED` | CPU halted, safe to read/write | — |
| `STATUS=OK` | Script completed successfully | — |
| `STATUS=ERROR:msg` | Script failed with error | `STATUS=ERROR:JTAG emulator is already in use` |
| `VAR:name=value` | Variable read result | `VAR:ctrl_Kp=12.500000` |
| `ADDR:name=0xHEX` | Symbol address | `ADDR:ctrl_Kp=0x0000C014` |
| `BEGIN_DATA` | Start of multi-variable block | — |
| `END_DATA` | End of multi-variable block | — |

### Complete Script

Save this as `D:\Drive\Study\ENSA\agy\c2000_dss_script.js`:

```javascript
// ================================================================
// c2000_dss_script.js — C2000 DSS Automation for LabVIEW
//
// USAGE:
//   dss.bat c2000_dss_script.js <CCXML> <OUT|SKIP> <CMD> [VAR] [VALUE]
//
// COMMANDS:
//   FLASH_AND_READ  — Load binary, run, halt, read variable
//   FLASH_ONLY      — Load binary, run, done
//   READ            — Connect to already-running target, halt, read
//   WRITE           — Connect, halt, write variable, read back
//   READ_MULTI      — Connect, halt, read comma-separated variable list
//   WRITE_MULTI     — Connect, halt, write comma-separated vars/vals
//
// ARGUMENTS:
//   [0] CCXML   — Path to target.ccxml
//   [1] OUT     — Path to firmware.out (or literal "SKIP")
//   [2] CMD     — One of the commands above
//   [3] VAR     — Variable name, or comma-separated list for *_MULTI
//   [4] VALUE   — New value (WRITE), or comma-separated values (WRITE_MULTI)
// ================================================================

importPackage(Packages.com.ti.ccstudio.scripting.environment);
importPackage(Packages.com.ti.dvt.engine.scripting);

var script = ScriptingEnvironment.instance();
script.traceSetConsoleLevel(TraceLevel.OFF);   // suppress DSS noise
script.traceSetFileLevel(TraceLevel.OFF);

function out(msg) { print(msg); }

// --- Argument Parsing ---
if (arguments.length < 3) {
    out("STATUS=ERROR:Need at least 3 args: CCXML, OUT/SKIP, CMD");
    java.lang.System.exit(1);
}

var CCXML    = arguments[0];
var OUT_FILE = arguments[1];
var CMD      = arguments[2].toUpperCase();
var VAR_ARG  = (arguments.length > 3) ? arguments[3] : "";
var VAL_ARG  = (arguments.length > 4) ? arguments[4] : "";

out("STATUS=INIT");

// --- Main Logic ---
var ds = null;   // DebugServer
var sess = null; // DebugSession

try {
    ds = script.getServer("DebugServer.1");
    ds.setConfig(CCXML);

    // Session pattern: ".*CPU1" for dual-core, ".*" for single-core
    // Adjust this if your target uses a different pattern
    sess = ds.openSession(".*CPU1");

    out("STATUS=CONNECTING");
    sess.target.connect();
    out("STATUS=CONNECTED");

    // --- Conditional Load ---
    if (OUT_FILE !== "SKIP" && OUT_FILE !== "skip") {
        out("STATUS=LOADING");
        sess.target.reset();
        sess.memory.loadProgram(OUT_FILE);
        out("STATUS=LOADED");

        sess.target.runAsynch();
        out("STATUS=RUNNING");
        java.lang.Thread.sleep(1500);  // let startup code initialize globals
    }

    // --- Always halt before memory access ---
    sess.target.halt();
    out("STATUS=HALTED");

    // --- Execute Command ---
    switch (CMD) {

        case "FLASH_AND_READ":
        case "READ":
            if (VAR_ARG !== "") {
                var addr = sess.symbol.getAddress(VAR_ARG);
                out("ADDR:" + VAR_ARG + "=0x"
                    + Number(addr).toString(16).toUpperCase());
                var val = sess.expression.evaluate(VAR_ARG);
                out("VAR:" + VAR_ARG + "=" + val);
            }
            break;

        case "WRITE":
            if (VAR_ARG === "" || VAL_ARG === "") {
                out("STATUS=ERROR:WRITE needs VAR and VALUE");
                break;
            }
            sess.expression.evaluate(VAR_ARG + " = " + VAL_ARG);
            var readback = sess.expression.evaluate(VAR_ARG);
            out("VAR:" + VAR_ARG + "=" + readback);
            break;

        case "READ_MULTI":
            var vars = VAR_ARG.split(",");
            out("BEGIN_DATA");
            for (var i = 0; i < vars.length; i++) {
                var vn = vars[i].trim();
                if (vn === "") continue;
                try {
                    var vv = sess.expression.evaluate(vn);
                    out("VAR:" + vn + "=" + vv);
                } catch (readErr) {
                    out("VAR:" + vn + "=ERROR:" + readErr);
                }
            }
            out("END_DATA");
            break;

        case "WRITE_MULTI":
            var wVars = VAR_ARG.split(",");
            var wVals = VAL_ARG.split(",");
            out("BEGIN_DATA");
            for (var j = 0; j < wVars.length; j++) {
                var wn = wVars[j].trim();
                var wv = (j < wVals.length) ? wVals[j].trim() : "0";
                if (wn === "") continue;
                try {
                    sess.expression.evaluate(wn + " = " + wv);
                    var cf = sess.expression.evaluate(wn);
                    out("VAR:" + wn + "=" + cf);
                } catch (writeErr) {
                    out("VAR:" + wn + "=WRITE_ERROR:" + writeErr);
                }
            }
            out("END_DATA");
            break;

        case "FLASH_ONLY":
            // Already loaded above; nothing else to do
            break;

        default:
            out("STATUS=ERROR:Unknown command: " + CMD);
            break;
    }

    // Resume CPU
    sess.target.run();
    out("STATUS=OK");

} catch (e) {
    out("STATUS=ERROR:" + e);
} finally {
    try { if (sess && sess.target.isConnected()) sess.target.disconnect(); }
    catch (dc) {}
    try { if (ds) ds.stop(); }
    catch (st) {}
}
```

### Why `expression.evaluate()` Instead of `memory.readData()`?

| Method | Pros | Cons |
|--------|------|------|
| `expression.evaluate("varName")` | Uses symbol name directly, handles type conversion, supports struct members like `myStruct.field` | Returns `long` for integer types; floats may show as integer bit patterns on some CCS versions |
| `memory.readData(page, addr, bits, count)` | Raw access, works without symbols | You must know the address, type size, and manually convert bytes to floats |

**Recommendation:** Use `expression.evaluate()` for scalar globals. If you
get incorrect float values, cast explicitly: `(float)varName` in the
evaluate string.

---

## 5. Test from the Command Line

**Never skip this step.** If it doesn't work in CMD, it won't work in LabVIEW.

Open **Windows Command Prompt** (not PowerShell — batch files behave
differently in PowerShell) and run:

### Test 1: Flash and Read

```cmd
"C:\ti\ccs1281\ccs\ccs_base\scripting\bin\dss.bat" ^
  "D:\Drive\Study\ENSA\agy\c2000_dss_script.js" ^
  "D:\Drive\Study\ENSA\agy\my_target.ccxml" ^
  "D:\path\to\Debug\firmware.out" ^
  "FLASH_AND_READ" ^
  "ctrl_gain_Kp"
```

**Expected output:**
```
STATUS=INIT
STATUS=CONNECTING
STATUS=CONNECTED
STATUS=LOADING
STATUS=LOADED
STATUS=RUNNING
STATUS=HALTED
ADDR:ctrl_gain_Kp=0x0000C014
VAR:ctrl_gain_Kp=12.5
STATUS=OK
```

### Test 2: Read Without Reloading

```cmd
"C:\ti\...\dss.bat" "...\c2000_dss_script.js" ^
  "...\my_target.ccxml" "SKIP" "READ" "ctrl_gain_Kp"
```

### Test 3: Write a Value

```cmd
"C:\ti\...\dss.bat" "...\c2000_dss_script.js" ^
  "...\my_target.ccxml" "SKIP" "WRITE" "ctrl_gain_Kp" "25.0"
```

### Test 4: Read Multiple Variables

```cmd
"C:\ti\...\dss.bat" "...\c2000_dss_script.js" ^
  "...\my_target.ccxml" "SKIP" "READ_MULTI" ^
  "ctrl_gain_Kp,ctrl_gain_Ki,system_state"
```

### What If It Fails?

| Symptom | Cause | Fix |
|---------|-------|-----|
| `'java' is not recognized` | 64-bit JRE not in PATH | Install JRE 8 64-bit, add to PATH |
| `ERROR:...emulator is already in use` | CCS GUI is connected | In CCS: Run → Disconnect (Alt+C) |
| `ERROR:...openSession` | Wrong session pattern | Change `".*CPU1"` to `".*"` in the script |
| Window flashes and closes | Script error | Run from CMD (not double-click) to see error text |
| `Unable to get address for symbol` | Variable optimized out or misspelled | Build with `-O0`, check exact spelling in `.map` file |

---

## 6. Choose the LabVIEW Execution Strategy

There are three ways LabVIEW can launch the DSS script. Each has different
trade-offs. Pick one.

| Strategy | Complexity | UI Blocking | Real-Time Output | Best For |
|----------|-----------|-------------|-----------------|----------|
| **A. System Exec** | Low | **Yes — UI freezes 5–15 sec** | No (all at end) | Simple tools, one-shot reads |
| **B. File-Based** | Medium | **Yes** (same as A) but with reliable large data | No | Multi-variable batch reads |
| **C. .NET Process** | High | **No — UI stays responsive** | Yes (line-by-line) | Production test applications |

---

## 7. Strategy A — System Exec (Simple)

### Palette Location

```
Programming → Connectivity → Libraries & Executables → System Exec.vi
```

### Terminal Wiring

| Terminal | Type | Wire To |
|----------|------|---------|
| `command line` (input) | String | Your built command string |
| `wait until completion? (T)` (input) | Boolean | Constant: **TRUE** |
| `working directory` (input) | String | (Leave empty — paths are absolute) |
| `standard output` (output) | String | Your parser SubVI or indicator |
| `standard error` (output) | String | Error display indicator |
| `return code` (output) | I32 | 0 = success, non-zero = failure |
| `error out` (output) | Error Cluster | Wire to Simple Error Handler |

### Build the Command String

Use **Concatenate Strings** (Programming → String → Concatenate Strings):

```
Wire 1:  [String constant] → "C:\ti\ccs1281\ccs\ccs_base\scripting\bin\dss.bat"
Wire 2:  [String constant] → " "
Wire 3:  [String constant] → "D:\Drive\Study\ENSA\agy\c2000_dss_script.js"
Wire 4:  [String constant] → " "
Wire 5:  [CCXML Path control] → (from front panel)
Wire 6:  [String constant] → " "
Wire 7:  [OUT Path control or "SKIP" constant]
Wire 8:  [String constant] → " "
Wire 9:  [Command control] → (from front panel enum/ring)
Wire 10: [String constant] → " "
Wire 11: [Variable Name control]
Wire 12: [String constant] → " "
Wire 13: [New Value control]
         ↓
    [Concatenate Strings]
         ↓
    output goes to System Exec.vi "command line" terminal
```

### Handling Paths with Spaces

If any path contains a space, you must quote it. Use **Format Into String**
or manually embed escaped quotes:

```
\"C:\ti\ccs 1281\ccs\ccs_base\scripting\bin\dss.bat\"
```

In LabVIEW string constants, type `\"` to produce a literal `"` character.

Alternatively, build each path segment and wrap it:

```
[Path control] → [Format Into String: "\"%s\""] → quoted path segment
```

### What Happens During Execution

1. LabVIEW calls Windows to spawn `cmd.exe /c dss.bat ...`
2. `dss.bat` configures Java classpath, launches JVM (~3 sec)
3. JVM executes your JavaScript (~2–10 sec depending on operations)
4. Script prints lines to stdout, then exits
5. JVM shuts down (~1 sec)
6. LabVIEW receives the complete stdout string

**Total time: 5–15 seconds per call.** Your LabVIEW UI will freeze
during this time if you use the simple System Exec approach.

---

## 8. Strategy B — File-Based Exchange (Robust)

Instead of parsing stdout (which can be corrupted by JVM warnings or
probe driver messages), write the DSS output to a file and read it in LabVIEW.

### Modify the DSS Script

Add a file output mode. Replace `print(msg)` with file writes:

```javascript
// At the top of the script, add a file output path argument:
var OUTPUT_FILE = (arguments.length > 5) ? arguments[5] : "";

// Replace the out() function:
var fileWriter = null;
if (OUTPUT_FILE !== "") {
    fileWriter = new java.io.FileWriter(OUTPUT_FILE);
}

function out(msg) {
    print(msg);  // still print to console for debugging
    if (fileWriter !== null) {
        fileWriter.write(msg + "\n");
        fileWriter.flush();
    }
}

// In the finally block, close the file:
// finally {
//     ...
//     if (fileWriter !== null) { try { fileWriter.close(); } catch(e){} }
// }
```

### LabVIEW Side

```
[System Exec.vi] → (ignore stdout) → [Wait 100 ms] →
[Read from Text File] → path = output file → [Parse SubVI]
```

### Advantages

- No stdout corruption from JVM/probe driver messages
- Works reliably with large multi-variable reads
- Output file can be inspected manually for debugging

---

## 9. Strategy C — .NET Process (Non-Blocking)

For production LabVIEW applications that must stay responsive during
the 5–15 second DSS execution time, use the .NET `System.Diagnostics.Process`
class instead of System Exec.

### Block Diagram Architecture

```
┌─────────────────────────────────────────────────────────┐
│  [Constructor Node: System.Diagnostics.Process]          │
│       ↓                                                  │
│  [Property Node: StartInfo.FileName = "cmd.exe"]         │
│  [Property Node: StartInfo.Arguments = "/c dss.bat ..."] │
│  [Property Node: StartInfo.UseShellExecute = FALSE]      │
│  [Property Node: StartInfo.RedirectStandardOutput = TRUE]│
│  [Property Node: StartInfo.CreateNoWindow = TRUE]        │
│       ↓                                                  │
│  [Invoke Node: Start()]                                  │
│       ↓                                                  │
│  [Invoke Node: StandardOutput.ReadToEnd()]               │
│       ↓                                                  │
│  [Invoke Node: WaitForExit()]                            │
│       ↓                                                  │
│  output string → Parse SubVI                             │
│       ↓                                                  │
│  [Invoke Node: Close()]                                  │
└─────────────────────────────────────────────────────────┘
```

### Key .NET Properties to Set

| Property | Value | Why |
|----------|-------|-----|
| `StartInfo.FileName` | `"cmd.exe"` | Required to run `.bat` files |
| `StartInfo.Arguments` | `"/c \"C:\\ti\\...\\dss.bat\" \"script.js\" ..."` | `/c` tells cmd to run and exit |
| `StartInfo.UseShellExecute` | `FALSE` | Required to redirect stdout |
| `StartInfo.RedirectStandardOutput` | `TRUE` | Captures print() output |
| `StartInfo.CreateNoWindow` | `TRUE` | Hides the console window |

### How to Create This in LabVIEW

1. Open **Functions → Connectivity → .NET → Constructor Node**.
2. Browse to assembly: `System` → Class: `System.Diagnostics.Process`.
3. Right-click the object wire → **Create → Property Node** for each StartInfo property.
4. Right-click → **Create → Invoke Node** → select `Start`, `WaitForExit`, etc.

### For True Non-Blocking Operation

If you want LabVIEW to remain responsive while DSS runs, put the
entire .NET Process logic in a **separate While Loop** (parallel to
your UI loop) inside a **Producer-Consumer** architecture:

```
┌─────────────────────┐      ┌────────────────────────────┐
│  UI LOOP (Producer)  │      │  WORKER LOOP (Consumer)     │
│                      │      │                              │
│  [Event Structure]   │      │  [Dequeue Element]           │
│    "Run" button →    │      │       ↓                      │
│    Enqueue "EXECUTE" │─────▶│  [.NET Process Launch]       │
│                      │ Queue│  [ReadToEnd]                 │
│  [Status Indicator]  │◀─────│  [Parse → Enqueue Results]   │
│  [Variable Display]  │ Queue│                              │
└─────────────────────┘      └────────────────────────────┘
```

---

## 10. Parse DSS Output in LabVIEW

Regardless of which execution strategy you chose, you end up with a
string containing the DSS output. Here is how to parse it.

### Extract a Single Variable Value

**VIs used:** Match Regular Expression
(Programming → String → Match Regular Expression)

```
Input:    "...STATUS=HALTED\nVAR:ctrl_Kp=12.5\nSTATUS=OK\n"
Pattern:  VAR:ctrl_Kp=([^\r\n]+)
                                         ↑
                                    Capture group 1 = "12.5"
```

Then convert to number:
```
"12.5" → [Fract/Exp String To Number] → 12.5 (DBL)
```

**Fract/Exp String To Number** is found at:
```
Programming → String → String/Number Conversion → Fract/Exp String To Number
```

### Extract the Status

```
Pattern:  STATUS=([^\r\n]+)
```

The captured group will be `OK`, `ERROR:message`, `HALTED`, etc.

### Detect Errors

```
Pattern:  STATUS=ERROR:(.+)
```

If this pattern matches, the captured group contains the error message.
Display it in a LabVIEW error indicator.

### Extract a Variable by Dynamic Name

If the variable name is not known at edit time (it comes from a front
panel control), build the pattern dynamically:

```
[Concatenate Strings]:
  "VAR:" + [Variable Name control] + "=([^\r\n]+)"
```

Wire this dynamic pattern into Match Regular Expression.

---

## 11. Design the LabVIEW Front Panel

### Recommended Controls (Inputs)

| Control | Type | Label | Purpose |
|---------|------|-------|---------|
| String Control | File Path | `CCXML Path` | Path to target.ccxml |
| String Control | File Path | `OUT File Path` | Path to firmware.out |
| Enum / Ring | Enum | `Command` | FLASH_AND_READ, READ, WRITE, READ_MULTI |
| String Control | String | `Variable Name` | e.g. `ctrl_gain_Kp` |
| Numeric Control | DBL | `New Value` | Value to write (used with WRITE command) |
| Boolean | Button | `Execute` | Triggers the DSS call |
| Boolean | Button | `Stop` | Stops periodic polling loop |

### Recommended Indicators (Outputs)

| Indicator | Type | Label | Purpose |
|-----------|------|-------|---------|
| String Indicator | String | `Status` | Shows STATUS=OK or ERROR message |
| Numeric Indicator | DBL | `Variable Value` | Parsed numeric result |
| String Indicator | String | `Variable Address` | Shows hex address |
| String Indicator | Multiline | `Raw Output` | Full DSS stdout for debugging |
| Error Cluster | Error | `Error Out` | System-level errors |

---

## 12. Wire the LabVIEW Block Diagram

### Complete Wiring for Strategy A (System Exec)

Here is the full block diagram logic, described as a wiring sequence:

```
STEP 1: BUILD COMMAND STRING
─────────────────────────────
[dss.bat path constant]                ─┐
[Space constant " "]                   ─┤
[Script path constant]                 ─┤
[Space constant " "]                   ─┤
[CCXML Path control]                   ─┤──▶ [Concatenate Strings] ─▶ cmdString
[Space constant " "]                   ─┤
[OUT File Path control]                ─┤
[Space constant " "]                   ─┤
[Command enum → Format Value]          ─┤
[Space constant " "]                   ─┤
[Variable Name control]               ─┤
[Space constant " "]                   ─┤
[New Value control → Number To String] ─┘


STEP 2: EXECUTE
────────────────
cmdString ──────────────▶ [System Exec.vi] ── command line
TRUE constant ──────────▶ [System Exec.vi] ── wait until completion?
                          [System Exec.vi] ──▶ standard output ──▶ rawOutput
                          [System Exec.vi] ──▶ return code ──▶ retCode
                          [System Exec.vi] ──▶ error out ──▶ errorCluster


STEP 3: PARSE STATUS
─────────────────────
rawOutput ──▶ [Match Regular Expression] ──▶ match = statusValue
              pattern = "STATUS=([^\r\n]+)"
                (use "after match" to get last STATUS line)

Repeat Match Regular Expression for the LAST occurrence:
  Use a While Loop that keeps matching "STATUS=" until no more matches.
  The last match is the final status.


STEP 4: PARSE VARIABLE VALUE
──────────────────────────────
rawOutput ──▶ [Match Regular Expression] ──▶ match = valueString
              pattern = "VAR:" + [Variable Name] + "=([^\r\n]+)"

valueString ──▶ [Fract/Exp String To Number] ──▶ numericValue
                                                      ↓
                                              [Variable Value indicator]


STEP 5: ERROR DETECTION
────────────────────────
statusValue ──▶ [Search/Split String: search for "ERROR:"]
                     ↓ (after substring)
               If found → wire error message to Status indicator
               If not found → wire "OK" to Status indicator
```

---

## 13. Read and Write Float Variables

### Reading a Float

`expression.evaluate("myFloat")` returns the float value directly in most cases.
If you get an integer bit-pattern instead, use the cast syntax:

```javascript
var val = sess.expression.evaluate("(float)myFloat");
```

### Writing a Float

```javascript
sess.expression.evaluate("myFloat = 12.5");
```

In LabVIEW, build the evaluate argument string:
```
[Variable Name] + " = " + [Number To Fractional String(New Value)]
```

This becomes the `VALUE` argument passed to the DSS script's WRITE command.

### C2000-Specific: 32-Bit Float in 16-Bit Memory

On C2000 (C28x core), memory is 16-bit word-addressable:
- A `float` (32-bit) occupies **2 consecutive 16-bit addresses**
- A `Uint16` occupies **1 address**
- A `Uint32` occupies **2 addresses**

You do NOT need to worry about this when using `expression.evaluate()` —
the DSS engine handles the type conversion automatically.
This only matters if you use `memory.readData()` directly.

---

## 14. Read Multiple Variables in One Call

### Command

```
CMD = READ_MULTI
VAR = "ctrl_Kp,ctrl_Ki,ctrl_Kd,system_state,adc_raw"
```

### DSS Output

```
BEGIN_DATA
VAR:ctrl_Kp=12.5
VAR:ctrl_Ki=0.002
VAR:ctrl_Kd=0.1
VAR:system_state=3
VAR:adc_raw=2048
END_DATA
STATUS=OK
```

### LabVIEW Parsing Logic

```
STEP 1: EXTRACT DATA BLOCK
────────────────────────────
rawOutput ──▶ [Match Regular Expression]
              pattern = "BEGIN_DATA\r?\n([\s\S]*?)\r?\nEND_DATA"
              ──▶ dataBlock string


STEP 2: SPLIT INTO LINES
──────────────────────────
dataBlock ──▶ [Spreadsheet String To Array]
              or
              [Search/Split String by "\n"] ──▶ lines array (1D string)


STEP 3: PARSE EACH LINE (For Loop)
────────────────────────────────────
[For Loop, auto-index on lines array]
  │
  ├── current line ──▶ [Match Regular Expression]
  │                    pattern = "VAR:(\w+)=(.+)"
  │                    ──▶ match[0] = variable name
  │                    ──▶ match[1] = value string
  │
  ├── variable name ──▶ [Build Array of names]
  │
  └── value string ──▶ [Fract/Exp String To Number]
                       ──▶ [Build Array of values]

Output: two parallel arrays — names[] and values[]
        or: use LabVIEW Map type to build a name→value lookup
```

---

## 15. Periodic Polling Architecture

To read variables repeatedly (e.g. once per second), wrap the DSS call
in a timed While Loop. But beware: each DSS call takes 5–15 seconds,
so your effective polling rate is ~0.07–0.2 Hz.

### Block Diagram

```
[While Loop]
  │
  ├── [Build Command String (READ_MULTI)]
  │       ↓
  ├── [System Exec.vi]
  │       ↓
  ├── [Parse Output SubVI]
  │       ↓
  ├── [Update Indicators]
  │
  ├── [Wait (ms): 1000]  ← additional delay between calls
  │
  └── [Stop Button] ──▶ loop condition
```

### Performance Reality Check

| Operation | Typical Time |
|-----------|-------------|
| JVM startup | 2–4 sec |
| JTAG connect | 0.5–1 sec |
| Halt CPU | < 0.1 sec |
| Read 1 variable | < 0.1 sec |
| Read 10 variables | 0.5–1 sec |
| Resume CPU | < 0.1 sec |
| JVM shutdown | 0.5–1 sec |
| **Total per cycle** | **4–7 sec** |

**If you need faster than ~0.2 Hz, DSS is the wrong approach.**
Use serial/CAN telemetry instead (see the separate integration guide).

---

## 16. Troubleshooting

### Error Messages and Solutions

| # | Error Message | Root Cause | Solution |
|---|--------------|------------|----------|
| 1 | `STATUS=ERROR:...emulator is already in use` | CCS GUI holds the JTAG lock | In CCS: Run → Disconnect Target (Alt+C) |
| 2 | `STATUS=ERROR:...openSession...no matching` | Session pattern doesn't match device | Change `".*CPU1"` to `".*"` for single-core chips |
| 3 | `Unable to get address for symbol 'X'` | Variable X doesn't exist in debug symbols | Build with -O0 (no optimization); verify name in .map file |
| 4 | `'java' is not recognized` | JRE not installed or not in PATH | Install 64-bit JRE 8; add `JAVA_HOME\bin` to system PATH |
| 5 | LabVIEW returns empty stdout | `wait until completion?` is FALSE | Set it to TRUE |
| 6 | LabVIEW returns garbage in stdout | JVM or probe driver printed warnings | Use file-based exchange (Strategy B) to avoid stdout pollution |
| 7 | `expression.evaluate` returns wrong float | CCS returns integer bit-pattern | Use `(float)varName` cast in the evaluate string |
| 8 | Script works in CMD but not LabVIEW | Path has spaces, not quoted | Wrap every path in escaped quotes: `\"path with spaces\"` |
| 9 | `loadProgram` fails | .out file path wrong or file is locked | Close CCS build; verify path; use forward slashes in path |
| 10 | DSS hangs forever | Target is in a bad state | Power-cycle the board, then retry |

### Debugging Technique: Redirect All Output to File

If something goes wrong and you can't see the error, redirect everything:

```cmd
cmd /c "C:\ti\...\dss.bat" "script.js" "target.ccxml" "SKIP" "READ" "x" > debug_log.txt 2>&1
```

Then open `debug_log.txt` to see exactly what happened, including Java
stack traces and probe driver messages.

---

## 17. DSS API Quick Reference

### Target Control

| Action | API Call |
|--------|---------|
| Connect to probe | `sess.target.connect()` |
| Disconnect | `sess.target.disconnect()` |
| Reset CPU | `sess.target.reset()` |
| Halt CPU | `sess.target.halt()` |
| Run (blocking — waits for breakpoint) | `sess.target.run()` |
| Run (non-blocking — returns immediately) | `sess.target.runAsynch()` |
| Check if connected | `sess.target.isConnected()` |

### Program Loading

| Action | API Call |
|--------|---------|
| Load .out to target | `sess.memory.loadProgram("path/to/fw.out")` |

### Variable Access (by Name)

| Action | API Call |
|--------|---------|
| Read variable value | `sess.expression.evaluate("varName")` |
| Write variable value | `sess.expression.evaluate("varName = 42")` |
| Read float explicitly | `sess.expression.evaluate("(float)varName")` |
| Read struct member | `sess.expression.evaluate("myStruct.field")` |
| Read array element | `sess.expression.evaluate("myArray[3]")` |
| Get symbol address | `sess.symbol.getAddress("varName")` |

### Raw Memory Access (by Address)

| Action | API Call |
|--------|---------|
| Read N words | `sess.memory.readData(0, address, bitWidth, count)` |
| Write words | `sess.memory.writeData(0, address, valueArray, bitWidth)` |

Parameters for `readData` / `writeData`:
- `page`: Always `0` for C2000
- `address`: 32-bit integer address
- `bitWidth`: `16` for 16-bit words, `32` for 32-bit
- `count`: Number of values to read
- `valueArray`: JavaScript array of values to write

### Breakpoints

| Action | API Call |
|--------|---------|
| Add breakpoint | `sess.breakpoint.add("filename.c", lineNumber)` |
| Remove all breakpoints | `sess.breakpoint.removeAll()` |

### Utility

| Action | API Call |
|--------|---------|
| Sleep N milliseconds | `java.lang.Thread.sleep(N)` |
| Print to stdout | `print("message")` |
| Write to file | `new java.io.FileWriter("path").write("text")` |
| Exit script | `java.lang.System.exit(code)` |
