"""wlansync_tutorial.route says "could not run" (exit 127) when it has no Verilog or no Vivado, never a pass."""
from wlansync_tutorial import route


def test_no_verilog_could_not_run(tmp_path):
    assert route.main(["--rtl", str(tmp_path), "--top", "t", "--clock", "clk", "--period", "3",
                       "--out", str(tmp_path / "out")]) == route.COULD_NOT_RUN


def test_no_vivado_could_not_run(tmp_path):
    (tmp_path / "t.v").write_text("module t(input clk); endmodule\n")
    assert route.main(["--rtl", str(tmp_path), "--top", "t", "--clock", "clk", "--period", "3",
                       "--out", str(tmp_path / "out"), "--vivado", str(tmp_path / "no-vivado")]) == route.COULD_NOT_RUN
