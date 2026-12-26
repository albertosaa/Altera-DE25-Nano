.PHONY: sim
sim:
	mkdir -p build
	iverilog -g2012 -Wall -s tb_matrix_dual_mm -o build/tb_matrix_dual_mm rtl/matrix_dual_mm.v rtl/matrix7_mac.v sim/tb_matrix_dual_mm.sv
	vvp build/tb_matrix_dual_mm
