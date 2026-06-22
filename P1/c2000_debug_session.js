/**
 * TI DSS Automation Script for C2000 DSP
 * Save as: c2000_debug_session.js
 */

// Import Debug Server Scripting packages
importPackage(Packages.com.ti.ccstudio.scripting.environment);
importPackage(Packages.com.ti.dvt.engine.scripting);

// 1. Initialize Scripting Environment
var script = ScriptingEnvironment.instance();

// Configure Logging
script.traceBegin("dss_session_log.xml", "dss_log.xsl");
script.traceSetConsoleLevel(TraceLevel.INFO);
script.traceSetFileLevel(TraceLevel.INFO);
script.traceWrite(">>> DSS Session Started <<<");

// 2. Fetch the Debug Server
var debugServer = script.getServer("DebugServer.1");

// 3. Set target configuration file (.ccxml)
var ccxmlPath = arguments[0]; 
script.traceWrite("Configuring Target using: " + ccxmlPath);
debugServer.setConfig(ccxmlPath);

// 4. Open a Debug Session for the C2000 C28x CPU
var debugSession = debugServer.openSession(".*CPU1");

try {
    // 5. Connect to the Target
    script.traceWrite("Connecting to target...");
    debugSession.target.connect();
    
    // 6. Reset CPU
    script.traceWrite("Resetting Target CPU...");
    debugSession.target.reset();
    
    // 7. Load compiled binary (.out file)
    var binaryPath = arguments[1];
    script.traceWrite("Loading binary program: " + binaryPath);
    debugSession.memory.loadProgram(binaryPath);
    
    // 8. Run the processor asynchronously (so the script can continue)
    script.traceWrite("Running CPU...");
    debugSession.target.runAsynch();
    
    // Allow code to execute for 2 seconds to initialize variables
    java.lang.Thread.sleep(2000);
    
    // 9. Read/Write Variables by Name
    var gainAddress = debugSession.symbol.getAddress("ctrl_gain_Kp");
    script.traceWrite("Found variable 'ctrl_gain_Kp' at address: 0x" + Number(gainAddress).toString(16).toUpperCase());
    
    // Read Current Value
    var currentGain = debugSession.expression.evaluate("ctrl_gain_Kp");
    script.traceWrite("CURRENT_GAIN=" + currentGain); // Format output for LabVIEW parsing
    
    // Write New Value
    script.traceWrite("Writing new value to 'ctrl_gain_Kp'...");
    debugSession.expression.evaluate("ctrl_gain_Kp = 12.5");
    
    // Verify Update
    var updatedGain = debugSession.expression.evaluate("ctrl_gain_Kp");
    script.traceWrite("UPDATED_GAIN=" + updatedGain);
    
    // 10. Halt CPU
    script.traceWrite("Halting CPU...");
    debugSession.target.halt();
    
} catch (e) {
    script.traceWrite("ERROR: JTAG Debug Session Failed: " + e);
} finally {
    // 11. Clean up and release JTAG interface
    script.traceWrite("Closing connection and clean-up...");
    if (debugSession && debugSession.target.isConnected()) {
        debugSession.target.disconnect();
    }
    debugServer.stop();
    script.traceEnd();
    script.traceWrite(">>> DSS Session Finished <<<");
}
