#!/bin/bash

# STT Service Startup Script for NVIDIA Jetson Orin with GPU Acceleration
# This script starts the Speech-to-Text service using GPU-accelerated transcription

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Service configuration
SERVICE_DIR="/home/levi/projects/TTSsystem"
SERVICE_BIN="./build/stt_service"
DEFAULT_PORT=8080
LOG_FILE="logs/stt_service_$(date +%Y%m%d_%H%M%S).log"

# Function to print colored messages
print_msg() {
    echo -e "${2}${1}${NC}"
}

# Function to check if port is in use
check_port() {
    local port=$1
    if lsof -Pi :$port -sTCP:LISTEN -t >/dev/null 2>&1; then
        return 0
    else
        return 1
    fi
}

# Function to check GPU availability
check_gpu() {
    if nvidia-smi >/dev/null 2>&1; then
        print_msg "✅ GPU detected: $(nvidia-smi --query-gpu=name --format=csv,noheader)" "$GREEN"
        nvidia-smi --query-gpu=memory.total,memory.free --format=csv
        return 0
    else
        print_msg "⚠️  No GPU detected. Service will run without GPU acceleration." "$YELLOW"
        return 1
    fi
}

# Function to check Python environment
check_python_env() {
    if [ -d "$SERVICE_DIR/.venv_cuda" ]; then
        print_msg "✅ CUDA Python environment found" "$GREEN"
        return 0
    else
        print_msg "⚠️  CUDA Python environment not found. GPU transcription may fail." "$YELLOW"
        return 1
    fi
}

# Function to stop the service
stop_service() {
    print_msg "\n🛑 Stopping STT Service..." "$YELLOW"

    # Find and kill the service process
    local pids=$(pgrep -f "stt_service" 2>/dev/null)
    if [ ! -z "$pids" ]; then
        kill $pids 2>/dev/null || true
        sleep 2
        # Force kill if still running
        pids=$(pgrep -f "stt_service" 2>/dev/null)
        if [ ! -z "$pids" ]; then
            kill -9 $pids 2>/dev/null || true
        fi
        print_msg "✅ Service stopped" "$GREEN"
    else
        print_msg "ℹ️  Service was not running" "$NC"
    fi
}

# Main script starts here
print_msg "🚀 Starting STT Service for NVIDIA Jetson Orin" "$GREEN"
print_msg "================================================" "$NC"

# Change to service directory
cd "$SERVICE_DIR"
print_msg "📁 Working directory: $SERVICE_DIR" "$NC"

# Check if service binary exists
if [ ! -f "$SERVICE_BIN" ]; then
    print_msg "❌ Service binary not found at $SERVICE_BIN" "$RED"
    print_msg "   Please run 'make all' to build the service first." "$YELLOW"
    exit 1
fi

# Parse command line arguments
PORT=$DEFAULT_PORT
if [ "$1" = "stop" ]; then
    stop_service
    exit 0
elif [ "$1" = "restart" ]; then
    stop_service
    print_msg "\n🔄 Restarting service..." "$YELLOW"
elif [ ! -z "$1" ] && [ "$1" != "start" ]; then
    PORT=$1
    print_msg "📡 Using custom port: $PORT" "$NC"
fi

# Check if port is already in use
if check_port $PORT; then
    print_msg "⚠️  Port $PORT is already in use!" "$YELLOW"
    print_msg "   Checking if it's our service..." "$NC"

    if pgrep -f "stt_service" >/dev/null 2>&1; then
        print_msg "ℹ️  STT Service is already running on port $PORT" "$GREEN"
        print_msg "   Use '$0 restart' to restart the service" "$NC"
        print_msg "   Use '$0 stop' to stop the service" "$NC"
        exit 0
    else
        print_msg "❌ Port $PORT is used by another process" "$RED"
        print_msg "   Please choose a different port or stop the other process" "$NC"
        exit 1
    fi
fi

# System checks
print_msg "\n🔍 Running system checks..." "$YELLOW"

# Check GPU
check_gpu

# Check Python environment
check_python_env

# Check CUDA
if command -v nvcc >/dev/null 2>&1; then
    CUDA_VERSION=$(nvcc --version | grep "release" | awk '{print $6}' | cut -c2-)
    print_msg "✅ CUDA version: $CUDA_VERSION" "$GREEN"
else
    print_msg "⚠️  CUDA compiler (nvcc) not found" "$YELLOW"
fi

# Create logs directory if it doesn't exist
mkdir -p logs

# Start the service
print_msg "\n🚀 Starting STT Service on port $PORT..." "$GREEN"
print_msg "📝 Log file: $LOG_FILE" "$NC"

# Start service in background with logging
nohup $SERVICE_BIN $PORT > "$LOG_FILE" 2>&1 &
SERVICE_PID=$!

# Wait a moment for service to start
sleep 3

# Check if service started successfully
if kill -0 $SERVICE_PID 2>/dev/null; then
    print_msg "\n✅ STT Service started successfully!" "$GREEN"
    print_msg "   PID: $SERVICE_PID" "$NC"
    print_msg "   Port: $PORT" "$NC"
    print_msg "\n📚 API Endpoints:" "$NC"
    print_msg "   POST http://localhost:$PORT/upload - Upload audio file" "$NC"
    print_msg "   POST http://localhost:$PORT/youtube - Process YouTube video" "$NC"
    print_msg "   GET  http://localhost:$PORT/results/<job_id> - Get results" "$NC"
    print_msg "   GET  http://localhost:$PORT/status - Service status" "$NC"
    print_msg "   GET  http://localhost:$PORT/health - Health check" "$NC"

    # Test health endpoint
    print_msg "\n🔍 Testing service..." "$YELLOW"
    if curl -s http://localhost:$PORT/health >/dev/null 2>&1; then
        print_msg "✅ Health check passed!" "$GREEN"
    else
        print_msg "⚠️  Health check failed. Check logs for details." "$YELLOW"
    fi

    print_msg "\n📊 To monitor GPU usage: watch nvidia-smi" "$NC"
    print_msg "📜 To view logs: tail -f $LOG_FILE" "$NC"
    print_msg "🛑 To stop service: $0 stop" "$NC"
    print_msg "🔄 To restart service: $0 restart" "$NC"

    # Show initial log output
    print_msg "\n📜 Initial log output:" "$YELLOW"
    tail -n 10 "$LOG_FILE"

else
    print_msg "\n❌ Failed to start STT Service!" "$RED"
    print_msg "   Check the log file for errors: $LOG_FILE" "$NC"
    tail -n 20 "$LOG_FILE"
    exit 1
fi

print_msg "\n✨ Service is ready for YouTube transcription with GPU acceleration!" "$GREEN"