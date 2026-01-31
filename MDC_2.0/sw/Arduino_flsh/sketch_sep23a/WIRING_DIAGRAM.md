# Collegamento modulo SD + due memorie W25Q64

## Schema dei collegamenti

### Arduino Uno/Nano pins:
```
Pin 13  -> SCK  (Clock) - collegato a tutti i dispositivi SPI
Pin 11  -> MOSI (Master Out Slave In) - collegato a tutti i dispositivi SPI  
Pin A0  -> MISO (Master In Slave Out) - collegato a tutti i dispositivi SPI
Pin 10  -> CS della prima memoria W25Q64
Pin 9   -> CS della seconda memoria W25Q64  
Pin 8   -> CS del modulo SD card
GND     -> GND di tutti i dispositivi
5V/3.3V -> VCC di tutti i dispositivi (controllare tensione supportata)
```

### Dettaglio collegamenti:

#### Prima memoria W25Q64:
```
W25Q64 #1    Arduino
---------    -------
VCC      ->  3.3V o 5V
GND      ->  GND
CS       ->  Pin 10
CLK/SCK  ->  Pin 13
DI/MOSI  ->  Pin 11
DO/MISO  ->  Pin A0
```

#### Seconda memoria W25Q64:
```
W25Q64 #2    Arduino
---------    -------
VCC      ->  3.3V o 5V
GND      ->  GND
CS       ->  Pin 9
CLK/SCK  ->  Pin 13 (condiviso)
DI/MOSI  ->  Pin 11 (condiviso)
DO/MISO  ->  Pin A0 (condiviso)
```

#### Modulo SD Card:
```
SD Module    Arduino
---------    -------
VCC      ->  5V (o 3.3V se il modulo lo richiede)
GND      ->  GND
CS       ->  Pin 8
SCK      ->  Pin 13 (condiviso)
MOSI     ->  Pin 11 (condiviso)
MISO     ->  Pin A0 (condiviso)
```

## Note importanti:

1. **Bus SPI condiviso**: Tutti i dispositivi condividono SCK, MOSI e MISO
2. **Chip Select unici**: Ogni dispositivo ha il suo pin CS dedicato
3. **Tensione di alimentazione**: Verificare se i moduli supportano 5V o richiedono 3.3V
4. **Pull-up resistors**: Alcuni moduli SD potrebbero richiedere resistori pull-up su CS
5. **Capacità di corrente**: Assicurarsi che Arduino possa fornire corrente sufficiente

## Moduli SD consigliati:
- Moduli con regolatore di tensione integrato (5V tolleranti)
- Moduli con level shifter per 3.3V
- Breakout board con condensatori per stabilizzazione

## Test di connessione:
Il codice include funzioni di test per verificare:
- Connessione alle memorie W25Q64 (JEDEC ID)
- Inizializzazione del modulo SD
- Test di lettura/scrittura su entrambe le memorie