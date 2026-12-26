`timescale 1ns/1ps
// Uma unidade 7x7: 49 produtos simultâneos, um para cada C[i,j].
// Cada termo k usa dois ciclos: registra produto e depois acumula.
// O controlador externo compartilha phase/k entre as duas unidades.
module matrix7_mac (
    input wire clk, reset, busy, phase,
    input wire [2:0] k,
    input wire [783:0] a_flat, b_flat,
    output wire [1714:0] c_flat
);
    genvar r, c;
    generate for (r=0; r<7; r=r+1) begin: rows
        for (c=0; c<7; c=c+1) begin: cols
            wire signed [15:0] av = a_flat[(7*r+k)*16 +: 16];
            wire signed [15:0] bv = b_flat[(7*k+c)*16 +: 16];
            (* multstyle = "dsp" *) wire signed [31:0] mult = av * bv;
            reg signed [31:0] product;
            reg signed [34:0] acc;
            wire signed [34:0] extended_product = {{3{product[31]}},product};
            always @(posedge clk) begin
                if (busy && !phase) product <= mult;
                if (reset) acc <= 0;
                else if (busy && phase)
                    // O primeiro termo substitui o resultado da operação anterior.
                    acc <= (k==0) ? extended_product : acc + extended_product;
            end
            assign c_flat[(7*r+c)*35 +: 35] = acc;
        end
    end endgenerate
endmodule
