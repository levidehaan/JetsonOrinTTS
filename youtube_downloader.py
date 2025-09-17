#!/usr/bin/env python3
import os
import sys
import json
import tempfile
import yt_dlp
import re
from pathlib import Path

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

def is_youtube_url(url):
    """Check if URL is a valid YouTube URL"""
    youtube_patterns = [
        r'(?:https?://)?(?:www\.)?youtube\.com/watch\?v=[\w-]+',
        r'(?:https?://)?youtu\.be/[\w-]+',
        r'(?:https?://)?(?:www\.)?youtube\.com/embed/[\w-]+',
        r'(?:https?://)?(?:www\.)?youtube\.com/v/[\w-]+',
        r'(?:https?://)?m\.youtube\.com/watch\?v=[\w-]+'
    ]

    return any(re.match(pattern, url) for pattern in youtube_patterns)

def get_video_info(url):
    """Get video information without downloading"""
    try:
        ydl_opts = {
            'quiet': True,
            'no_warnings': True,
        }

        with yt_dlp.YoutubeDL(ydl_opts) as ydl:
            info = ydl.extract_info(url, download=False)

            return {
                "success": True,
                "title": info.get('title', 'Unknown'),
                "duration": info.get('duration', 0),
                "uploader": info.get('uploader', 'Unknown'),
                "upload_date": info.get('upload_date', 'Unknown'),
                "view_count": info.get('view_count', 0),
                "description": info.get('description', '')[:500] + "..." if info.get('description', '') else ''
            }
    except Exception as e:
        return {
            "success": False,
            "error": str(e)
        }

def download_youtube_audio(url, output_dir=None):
    """
    Download audio from YouTube URL
    Returns path to downloaded audio file
    """
    try:
        if not is_youtube_url(url):
            return {
                "success": False,
                "error": "Invalid YouTube URL"
            }

        # Create output directory if not specified
        if output_dir is None:
            output_dir = tempfile.mkdtemp(prefix="yt_audio_")
        else:
            os.makedirs(output_dir, exist_ok=True)

        # Configure yt-dlp options for audio extraction
        ydl_opts = {
            'format': 'bestaudio/best',
            'outtmpl': os.path.join(output_dir, '%(title)s.%(ext)s'),
            'restrictfilenames': True,  # Avoid special characters in filenames
            'noplaylist': True,  # Download single video only
            'extractaudio': True,  # Extract audio
            'audioformat': 'wav',  # Convert to WAV for better Whisper compatibility
            'audioquality': 0,  # Best audio quality
            'postprocessors': [{
                'key': 'FFmpegExtractAudio',
                'preferredcodec': 'wav',
                'preferredquality': '192',
            }],
            'quiet': True,
            'no_warnings': True,
            'noprogress': True,  # Disable progress bar
        }

        # Download the audio
        with yt_dlp.YoutubeDL(ydl_opts) as ydl:
            # Get info first to get the filename
            info = ydl.extract_info(url, download=False)

            # Sanitize title for filename
            title = info.get('title', 'video')
            # Remove special characters and limit length
            safe_title = re.sub(r'[^\w\s-]', '', title)[:50]
            safe_title = re.sub(r'[-\s]+', '_', safe_title)

            # Update output template with safe filename
            ydl_opts['outtmpl'] = os.path.join(output_dir, f"{safe_title}.%(ext)s")

            # Download with new template
            with yt_dlp.YoutubeDL(ydl_opts) as ydl_download:
                ydl_download.download([url])

            # Find the downloaded audio file
            expected_file = os.path.join(output_dir, f"{safe_title}.wav")

            # First try the expected file
            if os.path.exists(expected_file):
                audio_file = expected_file
            else:
                # Find audio files that match our title pattern
                audio_files = []
                for file in os.listdir(output_dir):
                    if file.lower().endswith(('.wav', '.mp3', '.m4a', '.flac', '.ogg')) and safe_title.lower() in file.lower():
                        audio_files.append(os.path.join(output_dir, file))

                if not audio_files:
                    # Last resort: find any recently created audio file
                    all_audio_files = []
                    for file in os.listdir(output_dir):
                        if file.lower().endswith(('.wav', '.mp3', '.m4a', '.flac', '.ogg')):
                            full_path = os.path.join(output_dir, file)
                            all_audio_files.append((full_path, os.path.getmtime(full_path)))

                    if not all_audio_files:
                        return {
                            "success": False,
                            "error": "No audio file found after download"
                        }

                    # Sort by modification time (newest first) and return the newest
                    all_audio_files.sort(key=lambda x: x[1], reverse=True)
                    audio_file = all_audio_files[0][0]
                else:
                    # Return the first file that matches our title
                    audio_file = audio_files[0]

            return {
                "success": True,
                "audio_file": audio_file,
                "title": info.get('title', 'Unknown'),
                "duration": info.get('duration', 0),
                "uploader": info.get('uploader', 'Unknown'),
                "file_size": os.path.getsize(audio_file) if os.path.exists(audio_file) else 0
            }

    except Exception as e:
        return {
            "success": False,
            "error": str(e)
        }

def main():
    """Command line interface"""
    if len(sys.argv) < 2:
        print(json.dumps({"success": False, "error": "Usage: python youtube_downloader.py <youtube_url> [output_dir]"}))
        sys.exit(1)

    url = sys.argv[1]
    output_dir = sys.argv[2] if len(sys.argv) > 2 else None

    # Check if it's an info request
    if len(sys.argv) > 2 and sys.argv[2] == "--info":
        result = get_video_info(url)
        print(json.dumps(result))
        return

    # Download audio
    result = download_youtube_audio(url, output_dir)
    print(json.dumps(result))

if __name__ == "__main__":
    main()