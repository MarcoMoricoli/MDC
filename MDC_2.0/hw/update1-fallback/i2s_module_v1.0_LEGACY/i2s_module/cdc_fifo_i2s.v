// Clock Domain Crossing (CDC) Module for FIFO-I²S Integration
// Provides safe data transfer between system clock and I²S clock domains
// Implements dual-clock FIFO with proper synchronization

module cdc_fifo_i2s (
    // System clock domain (FIFO side)
    input wire sys_clk,
    input wire sys_reset_n,
    input wire [31:0] sys_data_in,
    input wire sys_write_en,
    output wire sys_full,
    output wire sys_almost_full,
    
    // I²S clock domain
    input wire i2s_clk,
    input wire i2s_reset_n,
    output reg [31:0] i2s_data_out,
    input wire i2s_read_en,
    output wire i2s_empty,
    output wire i2s_almost_empty,
    
    // Status outputs
    output wire [4:0] fifo_level
);

    // FIFO parameters
    parameter DATA_WIDTH = 32;
    parameter ADDR_WIDTH = 4;   // 16 entries
    parameter FIFO_DEPTH = (1 << ADDR_WIDTH);
    
    // Internal FIFO memory
    reg [DATA_WIDTH-1:0] fifo_mem [0:FIFO_DEPTH-1];
    
    // Pointer registers
    reg [ADDR_WIDTH:0] sys_write_ptr;
    reg [ADDR_WIDTH:0] i2s_read_ptr;
    
    // Gray code pointers for CDC
    reg [ADDR_WIDTH:0] sys_write_gray;
    reg [ADDR_WIDTH:0] i2s_read_gray;
    
    // Synchronized pointers
    reg [ADDR_WIDTH:0] sys_read_gray_sync [0:2];
    reg [ADDR_WIDTH:0] i2s_write_gray_sync [0:2];
    
    // Internal signals
    wire [ADDR_WIDTH:0] sys_write_gray_next;
    wire [ADDR_WIDTH:0] i2s_read_gray_next;
    wire sys_write_en_safe;
    wire i2s_read_en_safe;
    
    // Binary to Gray code conversion
    function [ADDR_WIDTH:0] bin_to_gray;
        input [ADDR_WIDTH:0] binary;
        begin
            bin_to_gray = binary ^ (binary >> 1);
        end
    endfunction
    
    // System clock domain - Write side
    assign sys_write_en_safe = sys_write_en && !sys_full;
    assign sys_write_gray_next = bin_to_gray(sys_write_ptr + 1'b1);
    
    always @(posedge sys_clk or negedge sys_reset_n) begin
        if (!sys_reset_n) begin
            sys_write_ptr <= 0;
            sys_write_gray <= 0;
        end else if (sys_write_en_safe) begin
            fifo_mem[sys_write_ptr[ADDR_WIDTH-1:0]] <= sys_data_in;
            sys_write_ptr <= sys_write_ptr + 1'b1;
            sys_write_gray <= sys_write_gray_next;
        end
    end
    
    // I²S clock domain - Read side
    assign i2s_read_en_safe = i2s_read_en && !i2s_empty;
    assign i2s_read_gray_next = bin_to_gray(i2s_read_ptr + 1'b1);
    
    always @(posedge i2s_clk or negedge i2s_reset_n) begin
        if (!i2s_reset_n) begin
            i2s_read_ptr <= 0;
            i2s_read_gray <= 0;
            i2s_data_out <= 32'h00000000;
        end else if (i2s_read_en_safe) begin
            i2s_data_out <= fifo_mem[i2s_read_ptr[ADDR_WIDTH-1:0]];
            i2s_read_ptr <= i2s_read_ptr + 1'b1;
            i2s_read_gray <= i2s_read_gray_next;
        end
    end
    
    // Cross-clock domain synchronization
    // Synchronize read pointer to system clock domain
    always @(posedge sys_clk or negedge sys_reset_n) begin
        if (!sys_reset_n) begin
            sys_read_gray_sync[0] <= 0;
            sys_read_gray_sync[1] <= 0;
            sys_read_gray_sync[2] <= 0;
        end else begin
            sys_read_gray_sync[0] <= i2s_read_gray;
            sys_read_gray_sync[1] <= sys_read_gray_sync[0];
            sys_read_gray_sync[2] <= sys_read_gray_sync[1];
        end
    end
    
    // Synchronize write pointer to I²S clock domain
    always @(posedge i2s_clk or negedge i2s_reset_n) begin
        if (!i2s_reset_n) begin
            i2s_write_gray_sync[0] <= 0;
            i2s_write_gray_sync[1] <= 0;
            i2s_write_gray_sync[2] <= 0;
        end else begin
            i2s_write_gray_sync[0] <= sys_write_gray;
            i2s_write_gray_sync[1] <= i2s_write_gray_sync[0];
            i2s_write_gray_sync[2] <= i2s_write_gray_sync[1];
        end
    end
    
    // Status flag generation
    assign sys_full = (sys_write_gray_next == sys_read_gray_sync[2]);
    assign sys_almost_full = (sys_write_gray == sys_read_gray_sync[2]);
    
    assign i2s_empty = (i2s_read_gray == i2s_write_gray_sync[2]);
    assign i2s_almost_empty = (i2s_read_gray_next == i2s_write_gray_sync[2]);
    
    // FIFO level calculation (approximate)
    assign fifo_level = sys_write_ptr[ADDR_WIDTH-1:0] - sys_read_gray_sync[2][ADDR_WIDTH-1:0];

endmodule
