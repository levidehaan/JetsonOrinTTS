#!/usr/bin/env python3
import os
import sys

# Activate virtual environment if it exists
venv_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '.venv')
if os.path.exists(venv_path):
    activate_script = os.path.join(venv_path, 'bin', 'activate_this.py')
    if os.path.exists(activate_script):
        exec(open(activate_script).read(), {'__file__': activate_script})
    else:
        # Add venv site-packages to path
        site_packages = os.path.join(venv_path, 'lib', 'python' + '.'.join(map(str, sys.version_info[:2])), 'site-packages')
        if os.path.exists(site_packages) and site_packages not in sys.path:
            sys.path.insert(0, site_packages)

import json
import time
import torch
import whisper
import numpy as np
import logging
from datetime import datetime

# Setup logging
log_file = f"logs/transcription_{datetime.now().strftime('%Y%m%d_%H%M%S')}.log"
os.makedirs("logs", exist_ok=True)

logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s',
    handlers=[
        logging.FileHandler(log_file),
        logging.StreamHandler(sys.stdout)
    ]
)
logger = logging.getLogger(__name__)

def transcribe_audio(audio_path, model_size="base", device="cuda", compute_type="float16"):
    """
    Transcribe audio file using OpenAI Whisper
    Optimized for Jetson Orin with CUDA support
    """
    try:
        logger.info(f"Starting transcription for: {audio_path}")
        logger.info(f"Model size: {model_size}, Device: {device}")

        # Check file size
        file_size = os.path.getsize(audio_path) / (1024*1024)  # Size in MB
        logger.info(f"Audio file size: {file_size:.2f} MB")

        # Check CUDA availability
        if device == "cuda" and not torch.cuda.is_available():
            logger.warning("CUDA not available, falling back to CPU")
            device = "cpu"
        else:
            logger.info(f"Using device: {device}")

        # Load model
        logger.info(f"Loading Whisper model: {model_size}")
        model_start = time.time()
        model = whisper.load_model(model_size, device=device)
        logger.info(f"Model loaded in {time.time() - model_start:.2f} seconds")

        # Set options optimized for speed/accuracy balance
        options = {
            "language": None,  # Auto-detect
            "task": "transcribe",
            "temperature": 0.0,
            "best_of": 5,
            "beam_size": 5,
            "patience": None,
            "length_penalty": None,
            "suppress_tokens": "-1",
            "initial_prompt": None,
            "condition_on_previous_text": True,
            "fp16": device == "cuda",
            "compression_ratio_threshold": 2.4,
            "logprob_threshold": -1.0,
            "no_speech_threshold": 0.6
        }

        # Transcribe with progress tracking
        logger.info("Starting transcription... This may take several minutes for long audio files.")
        transcribe_start = time.time()

        # Add verbose mode for progress
        options["verbose"] = True

        result = model.transcribe(audio_path, **options)

        transcribe_time = time.time() - transcribe_start
        logger.info(f"Transcription completed in {transcribe_time:.2f} seconds")
        logger.info(f"Processing speed: {file_size/transcribe_time:.2f} MB/s")

        # Process segments
        logger.info(f"Processing {len(result['segments'])} segments...")
        result_segments = []
        for i, segment in enumerate(result["segments"]):
            seg_data = {
                "start": segment["start"],
                "end": segment["end"],
                "text": segment["text"],
                "confidence": float(np.exp(segment.get("avg_logprob", -1.0))) if segment.get("avg_logprob") else 0.9
            }
            result_segments.append(seg_data)

            # Log progress every 10 segments
            if (i + 1) % 10 == 0:
                logger.info(f"Processed {i + 1}/{len(result['segments'])} segments")

        # Calculate average confidence
        total_confidence = sum(seg["confidence"] for seg in result_segments)
        avg_confidence = total_confidence / len(result_segments) if result_segments else 0

        # Log summary
        logger.info(f"Transcription summary:")
        logger.info(f"  - Total text length: {len(result['text'])} characters")
        logger.info(f"  - Number of segments: {len(result_segments)}")
        logger.info(f"  - Detected language: {result['language']}")
        logger.info(f"  - Average confidence: {avg_confidence:.2%}")
        logger.info(f"  - Audio duration: {result.get('duration', 0):.2f} seconds")
        logger.info(f"Successfully completed transcription!")

        return {
            "success": True,
            "text": result["text"],
            "segments": result_segments,
            "language": result["language"],
            "duration": result.get("duration", len(result_segments) * 30),
            "avg_confidence": avg_confidence
        }

    except Exception as e:
        logger.error(f"Transcription failed: {str(e)}")
        return {
            "success": False,
            "error": str(e)
        }

if __name__ == "__main__":
    if len(sys.argv) < 2:
        error_msg = {"success": False, "error": "No audio file path provided"}
        print(json.dumps(error_msg))
        logger.error("No audio file path provided")
        sys.exit(1)

    audio_path = sys.argv[1]
    model_size = sys.argv[2] if len(sys.argv) > 2 else "base"

    logger.info(f"Transcriber started with audio: {audio_path}, model: {model_size}")
    logger.info(f"Log file: {log_file}")

    result = transcribe_audio(audio_path, model_size)

    # Write result to file for large outputs
    result_file = f"results/transcription_{datetime.now().strftime('%Y%m%d_%H%M%S')}.json"
    os.makedirs("results", exist_ok=True)
    with open(result_file, 'w') as f:
        json.dump(result, f, indent=2)
    logger.info(f"Result saved to: {result_file}")

    # Print for pipe capture (limit text to avoid issues)
    if result.get("success") and len(result.get("text", "")) > 1000:
        limited_result = result.copy()
        limited_result["text"] = limited_result["text"][:1000] + "... [truncated - see full result in file]"
        print(json.dumps(limited_result))
    else:
        print(json.dumps(result))