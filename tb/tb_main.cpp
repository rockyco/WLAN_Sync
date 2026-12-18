// The testbench's clock: one edge a step until the testbench calls $finish.
#include "Vtb.h"
#include "verilated.h"

int main(int argc, char** argv) {
    VerilatedContext context;
    context.commandArgs(argc, argv);
    Vtb tb{&context};
    while (!context.gotFinish()) {
        tb.clk = 0;
        tb.eval();
        context.timeInc(1);
        tb.clk = 1;
        tb.eval();
        context.timeInc(1);
    }
    tb.final();
    return 0;
}
