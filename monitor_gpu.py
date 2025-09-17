#!/usr/bin/env python3
"""
Jetson Orin GPU/CPU Monitor with Visual Graphs
Parses tegrastats output and displays it in a nice format
"""

import subprocess
import re
import time
import sys
import os
from collections import deque
import threading
import signal

# ANSI color codes
class Colors:
    RED = '\033[91m'
    GREEN = '\033[92m'
    YELLOW = '\033[93m'
    BLUE = '\033[94m'
    MAGENTA = '\033[95m'
    CYAN = '\033[96m'
    WHITE = '\033[97m'
    BOLD = '\033[1m'
    UNDERLINE = '\033[4m'
    RESET = '\033[0m'
    CLEAR_SCREEN = '\033[2J'
    CURSOR_HOME = '\033[H'

class JetsonMonitor:
    def __init__(self, history_size=50):
        self.history_size = history_size
        self.gpu_history = deque(maxlen=history_size)
        self.cpu_history = deque(maxlen=history_size)
        self.temp_history = deque(maxlen=history_size)
        self.power_history = deque(maxlen=history_size)
        self.ram_history = deque(maxlen=history_size)
        self.running = True

    def parse_tegrastats_line(self, line):
        """Parse a single tegrastats output line"""
        data = {}

        # Parse timestamp
        timestamp_match = re.search(r'(\d{2}-\d{2}-\d{4} \d{2}:\d{2}:\d{2})', line)
        if timestamp_match:
            data['timestamp'] = timestamp_match.group(1)

        # Parse RAM usage
        ram_match = re.search(r'RAM (\d+)/(\d+)MB', line)
        if ram_match:
            data['ram_used'] = int(ram_match.group(1))
            data['ram_total'] = int(ram_match.group(2))
            data['ram_percent'] = (data['ram_used'] / data['ram_total']) * 100

        # Parse CPU usage and frequencies
        cpu_match = re.search(r'CPU \[([^\]]+)\]', line)
        if cpu_match:
            cpu_data = cpu_match.group(1)
            cpu_cores = re.findall(r'(\d+)%@(\d+)', cpu_data)
            data['cpu_cores'] = cpu_cores
            data['cpu_avg'] = sum(int(core[0]) for core in cpu_cores) / len(cpu_cores)

        # Parse GPU usage
        gpu_match = re.search(r'GR3D_FREQ (\d+)%', line)
        if gpu_match:
            data['gpu_usage'] = int(gpu_match.group(1))

        # Parse temperatures
        temp_matches = re.findall(r'(\w+)@([\d.]+)C', line)
        data['temperatures'] = {name: float(temp) for name, temp in temp_matches}

        # Parse power usage
        power_matches = re.findall(r'(\w+) (\d+)mW/(\d+)mW', line)
        data['power'] = {name: {'current': int(current), 'avg': int(avg)}
                        for name, current, avg in power_matches}

        return data

    def create_bar_graph(self, value, max_value, width=40, color=Colors.GREEN):
        """Create a colored bar graph"""
        if max_value == 0:
            percentage = 0
        else:
            percentage = min(value / max_value, 1.0)

        filled = int(percentage * width)
        bar = '█' * filled + '░' * (width - filled)

        # Color coding based on percentage
        if percentage > 0.8:
            color = Colors.RED
        elif percentage > 0.6:
            color = Colors.YELLOW
        else:
            color = Colors.GREEN

        return f"{color}{bar}{Colors.RESET}"

    def create_sparkline(self, data, width=30):
        """Create a sparkline chart"""
        if not data or len(data) < 2:
            return '─' * width

        min_val = min(data)
        max_val = max(data)

        if max_val == min_val:
            return '─' * width

        # Sparkline characters from lowest to highest
        chars = '▁▂▃▄▅▆▇█'

        sparkline = ''
        step = len(data) / width

        for i in range(width):
            idx = int(i * step)
            if idx < len(data):
                normalized = (data[idx] - min_val) / (max_val - min_val)
                char_idx = int(normalized * (len(chars) - 1))
                sparkline += chars[char_idx]
            else:
                sparkline += '─'

        return sparkline

    def display_status(self, data):
        """Display the current system status"""
        print(f"{Colors.CURSOR_HOME}", end='')

        # Header
        print(f"{Colors.BOLD}{Colors.CYAN}{'='*80}{Colors.RESET}")
        print(f"{Colors.BOLD}{Colors.CYAN}          NVIDIA Jetson Orin System Monitor{Colors.RESET}")
        print(f"{Colors.BOLD}{Colors.CYAN}{'='*80}{Colors.RESET}")
        print()

        if 'timestamp' in data:
            print(f"{Colors.BOLD}Timestamp:{Colors.RESET} {data['timestamp']}")
            print()

        # GPU Status
        if 'gpu_usage' in data:
            gpu_usage = data['gpu_usage']
            self.gpu_history.append(gpu_usage)

            print(f"{Colors.BOLD}{Colors.MAGENTA}GPU USAGE:{Colors.RESET}")
            print(f"  Current: {gpu_usage:3d}% {self.create_bar_graph(gpu_usage, 100)}")
            print(f"  History: {Colors.BLUE}{self.create_sparkline(list(self.gpu_history))}{Colors.RESET}")
            print()

        # CPU Status
        if 'cpu_cores' in data and 'cpu_avg' in data:
            cpu_avg = data['cpu_avg']
            self.cpu_history.append(cpu_avg)

            print(f"{Colors.BOLD}{Colors.GREEN}CPU USAGE:{Colors.RESET}")
            print(f"  Average: {cpu_avg:5.1f}% {self.create_bar_graph(cpu_avg, 100)}")

            # Individual cores
            for i, (usage, freq) in enumerate(data['cpu_cores']):
                usage_int = int(usage)
                freq_ghz = int(freq) / 1000
                print(f"  Core {i}: {usage_int:3d}% @ {freq_ghz:.1f}GHz {self.create_bar_graph(usage_int, 100, 20)}")

            print(f"  History: {Colors.GREEN}{self.create_sparkline(list(self.cpu_history))}{Colors.RESET}")
            print()

        # RAM Status
        if 'ram_used' in data:
            ram_used = data['ram_used']
            ram_total = data['ram_total']
            ram_percent = data['ram_percent']
            self.ram_history.append(ram_percent)

            print(f"{Colors.BOLD}{Colors.YELLOW}MEMORY USAGE:{Colors.RESET}")
            print(f"  RAM: {ram_used:4d}MB / {ram_total:4d}MB ({ram_percent:5.1f}%)")
            print(f"       {self.create_bar_graph(ram_used, ram_total)}")
            print(f"  History: {Colors.YELLOW}{self.create_sparkline(list(self.ram_history))}{Colors.RESET}")
            print()

        # Temperature Status
        if 'temperatures' in data:
            temps = data['temperatures']
            gpu_temp = temps.get('gpu', 0)
            cpu_temp = temps.get('cpu', 0)
            self.temp_history.append(max(gpu_temp, cpu_temp))

            print(f"{Colors.BOLD}{Colors.RED}TEMPERATURES:{Colors.RESET}")
            for name, temp in sorted(temps.items()):
                color = Colors.RED if temp > 70 else Colors.YELLOW if temp > 60 else Colors.GREEN
                print(f"  {name.upper():8s}: {color}{temp:5.1f}°C{Colors.RESET} {self.create_bar_graph(temp, 85, 20)}")

            print(f"  History: {Colors.RED}{self.create_sparkline(list(self.temp_history))}{Colors.RESET}")
            print()

        # Power Status
        if 'power' in data:
            total_current = sum(p['current'] for p in data['power'].values())
            total_avg = sum(p['avg'] for p in data['power'].values())
            self.power_history.append(total_current)

            print(f"{Colors.BOLD}{Colors.CYAN}POWER USAGE:{Colors.RESET}")
            print(f"  Total: {total_current:5d}mW (avg: {total_avg:5d}mW)")

            for name, power in data['power'].items():
                current = power['current']
                avg = power['avg']
                print(f"  {name:12s}: {current:5d}mW / {avg:5d}mW {self.create_bar_graph(current, 8000, 15)}")

            print(f"  History: {Colors.CYAN}{self.create_sparkline(list(self.power_history))}{Colors.RESET}")
            print()

        # Control instructions
        print(f"{Colors.BOLD}{Colors.WHITE}Controls: Ctrl+C to exit{Colors.RESET}")

        # Add some padding to prevent flickering
        for _ in range(5):
            print()

    def run_monitor(self, interval=1):
        """Run the monitoring loop"""
        try:
            # Clear screen initially
            print(f"{Colors.CLEAR_SCREEN}", end='')

            process = subprocess.Popen(
                ['tegrastats', '--interval', str(interval * 1000)],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                universal_newlines=True,
                bufsize=1
            )

            print(f"{Colors.BOLD}{Colors.GREEN}Starting Jetson Orin monitoring...{Colors.RESET}")
            time.sleep(1)

            while self.running:
                line = process.stdout.readline()
                if line:
                    data = self.parse_tegrastats_line(line.strip())
                    if data:
                        self.display_status(data)
                else:
                    break

        except KeyboardInterrupt:
            print(f"\n{Colors.BOLD}{Colors.YELLOW}Monitoring stopped by user{Colors.RESET}")
        except Exception as e:
            print(f"\n{Colors.BOLD}{Colors.RED}Error: {e}{Colors.RESET}")
        finally:
            if 'process' in locals():
                process.terminate()

def signal_handler(sig, frame):
    print(f"\n{Colors.BOLD}{Colors.YELLOW}Shutting down monitor...{Colors.RESET}")
    sys.exit(0)

def main():
    # Register signal handler for graceful shutdown
    signal.signal(signal.SIGINT, signal_handler)

    # Parse command line arguments
    interval = 1
    if len(sys.argv) > 1:
        try:
            interval = float(sys.argv[1])
        except ValueError:
            print(f"{Colors.RED}Invalid interval. Using default 1 second.{Colors.RESET}")

    print(f"{Colors.BOLD}{Colors.GREEN}NVIDIA Jetson Orin System Monitor{Colors.RESET}")
    print(f"Update interval: {interval} seconds")
    print(f"Press Ctrl+C to exit\n")

    monitor = JetsonMonitor()
    monitor.run_monitor(interval)

if __name__ == "__main__":
    main()