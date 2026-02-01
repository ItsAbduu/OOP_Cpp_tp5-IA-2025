#!/bin/bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MONITOR_BIN="${SCRIPT_DIR}/traffic_monitor"
PID_FILE="/tmp/traffic_monitor.pid"
DEFAULT_LOG_FILE="traffic.log"

show_usage() {
    cat << EOF
Usage: $0 {start|stop|status|restart|rotate} [options]

Commands:
    start   Start the traffic monitor daemon
    stop    Stop the traffic monitor daemon
    status  Check if the daemon is running
    restart Restart the traffic monitor daemon
    rotate  Rotate the log file

Options for start/restart:
    -f, --folder <path>     Folder to monitor (required)
    -l, --log <path>        Log file path (default: ${DEFAULT_LOG_FILE})
    -h, --help              Show this help message

Examples:
    $0 start -f /var/www/html -l /var/log/web_traffic.log
    $0 stop
    $0 status
EOF
}

check_binary() {
    if [[ ! -x "$MONITOR_BIN" ]]; then
        echo "Error: traffic_monitor binary not found at $MONITOR_BIN"
        echo "Please compile it first using: make"
        return 1
    fi
    return 0
}

get_pid() {
    if [[ -f "$PID_FILE" ]]; then
        cat "$PID_FILE" 2>/dev/null
    else
        pgrep -f "traffic_monitor.*$folder" 2>/dev/null | head -1
    fi
}

is_running() {
    local pid
    pid=$(get_pid)
    if [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null; then
        return 0
    fi
    return 1
}

do_start() {
    local folder=""
    local log_file="$DEFAULT_LOG_FILE"
    
    while [[ $# -gt 0 ]]; do
        case $1 in
            -f|--folder)
                folder="$2"
                shift 2
                ;;
            -l|--log)
                log_file="$2"
                shift 2
                ;;
            -h|--help)
                show_usage
                return 0
                ;;
            *)
                echo "Unknown option: $1"
                show_usage
                return 1
                ;;
        esac
    done
    
    if [[ -z "$folder" ]]; then
        echo "Error: Folder path is required. Use -f or --folder option."
        show_usage
        return 1
    fi
    
    if [[ ! -d "$folder" ]]; then
        echo "Error: '$folder' is not a valid directory"
        return 1
    fi
    
    folder=$(realpath "$folder")
    
    if is_running; then
        echo "Traffic monitor is already running (PID: $(get_pid))"
        return 1
    fi
    
    check_binary || return 1
    
    echo "Starting traffic monitor..."
    echo "  Folder: $folder"
    echo "  Log file: $log_file"
    
    "$MONITOR_BIN" "$folder" "$log_file"
    
    sleep 1
    
    if is_running; then
        echo "Traffic monitor started successfully (PID: $(get_pid))"
    else
        echo "Failed to start traffic monitor"
        return 1
    fi
}

do_stop() {
    local pid
    pid=$(get_pid)
    
    if ! is_running; then
        echo "Traffic monitor is not running"
        return 0
    fi
    
    echo "Stopping traffic monitor (PID: $pid)..."
    
    kill -TERM "$pid" 2>/dev/null
    
    local count=0
    while is_running && [[ $count -lt 10 ]]; do
        sleep 1
        ((count++))
    done
    
    if is_running; then
        echo "Force killing traffic monitor..."
        kill -KILL "$pid" 2>/dev/null
        sleep 1
    fi
    
    if is_running; then
        echo "Failed to stop traffic monitor"
        return 1
    else
        echo "Traffic monitor stopped"
        rm -f "$PID_FILE"
    fi
}

do_status() {
    if is_running; then
        local pid
        pid=$(get_pid)
        echo "Traffic monitor is running (PID: $pid)"
        
        if [[ -f "$PID_FILE" ]]; then
            local stored_pid
            stored_pid=$(cat "$PID_FILE")
            if [[ "$stored_pid" != "$pid" ]]; then
                echo "Warning: PID file mismatch (file: $stored_pid, actual: $pid)"
            fi
        fi
        
        if [[ -f "$DEFAULT_LOG_FILE" ]]; then
            local line_count
            line_count=$(wc -l < "$DEFAULT_LOG_FILE" 2>/dev/null || echo "0")
            echo "Log file entries: $line_count"
        fi
    else
        echo "Traffic monitor is not running"
    fi
}

do_restart() {
    local folder=""
    local log_file="$DEFAULT_LOG_FILE"
    local args=()
    
    while [[ $# -gt 0 ]]; do
        case $1 in
            -f|--folder)
                args+=("$1" "$2")
                folder="$2"
                shift 2
                ;;
            -l|--log)
                args+=("$1" "$2")
                log_file="$2"
                shift 2
                ;;
            *)
                args+=("$1")
                shift
                ;;
        esac
    done
    
    do_stop
    sleep 1
    do_start "${args[@]}"
}

do_rotate() {
    local log_file="$DEFAULT_LOG_FILE"
    
    while [[ $# -gt 0 ]]; do
        case $1 in
            -l|--log)
                log_file="$2"
                shift 2
                ;;
            *)
                shift
                ;;
        esac
    done
    
    if [[ ! -f "$log_file" ]]; then
        echo "Log file not found: $log_file"
        return 1
    fi
    
    local timestamp
    timestamp=$(date +"%Y%m%d_%H%M%S")
    local backup="${log_file}.${timestamp}"
    
    echo "Rotating log file: $log_file -> $backup"
    
    if is_running; then
        echo "Note: Daemon is running, new entries will be written to new log file"
    fi
    
    mv "$log_file" "$backup"
    
    if [[ $? -eq 0 ]]; then
        echo "Log rotated successfully"
        echo "Compressed backup: gzip $backup"
        gzip "$backup" 2>/dev/null || true
    else
        echo "Failed to rotate log file"
        return 1
    fi
}

case "${1:-}" in
    start)
        shift
        do_start "$@"
        ;;
    stop)
        do_stop
        ;;
    status)
        do_status
        ;;
    restart)
        shift
        do_restart "$@"
        ;;
    rotate)
        shift
        do_rotate "$@"
        ;;
    -h|--help|help)
        show_usage
        ;;
    *)
        echo "Unknown command: ${1:-}"
        show_usage
        exit 1
        ;;
esac
