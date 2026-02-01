# Linux Folder Traffic Detector

A daemon that monitors and logs all file system events for a specified folder using the `/proc` filesystem.

## Overview

This tool monitors folder access by scanning `/proc/*/fd/` to detect which processes have open file descriptors pointing to the target folder. It logs detailed information about each access including timestamp, PID, user info, process name, and action type.

## Features

- **Real-time Monitoring**: Continuously scans processes every 3 seconds
- **Detailed Logging**: Records timestamp, PID, UID, username, process name, action type, and local address
- **Daemon Mode**: Runs as a background daemon
- **Bash Wrapper**: Easy-to-use control script for start/stop/status operations
- **Log Rotation**: Built-in log rotation support

## Files

- `traffic_monitor.c` - Main C program implementing the monitoring daemon
- `traffic_monitor.sh` - Bash wrapper script for managing the daemon
- `Makefile` - Build configuration
- `README.md` - This documentation

## Building

```bash
# Compile the C program
make

# Or compile manually:
gcc -Wall -Wextra -O2 -std=c99 -o traffic_monitor traffic_monitor.c
```

## Installation

```bash
# Install to /usr/local/bin
sudo make install

# Or use directly from current directory
```

## Usage

### Using the Bash Wrapper Script

```bash
# Start monitoring a folder
./traffic_monitor.sh start -f /path/to/folder -l /path/to/logfile.log

# Check daemon status
./traffic_monitor.sh status

# Stop the daemon
./traffic_monitor.sh stop

# Restart the daemon
./traffic_monitor.sh restart -f /path/to/folder

# Rotate log files
./traffic_monitor.sh rotate -l /path/to/logfile.log
```

### Using the C Program Directly

```bash
# Start daemon with default log file (traffic.log)
./traffic_monitor /path/to/folder

# Start daemon with custom log file
./traffic_monitor /path/to/folder /path/to/logfile.log
```

## Log File Format

The log file uses pipe-separated values:

```
[TIMESTAMP] | PID | UID | USERNAME | PROCESS_NAME | ACTION | LOCAL_ADDRESS
```

Example:
```
2025-01-02 14:35:22 | 1234 | 1000 | user1 | bash | open | 127.0.0.1
2025-01-02 14:35:23 | 5678 | 1000 | user1 | cat | read | 127.0.0.1
2025-01-02 14:35:24 | 9012 | 1000 | user1 | vim | write | 127.0.0.1
```

## How It Works

1. **Process Discovery**: Scans `/proc` directory for all running processes
2. **FD Analysis**: For each process, checks `/proc/[pid]/fd/` for file descriptors
3. **Path Resolution**: Uses `readlink()` to resolve symlink paths in fd directory
4. **Path Matching**: Compares resolved paths against the target folder
5. **Event Logging**: When a match is found, extracts process info and logs the event

## Technical Details

### Information Sources

- `/proc/[pid]/fd/` - Open file descriptors
- `/proc/[pid]/cmdline` - Process command line
- `/proc/[pid]/status` - Process status including UID
- `/etc/passwd` - User database for username lookup

### Action Types

- `read` - Process has read access to files in the folder
- `write` - Process has write access to files in the folder
- `access` - Process has the folder open

## Requirements

- Linux operating system with `/proc` filesystem
- GCC compiler (for building)
- Bash shell (for wrapper script)
- Root privileges may be required to monitor system directories

## Limitations

- Only detects processes with open file descriptors to the target folder
- Very short-lived processes may be missed between scan intervals
- Cannot detect file system events for processes that don't keep files open
- Some process information may be inaccessible for security reasons

## Examples

### Monitor Web Server Directory

```bash
./traffic_monitor.sh start -f /var/www/html -l /var/log/web_access.log
```

### Monitor Home Directory

```bash
./traffic_monitor.sh start -f /home/username -l /tmp/home_traffic.log
```

### Monitor Temporary Directory

```bash
./traffic_monitor /tmp /var/log/tmp_access.log
```

## Stopping the Daemon

The daemon can be stopped in several ways:

1. Using the wrapper script: `./traffic_monitor.sh stop`
2. Sending SIGTERM: `kill $(cat /tmp/traffic_monitor.pid)`
3. Sending SIGINT: `kill -INT $(cat /tmp/traffic_monitor.pid)`

## License

This is a demonstration tool for educational purposes.
