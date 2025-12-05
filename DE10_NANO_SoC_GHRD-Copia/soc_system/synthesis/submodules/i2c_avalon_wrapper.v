module i2c_avalon_wrapper (
    // Clock e reset
    input         clk,          // Segnale di clock
    input         reset_n,      // Reset attivo basso
    
    // Interfaccia Avalon-MM
    input  [2:0]  address,      // Indirizzo a 3 bit
    input         chipselect,    // Selezione del componente
    input         read,         // Richiesta di lettura
    output [7:0]  readdata,     // Dati letti
    output        readdatavalid,// Dati validi
    input         write,        // Richiesta di scrittura
    input  [7:0]  writedata,    // Dati da scrivere
    output        waitrequest,  // Richiesta di attesa
    
    // Interfaccia I2C fisica (conduit)
    inout         scl,          // Linea clock I2C
    inout         sda           // Linea dati I2C
);

    // Segnali interni per la gestione I2C
    wire scl_i, scl_o, scl_oe;
    wire sda_i, sda_o, sda_oe;
    
    // Logica per waitrequest (semplificata)
    assign waitrequest = 1'b0;  // Sempre pronto a ricevere comandi
    
    // Logica per readdatavalid
    reg readdatavalid_reg;
    assign readdatavalid = readdatavalid_reg;
    
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            readdatavalid_reg <= 1'b0;
        end else begin
            readdatavalid_reg <= chipselect && read;
        end
    end
    
    // Buffer tri-state per I2C
    assign scl = scl_oe ? scl_o : 1'bz;
    assign sda = sda_oe ? sda_o : 1'bz;
    assign scl_i = scl;
    assign sda_i = sda;
    
    // Istanza del core I2C originale
    i2c_master_top i2c_core (
        // Wishbone
        .wb_clk_i(clk),
        .wb_rst_i(~reset_n),
        .arst_i(1'b1),        // Disabilitato
        .wb_adr_i(address),
        .wb_dat_i(writedata),
        .wb_dat_o(readdata),
        .wb_we_i(write && chipselect),
        .wb_stb_i((read || write) && chipselect),
        .wb_cyc_i((read || write) && chipselect),
        .wb_ack_o(),         // Non usato
        .wb_inta_o(),         // Interrupt opzionale
        
        // I2C
        .scl_pad_i(scl_i),
        .scl_pad_o(scl_o),
        .scl_padoen_o(scl_oe),
        .sda_pad_i(sda_i),
        .sda_pad_o(sda_o),
        .sda_padoen_o(sda_oe)
    );

endmodule