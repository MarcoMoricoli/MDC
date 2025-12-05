/*
JP1 | GPIO_0         |      PIN     |   Function
///////////////////////////////////////////////////
1   | GPIO_0_D0      |      V12     |   PCM5102_FIL
2   | GPIO_0_D1      |      E8      |   PCM5102_DE
3   | GPIO_0_D2      |      W12     |   PCM5102_MU
4   | GPIO_0_D3      |      D11     |   PCM5102_MCK
5   | GPIO_0_D4      |      D8      |   PCM5102_WSEL
6   | GPIO_0_D5      |      AH13    |   PCM5102_FM
7   | GPIO_0_D6      |      AF7     |   PCM5102_BCK
8   | GPIO_0_D7      |      AH14    |   PCM5102_DIN
9   | GPIO_0_D8      |      AF4     |   SSD1306_SDA
10  | GPIO_0_D9      |      AH3     |   SSD1306_SCL
11  | VCC5O          |      -       |   -
12  | GND            |      -       |   -
13  | GPIO_0_D10     |      AD5     |   SW_SEL_MODE
14  | GPIO_0_D11     |      AG14    |   W25Q64_CLK
15  | GPIO_0_D12     |      AE23    |   W25Q64_IO0
16  | GPIO_0_D13     |      AE6     |   W25Q64_IO3
17  | GPIO_0_D14     |      AD23    |   W25Q64_IO2
18  | GPIO_0_D15     |      AE24    |   W25Q64_IO1
19  | GPIO_0_D16     |      D12     |   W25Q64_CS0
20  | GPIO_0_D17     |      AD20    |   W25Q64_CS1
21  | GPIO_0_D18     |      C12     |   SW_SEL_WAVE_0
22  | GPIO_0_D19     |      AD17    |   SW_SEL_WAVE_1
23  | GPIO_0_D20     |      AC23    |   FDC2112_SDA
24  | GPIO_0_D21     |      AC22    |   FDC2112_SCL
25  | GPIO_0_D22     |      - Y19   |   -
26  | GPIO_0_D23     |      - AB23  |   KEY_SOLd
27  | GPIO_0_D24     |      AA19    |   KEY_LAd
28  | GPIO_0_D25     |      W11     |   KEY_SI
29  | VCC3P3         |      -       |   -
30  | GND            |      -       |   -
31  | GPIO_0_D26     |      AA18    |   - KEY_SOLd
32  | GPIO_0_D27     |      W14     |   KEY_LA
33  | GPIO_0_D28     |      Y18     |   KEY_FAd
34  | GPIO_0_D29     |      Y17     |   KEY_SOL
35  | GPIO_0_D30     |      AB25    |   KEY_FA
36  | GPIO_0_D31     |      AB26    |   KEY_REd
37  | GPIO_0_D32     |      Y11     |   KEY_MI
38  | GPIO_0_D33     |      AA26    |   KEY_DOd
39  | GPIO_0_D34     |      AA13    |   KEY_RE
40  | GPIO_0_D35     |      AA11    |   KEY_DO
*/

module DE10_NANO_SoC_GHRD(
    //////////// CLOCK //////////
    input               FPGA_CLK1_50,
    input               FPGA_CLK2_50,
    input               FPGA_CLK3_50,

    //////////// HPS //////////
    inout               HPS_CONV_USB_N,
    output   [14: 0]    HPS_DDR3_ADDR,
    output   [ 2: 0]    HPS_DDR3_BA,
    output              HPS_DDR3_CAS_N,
    output              HPS_DDR3_CK_N,
    output              HPS_DDR3_CK_P,
    output              HPS_DDR3_CKE,
    output              HPS_DDR3_CS_N,
    output   [ 3: 0]    HPS_DDR3_DM,
    inout    [31: 0]    HPS_DDR3_DQ,
    inout    [ 3: 0]    HPS_DDR3_DQS_N,
    inout    [ 3: 0]    HPS_DDR3_DQS_P,
    output              HPS_DDR3_ODT,
    output              HPS_DDR3_RAS_N,
    output              HPS_DDR3_RESET_N,
    input               HPS_DDR3_RZQ,
    output              HPS_DDR3_WE_N,
    output              HPS_ENET_GTX_CLK,
    inout               HPS_ENET_INT_N,
    output              HPS_ENET_MDC,
    inout               HPS_ENET_MDIO,
    input               HPS_ENET_RX_CLK,
    input    [ 3: 0]    HPS_ENET_RX_DATA,
    input               HPS_ENET_RX_DV,
    output   [ 3: 0]    HPS_ENET_TX_DATA,
    output              HPS_ENET_TX_EN,
    inout               HPS_GSENSOR_INT,
    inout               HPS_I2C0_SCLK,
    inout               HPS_I2C0_SDAT,
    inout               HPS_I2C1_SCLK,
    inout               HPS_I2C1_SDAT,
    inout               HPS_KEY,
    inout               HPS_LED,
    inout               HPS_LTC_GPIO,
    output              HPS_SD_CLK,
    inout               HPS_SD_CMD,
    inout    [ 3: 0]    HPS_SD_DATA,
    output              HPS_SPIM_CLK,
    input               HPS_SPIM_MISO,
    output              HPS_SPIM_MOSI,
    inout               HPS_SPIM_SS,
    input               HPS_UART_RX,
    output              HPS_UART_TX,
    input               HPS_USB_CLKOUT,
    inout    [ 7: 0]    HPS_USB_DATA,
    input               HPS_USB_DIR,
    input               HPS_USB_NXT,
    output              HPS_USB_STP,

    //////////// LED //////////
    output   [ 7: 0]    LED,

    //////////// SW //////////
    input    [ 3: 0]    SW,

    //////////// PCM5102 DAC //////////
    output              PCM5102_FIL,    // PCM5102 Filter select
    output              PCM5102_DE,     // PCM5102 De-emphasis
    output              PCM5102_MU,     // PCM5102 Mute control
    output              PCM5102_MCK,    // PCM5102 Master Clock
    output              PCM5102_WSEL,   // PCM5102 Word Select (LRCK)
    output              PCM5102_FM,     // PCM5102 Format select
    output              PCM5102_BCK,    // PCM5102 Bit Clock
    output              PCM5102_DIN,    // PCM5102 Data Input

    //////////// SSD1306 OLED //////////
    inout               SSD1306_SDA,    // SSD1306 I2C Serial Data
    inout               SSD1306_SCL,    // SSD1306 I2C Serial Clock

    //////////// SWITCH //////////
    input               SW_SEL_MODE,    // Mode selection switch
    input               SW_SEL_WAVE_0,  // Waveform selection switch 0  
    input               SW_SEL_WAVE_1,  // Waveform selection switch 1

    //////////// W25Q64 Flash Memory //////////
    output              W25Q64_CLK,     // W25Q64 Serial Clock
    inout               W25Q64_IO0,     // W25Q64 Data IO0
    inout               W25Q64_IO3,     // W25Q64 Data IO3
    inout               W25Q64_IO2,     // W25Q64 Data IO2
    inout               W25Q64_IO1,     // W25Q64 Data IO1
    output              W25Q64_CS0,     // W25Q64 Chip Select 0
    output              W25Q64_CS1,     // W25Q64 Chip Select 1

    //////////// FDC2112 Capacitive Sensor //////////
    inout               FDC2112_SDA,    // FDC2112 I2C Serial Data
    inout               FDC2112_SCL,    // FDC2112 I2C Serial Clock

    //////////// Musical Keys (Debounced) //////////
    input               KEY_LAd,        // Key LA diesis
    input               KEY_SI,         // Key SI
    input               KEY_SOLd,       // Key SOL diesis
    input               KEY_LA,         // Key LA
    input               KEY_FAd,        // Key FA diesis
    input               KEY_SOL,        // Key SOL
    input               KEY_FA,         // Key FA
    input               KEY_REd,        // Key RE diesis
    input               KEY_MI,         // Key MI
    input               KEY_DOd,        // Key DO diesis
    input               KEY_RE,         // Key RE
    input               KEY_DO          // Key DO
);

//=======================================================
//  REG/WIRE declarations
//=======================================================
wire hps_fpga_reset_n;
wire     [11: 0]    fpga_debounced_buttons;  // 12 musical keys only (debounced)
wire     [ 2: 0]    fpga_switches;           // 3 hardware switches (direct)
wire     [2: 0]     hps_reset_req;
wire                hps_cold_reset;
wire                hps_warm_reset;
wire                hps_debug_reset;
wire     [27: 0]    stm_hw_events;
wire                fpga_clk_50;

// Intel I2C Master signals for FDC2112
wire                i2c_sda_oe;
wire                i2c_scl_oe;

// Second I2C Master signals for SSD1306
wire                i2c_1_sda_oe;
wire                i2c_1_scl_oe;

// I²S/PCM5102 signals from Platform Designer
wire                i2s_sck;
wire                i2s_lrck;
wire                i2s_din;
wire                i2s_mck;
wire                i2s_flt_demp;
wire                i2s_flt;
wire                i2s_xsmt_mute;
wire                i2s_fmt;

// connection of internal logics
assign fpga_clk_50 = FPGA_CLK1_50;
assign stm_hw_events = {{15{1'b0}}, SW, 6'b0, fpga_debounced_buttons[2:0]};

// Assign switches directly (no debouncing needed)
assign fpga_switches = {SW_SEL_WAVE_1, SW_SEL_WAVE_0, SW_SEL_MODE};

//=======================================================
//  Structural coding
//=======================================================
soc_system u0(
               //Clock&Reset
               .clk_clk(FPGA_CLK1_50),                                      //                            clk.clk
               .reset_reset_n(hps_fpga_reset_n),                            //                          reset.reset_n
               //HPS ddr3
               .memory_mem_a(HPS_DDR3_ADDR),                                //                         memory.mem_a
               .memory_mem_ba(HPS_DDR3_BA),                                 //                               .mem_ba
               .memory_mem_ck(HPS_DDR3_CK_P),                               //                               .mem_ck
               .memory_mem_ck_n(HPS_DDR3_CK_N),                             //                               .mem_ck_n
               .memory_mem_cke(HPS_DDR3_CKE),                               //                               .mem_cke
               .memory_mem_cs_n(HPS_DDR3_CS_N),                             //                               .mem_cs_n
               .memory_mem_ras_n(HPS_DDR3_RAS_N),                           //                               .mem_ras_n
               .memory_mem_cas_n(HPS_DDR3_CAS_N),                           //                               .mem_cas_n
               .memory_mem_we_n(HPS_DDR3_WE_N),                             //                               .mem_we_n
               .memory_mem_reset_n(HPS_DDR3_RESET_N),                       //                               .mem_reset_n
               .memory_mem_dq(HPS_DDR3_DQ),                                 //                               .mem_dq
               .memory_mem_dqs(HPS_DDR3_DQS_P),                             //                               .mem_dqs
               .memory_mem_dqs_n(HPS_DDR3_DQS_N),                           //                               .mem_dqs_n
               .memory_mem_odt(HPS_DDR3_ODT),                               //                               .mem_odt
               .memory_mem_dm(HPS_DDR3_DM),                                 //                               .mem_dm
               .memory_oct_rzqin(HPS_DDR3_RZQ),                             //                               .oct_rzqin
               //HPS ethernet
               .hps_0_hps_io_hps_io_emac1_inst_TX_CLK(HPS_ENET_GTX_CLK),    //                   hps_0_hps_io.hps_io_emac1_inst_TX_CLK
               .hps_0_hps_io_hps_io_emac1_inst_TXD0(HPS_ENET_TX_DATA[0]),   //                               .hps_io_emac1_inst_TXD0
               .hps_0_hps_io_hps_io_emac1_inst_TXD1(HPS_ENET_TX_DATA[1]),   //                               .hps_io_emac1_inst_TXD1
               .hps_0_hps_io_hps_io_emac1_inst_TXD2(HPS_ENET_TX_DATA[2]),   //                               .hps_io_emac1_inst_TXD2
               .hps_0_hps_io_hps_io_emac1_inst_TXD3(HPS_ENET_TX_DATA[3]),   //                               .hps_io_emac1_inst_TXD3
               .hps_0_hps_io_hps_io_emac1_inst_RXD0(HPS_ENET_RX_DATA[0]),   //                               .hps_io_emac1_inst_RXD0
               .hps_0_hps_io_hps_io_emac1_inst_MDIO(HPS_ENET_MDIO),         //                               .hps_io_emac1_inst_MDIO
               .hps_0_hps_io_hps_io_emac1_inst_MDC(HPS_ENET_MDC),           //                               .hps_io_emac1_inst_MDC
               .hps_0_hps_io_hps_io_emac1_inst_RX_CTL(HPS_ENET_RX_DV),      //                               .hps_io_emac1_inst_RX_CTL
               .hps_0_hps_io_hps_io_emac1_inst_TX_CTL(HPS_ENET_TX_EN),      //                               .hps_io_emac1_inst_TX_CTL
               .hps_0_hps_io_hps_io_emac1_inst_RX_CLK(HPS_ENET_RX_CLK),     //                               .hps_io_emac1_inst_RX_CLK
               .hps_0_hps_io_hps_io_emac1_inst_RXD1(HPS_ENET_RX_DATA[1]),   //                               .hps_io_emac1_inst_RXD1
               .hps_0_hps_io_hps_io_emac1_inst_RXD2(HPS_ENET_RX_DATA[2]),   //                               .hps_io_emac1_inst_RXD2
               .hps_0_hps_io_hps_io_emac1_inst_RXD3(HPS_ENET_RX_DATA[3]),   //                               .hps_io_emac1_inst_RXD3
               //HPS SD card
               .hps_0_hps_io_hps_io_sdio_inst_CMD(HPS_SD_CMD),              //                               .hps_io_sdio_inst_CMD
               .hps_0_hps_io_hps_io_sdio_inst_D0(HPS_SD_DATA[0]),           //                               .hps_io_sdio_inst_D0
               .hps_0_hps_io_hps_io_sdio_inst_D1(HPS_SD_DATA[1]),           //                               .hps_io_sdio_inst_D1
               .hps_0_hps_io_hps_io_sdio_inst_CLK(HPS_SD_CLK),              //                               .hps_io_sdio_inst_CLK
               .hps_0_hps_io_hps_io_sdio_inst_D2(HPS_SD_DATA[2]),           //                               .hps_io_sdio_inst_D2
               .hps_0_hps_io_hps_io_sdio_inst_D3(HPS_SD_DATA[3]),           //                               .hps_io_sdio_inst_D3
               //HPS USB
               .hps_0_hps_io_hps_io_usb1_inst_D0(HPS_USB_DATA[0]),          //                               .hps_io_usb1_inst_D0
               .hps_0_hps_io_hps_io_usb1_inst_D1(HPS_USB_DATA[1]),          //                               .hps_io_usb1_inst_D1
               .hps_0_hps_io_hps_io_usb1_inst_D2(HPS_USB_DATA[2]),          //                               .hps_io_usb1_inst_D2
               .hps_0_hps_io_hps_io_usb1_inst_D3(HPS_USB_DATA[3]),          //                               .hps_io_usb1_inst_D3
               .hps_0_hps_io_hps_io_usb1_inst_D4(HPS_USB_DATA[4]),          //                               .hps_io_usb1_inst_D4
               .hps_0_hps_io_hps_io_usb1_inst_D5(HPS_USB_DATA[5]),          //                               .hps_io_usb1_inst_D5
               .hps_0_hps_io_hps_io_usb1_inst_D6(HPS_USB_DATA[6]),          //                               .hps_io_usb1_inst_D6
               .hps_0_hps_io_hps_io_usb1_inst_D7(HPS_USB_DATA[7]),          //                               .hps_io_usb1_inst_D7
               .hps_0_hps_io_hps_io_usb1_inst_CLK(HPS_USB_CLKOUT),          //                               .hps_io_usb1_inst_CLK
               .hps_0_hps_io_hps_io_usb1_inst_STP(HPS_USB_STP),             //                               .hps_io_usb1_inst_STP
               .hps_0_hps_io_hps_io_usb1_inst_DIR(HPS_USB_DIR),             //                               .hps_io_usb1_inst_DIR
               .hps_0_hps_io_hps_io_usb1_inst_NXT(HPS_USB_NXT),             //                               .hps_io_usb1_inst_NXT
               //HPS SPI
               .hps_0_hps_io_hps_io_spim1_inst_CLK(HPS_SPIM_CLK),           //                               .hps_io_spim1_inst_CLK
               .hps_0_hps_io_hps_io_spim1_inst_MOSI(HPS_SPIM_MOSI),         //                               .hps_io_spim1_inst_MOSI
               .hps_0_hps_io_hps_io_spim1_inst_MISO(HPS_SPIM_MISO),         //                               .hps_io_spim1_inst_MISO
               .hps_0_hps_io_hps_io_spim1_inst_SS0(HPS_SPIM_SS),            //                               .hps_io_spim1_inst_SS0
               //HPS UART
               .hps_0_hps_io_hps_io_uart0_inst_RX(HPS_UART_RX),             //                               .hps_io_uart0_inst_RX
               .hps_0_hps_io_hps_io_uart0_inst_TX(HPS_UART_TX),             //                               .hps_io_uart0_inst_TX
               //GPIO
               .hps_0_hps_io_hps_io_gpio_inst_GPIO09(HPS_CONV_USB_N),       //                               .hps_io_gpio_inst_GPIO09
               .hps_0_hps_io_hps_io_gpio_inst_GPIO35(HPS_ENET_INT_N),       //                               .hps_io_gpio_inst_GPIO35
               .hps_0_hps_io_hps_io_gpio_inst_GPIO40(HPS_LTC_GPIO),         //                               .hps_io_gpio_inst_GPIO40
               .hps_0_hps_io_hps_io_gpio_inst_GPIO53(HPS_LED),              //                               .hps_io_gpio_inst_GPIO53
               .hps_0_hps_io_hps_io_gpio_inst_GPIO54(HPS_KEY),              //                               .hps_io_gpio_inst_GPIO54
               .hps_0_hps_io_hps_io_gpio_inst_GPIO61(HPS_GSENSOR_INT),      //                               .hps_io_gpio_inst_GPIO61
               //FPGA Partion
               .dipsw_pio_external_connection_export(fpga_switches),        //  dipsw_pio_external_connection.export
               .button_pio_external_connection_export(fpga_debounced_buttons), // button_pio_external_connection.export
               .hps_0_h2f_reset_reset_n(hps_fpga_reset_n),                  //                hps_0_h2f_reset.reset_n
               .hps_0_f2h_cold_reset_req_reset_n(~hps_cold_reset),          //       hps_0_f2h_cold_reset_req.reset_n
               .hps_0_f2h_debug_reset_req_reset_n(~hps_debug_reset),        //      hps_0_f2h_debug_reset_req.reset_n
               .hps_0_f2h_stm_hw_events_stm_hwevents(stm_hw_events),        //Debugga tutto        hps_0_f2h_stm_hw_events.stm_hwevents
               .hps_0_f2h_warm_reset_req_reset_n(~hps_warm_reset),          //       hps_0_f2h_warm_reset_req.reset_n
               // Intel I2C Master exports for FDC2112 (open-drain interface)
               .i2c_export_sda_in(FDC2112_SDA),     // SDA input from FDC2112
               .i2c_export_scl_in(FDC2112_SCL),     // SCL input from FDC2112
               .i2c_export_sda_oe(i2c_sda_oe),      // SDA output enable
               .i2c_export_scl_oe(i2c_scl_oe),      // SCL output enable
               
               // Second I2C Master exports for SSD1306 (open-drain interface)
               .i2c_export_1_sda_in(SSD1306_SDA),   // SDA input from SSD1306 pin
               .i2c_export_1_scl_in(SSD1306_SCL),   // SCL input from SSD1306 pin
               .i2c_export_1_sda_oe(i2c_1_sda_oe),  // SDA output enable
               .i2c_export_1_scl_oe(i2c_1_scl_oe),  // SCL output enable
               
               // I²S/PCM5102 exports
               .i2s_export_sck(i2s_sck),                // I²S Serial Clock
               .i2s_export_lrck(i2s_lrck),              // I²S Word Select
               .i2s_export_din(i2s_din),                // I²S Data Input
               .i2s_export_mck(i2s_mck),                // I²S Master Clock
               .i2s_export_flt_demp(i2s_flt_demp),      // PCM5102 De-emphasis
               .i2s_export_flt(i2s_flt),                // PCM5102 Filter select
               .i2s_export_xsmt_mute(i2s_xsmt_mute),    // PCM5102 Mute control
               .i2s_export_fmt(i2s_fmt),                // PCM5102 Format select
               
               // QSPI exports for W25Q64 memories
               .quad_spi_export_dclk(W25Q64_CLK),        // QSPI Serial Clock
               .quad_spi_export_ncs({W25Q64_CS1, W25Q64_CS0}), // QSPI Chip Selects [1:0]
               .quad_spi_export_data({W25Q64_IO3, W25Q64_IO2, W25Q64_IO1, W25Q64_IO0}) // QSPI Data IO[3:0]
           );

// Debounce logic for musical keys only (switches are direct, not debounced)
debounce debounce_inst(
             .clk(fpga_clk_50),
             .reset_n(hps_fpga_reset_n),
             .data_in({KEY_DO, KEY_RE, KEY_DOd, KEY_MI, KEY_REd, KEY_FA, 
                      KEY_SOL, KEY_FAd, KEY_LA, KEY_SOLd, KEY_SI, KEY_LAd}),
             .data_out(fpga_debounced_buttons)
         );
defparam debounce_inst.WIDTH = 12;
defparam debounce_inst.POLARITY = "LOW";
defparam debounce_inst.TIMEOUT = 50000;               // at 50Mhz this is a debounce time of 1ms
defparam debounce_inst.TIMEOUT_WIDTH = 16;            // ceil(log2(TIMEOUT))

// Source/Probe megawizard instance
hps_reset hps_reset_inst(
              .source_clk(fpga_clk_50),
              .source(hps_reset_req)
          );

altera_edge_detector pulse_cold_reset(
                         .clk(fpga_clk_50),
                         .rst_n(hps_fpga_reset_n),
                         .signal_in(hps_reset_req[0]),
                         .pulse_out(hps_cold_reset)
                     );
defparam pulse_cold_reset.PULSE_EXT = 6;
defparam pulse_cold_reset.EDGE_TYPE = 1;
defparam pulse_cold_reset.IGNORE_RST_WHILE_BUSY = 1;

altera_edge_detector pulse_warm_reset(
                         .clk(fpga_clk_50),
                         .rst_n(hps_fpga_reset_n),
                         .signal_in(hps_reset_req[1]),
                         .pulse_out(hps_warm_reset)
                     );
defparam pulse_warm_reset.PULSE_EXT = 2;
defparam pulse_warm_reset.EDGE_TYPE = 1;
defparam pulse_warm_reset.IGNORE_RST_WHILE_BUSY = 1;

altera_edge_detector pulse_debug_reset(
                         .clk(fpga_clk_50),
                         .rst_n(hps_fpga_reset_n),
                         .signal_in(hps_reset_req[2]),
                         .pulse_out(hps_debug_reset)
                     );
defparam pulse_debug_reset.PULSE_EXT = 32;
defparam pulse_debug_reset.EDGE_TYPE = 1;
defparam pulse_debug_reset.IGNORE_RST_WHILE_BUSY = 1;

reg [25: 0] counter;
reg led_level;
always @(posedge fpga_clk_50 or negedge hps_fpga_reset_n) begin
    if (~hps_fpga_reset_n) begin
        counter <= 0;
        led_level <= 0;
    end
    else if (counter == 24999999) begin
        counter <= 0;
        led_level <= ~led_level;
    end
    else
        counter <= counter + 1'b1;
end

assign LED[0] = led_level;

// Intel I2C Master open-drain implementation for FDC2112
// When OE is low, pin is high-impedance (pulled up externally)
// When OE is high, pin is driven low
assign FDC2112_SCL = i2c_scl_oe ? 1'b0 : 1'bz;  // SCL open-drain
assign FDC2112_SDA = i2c_sda_oe ? 1'b0 : 1'bz;  // SDA open-drain

// Second I2C Master open-drain implementation for SSD1306
// When OE is low, pin is high-impedance (pulled up externally)
// When OE is high, pin is driven low
assign SSD1306_SCL = i2c_1_scl_oe ? 1'b0 : 1'bz;  // SCL open-drain for SSD1306
assign SSD1306_SDA = i2c_1_sda_oe ? 1'b0 : 1'bz;  // SDA open-drain for SSD1306

// PCM5102 DAC I²S signal assignments
// Assign internal I²S signals to external PCM5102 pins
assign PCM5102_FIL    = i2s_flt;        // Filter select
assign PCM5102_DE     = i2s_flt_demp;   // De-emphasis
assign PCM5102_MU     = ~i2s_xsmt_mute; // Mute control (inverted logic)
assign PCM5102_MCK    = i2s_mck;        // Master Clock
assign PCM5102_WSEL   = i2s_lrck;       // Word Select (LRCK)
assign PCM5102_FM     = i2s_fmt;        // Format select
assign PCM5102_BCK    = i2s_sck;        // Bit Clock (SCK)
assign PCM5102_DIN    = i2s_din;        // Data Input

// LED debug assignments for I2C monitoring
/*
assign LED[1] = ;
assign LED[2] = ;
assign LED[3] = ;
assign LED[4] = ;
assign LED[5] = ;
assign LED[6] = ;
assign LED[7] = ;
*/

// Unused HPS I2C pins (custom FPGA I2C masters are used instead via GPIO)
assign HPS_I2C0_SCLK = 1'bz;  // High impedance - not used
assign HPS_I2C0_SDAT = 1'bz;  // High impedance - not used  
assign HPS_I2C1_SCLK = 1'bz;  // High impedance - not used
assign HPS_I2C1_SDAT = 1'bz;  // High impedance - not used

endmodule