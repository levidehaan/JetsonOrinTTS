#!/bin/bash

echo "Setting up STT Service for Jetson Orin..."

echo "Installing system dependencies..."
sudo apt-get update
sudo apt-get install -y \
    build-essential \
    cmake \
    libsqlite3-dev \
    python3-dev \
    python3-pip \
    ffmpeg \
    libavcodec-dev \
    libavformat-dev \
    libavutil-dev \
    libswscale-dev \
    curl

echo "Installing UV package manager..."
if ! command -v uv &> /dev/null; then
    curl -LsSf https://astral.sh/uv/install.sh | sh
    export PATH="$HOME/.local/bin:$PATH"
fi

echo "Creating Python virtual environment..."
uv venv .venv

echo "Installing Python dependencies..."
source .venv/bin/activate
uv pip install -r requirements.txt

echo "Downloading Whisper model..."
source .venv/bin/activate && python3 -c "from faster_whisper import WhisperModel; model = WhisperModel('base', device='cuda', compute_type='float16'); print('Model downloaded successfully')"

echo "Creating necessary directories..."
mkdir -p uploads results logs

echo "Building C++ service..."
mkdir -p build
cd build
cmake ..
make -j$(nproc)
cd ..

echo "Setup complete!"
echo "Activate the virtual environment with: source .venv/bin/activate"
echo "Run the service with: ./build/stt_service [port]"