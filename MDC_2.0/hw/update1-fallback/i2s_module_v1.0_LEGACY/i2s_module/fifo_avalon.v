// Professional FIFO Module with Avalon-MM Interface
// Provides buffering for I²S audio data with register-based control

module fifo_avalon (
    input wire clk,                   // System clock
    input wire reset_n,               // Active-low reset

    // Avalon-MM Slave Interface
    input wire [3:0] avs_addr,        // Address for register access
    input wire avs_read,              // Read enable
    input wire avs_write,             // Write enable
    input wire [31:0] avs_writedata,  // Write data
    output reg [31:0] avs_readdata,   // Read data
    
    // FIFO data interface
    input wire [31:0] data_in,        // Input data
    input wire write_enable,          // Write enable
    output reg [31:0] data_out,       // Output data
    input wire read_enable,           // Read enable
    
    // Status outputs
    output wire full,                 // FIFO full flag
    output wire empty,                // FIFO empty flag
    output wire almost_full,          // Almost full flag
    output wire almost_empty,         // Almost empty flag
    output wire [7:0] level           // FIFO level
);

    // Parameters
    parameter FIFO_DEPTH = 256;
    parameter ADDR_WIDTH = 8;
    parameter ALMOST_FULL_THRESHOLD = 224;   // 87.5%
    parameter ALMOST_EMPTY_THRESHOLD = 32;   // 12.5%
    
    // Register map
    localparam REG_CONTROL = 4'h0;    // Control register
    localparam REG_STATUS  = 4'h4;    // Status register
    localparam REG_DATA    = 4'h8;    // Data register
    localparam REG_LEVEL   = 4'hC;    // Level register
    
    // Internal FIFO memory
    reg [31:0] fifo_mem [0:FIFO_DEPTH-1];
    
    // Pointers and counters
    reg [ADDR_WIDTH-1:0] write_ptr;
    reg [ADDR_WIDTH-1:0] read_ptr;
    reg [ADDR_WIDTH:0] fifo_count;
    
    // Control and status registers
    reg [31:0] control_reg;
    reg [31:0] status_reg;
    
    // Internal signals
    wire fifo_enable;
    wire write_en_internal;
    wire read_en_internal;
    
    // Control register bits
    assign fifo_enable = control_reg[0];
    
    // FIFO control logic
    assign write_en_internal = write_enable && fifo_enable && !full;
    assign read_en_internal = read_enable && fifo_enable && !empty;
    
    // Status flags
    assign full = (fifo_count >= FIFO_DEPTH);
    assign empty = (fifo_count == 0);
    assign almost_full = (fifo_count >= ALMOST_FULL_THRESHOLD);
    assign almost_empty = (fifo_count <= ALMOST_EMPTY_THRESHOLD);
    assign level = fifo_count[ADDR_WIDTH-1:0];
    
    // FIFO write operation
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            write_ptr <= 0;
            fifo_count <= 0;
        end else if (write_en_internal && !read_en_internal) begin
            fifo_mem[write_ptr] <= data_in;
            write_ptr <= write_ptr + 1'b1;
            fifo_count <= fifo_count + 1'b1;
        end else if (!write_en_internal && read_en_internal) begin
            fifo_count <= fifo_count - 1'b1;
        end else if (write_en_internal && read_en_internal) begin
            fifo_mem[write_ptr] <= data_in;
            write_ptr <= write_ptr + 1'b1;
            // Count stays the same (read and write simultaneously)
        end
    end
    
    // FIFO read operation
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            read_ptr <= 0;
            data_out <= 32'h00000000;
        end else if (read_en_internal) begin
            data_out <= fifo_mem[read_ptr];
            read_ptr <= read_ptr + 1'b1;
        end
    end
    
    // Avalon-MM register interface
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            control_reg <= 32'h00000001;  // FIFO enabled by default
            avs_readdata <= 32'h00000000;
        end else begin
            // Register writes
            if (avs_write) begin
                case (avs_addr)
                    REG_CONTROL: control_reg <= avs_writedata;
                    REG_DATA: begin
                        if (fifo_enable && !full) begin
                            fifo_mem[write_ptr] <= avs_writedata;
                            write_ptr <= write_ptr + 1'b1;
                            fifo_count <= fifo_count + 1'b1;
                        end
                    end
                endcase
            end
            
            // Register reads
            if (avs_read) begin
                case (avs_addr)
                    REG_CONTROL: avs_readdata <= control_reg;
                    REG_STATUS: begin
                        avs_readdata <= {16'h0000, 
                                       4'b0000,
                                       almost_empty, almost_full, empty, full,
                                       level};
                    end
                    REG_DATA: begin
                        if (fifo_enable && !empty) begin
                            avs_readdata <= fifo_mem[read_ptr];
                            read_ptr <= read_ptr + 1'b1;
                            fifo_count <= fifo_count - 1'b1;
                        end else begin
                            avs_readdata <= 32'h00000000;
                        end
                    end
                    REG_LEVEL: avs_readdata <= {24'h000000, level};
                    default: avs_readdata <= 32'h00000000;
                endcase
            end
            
            // Update status register
            status_reg <= {16'h0000, 
                          4'b0000,
                          almost_empty, almost_full, empty, full,
                          level};
        end
    end

endmodule
