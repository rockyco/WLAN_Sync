% Regenerate the reference example's HDL with your own MATLAB, and write its Verilog to build/example/hdlsrc.
%
% The example is MathWorks' "WLAN HDL Time and Frequency Synchronization". This repository contains none of its files:
% openExample copies it from your installation. You need MATLAB, Simulink, Wireless HDL Toolbox, WLAN Toolbox and
% HDL Coder, under your own licence. Run it from the repository's top folder:
%
%     matlab -batch "run('example/hdlcoder_example.m')"
%
% It simulates the example once (its own frame, channel and impairments), prints the packets it detected and its CFO
% estimate, then generates Verilog from the example's synchronisation subsystem with the model's own HDL settings.
% wlansync_tutorial.route then places and routes that Verilog (docs/results.md gives the commands).

top_folder = fileparts(fileparts(mfilename('fullpath')));   % run() changes into example/; the repository is above it
work_folder = fullfile(top_folder, 'build', 'example');
hdl_folder = fullfile(work_folder, 'hdlsrc');

example_name = 'whdl/WLANHDLTimeAndFrequencySynchronizationExample';
if matlab.ui.internal.hasDisplay
    openExample(example_name, 'workDir', work_folder);
else
    % openExample needs a display; with -batch on a server, copy the example the way openExample does
    setupExample(matlab.internal.examples.identifyExample(example_name), work_folder);
    cd(work_folder);
end
model_name = 'wlanhdlTimeAndFrequencySynchronization';
subsystem_name = [model_name '/WLANTimeAndFrequencySynchronization'];
load_system(model_name);

sim_out = sim(model_name);
cfo_valid = logical(squeeze(sim_out.freqOffValid));
cfo_hz = double(squeeze(sim_out.freqOffset));
sample_valid = logical(squeeze(sim_out.validOut));
fprintf('example: %d packet(s) detected, CFO estimate %.1f Hz\n', ...
        sim_out.numPacketsDetected(end), cfo_hz(find(cfo_valid, 1)));
fprintf('example: first synchronised sample at input sample %d\n', find(sample_valid, 1));

makehdl(subsystem_name, 'TargetLanguage', 'Verilog', 'TargetDirectory', hdl_folder);
close_system(model_name, 0);
cd(top_folder);
fprintf('example: Verilog in %s\n', fullfile(hdl_folder, model_name));
