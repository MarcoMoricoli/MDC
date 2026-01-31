# FDC2112 Test Suite

Complete testing framework for the FDC2112 capacitive sensor on DE10-Nano FPGA.

## 🧪 Test Suite Features

### 🔌 Hardware Connectivity Test
- I2C communication verification
- Device ID validation
- Register read/write testing
- Basic functionality check

### 🎯 Sensitivity Analysis
- Real-time variation detection
- Micro-change monitoring (1 unit resolution)
- Dynamic range assessment
- Interactive sensor response testing

### 🔧 Configuration Validation
- Default vs Ultra-High Resolution comparison
- Register configuration verification
- Timing parameter analysis
- Drive current optimization

### 📏 Calibration Accuracy
- Baseline calibration process
- Stability measurement (3-sigma analysis)
- Long-term drift detection
- Calibration quality assessment

### ⚡ Performance Benchmark
- Multi-rate sampling tests (10Hz to 100Hz)
- Timing accuracy measurement
- Data validity assessment
- Throughput analysis

### 🎮 Interactive Mode
- Manual sensor testing
- Real-time value monitoring
- Quick calibration
- Register debugging

## 🚀 Quick Start

### Method 1: Automated Script (Recommended)
```bash
# Make script executable
chmod +x run_fdc2112_tests.sh

# Run interactive menu
./run_fdc2112_tests.sh
```

### Method 2: Direct Compilation
```bash
# Build test program
make -f Makefile.fdc2112_test

# Run basic test
./fdc2112_test basic

# Run sensitivity test
./fdc2112_test sensitivity

# Run all tests
./fdc2112_test all
```

### Method 3: Quick Tests
```bash
# Build and run basic test
make -f Makefile.fdc2112_test test-basic

# Build and run sensitivity test  
make -f Makefile.fdc2112_test test-sensitivity

# Build and run interactive mode
make -f Makefile.fdc2112_test test-interactive
```

## 📋 Test Modes

| Mode | Duration | Description | Use Case |
|------|----------|-------------|----------|
| `basic` | ~30 seconds | Hardware connectivity check | First-time setup validation |
| `sensitivity` | 30 seconds | Real-time sensor response | Verify ultra-high resolution config |
| `config` | ~1 minute | Configuration mode comparison | Validate register settings |
| `calibration` | ~45 seconds | Calibration accuracy test | Verify baseline stability |
| `performance` | ~2 minutes | Multi-rate benchmark | Performance optimization |
| `interactive` | User-controlled | Manual testing interface | Debugging and exploration |
| `all` | ~5 minutes | Complete test suite | Full system validation |

## 🔊 Verbose Mode

Add `-v` flag for detailed debug output:
```bash
./fdc2112_test -v sensitivity
```

Debug mode shows:
- I2C transaction details
- Register access logs
- Timing measurements
- Error diagnostics

## 📊 Expected Results

### ✅ Healthy FDC2112 System

**Basic Test:**
- Device ID: Valid (not 0x0000 or 0xFFFF)
- Register read/write: Successful
- I2C communication: Stable

**Sensitivity Test:**
- Variation frequency: >10% (high sensitivity)
- Dynamic range: >100 units
- Micro-variations: Detected reliably

**Calibration Test:**
- Stability error: <0.5%
- Long-term drift: <1% outliers
- Baseline consistency: Good

**Performance Test:**
- Sampling accuracy: >95% at target rates
- Valid readings: >98%
- Data stability: Low standard deviation

### ⚠️ Common Issues

**Connection Problems:**
```
❌ FDC2112 initialization failed
❌ Invalid Device ID - communication may be faulty
```
*Solution: Check I2C wiring, power supply, pull-up resistors*

**Low Sensitivity:**
```
❌ LOW SENSITIVITY - limited response to changes
❌ VERY LIMITED dynamic range
```
*Solution: Verify sensor configuration, check LC circuit*

**Calibration Issues:**
```
❌ POOR calibration stability (>1% error)
❌ Insufficient calibration samples
```
*Solution: Stabilize sensor position, reduce environmental interference*

## 🔧 Configuration Details

The test suite validates the **Ultra-High Resolution** configuration:

| Parameter | Value | Purpose |
|-----------|-------|---------|
| SETTLECOUNT_CH0 | 0x1000 (4096) | Maximum settling time |
| RCOUNT_CH0 | 0xFFFF (65535) | Maximum precision |
| DRIVE_CURRENT_CH0 | 0x7C00 (31.875mA) | Maximum signal strength |
| CLOCK_DIVIDERS_CH0 | 0x1001 | Minimum dividers |
| MUX_CONFIG | 0x000F | Maximum filtering |

## 📈 Interpreting Results

### Sensitivity Analysis Output:
```
🔍 [00:15] Value: 32750 → 32755 (Δ+5) 📉 Small change
🔍 [00:16] Value: 32755 → 32740 (Δ-15) 📈 LARGE change
⚡ LARGE VARIATION detected: -15 units!
```

### Statistics Summary:
```
📊 SENSITIVITY TEST STATISTICS:
   Total readings:    900
   Valid readings:    895 (99.4%)
   Value range:       32650 - 32850 (span: 200)
   Mean value:        32750.50
   Standard dev:      25.30
   Variations:        234
   Large variations:  12 (>10 units)
```

### Quality Assessment:
```
🎯 SENSITIVITY ANALYSIS:
   Variation frequency: 26.1% (0.261 variations per reading)
   ✅ HIGH SENSITIVITY detected - sensor responds to small changes
   Dynamic range: 200 units
   ✅ GOOD dynamic range
```

## 🐛 Troubleshooting

### Debug Mode
```bash
# Compile with debug symbols and verbose output
make -f Makefile.fdc2112_test debug

# Run with maximum verbosity
./fdc2112_test -v basic
```

### Manual Register Inspection
Use interactive mode to examine registers:
```bash
./fdc2112_test interactive
# Then use 'd' command for register dump
```

### I2C Communication Issues
1. Check physical connections
2. Verify power supply (3.3V)
3. Confirm I2C address (0x2A)
4. Test with basic connectivity first

### Sensor Performance Issues
1. Verify LC circuit connections
2. Check external inductor value
3. Minimize electromagnetic interference
4. Stabilize mechanical setup

## 📝 Test Logs

All tests provide detailed output that can be redirected to files:
```bash
# Save complete test results
./fdc2112_test all > test_results.log 2>&1

# Save only sensitivity data
./fdc2112_test sensitivity | grep "🔍" > sensitivity_data.txt
```

## 🔗 Integration

The test suite uses the same FDC2112 driver as the main MDC system, ensuring compatibility and consistency with your musical controller application.

## ⚡ Performance Notes

- **Ultra-High Resolution mode**: ~30Hz sampling rate (33ms per sample)
- **Memory usage**: Minimal (~50KB executable)
- **CPU usage**: Low (~5% on DE10-Nano ARM)
- **Test duration**: Complete suite runs in ~5 minutes

## 🎯 Success Criteria

A fully functional FDC2112 system should achieve:
- ✅ 100% basic connectivity tests pass
- ✅ >95% valid readings in all modes
- ✅ <0.5% calibration stability error
- ✅ Consistent detection of 1-unit variations
- ✅ Dynamic range >100 units
- ✅ Stable operation across all sampling rates