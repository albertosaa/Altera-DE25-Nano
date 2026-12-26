`timescale 1ns/1ps
module tb_matrix_dual_mm;
    reg clk=0;
    always #5 clk=~clk;
    reg reset=1,write=0;
    reg [9:0] address=0;
    reg [31:0] writedata=0;
    wire [31:0] readdata;
    reg signed [15:0] a[0:97],b[0:97];
    reg signed [63:0] expected,obtained;
    reg [31:0] low,high,status,count;
    integer test_id,u,i,r,c,k,runs,polls,observed=0;
    matrix_dual_mm dut(.*);
    always @(posedge clk) if(!reset&&dut.busy) observed=observed+1;
    task put(input [9:0] addr,input [31:0] value);
        @(negedge clk);address=addr;writedata=value;write=1;
        @(negedge clk);write=0;
    endtask
    task get(input [9:0] addr,output [31:0] value);
        address=addr;#1;value=readdata;
    endtask
    initial begin
        repeat(2) @(negedge clk);reset=0;
        get(2,low);if(low!==32'h4d4d0e02) $fatal(1,"ID");
        get(7,low);if(low!==14) $fatal(1,"Latência");
        get(8,low);if(low!==2) $fatal(1,"Duas unidades");
        for(test_id=0;test_id<104;test_id=test_id+1) begin
            put(0,0);
            get(1,status);if(status!==0) $fatal(1,"DONE anterior");
            for(u=0;u<2;u=u+1) for(i=0;i<49;i=i+1) begin
                a[49*u+i]=$random;b[49*u+i]=$random;
                if(test_id==0) begin a[49*u+i]=0;b[49*u+i]=0;end
                if(test_id==1) begin a[49*u+i]=-32768;b[49*u+i]=-32768;end
                if(test_id==2) begin a[49*u+i]=-32768;b[49*u+i]=32767;end
                if(test_id==3) a[49*u+i]=(i/7==i%7);
                put(512*u+64+i,{{16{a[49*u+i][15]}},a[49*u+i]});
                put(512*u+128+i,{{16{b[49*u+i][15]}},b[49*u+i]});
            end
            runs=test_id%5+1;
            if(test_id==4) runs=10;
            put(4,runs);observed=0;put(0,1);
            if(test_id==4) begin put(64,123);put(576,456);put(4,1);put(0,1);end
            polls=0;get(1,status);
            while(!(status&1)&&polls<200) begin
                @(negedge clk);get(1,status);polls=polls+1;
            end
            if(status!==1) $fatal(1,"DONE/busy ou timeout");
            get(3,count);
            if(count!==14*runs||observed!=14*runs)
                $fatal(1,"Ciclos: %0d, observados %0d, esperado %0d",count,observed,14*runs);
            for(u=0;u<2;u=u+1) for(r=0;r<7;r=r+1) for(c=0;c<7;c=c+1) begin
                expected=0;
                for(k=0;k<7;k=k+1)
                    expected=expected+64'($signed(a[49*u+7*r+k]))*64'($signed(b[49*u+7*k+c]));
                get(512*u+256+2*(7*r+c),low);
                get(512*u+257+2*(7*r+c),high);
                obtained={high,low};
                if(obtained!==expected)
                    $fatal(1,"Caso %0d unidade %0d C[%0d,%0d] esperado %0d obtido %0d",test_id,u,r,c,expected,obtained);
            end
        end
        put(4,100);put(0,1);
        @(negedge clk);reset=1;repeat(2) @(negedge clk);reset=0;
        get(1,status);if(status!==0) $fatal(1,"Reset de estado");
        get(3,low);if(low!==0) $fatal(1,"Reset de ciclos");
        for(u=0;u<2;u=u+1) for(i=0;i<49;i=i+1) begin
            get(512*u+256+2*i,low);if(low!==0) $fatal(1,"Reset de C");
        end
        $display("RTL: 104 pares de blocos independentes, duas unidades em 14 ciclos, busy, lotes e reset corretos.");
        $finish;
    end
    initial begin #2000000;$fatal(1,"Timeout global");end
endmodule
