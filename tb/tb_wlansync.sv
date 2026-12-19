// The tutorial's testbench: the generated wlansync RTL fed one sample every 16 clocks (20 MS/s at 320 MHz), every
// input and output word logged with the clock it moved on. Its input is vectors/stim.hex ({TUSER[1:0], TLAST, TDATA[31:0]}).
// N_WORDS sizes the stimulus memory; +n_words=<n> and +n_frames=<n> at run time drive fewer words and frames than the
// parameters, so one build serves any input up to N_WORDS.
`timescale 1ns/1ps
module tb #(parameter int N_WORDS = 1, parameter int N_FRAMES = 1, parameter int PERIOD = 16) (
    input logic clk                                      // driven by tb_main.cpp
);
    logic rst_n = 1'b0;
    logic [34:0] stim [0:N_WORDS-1];
    logic in_valid = 1'b0;
    logic in_ready;
    logic [34:0] in_word = '0;
    logic out_valid;
    logic [31:0] out_data;
    logic [1:0] out_user;
    logic out_last;
    integer fout;
    integer cyc = 0;
    integer idx = 0;
    integer phase = 0;
    integer frames = 0;
    integer n_words = N_WORDS;
    integer n_frames = N_FRAMES;

    wlansync dut (
        .ap_clk(clk), .ap_rst_n(rst_n), .ap_start(1'b1), .ap_done(), .ap_ready(), .ap_idle(),
        .s_axis_TDATA(in_word[31:0]), .s_axis_TKEEP(4'hF), .s_axis_TSTRB(4'hF), .s_axis_TUSER(in_word[34:33]),
        .s_axis_TLAST(in_word[32]), .s_axis_TVALID(in_valid), .s_axis_TREADY(in_ready),
        .m_axis_TDATA(out_data), .m_axis_TKEEP(), .m_axis_TSTRB(), .m_axis_TUSER(out_user), .m_axis_TLAST(out_last),
        .m_axis_TVALID(out_valid), .m_axis_TREADY(1'b1));

    initial begin
        if (!$value$plusargs("n_words=%d", n_words)) n_words = N_WORDS;
        if (!$value$plusargs("n_frames=%d", n_frames)) n_frames = N_FRAMES;
        $readmemh("stim.hex", stim, 0, n_words - 1);
        fout = $fopen("out.log", "w");
    end

    always @(posedge clk) begin
        cyc <= cyc + 1;
        if (cyc == 16) rst_n <= 1'b1;
        phase <= (phase == PERIOD - 1) ? 0 : phase + 1;
        if (in_valid && in_ready) begin
            $fwrite(fout, "i %0d\n", cyc);
            in_valid <= 1'b0;
            idx <= idx + 1;
        end else if (rst_n && !in_valid && phase == 0 && idx < n_words) begin
            in_word <= stim[idx];
            in_valid <= 1'b1;
        end
        if (rst_n && out_valid) begin
            $fwrite(fout, "%0d %0d %08x %0d\n", out_user, out_last, out_data, cyc);
            if (out_last) frames <= frames + 1;
        end
        if (frames == n_frames || cyc == n_words * PERIOD * 4 + 200000) begin
            $fwrite(fout, "end %0d %0d\n", cyc, frames);
            $fclose(fout);
            $finish;
        end
    end
endmodule
