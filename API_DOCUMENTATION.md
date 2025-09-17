# Speech-to-Text Service API Documentation

## Overview
High-performance Speech-to-Text service running on NVIDIA Jetson Orin with GPU acceleration. The service accepts audio files via HTTP, processes them in a queue, and returns transcription results.

## Service Information
- **Base URL**: `http://localhost:8083` (or your Jetson Orin IP address)
- **GPU Acceleration**: ✅ Enabled (4.5x faster than CPU)
- **Supported Audio Formats**: WAV, MP3, M4A, FLAC, OGG
- **Model**: OpenAI Whisper (base model by default)
- **Processing**: Asynchronous job queue with SQLite persistence

## Performance Metrics
- **GPU Speed**: ~1.31 MB/s processing rate
- **CPU Baseline**: ~0.29 MB/s processing rate
- **Speedup**: 4.5x faster with GPU acceleration
- **Example**: 505MB audio file processes in ~6.4 minutes (GPU) vs 28.7 minutes (CPU)

---

## API Endpoints

### 1. Upload Audio File
**Endpoint**: `POST /upload`
**Description**: Upload an audio file for transcription

**Request**:
```bash
curl -X POST \
  -F "audio=@your_audio_file.wav" \
  -F "model=base" \
  http://localhost:8083/upload
```

**Form Parameters**:
- `audio` (required): Audio file (multipart/form-data)
- `model` (optional): Whisper model size (`tiny`, `base`, `small`, `medium`, `large`)

**Response**:
```json
{
  "success": true,
  "job_id": "123e4567-e89b-12d3-a456-426614174000",
  "message": "File uploaded and queued for transcription",
  "filename": "your_audio_file.wav",
  "model": "base",
  "estimated_time": "Processing time depends on file size"
}
```

**Example with cURL**:
```bash
# Upload a local audio file
curl -X POST \
  -F "audio=@meeting_recording.wav" \
  -F "model=base" \
  http://localhost:8083/upload

# Upload with different model
curl -X POST \
  -F "audio=@podcast.mp3" \
  -F "model=small" \
  http://localhost:8083/upload
```

### 2. Download from YouTube URL
**Endpoint**: `POST /youtube`
**Description**: Download audio from YouTube URL and transcribe

**Request**:
```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"url": "https://www.youtube.com/watch?v=VIDEO_ID", "model": "base"}' \
  http://localhost:8083/youtube
```

**JSON Body**:
```json
{
  "url": "https://www.youtube.com/watch?v=dQw4w9WgXcQ",
  "model": "base"
}
```

**Response**:
```json
{
  "success": true,
  "job_id": "456e7890-e89b-12d3-a456-426614174001",
  "message": "YouTube video queued for download and transcription",
  "url": "https://www.youtube.com/watch?v=dQw4w9WgXcQ",
  "model": "base"
}
```

### 3. Get Transcription Results
**Endpoint**: `GET /results/<job_id>`
**Description**: Retrieve transcription results for a job

**Request**:
```bash
curl http://localhost:8083/results/123e4567-e89b-12d3-a456-426614174000
```

**Response (Processing)**:
```json
{
  "success": true,
  "job_id": "123e4567-e89b-12d3-a456-426614174000",
  "status": "processing",
  "message": "Job is being processed",
  "created_at": "2025-09-14T03:54:15Z",
  "progress": "Model loaded, transcription in progress..."
}
```

**Response (Completed)**:
```json
{
  "success": true,
  "job_id": "123e4567-e89b-12d3-a456-426614174000",
  "status": "completed",
  "filename": "your_audio_file.wav",
  "model": "base",
  "text": "Hello, this is the transcribed text from your audio file...",
  "segments": [
    {
      "start": 0.0,
      "end": 3.5,
      "text": "Hello, this is the transcribed text",
      "confidence": 0.95
    }
  ],
  "language": "en",
  "duration": 180.5,
  "avg_confidence": 0.86,
  "processing_time": 386.73,
  "model_load_time": 1.70,
  "gpu_speedup": 4.5,
  "device_used": "cuda:0",
  "created_at": "2025-09-14T03:54:15Z",
  "completed_at": "2025-09-14T04:00:43Z"
}
```

**Response (Error)**:
```json
{
  "success": false,
  "job_id": "123e4567-e89b-12d3-a456-426614174000",
  "status": "failed",
  "error": "Audio file format not supported",
  "created_at": "2025-09-14T03:54:15Z"
}
```

### 4. Service Status
**Endpoint**: `GET /status`
**Description**: Get service status and queue information

**Request**:
```bash
curl http://localhost:8083/status
```

**Response**:
```json
{
  "status": "running",
  "queue_size": 2,
  "active_jobs": 1,
  "completed_jobs": 15,
  "failed_jobs": 1,
  "gpu_available": true,
  "gpu_name": "Orin",
  "model_loaded": "base",
  "uptime": "2 hours 34 minutes"
}
```

### 5. Health Check
**Endpoint**: `GET /health`
**Description**: Simple health check endpoint

**Request**:
```bash
curl http://localhost:8083/health
```

**Response**:
```json
{
  "status": "healthy",
  "timestamp": "2025-09-14T12:00:00Z"
}
```

---

## Usage Examples

### Basic File Upload Workflow
```bash
# 1. Upload file and get job ID
RESPONSE=$(curl -s -X POST \
  -F "audio=@my_audio.wav" \
  -F "model=base" \
  http://localhost:8083/upload)

# Extract job ID (using jq)
JOB_ID=$(echo $RESPONSE | jq -r '.job_id')

# 2. Check status periodically
curl http://localhost:8083/results/$JOB_ID

# 3. Get final results when completed
curl http://localhost:8083/results/$JOB_ID > transcription.json
```

### YouTube Transcription Workflow
```bash
# 1. Submit YouTube URL
RESPONSE=$(curl -s -X POST \
  -H "Content-Type: application/json" \
  -d '{"url": "https://www.youtube.com/watch?v=dQw4w9WgXcQ", "model": "small"}' \
  http://localhost:8083/youtube)

JOB_ID=$(echo $RESPONSE | jq -r '.job_id')

# 2. Monitor progress
watch -n 10 "curl -s http://localhost:8083/results/$JOB_ID | jq '.status'"

# 3. Get completed transcription
curl http://localhost:8083/results/$JOB_ID | jq '.text' > youtube_transcript.txt
```

### Batch Processing Multiple Files
```bash
#!/bin/bash
# Process multiple files and collect results

FILES=("audio1.wav" "audio2.mp3" "audio3.flac")
JOB_IDS=()

# Upload all files
for file in "${FILES[@]}"; do
    echo "Uploading $file..."
    RESPONSE=$(curl -s -X POST -F "audio=@$file" -F "model=base" http://localhost:8083/upload)
    JOB_ID=$(echo $RESPONSE | jq -r '.job_id')
    JOB_IDS+=($JOB_ID)
    echo "Job ID: $JOB_ID"
done

# Check all results
for job_id in "${JOB_IDS[@]}"; do
    echo "Checking job $job_id..."
    curl -s http://localhost:8083/results/$job_id | jq '.status'
done
```

---

## Error Codes and Troubleshooting

### HTTP Status Codes
- `200 OK`: Request successful
- `400 Bad Request`: Invalid request (missing file, invalid JSON, etc.)
- `404 Not Found`: Job ID not found
- `500 Internal Server Error`: Server error during processing

### Common Error Messages
- `"No audio file provided"`: Missing audio file in upload request
- `"Unsupported audio format"`: Audio file format not supported
- `"Invalid YouTube URL"`: URL format invalid or video not accessible
- `"Model not available"`: Requested Whisper model not installed
- `"GPU not available"`: CUDA/GPU acceleration failed, falling back to CPU

### Troubleshooting
1. **Slow processing**: Large files take time. Check `/status` for queue position
2. **Failed jobs**: Check logs in `/home/levi/projects/TTSsystem/logs/`
3. **GPU not working**: Verify CUDA installation and PyTorch GPU support
4. **Out of memory**: Use smaller model (`tiny` or `base`) for large files
5. **Port conflicts**: Service may be running on different port, check console output

---

## Model Information

### Available Whisper Models
| Model | Size | GPU Memory | Speed | Accuracy |
|-------|------|------------|--------|----------|
| `tiny` | ~39 MB | ~1 GB | Fastest | Good |
| `base` | ~74 MB | ~1 GB | Fast | Better |
| `small` | ~244 MB | ~2 GB | Medium | Good |
| `medium` | ~769 MB | ~5 GB | Slow | Better |
| `large` | ~1550 MB | ~10 GB | Slowest | Best |

### Recommended Settings
- **Quick transcription**: `tiny` or `base` model
- **High accuracy**: `small` or `medium` model
- **Production use**: `base` model (good balance of speed/accuracy)
- **Maximum accuracy**: `large` model (if you have enough GPU memory)

---

## System Requirements

### Hardware
- NVIDIA Jetson Orin Developer Edition (recommended)
- CUDA 12.6 or compatible
- At least 8GB RAM
- 10GB+ storage for models and temp files

### Software
- Ubuntu 20.04/22.04 (Jetpack 6.2)
- Python 3.10+
- PyTorch with CUDA support
- OpenAI Whisper
- yt-dlp for YouTube support

### Performance Optimization
- GPU acceleration provides 4.5x speedup over CPU
- Use appropriate model size for your hardware
- Process multiple small files rather than one very large file
- Monitor system resources during processing

---

## Logs and Monitoring

### Log Files
- Service logs: Console output from `./build/stt_service`
- Transcription logs: `logs/gpu_transcription_YYYYMMDD_HHMMSS.log`
- Results: `results/gpu_transcription_YYYYMMDD_HHMMSS.json`

### Monitoring Commands
```bash
# Check service status
curl http://localhost:8083/status

# Monitor logs in real-time
tail -f logs/gpu_transcription_*.log

# Check GPU usage
nvidia-smi

# Monitor system resources
htop
```

Happy transcribing! 🎯🚀