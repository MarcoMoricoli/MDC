# Makefile for MDC system with Arduino W25Q64 sample support
# Compiles the complete MDC system with Arduino sample integration

CC = gcc
CFLAGS = -Wall -Wextra -g -O2 -I. -I./libs -pthread -std=c99
LDFLAGS = -lm -lpthread -lrt

# Directories
LIBS_DIR = libs
BUILD_DIR = build

# Main targets
MAIN_TARGET = mdc_system
TEST_TARGET = test_arduino_samples

# Source files for main MDC system
MAIN_SRCS = main.c \
           MDC_lib.c \
           $(LIBS_DIR)/w25q64_driver.c \
           $(LIBS_DIR)/wav_translator.c \
           $(LIBS_DIR)/i2s_driver.c \
           $(LIBS_DIR)/button_driver.c \
           $(LIBS_DIR)/fdc2112_driver.c \
           $(LIBS_DIR)/ssd1306_driver.c \
           $(LIBS_DIR)/ssd1306_graphics.c \
           $(LIBS_DIR)/adsr_envelope.c

# Source files for Arduino test
TEST_SRCS = test_arduino_samples.c \
           $(LIBS_DIR)/w25q64_driver.c \
           $(LIBS_DIR)/wav_translator.c

# Object files
MAIN_OBJS = $(MAIN_SRCS:.c=.o)
TEST_OBJS = $(TEST_SRCS:.c=.o)

# Default target
all: $(MAIN_TARGET) $(TEST_TARGET)

# Build main MDC system
$(MAIN_TARGET): $(MAIN_OBJS)
	@echo "🔧 Linking MDC system..."
	$(CC) $(MAIN_OBJS) -o $(MAIN_TARGET) $(LDFLAGS)
	@echo "✅ MDC system built: $(MAIN_TARGET)"

# Build Arduino samples test
$(TEST_TARGET): $(TEST_OBJS)
	@echo "🔧 Linking Arduino test..."
	$(CC) $(TEST_OBJS) -o $(TEST_TARGET) $(LDFLAGS)
	@echo "✅ Arduino test built: $(TEST_TARGET)"

# Compile source files
%.o: %.c
	@echo "🔨 Compiling $<..."
	$(CC) $(CFLAGS) -c $< -o $@

# Create build directory
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Install on DE10-Nano (copy to target system)
install: $(MAIN_TARGET)
	@echo "📦 Installing MDC system to DE10-Nano..."
	# Add scp commands here for deployment
	@echo "✅ Installation ready"

# Test Arduino samples functionality
test-arduino: $(TEST_TARGET)
	@echo "🧪 Running Arduino samples test..."
	./$(TEST_TARGET)

# Run main MDC system
run: $(MAIN_TARGET)
	@echo "🚀 Starting MDC system..."
	sudo ./$(MAIN_TARGET)

# Clean build files
clean:
	@echo "🧹 Cleaning build files..."
	rm -f $(MAIN_OBJS) $(TEST_OBJS) $(MAIN_TARGET) $(TEST_TARGET)
	rm -rf $(BUILD_DIR)
	@echo "✅ Clean completed"

# Debug build with extra flags
debug: CFLAGS += -DDEBUG -g3 -O0
debug: clean all

# Release build optimized
release: CFLAGS += -DNDEBUG -O3 -s
release: clean all

# Check for compilation errors without building
check:
	@echo "🔍 Checking syntax..."
	$(CC) $(CFLAGS) -fsyntax-only $(MAIN_SRCS)
	$(CC) $(CFLAGS) -fsyntax-only $(TEST_SRCS)
	@echo "✅ Syntax check passed"

# Show system configuration
info:
	@echo "📋 MDC System Build Configuration:"
	@echo "   Compiler: $(CC)"
	@echo "   Flags: $(CFLAGS)"
	@echo "   Libraries: $(LDFLAGS)"
	@echo "   Main Sources: $(MAIN_SRCS)"
	@echo "   Test Sources: $(TEST_SRCS)"

# Help
help:
	@echo "Available targets:"
	@echo "  all         - Build both main system and test program"
	@echo "  mdc_system  - Build main MDC system"
	@echo "  test        - Build Arduino samples test"
	@echo "  run         - Run main MDC system (requires sudo)"
	@echo "  test-arduino- Run Arduino samples test"
	@echo "  install     - Install to DE10-Nano target"
	@echo "  debug       - Debug build with extra symbols"
	@echo "  release     - Optimized release build"
	@echo "  check       - Syntax check only"
	@echo "  clean       - Clean build files"
	@echo "  info        - Show build configuration"
	@echo "  help        - Show this help"

.PHONY: all clean debug release check install test-arduino run info help