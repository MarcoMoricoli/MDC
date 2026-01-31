# Sistema di gestione PCM con SD Card e doppia memoria W25Q64

## Funzionalità principali:

### 1. **Gestione file da SD Card**
- Lettura di file PCM/WAV dalla scheda SD
- Copia automatica dei file sulle memorie W25Q64
- Supporto per file di qualsiasi dimensione (fino a 8MB per memoria)

### 2. **Doppia memoria W25Q64**
- Due memorie separate da 8MB ciascuna (16MB totali)
- Switching automatico tra le due memorie
- File Allocation Table (FAT) per ogni memoria
- Gestione automatica dello spazio libero

### 3. **Sistema di archiviazione**
- File system semplificato con tabella di allocazione
- Supporto fino a 100 file per memoria
- Nomi file fino a 31 caratteri
- Cancellazione logica dei file (recupero spazio)

## Comandi disponibili:

### **LISTSD** - Elenca file sulla SD Card
```
Mostra tutti i file .PCM e .WAV presenti sulla scheda SD
con dimensioni in bytes
```

### **COPY** - Copia file da SD a memoria
```
1. Inserisci il nome del file (con estensione)
2. Il sistema controlla spazio disponibile
3. Copia automatica sulla memoria attiva
4. Aggiornamento della tabella FAT
```

### **LIST** - Elenca file in memoria
```
Mostra tutti i file presenti nella memoria attiva
con indirizzo di partenza e dimensione
```

### **SWITCH** - Cambia memoria attiva
```
Permette di passare tra memoria 1 e memoria 2
Ricarica automaticamente la tabella FAT
```

### **READ** - Legge file dalla memoria
```
1. Seleziona file dalla lista
2. Mostra dump esadecimale dei primi 256 bytes
3. Utile per verificare l'integrità dei dati
```

### **DELETE** - Cancella file dalla memoria
```
Cancellazione logica (marca il file come non valido)
Lo spazio viene riutilizzato per nuovi file
```

### **FORMAT** - Formatta memoria
```
Cancella TUTTI i dati dalla memoria attiva
Richiede conferma digitando "CONFIRM"
```

### **TEST** - Test hardware
```
Verifica funzionamento di entrambe le memorie:
- Controllo JEDEC ID
- Test di scrittura/lettura
- Verifica integrità dati
```

## Struttura memoria:

### File Allocation Table (FAT):
```
Indirizzo: 0x000000 - 0x12BF (4800 bytes)
Contiene: 100 entries da 48 bytes ciascuna
- Nome file (32 bytes)
- Indirizzo di partenza (4 bytes)
- Dimensione file (4 bytes)  
- Flag validità (1 byte)
- Riservato (7 bytes)
```

### Area dati:
```
Indirizzo: 0x1000 - 0x7FFFFF
Spazio disponibile: ~8MB per file
Allineamento: settori da 4KB
```

## Esempio di utilizzo:

1. **Inserire scheda SD** con file .PCM/.WAV
2. **Collegare le memorie** secondo lo schema
3. **Avviare il sistema** - test automatico all'avvio
4. **Visualizzare file SD**: `LISTSD`
5. **Copiare un file**: `COPY` → inserire nome file
6. **Verificare copia**: `LIST` → `READ`
7. **Cambiare memoria**: `SWITCH` → inserire 1 o 2
8. **Gestire spazio**: `DELETE` per rimuovere file non necessari

## Formati supportati:
- File .PCM (raw PCM data)
- File .WAV (tutti i campionamenti)
- File fino a 8MB per memoria
- Qualsiasi sample rate e bit depth

## Limitazioni:
- Massimo 100 file per memoria
- Nome file massimo 31 caratteri
- Memoria totale 16MB (8MB × 2)
- Velocità limitata da SPI software (bit-banging)

## Risoluzione problemi:

### SD Card non rilevata:
- Verificare collegamenti SPI
- Controllare alimentazione (3.3V vs 5V)
- Provare con scheda SD diversa
- Verificare formato (FAT16/FAT32)

### Memoria W25Q64 non funzionante:
- Controllare JEDEC ID (deve essere 0xEF4017)
- Verificare collegamenti CS, SCK, MOSI, MISO
- Controllare alimentazione
- Testare con comando TEST

### Errori di scrittura:
- Memoria piena: usare DELETE o FORMAT
- File troppo grande: dividere in più parti
- Errore hardware: riavviare e testare memorie