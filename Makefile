.PHONY: all clean setup install run test

# Default target
all: build/stt_service

# Create build directory and build project
build/stt_service:
	@mkdir -p build
	@cd build && cmake .. && make -j$(shell nproc)

# Setup dependencies and build
setup:
	@chmod +x setup.sh
	@./setup.sh

# Install system dependencies only
install-deps:
	@sudo apt-get update
	@sudo apt-get install -y build-essential cmake libsqlite3-dev python3-dev python3-pip ffmpeg libavcodec-dev libavformat-dev libavutil-dev libswscale-dev

# Install Python packages only
install-python:
	@pip3 install --upgrade pip
	@pip3 install -r requirements.txt

# Run the service
run: build/stt_service
	@mkdir -p uploads results logs
	@./build/stt_service

# Test with a sample audio file
test:
	@python3 test_client.py

# Clean build files
clean:
	@rm -rf build uploads/*.* results/*.* logs/*.*
	@echo "Cleaned build and temporary files"

# Development build (debug mode)
debug:
	@mkdir -p build
	@cd build && cmake -DCMAKE_BUILD_TYPE=Debug .. && make -j$(shell nproc)

# Check system compatibility
check:
	@echo "Checking system compatibility..."
	@echo "CUDA: $$(nvcc --version 2>/dev/null || echo 'Not found')"
	@echo "Python: $$(python3 --version)"
	@echo "CMake: $$(cmake --version | head -1)"
	@echo "SQLite3: $$(sqlite3 --version 2>/dev/null || echo 'Not found')"
	@echo "FFmpeg: $$(ffmpeg -version 2>/dev/null | head -1 || echo 'Not found')"

help:
	@echo "Available targets:"
	@echo "  all          - Build the project (default)"
	@echo "  setup        - Full setup including dependencies and build"
	@echo "  install-deps - Install system dependencies only"
	@echo "  install-python - Install Python packages only"
	@echo "  run          - Build and run the service"
	@echo "  test         - Run test client"
	@echo "  debug        - Build in debug mode"
	@echo "  check        - Check system compatibility"
	@echo "  clean        - Clean build and temporary files"
	@echo "  help         - Show this help message"