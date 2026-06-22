// ================================================================
// c2000_dss_script.js — C2000 DSS Automation for LabVIEW
//
// USAGE:
//   dss.bat c2000_dss_script.js <CCXML> <OUT|SKIP> <CMD> [VAR] [VALUE] [OUTFILE]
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
//   [0] CCXML    — Path to target.ccxml
//   [1] OUT      — Path to firmware.out (or literal "SKIP")
//   [2] CMD      — One of the commands above
//   [3] VAR      — Variable name, or comma-separated list for *_MULTI
//   [4] VALUE    — New value (WRITE), or comma-separated values (WRITE_MULTI)
//   [5] OUTFILE  — (Optional) Path to output file for file-based exchange
//
// OUTPUT FORMAT (parsed by LabVIEW):
//   STATUS=INIT | CONNECTING | CONNECTED | LOADING | LOADED
//   STATUS=RUNNING | HALTED | OK | ERROR:<message>
//   VAR:<name>=<value>
//   ADDR:<name>=0x<hex>
//   BEGIN_DATA / END_DATA  (brackets around multi-variable blocks)
// ================================================================

importPackage(Packages.com.ti.ccstudio.scripting.environment);
importPackage(Packages.com.ti.dvt.engine.scripting);

var script = ScriptingEnvironment.instance();
script.traceSetConsoleLevel(TraceLevel.OFF);
script.traceSetFileLevel(TraceLevel.OFF);

// --- Argument Parsing ---
if (arguments.length < 3) {
    print("STATUS=ERROR:Need at least 3 args: CCXML, OUT/SKIP, CMD");
    java.lang.System.exit(1);
}

var CCXML    = arguments[0];
var OUT_FILE = arguments[1];
var CMD      = arguments[2].toUpperCase();
var VAR_ARG  = (arguments.length > 3) ? arguments[3] : "";
var VAL_ARG  = (arguments.length > 4) ? arguments[4] : "";
var OUT_PATH = (arguments.length > 5) ? arguments[5] : "";

// --- Output System (stdout + optional file) ---
var fileWriter = null;
if (OUT_PATH !== "") {
    fileWriter = new java.io.FileWriter(OUT_PATH);
}

function out(msg) {
    print(msg);
    if (fileWriter !== null) {
        fileWriter.write(msg + "\n");
        fileWriter.flush();
    }
}

out("STATUS=INIT");

// --- Main Logic ---
var ds = null;
var sess = null;

try {
    ds = script.getServer("DebugServer.1");
    ds.setConfig(CCXML);

    // Session pattern:
    //   ".*CPU1"  — dual-core devices (F28379D, F2838x)
    //   ".*"      — single-core devices (F28335, F28069)
    // Change this to match your target.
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

        // Let startup code initialize global variables
        // Increase this if your init takes longer
        java.lang.Thread.sleep(1500);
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
                out("STATUS=ERROR:WRITE needs VAR and VALUE args");
                break;
            }
            sess.expression.evaluate(VAR_ARG + " = " + VAL_ARG);
            var rb = sess.expression.evaluate(VAR_ARG);
            out("VAR:" + VAR_ARG + "=" + rb);
            break;

        case "READ_MULTI":
            var rVars = VAR_ARG.split(",");
            out("BEGIN_DATA");
            for (var i = 0; i < rVars.length; i++) {
                var vn = rVars[i].trim();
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
            break;

        default:
            out("STATUS=ERROR:Unknown command: " + CMD);
            break;
    }

    // Resume CPU so target keeps running after we disconnect
    sess.target.run();
    out("STATUS=OK");

} catch (e) {
    out("STATUS=ERROR:" + e);
} finally {
    try { if (sess && sess.target.isConnected()) sess.target.disconnect(); }
    catch (dc) {}
    try { if (ds) ds.stop(); }
    catch (st) {}
    try { if (fileWriter !== null) fileWriter.close(); }
    catch (fc) {}
}
