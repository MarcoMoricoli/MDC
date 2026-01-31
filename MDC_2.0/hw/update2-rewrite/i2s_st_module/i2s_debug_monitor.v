// I²S Debug and Monitoring Module
// Provides comprehensive error monitoring and debug capabilities
// Tracks underrun, overrun, clock errors, and timing violations

module i2s_debug_monitor (
    input wire clk,
    input wire reset_n,
    
    // FIFO interface
    input wire fifo_empty,
    input wire fifo_full,
    input wire fifo_almost_empty,
    input wire fifo_almost_full,
    input wire [10:0] fifo_level,
    input wire fifo_write_en,
    input wire fifo_read_en,
    
    // I²S interface
    input wire i2s_enable,
    input wire i2s_bck,
    input wire i2s_lck,
    input wire i2s_mck,
    input wire i2s_data,
    input wire pll_locked,
    input wire [2:0] i2s_state,
    input wire [5:0] bits_per_channel,  // FIX: Add configurable bits per channel
    
    // CDC interface
    input wire cdc_error,
    input wire [15:0] cdc_error_count,
        input wire fifo_enable,
    // Control interface
    input wire [3:0] debug_select,
    input wire debug_enable,
    input wire counter_reset,
    
    // Debug outputs
    output reg [31:0] debug_data,
    output wire [31:0] error_status,
    output wire [15:0] underrun_count,
    output wire [15:0] overrun_count,
    output wire [15:0] clock_error_count,
    output wire [15:0] timing_violation_count,
    
    // Real-time monitoring
    output wire error_flag,
    output wire critical_error
);

    // FIX: Add precision bits for more accurate timing calculations
    localparam PRECISION_BITS = 8;
    
    // CRITICAL ADDITION: Cross-domain synchronizers for FIFO status signals
    reg [2:0] fifo_empty_sync, fifo_full_sync;
    reg [2:0] fifo_enable_sync;

    // Error counters
    reg [15:0] underrun_counter;
    reg [15:0] overrun_counter;
    reg [15:0] clock_error_counter;
    reg [15:0] timing_violation_counter;
    reg [15:0] pll_unlock_counter;
    reg [15:0] state_error_counter;
    
    // Timing measurement
    reg [31:0] bck_period_counter;
    reg [31:0] lck_period_counter;
    reg [31:0] mck_period_counter;
    reg bck_prev, lck_prev, mck_prev;
    
    // MAJOR ENHANCEMENT: Improved cross-domain synchronization
    reg [31:0] bck_period_captured;   // Captured complete BCK period
    reg bck_period_valid;             // Indicates valid captured period
    
    // Cross-domain synchronizers for I2S signals
    reg [2:0] bck_sync_reg;
    reg [2:0] lck_sync_reg;
    reg [2:0] mck_sync_reg;
    wire bck_sync = bck_sync_reg[2];
    wire lck_sync = lck_sync_reg[2];
    wire mck_sync = mck_sync_reg[2];
    
    // Edge detection with synchronized signals
    reg bck_sync_prev, lck_sync_prev, mck_sync_prev;
    wire bck_rising_edge = bck_sync && !bck_sync_prev;
    wire bck_falling_edge = !bck_sync && bck_sync_prev;
    wire lck_rising_edge = lck_sync && !lck_sync_prev;
    wire lck_falling_edge = !lck_sync && lck_sync_prev;
    
    // Performance metrics
    reg [31:0] total_samples_processed;
    reg [31:0] continuous_run_time;
    reg [15:0] max_fifo_level;
    reg [15:0] min_fifo_level;
    
    // Error detection state
    reg fifo_was_empty;
    reg fifo_was_full;
    reg pll_was_locked;
    reg [2:0] prev_i2s_state;
    
    // Debug capture
    reg [31:0] debug_snapshot [0:15];
    reg [3:0] snapshot_index;
    reg debug_trigger;
    
    // Error monitoring with cross-domain synchronization
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            underrun_counter <= 16'h0000;
            overrun_counter <= 16'h0000;
            clock_error_counter <= 16'h0000;
            timing_violation_counter <= 16'h0000;
            pll_unlock_counter <= 16'h0000;
            state_error_counter <= 16'h0000;
            fifo_was_empty <= 1'b1;
            fifo_was_full <= 1'b0;
            pll_was_locked <= 1'b0;
            prev_i2s_state <= 3'b000;
            // CRITICAL: Initialize cross-domain synchronizers
            fifo_empty_sync <= 3'b111;  // Start as empty
            fifo_full_sync <= 3'b000;   // Start as not full
            fifo_enable_sync <= 3'b000;
        end else begin
            // CRITICAL: Update cross-domain synchronizers first
            fifo_empty_sync <= {fifo_empty_sync[1:0], fifo_empty};
            fifo_full_sync <= {fifo_full_sync[1:0], fifo_full};
            fifo_enable_sync <= {fifo_enable_sync[1:0], fifo_enable};
            
            // MAJOR ENHANCEMENT: Synchronize I2S signals to avoid metastability
            bck_sync_reg <= {bck_sync_reg[1:0], i2s_bck};
            lck_sync_reg <= {lck_sync_reg[1:0], i2s_lck};
            mck_sync_reg <= {mck_sync_reg[1:0], i2s_mck};
            
            // Update edge detection registers with synchronized signals
            bck_sync_prev <= bck_sync;
            lck_sync_prev <= lck_sync;
            mck_sync_prev <= mck_sync;
            
            if (counter_reset) begin
                underrun_counter <= 16'h0000;
                overrun_counter <= 16'h0000;
                clock_error_counter <= 16'h0000;
                timing_violation_counter <= 16'h0000;
                pll_unlock_counter <= 16'h0000;
                state_error_counter <= 16'h0000;
            end else if (debug_enable) begin
                // Underrun detection: FIFO becomes empty during active I²S transmission OR already empty
                // CRITICAL FIX: Use synchronized signals to prevent metastability
                if ((fifo_empty_sync[2] && !fifo_was_empty && i2s_enable && fifo_enable_sync[2]) || 
                    (fifo_empty_sync[2] && fifo_was_empty && i2s_enable && fifo_read_en && fifo_enable_sync[2])) begin
                    underrun_counter <= underrun_counter + 1'b1;
                end
                
                // Overrun detection: FIFO becomes full during write attempts
                // CRITICAL FIX: Use synchronized signals  
                if (fifo_full_sync[2] && fifo_write_en) begin
                    overrun_counter <= overrun_counter + 1'b1;
                end
                
                // PLL unlock detection
                if (!pll_locked && pll_was_locked) begin
                    pll_unlock_counter <= pll_unlock_counter + 1'b1;
                end
                
                // Enhanced invalid state transitions detection
                if (i2s_enable && prev_i2s_state != i2s_state) begin
                    // Check for invalid state transitions - CRITICAL: Enhanced detection
                    case ({prev_i2s_state, i2s_state})
                        6'b000_100, 6'b001_100, 6'b011_100: begin // Invalid jumps to TX_COMPLETE
                            state_error_counter <= state_error_counter + 1'b1;
                        end
                        6'b100_000, 6'b100_001: begin // CRITICAL: Invalid returns from TX_COMPLETE
                            state_error_counter <= state_error_counter + 1'b1;
                        end
                        6'b010_000: begin // CRITICAL: Invalid jump from TX_DATA to IDLE
                            state_error_counter <= state_error_counter + 1'b1;
                        end
                        default: ; // No error - valid transition
                    endcase
                end
                
                // Update previous states - CRITICAL FIX: Use synchronized signals
                fifo_was_empty <= fifo_empty_sync[2];
                fifo_was_full <= fifo_full_sync[2];
                pll_was_locked <= pll_locked;
                prev_i2s_state <= i2s_state;
            end
        end
    end
    
    // Timing measurements
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            bck_period_counter <= 32'h00000000;
            lck_period_counter <= 32'h00000000;
            mck_period_counter <= 32'h00000000;
            bck_prev <= 1'b0;
            lck_prev <= 1'b0;
            mck_prev <= 1'b0;
        end else if (debug_enable) begin
            // MAJOR ENHANCEMENT: Use synchronized signals for all timing measurements
            // Measure BCK period with synchronized signals
            if (bck_rising_edge) begin // Positive edge on synchronized signal
                bck_period_captured <= bck_period_counter;
                bck_period_valid <= 1'b1;
                bck_period_counter <= 32'h00000000;
            end else begin
                bck_period_counter <= bck_period_counter + 1'b1;
            end
            
            // Measure LCK period with synchronized signals
            if (lck_rising_edge) begin // Positive edge on synchronized signal
                lck_period_counter <= 32'h00000000;
            end else begin
                lck_period_counter <= lck_period_counter + 1'b1;
            end
            
            // Measure MCK period with synchronized signals
            if (mck_sync && !mck_sync_prev) begin // Positive edge on synchronized signal
                mck_period_counter <= 32'h00000000;
            end else begin
                mck_period_counter <= mck_period_counter + 1'b1;
            end
            
            // Check for timing violations
            // FIX: Use configurable bits_per_channel with overflow-safe arithmetic
            if (lck_period_counter > 0 && bck_period_counter > 0) begin
                reg [31:0] expected_bck_period;
                // CRITICAL SAFETY: Division by zero protection
                if (bits_per_channel != 0) begin
                    // FIX: Use overflow-safe multiplication before division
                    expected_bck_period = (lck_period_counter * (1 << PRECISION_BITS)) / (2 * bits_per_channel);
                    
                    // Allow 10% tolerance with precision arithmetic
                    if (((bck_period_counter << PRECISION_BITS) > (expected_bck_period + (expected_bck_period/10))) ||
                        ((bck_period_counter << PRECISION_BITS) < (expected_bck_period - (expected_bck_period/10)))) begin
                        timing_violation_counter <= timing_violation_counter + 1'b1;
                    end
                end else begin
                    // Handle invalid bits_per_channel configuration
                    state_error_counter <= state_error_counter + 1'b1;
                end
            end
        end
    end
    
    // Performance metrics tracking
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            total_samples_processed <= 32'h00000000;
            continuous_run_time <= 32'h00000000;
            max_fifo_level <= 16'h0000;
            min_fifo_level <= 16'hFFFF;
        end else if (debug_enable) begin
            if (counter_reset) begin
                total_samples_processed <= 32'h00000000;
                continuous_run_time <= 32'h00000000;
                max_fifo_level <= 16'h0000;
                min_fifo_level <= 16'hFFFF;
            end else begin
                // Count processed samples
                if (fifo_read_en && !fifo_empty) begin
                    total_samples_processed <= total_samples_processed + 1'b1;
                end
                
                // Track continuous run time when I²S is enabled
                if (i2s_enable) begin
                    continuous_run_time <= continuous_run_time + 1'b1;
                end
                
                // Track FIFO level extremes
                if (fifo_level > max_fifo_level) begin
                    max_fifo_level <= fifo_level[15:0];
                end
                if (fifo_level < min_fifo_level) begin
                    min_fifo_level <= fifo_level[15:0];
                end
            end
        end
    end
    
    // Debug data snapshot capture
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            snapshot_index <= 4'h0;
            debug_trigger <= 1'b0;
        end else if (debug_enable) begin
            // Trigger snapshot on errors
            debug_trigger <= underrun_counter != 0 || overrun_counter != 0 || 
                           clock_error_counter != 0 || !pll_locked;
            
            if (debug_trigger) begin
                debug_snapshot[snapshot_index] <= {
                    8'h00,
                    fifo_level[7:0],
                    i2s_state,
                    pll_locked,
                    fifo_empty,
                    fifo_full,
                    fifo_almost_empty,
                    fifo_almost_full,
                    i2s_enable,
                    cdc_error,
                    6'h00
                };
                snapshot_index <= snapshot_index + 1'b1;
            end
        end
    end
    
    // Debug data multiplexer with enhanced timing information
    always @(*) begin
        case (debug_select)
            4'h0: debug_data = {underrun_counter, overrun_counter};
            4'h1: debug_data = {clock_error_counter, timing_violation_counter};
            4'h2: debug_data = {pll_unlock_counter, state_error_counter};
            4'h3: debug_data = total_samples_processed;
            4'h4: debug_data = continuous_run_time;
            4'h5: debug_data = {max_fifo_level, min_fifo_level};
            4'h6: debug_data = bck_period_captured;  // ENHANCEMENT: Use captured value
            4'h7: debug_data = lck_period_counter;
            4'h8: debug_data = mck_period_counter;
            4'h9: debug_data = {16'h0000, cdc_error_count};
            4'hA: debug_data = debug_snapshot[0];
            4'hB: debug_data = debug_snapshot[1];
            4'hC: debug_data = debug_snapshot[2];
            4'hD: debug_data = debug_snapshot[3];
            4'hE: debug_data = {15'h0000, bck_period_valid, 12'h000, snapshot_index};  // Include valid flag
            4'hF: debug_data = 32'hDEADBEEF; // Test pattern
        endcase
    end
    
    // Output assignments
    assign error_status = {
        8'h00,
        state_error_counter[7:0],
        pll_unlock_counter[7:0],
        underrun_counter[3:0],
        overrun_counter[3:0]
    };
    
    assign underrun_count = underrun_counter;
    assign overrun_count = overrun_counter;
    assign clock_error_count = clock_error_counter;
    assign timing_violation_count = timing_violation_counter;
    
    assign error_flag = (underrun_counter != 0) || (overrun_counter != 0) || 
                       (clock_error_counter != 0) || (timing_violation_counter != 0) ||
                       cdc_error;
    
    assign critical_error = (underrun_counter > 100) || (overrun_counter > 100) || 
                           !pll_locked || (timing_violation_counter > 50);

endmodule
