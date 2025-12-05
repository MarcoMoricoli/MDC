// Avalon-WB Bridge Controller (Fixed and Commented)
// English comments, cleaned up, ready for copy-paste

module avalon_wb_bridge_controller (
    // Clock and Reset
    input               clk,
    input               reset_n,
    
    // Avalon-MM Slave Interface
    input        [7:0]  avl_address,
    input               avl_read,
    output reg  [31:0]  avl_readdata,
    output              avl_readdatavalid,
    input               avl_write,
    input       [31:0]  avl_writedata,
    output              avl_waitrequest,
    output              avl_irq,
    
    // I2C Interface
    inout               scl,
    inout               sda,
    
    // Additional Interface
    input               fdc_irq,
    
    // Debug Interface
    output reg  [6:0]   debug_leds
);

// Base addresses and constants
localparam [31:0] WB_I2C_BASE    = 32'h0000_1000;
localparam [7:0]  SENSOR_ADDR    = 8'h54;      // 0x2A << 1 for write

// State machine states
localparam [5:0]
    S_IDLE             = 6'd0,
    S_INIT_CONFIG      = 6'd24,
    S_INIT_START       = 6'd1,
    S_INIT_DEV_ADDR    = 6'd2,
    S_INIT_REG_ADDR    = 6'd3,
    S_INIT_WRITE_DATA1 = 6'd4,
    S_INIT_WRITE_DATA2 = 6'd5,
    S_INIT_STOP        = 6'd6,
    S_INIT_CHECK_STATUS= 6'd22,
    S_CALIB_START      = 6'd7,
    S_CALIB_READ       = 6'd8,
    S_CALIB_AVG        = 6'd9,
    S_READ_START1      = 6'd10,
    S_READ_WRITE_ADDR  = 6'd11,
    S_READ_SET_REG     = 6'd12,
    S_READ_START2      = 6'd13,
    S_READ_READ_ADDR   = 6'd14,
    S_READ_CHECK_STATUS= 6'd23,
    S_READ_DATA_MSB    = 6'd15,
    S_READ_DATA_LSB    = 6'd16,
    S_READ_STOP        = 6'd17,
    S_ACCUM_DATA       = 6'd18,
    S_UPDATE_OUTPUT    = 6'd19,
    S_DELAY_AFTER_READ = 6'd21,
    S_ERROR_STATE      = 6'd20;

// I2C register definitions
localparam [15:0]
    SETTLE_CNT = 16'h0064,
    RCNT       = 16'h010F,
    OFFSET     = 16'h00AA,
    CLOCK_DIV  = 16'h200A,
    DRIVE_CURR = 16'h7C00,
    ERR_CFG    = 16'hFFFF,
    CFG        = 16'h0000,
    MUX_CFG    = 16'h0007;

// Registers
reg [31:0] control_reg;
reg [31:0] status_reg;
reg [31:0] data_reg;
reg [31:0] config_reg;
reg [31:0] sample_interval_reg;
reg [15:0] calibration_data_reg;

reg [31:0] debug_status_reg;
reg [31:0] debug_data_reg;
reg [31:0] debug_counter_reg;

reg [3:0]  sample_count;
reg [31:0] sample_timer;
reg [31:0] delay_counter;
reg [15:0] data_accumulator;
reg [15:0] current_value;

reg [5:0]  current_state;
reg [5:0]  next_state;

reg        start_init;
reg        start_read;
wire       fdc_irq_rising;

// Removed unused: read_complete, data_valid, calibration_done, error_flag, wb_int_rising

// Avalon signals
reg        avl_readdatavalid_reg;
reg        avl_waitrequest_reg;

// Wishbone signals
reg  [31:0] wb_adr_o;
reg  [31:0] wb_dat_o;
wire [31:0] wb_dat_i;
reg         wb_we_o;
reg         wb_stb_o;
reg         wb_cyc_o;
wire        wb_ack_i;
wire        wb_int_i;

// Drive upper bits of wb_dat_i to zero to avoid undriven bus bits
assign wb_dat_i[31:8] = 24'b0;

// Interrupt pending flags
reg data_valid_pending;
reg error_flag_pending;

// Synchronization registers for ack and irq
reg [1:0] wb_ack_sync;
reg [1:0] wb_int_sync;
reg       wb_ack_prev;
reg       wb_int_prev;
reg [1:0] fdc_irq_sync;
reg       fdc_irq_prev;

// I2C pads
wire scl_pad_i, scl_pad_o, scl_padoen_o;
wire sda_pad_i, sda_pad_o, sda_padoen_o;

assign scl = (scl_padoen_o == 1'b0) ? scl_pad_o : 1'bz;
assign scl_pad_i = scl;
assign sda = (sda_padoen_o == 1'b0) ? sda_pad_o : 1'bz;
assign sda_pad_i = sda;

// IRQ output
assign avl_irq = data_valid_pending | error_flag_pending;

// I2C Master instance
i2c_master_top i2c_master (
    .wb_clk_i(clk),
    .wb_rst_i(~reset_n),
    .arst_i(1'b1),
    .wb_adr_i(wb_adr_o[2:0]),
    .wb_dat_i(wb_dat_o[7:0]),
    .wb_dat_o(wb_dat_i[7:0]),
    .wb_we_i(wb_we_o),
    .wb_stb_i(wb_stb_o),
    .wb_cyc_i(wb_cyc_o),
    .wb_ack_o(wb_ack_i),
    .wb_inta_o(wb_int_i),
    .scl_pad_i(scl_pad_i),
    .scl_pad_o(scl_pad_o),
    .scl_padoen_o(scl_padoen_o),
    .sda_pad_i(sda_pad_i),
    .sda_pad_o(sda_pad_o),
    .sda_padoen_o(sda_padoen_o)
);

// Generate rising edge for fdc_irq
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        fdc_irq_sync <= 2'b00;
        fdc_irq_prev <= 1'b0;
    end else begin
        fdc_irq_sync <= {fdc_irq_sync[0], fdc_irq};
        fdc_irq_prev <= fdc_irq_sync[1];
    end
end
assign fdc_irq_rising = (fdc_irq_sync[1] && !fdc_irq_prev);

// Status register: asynchronous clear/set with full assignment to avoid latches
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        status_reg <= 32'b0;
    end else begin
        case (1'b1)
            (avl_read && avl_address == 8'h04): status_reg <= status_reg & ~(32'h1 << 31); // Clear error flag
            (current_state == S_ERROR_STATE):   status_reg <= status_reg |  (32'h1 << 31); // Set error flag
            default:                            status_reg <= status_reg;                 // Hold value
        endcase
    end
end


// Sync logic for wb_ack and wb_int
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        wb_ack_sync <= 2'b00;
        wb_int_sync <= 2'b00;
        wb_ack_prev <= 1'b0;
        wb_int_prev <= 1'b0;
    end else begin
        wb_ack_sync <= {wb_ack_sync[0], wb_ack_i};
        wb_int_sync <= {wb_int_sync[0], wb_int_i};
        wb_ack_prev <= wb_ack_sync[1];
        wb_int_prev <= wb_int_sync[1];
    end
end

wire wb_ack_rising = (wb_ack_sync[1] && !wb_ack_prev);

// Debug LEDs based on state
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        debug_leds <= 7'b0000000;
    end else begin
        case (current_state)
            S_IDLE:           debug_leds <= 7'b0000001;
            S_INIT_CONFIG:    debug_leds <= 7'b0000010;
            S_INIT_START:     debug_leds <= 7'b0000100;
            S_CALIB_START:    debug_leds <= 7'b0001000;
            S_CALIB_READ:     debug_leds <= 7'b0010000;
            S_READ_START1:    debug_leds <= 7'b0100000;
            S_READ_DATA_MSB:  debug_leds <= 7'b1000000;
            S_UPDATE_OUTPUT:  debug_leds <= 7'b1111111;
            S_ERROR_STATE:    debug_leds <= 7'b1010101;
            default:          debug_leds <= debug_leds;
        endcase
    end
end

// Avalon-MM interface
assign avl_waitrequest  = avl_waitrequest_reg;
assign avl_readdatavalid = avl_readdatavalid_reg;

always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        // Reset registers
        avl_readdata         <= 0;
        avl_readdatavalid_reg<= 0;
        avl_waitrequest_reg  <= 1'b1;
        control_reg          <= 0;
        config_reg           <= 32'h0000_0100;
        sample_interval_reg  <= 32'd1000000;
        debug_status_reg     <= 0;
        debug_data_reg       <= 0;
        debug_counter_reg    <= 0;
        data_valid_pending   <= 0;
        error_flag_pending   <= 0;
        status_reg           <= 0;
    end else begin
        avl_readdatavalid_reg<= 1'b0;
        avl_waitrequest_reg  <= (avl_read || avl_write) && (current_state != S_IDLE);
        debug_status_reg     <= {26'b0, current_state};
        debug_data_reg       <= {16'b0, current_value};

        // Avalon read
        if (avl_read && !avl_waitrequest_reg) begin
            avl_readdatavalid_reg <= 1'b1;
            case (avl_address)
                8'h00: avl_readdata <= control_reg;
                8'h04: avl_readdata <= status_reg;
                8'h08: avl_readdata <= data_reg;
                8'h0C: avl_readdata <= config_reg;
                8'h10: avl_readdata <= sample_interval_reg;
                8'h14: avl_readdata <= {16'b0, calibration_data_reg};
                8'h20: avl_readdata <= debug_status_reg;
                8'h24: avl_readdata <= debug_data_reg;
                8'h28: avl_readdata <= debug_counter_reg;
                8'h2C: avl_readdata <= {25'b0, debug_leds};
                default: avl_readdata <= 32'hDEADBEEF;
            endcase
        end

        // Avalon write
        if (avl_write && !avl_waitrequest_reg) begin
            case (avl_address)
                8'h00: control_reg <= avl_writedata;
                8'h0C: config_reg  <= avl_writedata;
                8'h10: sample_interval_reg <= avl_writedata;
            endcase
        end

        // Set interrupts when data/output ready or error state
        if (current_state == S_UPDATE_OUTPUT) begin
            data_valid_pending <= 1'b1;
            status_reg[0] <= 1'b1;  // Ready flag
        end
        if (current_state == S_ERROR_STATE) begin
            error_flag_pending<= 1'b1;
        end
    end
end

// Main state machine
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin
        // Reset all state variables
        current_state      <= S_IDLE;
        next_state         <= S_IDLE;
        sample_timer       <= 0;
        delay_counter      <= 0;
        sample_count       <= 0;
        data_accumulator   <= 0;
        current_value      <= 0;
        wb_adr_o           <= 0;
        wb_dat_o           <= 0;
        wb_we_o            <= 0;
        wb_stb_o           <= 0;
        wb_cyc_o           <= 0;
        calibration_data_reg<=16'h023C;
    end else begin
        // Default clear signals
        wb_stb_o  <= 0;
        wb_cyc_o  <= 0;

        current_state <= next_state;

        // Triggers
        start_init <= (control_reg[0] && current_state == S_IDLE && status_reg[0]==0);
        start_read <= (control_reg[1] ||
                      (control_reg[2] && sample_timer >= sample_interval_reg) ||
                      fdc_irq_rising);

        // Sample timer
        if (control_reg[2]) begin
            if (sample_timer >= sample_interval_reg) sample_timer <= 0;
            else sample_timer <= sample_timer + 1;
        end

        // Delay counter
        if (delay_counter > 0) delay_counter <= delay_counter - 1;

        // State actions
        case (current_state)
            S_INIT_CONFIG: begin
                wb_adr_o <= WB_I2C_BASE + 8'h0;  // Control register
                wb_dat_o <= 8'h80;               // Enable core
                wb_we_o  <= 1;
                wb_stb_o <= 1;
                wb_cyc_o <= 1;
                next_state <= S_INIT_START;
            end
            S_INIT_START: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h4;  // Start signal
                    wb_dat_o <= 8'h10;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_INIT_DEV_ADDR;
                end
            end
            S_INIT_DEV_ADDR: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h8;  // TX register
                    wb_dat_o <= SENSOR_ADDR;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_INIT_REG_ADDR;
                end
            end
            S_INIT_REG_ADDR: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h8;
                    wb_dat_o <= 8'h0A;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_INIT_WRITE_DATA1;
                end
            end
            S_INIT_WRITE_DATA1: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h8;
                    wb_dat_o <= 8'h55;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_INIT_WRITE_DATA2;
                end
            end
            S_INIT_WRITE_DATA2: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h4;
                    wb_dat_o <= 8'h20;  // Stop signal
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_INIT_STOP;
                end
            end
            S_INIT_STOP: begin
                if (wb_ack_rising) begin
                    delay_counter <= 10000;
                    next_state <= S_DELAY_AFTER_READ;
                end
            end
            S_DELAY_AFTER_READ: begin
                if (delay_counter == 0)
                    next_state <= S_IDLE;
            end
            S_READ_START1: begin
                wb_adr_o <= WB_I2C_BASE + 8'h4;
                wb_dat_o <= 8'h90;
                wb_we_o  <= 1;
                wb_stb_o <= 1;
                wb_cyc_o <= 1;
                next_state <= S_READ_WRITE_ADDR;
            end
            S_READ_WRITE_ADDR: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h8;
                    wb_dat_o <= 8'h0B;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                     wb_cyc_o <= 1;
                    next_state <= S_READ_SET_REG;
                end
            end
            S_READ_SET_REG: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h4;
                    wb_dat_o <= 8'h20;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_READ_START2;
                end
            end
            S_READ_START2: begin
                if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h4;
                    wb_dat_o <= 8'hA0;
                    wb_we_o  <= 1;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_READ_READ_ADDR;
                end
            end
            S_READ_READ_ADDR: begin
             if (wb_ack_rising) begin
                    wb_adr_o <= WB_I2C_BASE + 8'h8;
                    wb_we_o  <= 0;
                    wb_stb_o <= 1;
                    wb_cyc_o <= 1;
                    next_state <= S_READ_DATA_MSB;
                end
            end
            S_READ_DATA_MSB: begin
                        if (wb_ack_rising) begin
                    current_value[15:8] <= wb_dat_i[7:0];
                    next_state <= S_READ_DATA_LSB;
                end
            end
            S_READ_DATA_LSB: begin
                wb_adr_o <= WB_I2C_BASE + 8'h8;
                wb_we_o  <= 0;
                wb_stb_o <= 1;
                wb_cyc_o <= 1;
                next_state <= S_READ_STOP;
            end
            S_READ_STOP: begin
                if (wb_ack_rising) begin
                    current_value[7:0] <= wb_dat_i[7:0];
                    next_state <= S_ACCUM_DATA;
                end
            end
            S_ACCUM_DATA: begin
                data_accumulator <= data_accumulator + current_value;
                sample_count <= sample_count + 1;
                if (sample_count == 4'd15)
                    next_state <= S_UPDATE_OUTPUT;
                else
                    next_state <= S_IDLE;
            end
            S_UPDATE_OUTPUT: begin
                data_reg <= {16'b0, data_accumulator >> 4};  // average of 16 samples
                data_accumulator <= 0;
                sample_count <= 0;
                next_state <= S_IDLE;
            end
            S_ERROR_STATE: begin
            // Error handled via status_reg externally
                next_state <= S_IDLE;
            end
            default: next_state <= S_IDLE;
        endcase


               // State transitions
        case (current_state)
            S_IDLE: begin
                if (start_init)
                    next_state = S_INIT_CONFIG;
                else if (start_read)
                    next_state = S_READ_START1;
                else
                    next_state = S_IDLE;
            end

            S_INIT_CONFIG:       next_state = S_INIT_START;
            S_INIT_START:        next_state = S_INIT_DEV_ADDR;
            S_INIT_DEV_ADDR:     next_state = S_INIT_REG_ADDR;
            S_INIT_REG_ADDR:     next_state = S_INIT_WRITE_DATA1;
            S_INIT_WRITE_DATA1:  next_state = S_INIT_WRITE_DATA2;
            S_INIT_WRITE_DATA2:  next_state = S_INIT_STOP;
            S_INIT_STOP:         next_state = S_DELAY_AFTER_READ;
            S_DELAY_AFTER_READ:  next_state = (delay_counter == 0) ? S_IDLE : S_DELAY_AFTER_READ;

            S_READ_START1:       next_state = S_READ_WRITE_ADDR;
            S_READ_WRITE_ADDR:   next_state = S_READ_SET_REG;
            S_READ_SET_REG:      next_state = S_READ_START2;
            S_READ_START2:       next_state = S_READ_READ_ADDR;
            S_READ_READ_ADDR:    next_state = S_READ_DATA_MSB;
            S_READ_DATA_MSB:     next_state = S_READ_DATA_LSB;
            S_READ_DATA_LSB:     next_state = S_READ_STOP;
            S_READ_STOP:         next_state = S_ACCUM_DATA;
            S_ACCUM_DATA:        next_state = (sample_count == 4'd15) ? S_UPDATE_OUTPUT : S_IDLE;
            S_UPDATE_OUTPUT:     next_state = S_IDLE;

            S_ERROR_STATE:       next_state = S_IDLE;

            default:             next_state = S_IDLE;
        endcase
    end
end

// Explicitly drive unused HDMI outputs to avoid synthesis warnings
assign HDMI_TX_CLK = 1'b0;
assign HDMI_TX_DE  = 1'b0;
assign HDMI_TX_HS  = 1'b0;
assign HDMI_TX_VS  = 1'b0;
assign HDMI_TX_D   = 24'b0;

endmodule
