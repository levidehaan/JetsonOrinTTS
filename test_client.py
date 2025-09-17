#!/usr/bin/env python3
import requests
import sys
import time
import json
import os

def upload_audio(file_path, server_url="http://localhost:8080"):
    """Upload audio file to the STT service"""
    if not os.path.exists(file_path):
        print(f"Error: File {file_path} not found")
        return None

    with open(file_path, 'rb') as f:
        files = {'audio': (os.path.basename(file_path), f, 'audio/wav')}
        response = requests.post(f"{server_url}/upload", files=files)

    if response.status_code == 200:
        result = response.json()
        print(f"Upload successful! Job ID: {result['job_id']}")
        return result['job_id']
    else:
        print(f"Upload failed: {response.text}")
        return None

def check_results(job_id, server_url="http://localhost:8080"):
    """Check transcription results"""
    response = requests.get(f"{server_url}/results/{job_id}")

    if response.status_code == 200:
        return response.json()
    else:
        print(f"Error checking results: {response.text}")
        return None

def wait_for_completion(job_id, server_url="http://localhost:8080", timeout=3600):
    """Wait for transcription to complete"""
    start_time = time.time()

    while time.time() - start_time < timeout:
        result = check_results(job_id, server_url)

        if result:
            status = result.get('status')

            if status == 'completed':
                return result
            elif status == 'failed':
                print(f"Transcription failed: {result.get('error')}")
                return result
            elif status == 'processing':
                print("Processing audio...", end='\r')
            elif status == 'pending':
                print(f"In queue (position: {result.get('position_in_queue', 'unknown')})...", end='\r')

        time.sleep(2)

    print(f"Timeout waiting for results after {timeout} seconds")
    return None

def main():
    if len(sys.argv) < 2:
        print("Usage: python test_client.py <audio_file> [server_url]")
        sys.exit(1)

    audio_file = sys.argv[1]
    server_url = sys.argv[2] if len(sys.argv) > 2 else "http://localhost:8080"

    print(f"Uploading {audio_file} to {server_url}...")
    job_id = upload_audio(audio_file, server_url)

    if job_id:
        print("Waiting for transcription to complete...")
        start_time = time.time()

        result = wait_for_completion(job_id, server_url)

        if result and result.get('status') == 'completed':
            end_time = time.time()
            total_time = end_time - start_time

            print("\n" + "="*50)
            print("TRANSCRIPTION COMPLETE")
            print("="*50)
            print(f"Job ID: {job_id}")
            print(f"Processing Time: {result.get('processing_time_seconds', 0):.2f} seconds")
            print(f"Total Wait Time: {total_time:.2f} seconds")
            print(f"Confidence Score: {result.get('confidence_score', 0):.2%}")
            print(f"Model Used: {result.get('model_used', 'unknown')}")
            print("\nTranscription:")
            print("-"*50)
            print(result.get('transcription', ''))
            print("-"*50)
        else:
            print("\nTranscription failed or timed out")

if __name__ == "__main__":
    main()