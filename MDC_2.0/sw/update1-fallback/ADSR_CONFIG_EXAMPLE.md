# ADSR Configuration Guide
## How to modify ADSR parameters for your MDC system

### 📁 File to modify: `libs/adsr_envelope.h`

The ADSR parameters are easily configurable by changing the `#define` constants:

```c
// Easy configuration constants (modify these values as needed)
#define ADSR_DEFAULT_ATTACK_MS      10.0f      // Attack time in milliseconds
#define ADSR_DEFAULT_DECAY_MS       300.0f     // Decay time in milliseconds  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  0.7f       // Sustain level (0.0 to 1.0)
#define ADSR_DEFAULT_RELEASE_MS     800.0f     // Release time in milliseconds
#define ADSR_DEFAULT_ATTACK_CURVE   2.0f       // Attack curve shape (1.0=linear, >1.0=exponential)
#define ADSR_DEFAULT_DECAY_CURVE    2.5f       // Decay curve shape
#define ADSR_DEFAULT_RELEASE_CURVE  2.0f       // Release curve shape
```

### 🎹 Parameter Explanations:

**Attack (ADSR_DEFAULT_ATTACK_MS)**
- Time for volume to rise from 0 to maximum when note starts
- Range: 1.0 - 10000.0 milliseconds
- Examples: 1ms = instant (organ), 500ms = slow strings

**Decay (ADSR_DEFAULT_DECAY_MS)**  
- Time for volume to fall from maximum to sustain level
- Range: 1.0 - 10000.0 milliseconds
- Examples: 50ms = fast piano, 1000ms = slow pad

**Sustain (ADSR_DEFAULT_SUSTAIN_LEVEL)**
- Volume level while note is held down
- Range: 0.0 - 1.0 (0% - 100%)
- Examples: 0.0 = no sustain (pluck), 1.0 = full volume (organ)

**Release (ADSR_DEFAULT_RELEASE_MS)**
- Time for volume to fade to 0 when note is released
- Range: 1.0 - 10000.0 milliseconds  
- Examples: 100ms = quick piano, 3000ms = reverb tail

**Curves (ADSR_DEFAULT_*_CURVE)**
- Shape of envelope transitions
- 1.0 = linear, >1.0 = exponential (more natural)
- Range: 0.1 - 10.0
- Examples: 1.0 = mechanical, 2.5 = natural

### 🎵 Popular ADSR Settings:

**Piano-like:**
```c
#define ADSR_DEFAULT_ATTACK_MS      5.0f
#define ADSR_DEFAULT_DECAY_MS       200.0f  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  0.6f
#define ADSR_DEFAULT_RELEASE_MS     1500.0f
```

**Organ-like:**
```c
#define ADSR_DEFAULT_ATTACK_MS      1.0f
#define ADSR_DEFAULT_DECAY_MS       1.0f  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  1.0f
#define ADSR_DEFAULT_RELEASE_MS     300.0f
```

**Strings-like:**
```c
#define ADSR_DEFAULT_ATTACK_MS      300.0f
#define ADSR_DEFAULT_DECAY_MS       100.0f  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  0.9f
#define ADSR_DEFAULT_RELEASE_MS     2000.0f
```

**Plucked instrument:**
```c
#define ADSR_DEFAULT_ATTACK_MS      1.0f
#define ADSR_DEFAULT_DECAY_MS       400.0f  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  0.2f
#define ADSR_DEFAULT_RELEASE_MS     200.0f
```

### 🔧 How to change:

1. Open `libs/adsr_envelope.h`
2. Modify the `#define` values 
3. Recompile the project
4. The new ADSR will be loaded automatically

### 🎛️ Runtime Control:

- **SI + LA# + LA**: Toggle ADSR ON/OFF
- No more preset switching - just one configurable ADSR!