%% ========================================================================
%  W5500 + TMS320F28335 Ethernet — Simulink Model Setup Script
%  ========================================================================
%  This script creates and configures a Simulink model for the W5500
%  Ethernet interface project. It sets up:
%    - Hardware target (TI Delfino F28335)
%    - Custom C code integration (driver files)
%    - UDP Transmit subsystem with C Caller block
%    - UDP Receive subsystem with C Caller block
%
%  PREREQUISITES:
%    - MATLAB R2020a or later
%    - Simulink
%    - Embedded Coder
%    - C2000 Microcontroller Blockset (TI C2000 Support Package)
%
%  USAGE:
%    1. Open MATLAB
%    2. Navigate to the project root directory
%    3. Run this script: >> setup_simulink_model
%    4. Follow the manual steps printed at the end
%
%  NOTE: C Caller blocks require manual configuration of function
%  signatures. This script creates the model structure and prints
%  step-by-step instructions for completing the setup.
%  ========================================================================

%% Clean up
clc;
fprintf('=== W5500 + F28335 Simulink Model Setup ===\n\n');

%% Configuration
modelName = 'W5500_F28335_Ethernet';
scriptDir = fileparts(mfilename('fullpath'));
rootDir   = fileparts(scriptDir);
srcDir    = fullfile(rootDir, 'src');

% Verify source files exist
requiredFiles = {'w5500_simulink.h', 'w5500_simulink.c', ...
                 'w5500_socket.c', 'w5500_driver.c', 'w5500_spi.c'};
for i = 1:length(requiredFiles)
    fpath = fullfile(srcDir, requiredFiles{i});
    if ~exist(fpath, 'file')
        error('Missing source file: %s\nMake sure you run this script from the project root.', fpath);
    end
end
fprintf('[OK] All source files found in: %s\n', srcDir);

%% Create New Model
if bdIsLoaded(modelName)
    close_system(modelName, 0);
end
if exist([modelName '.slx'], 'file')
    delete([modelName '.slx']);
end

new_system(modelName);
open_system(modelName);
fprintf('[OK] Created model: %s\n', modelName);

%% Configure Solver
set_param(modelName, 'SolverType', 'Fixed-step');
set_param(modelName, 'Solver', 'FixedStepDiscrete');
set_param(modelName, 'FixedStep', '0.01');  % 10 ms sample time
set_param(modelName, 'StopTime', '10');     % 10 second simulation
fprintf('[OK] Solver: Fixed-step discrete, Ts = 0.01s\n');

%% Configure Hardware Target
try
    set_param(modelName, 'HardwareBoard', 'TI Delfino F28335');
    fprintf('[OK] Hardware board: TI Delfino F28335\n');
catch ME
    fprintf('[WARN] Could not set hardware board automatically.\n');
    fprintf('       Install C2000 Support Package and set manually.\n');
    fprintf('       Error: %s\n', ME.message);
end

%% Configure Code Generation
try
    set_param(modelName, 'SystemTargetFile', 'ert.tlc');
    set_param(modelName, 'GenerateMakefile', 'on');
    fprintf('[OK] Code generation: Embedded Coder (ert.tlc)\n');
catch ME
    fprintf('[WARN] Could not set code gen target: %s\n', ME.message);
end

%% Configure Custom Code Integration
% This tells Simulink where to find our W5500 driver files
try
    % Include header
    set_param(modelName, 'CustomHeaderCode', '#include "w5500_simulink.h"');

    % Source files to compile
    set_param(modelName, 'CustomSourceCode', '');
    set_param(modelName, 'CustomSource', ...
        'w5500_simulink.c w5500_socket.c w5500_driver.c w5500_spi.c');

    % Include path
    set_param(modelName, 'CustomInclude', srcDir);

    % Initialization function (called once at model start)
    set_param(modelName, 'CustomInitializer', 'W5500_Simulink_Init();');

    fprintf('[OK] Custom code configured:\n');
    fprintf('     Header:  #include "w5500_simulink.h"\n');
    fprintf('     Sources: w5500_simulink.c w5500_socket.c w5500_driver.c w5500_spi.c\n');
    fprintf('     Include: %s\n', srcDir);
    fprintf('     Init:    W5500_Simulink_Init();\n');
catch ME
    fprintf('[WARN] Could not set custom code params: %s\n', ME.message);
    fprintf('       Set them manually in Model Settings > Code Generation > Custom Code\n');
end

%% ===== BUILD TRANSMIT PATH =====
fprintf('\n--- Building Transmit Path ---\n');

% Sine Wave source (generates test signal)
add_block('simulink/Sources/Sine Wave', ...
    [modelName '/Sine_Signal'], ...
    'Position', [50 50 130 80], ...
    'Amplitude', '1', ...
    'Frequency', '2*pi*1', ...
    'SampleTime', '0.01');
fprintf('[OK] Added: Sine Wave source\n');

% Constant for num_floats
add_block('simulink/Sources/Constant', ...
    [modelName '/Num_Floats_TX'], ...
    'Position', [50 120 130 150], ...
    'Value', 'int16(1)');
fprintf('[OK] Added: Num_Floats constant (=1)\n');

% MATLAB Function block for UDP Send (alternative to C Caller)
% Using MATLAB Function because C Caller requires manual signature config
add_block('simulink/User-Defined Functions/MATLAB Function', ...
    [modelName '/UDP_Send'], ...
    'Position', [250 50 400 150]);
fprintf('[OK] Added: UDP_Send MATLAB Function block\n');

% Display for TX result
add_block('simulink/Sinks/Display', ...
    [modelName '/TX_Status'], ...
    'Position', [500 80 580 110]);
fprintf('[OK] Added: TX Status display\n');

% Connect transmit path
add_line(modelName, 'Sine_Signal/1', 'UDP_Send/1');
add_line(modelName, 'Num_Floats_TX/1', 'UDP_Send/2');
add_line(modelName, 'UDP_Send/1', 'TX_Status/1');
fprintf('[OK] Connected transmit path\n');

%% ===== BUILD RECEIVE PATH =====
fprintf('\n--- Building Receive Path ---\n');

% Constant for max_floats
add_block('simulink/Sources/Constant', ...
    [modelName '/Max_Floats_RX'], ...
    'Position', [50 250 130 280], ...
    'Value', 'int16(4)');
fprintf('[OK] Added: Max_Floats constant (=4)\n');

% MATLAB Function block for UDP Recv
add_block('simulink/User-Defined Functions/MATLAB Function', ...
    [modelName '/UDP_Recv'], ...
    'Position', [250 230 400 330]);
fprintf('[OK] Added: UDP_Recv MATLAB Function block\n');

% Scope for received data
add_block('simulink/Sinks/Scope', ...
    [modelName '/RX_Scope'], ...
    'Position', [500 230 560 270]);
fprintf('[OK] Added: RX Scope\n');

% Display for RX count
add_block('simulink/Sinks/Display', ...
    [modelName '/RX_Count'], ...
    'Position', [500 300 580 330]);
fprintf('[OK] Added: RX Count display\n');

% Connect receive path
add_line(modelName, 'Max_Floats_RX/1', 'UDP_Recv/1');
add_line(modelName, 'UDP_Recv/1', 'RX_Scope/1');
add_line(modelName, 'UDP_Recv/2', 'RX_Count/1');
fprintf('[OK] Connected receive path\n');

%% ===== ADD ANNOTATIONS =====
% Add text annotations to explain the model
add_block('built-in/Note', [modelName '/Title'], ...
    'Position', [50 -30 500 0], ...
    'Text', 'W5500 + F28335 Ethernet Communication (UDP)');

add_block('built-in/Note', [modelName '/TX_Label'], ...
    'Position', [50 30 200 45], ...
    'Text', '=== TRANSMIT PATH ===');

add_block('built-in/Note', [modelName '/RX_Label'], ...
    'Position', [50 210 200 225], ...
    'Text', '=== RECEIVE PATH ===');

%% Save Model
save_system(modelName);
fprintf('\n[OK] Model saved: %s.slx\n', modelName);

%% ===== PRINT MANUAL STEPS =====
fprintf('\n');
fprintf('=====================================================================\n');
fprintf('  IMPORTANT: Manual Steps Required to Complete Setup\n');
fprintf('=====================================================================\n');
fprintf('\n');
fprintf('The MATLAB Function blocks need their code replaced.\n');
fprintf('Double-click each block and paste the corresponding code:\n');
fprintf('\n');
fprintf('--- UDP_Send Block Code ---\n');
fprintf('  function bytes_sent = UDP_Send(data, num_floats)\n');
fprintf('    %%#codegen\n');
fprintf('    bytes_sent = int16(0);\n');
fprintf('    coder.cinclude(''w5500_simulink.h'');\n');
fprintf('    bytes_sent = coder.ceval(''W5500_Simulink_UDP_Send'', ...\n');
fprintf('                             coder.rref(data), num_floats);\n');
fprintf('  end\n');
fprintf('\n');
fprintf('--- UDP_Recv Block Code ---\n');
fprintf('  function [data, count] = UDP_Recv(max_floats)\n');
fprintf('    %%#codegen\n');
fprintf('    data = zeros(4, 1, ''single'');\n');
fprintf('    count = int16(0);\n');
fprintf('    coder.cinclude(''w5500_simulink.h'');\n');
fprintf('    count = coder.ceval(''W5500_Simulink_UDP_Recv'', ...\n');
fprintf('                        coder.wref(data), max_floats);\n');
fprintf('  end\n');
fprintf('\n');
fprintf('=====================================================================\n');
fprintf('  Alternative: Using C Caller Blocks (Recommended for Advanced Users)\n');
fprintf('=====================================================================\n');
fprintf('\n');
fprintf('If you prefer C Caller blocks instead of MATLAB Function blocks:\n');
fprintf('\n');
fprintf('1. Delete the MATLAB Function blocks\n');
fprintf('2. Add C Caller blocks from: Simulink > User-Defined Functions > C Caller\n');
fprintf('3. For UDP Send:\n');
fprintf('   - Function name: W5500_Simulink_UDP_Send\n');
fprintf('   - Input 1: data (const float*, size=num_floats)\n');
fprintf('   - Input 2: num_floats (int16)\n');
fprintf('   - Output: return (int16)\n');
fprintf('4. For UDP Recv:\n');
fprintf('   - Function name: W5500_Simulink_UDP_Recv\n');
fprintf('   - Input 1: max_floats (int16)\n');
fprintf('   - Output 1: data (float*, size=max_floats)\n');
fprintf('   - Output 2: return (int16)\n');
fprintf('\n');
fprintf('=====================================================================\n');
fprintf('  Deployment Steps\n');
fprintf('=====================================================================\n');
fprintf('\n');
fprintf('1. Verify model compiles: Ctrl+B (Build)\n');
fprintf('2. Connect F28335 board via JTAG/USB\n');
fprintf('3. Click "Monitor & Tune" or "Deploy to Hardware"\n');
fprintf('4. Test with: python scripts/test_udp_pc.py\n');
fprintf('\n');
fprintf('=== Setup Complete ===\n');
