`timescale 1ns/1ps
// Periférico comum a Alice e Bob. As duas unidades iniciam na MESMA borda.
// 7 termos x 2 ciclos = 14 ciclos por par de multiplicações 7x7.
// Um lote repete o mesmo par RUNS vezes; o software usa duas rodadas distintas.
module matrix_dual_mm (
    input wire clk, reset,
    input wire [9:0] address, // palavras de 32 bits; janela de 4096 bytes
    input wire write,
    input wire [31:0] writedata,
    output reg [31:0] readdata
);
    reg signed [15:0] a [0:97], b [0:97];
    wire [783:0] af [0:1], bf [0:1];
    wire [1714:0] cf [0:1];
    reg busy, done, phase;
    reg [2:0] k;
    reg [31:0] runs, remaining, cycles;
    wire bank = address[9];
    wire [8:0] offset = address[8:0];
    integer i;
    genvar unit_id, e;
    generate for (unit_id=0; unit_id<2; unit_id=unit_id+1) begin: engines
        for (e=0; e<49; e=e+1) begin: entries
            assign af[unit_id][e*16 +: 16] = a[unit_id*49+e];
            assign bf[unit_id][e*16 +: 16] = b[unit_id*49+e];
        end
        matrix7_mac mac(.clk(clk), .reset(reset), .busy(busy), .phase(phase),
            .k(k), .a_flat(af[unit_id]), .b_flat(bf[unit_id]), .c_flat(cf[unit_id]));
    end endgenerate

    always @(posedge clk) begin
        if (reset) begin
            busy<=0; done<=0; phase<=0; k<=0;
            runs<=1; remaining<=0; cycles<=0;
            for (i=0; i<98; i=i+1) begin a[i]<=0; b[i]<=0; end
        end else if (busy) begin
            cycles <= cycles+1'b1;
            phase <= !phase;
            if (phase) begin
                if (k==6) begin
                    k<=0;
                    if (remaining==1) begin busy<=0; done<=1; end
                    else remaining<=remaining-1'b1;
                end else k<=k+1'b1;
            end
        end else if (write) begin
            if (address==0) begin
                done<=0;
                if (writedata[0]) begin
                    busy<=1; phase<=0; k<=0; cycles<=0; remaining<=runs;
                end
            end else if (address==4) begin
                if (writedata>=1 && writedata<=1000000) runs<=writedata;
            end else if (offset>=64 && offset<113)
                a[bank*49+offset-64]<=writedata[15:0];
            else if (offset>=128 && offset<177)
                b[bank*49+offset-128]<=writedata[15:0];
        end
    end

    reg signed [34:0] selected_result;
    always @* begin
        readdata=0;
        selected_result=0;
        case (address)
            1: readdata={30'b0,busy,done};
            2: readdata=32'h4d4d0e02;
            3: readdata=cycles;
            4: readdata=runs;
            6: readdata=100000000;
            7: readdata=14;
            8: readdata=2;
            default: begin
                if (offset>=256 && offset<354) begin
                    selected_result=cf[bank][((offset-256)/2)*35 +: 35];
                    if (address[0]) readdata={{29{selected_result[34]}},selected_result[34:32]};
                    else readdata=selected_result[31:0];
                end
            end
        endcase
    end
endmodule
