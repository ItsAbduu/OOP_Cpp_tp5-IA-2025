#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pwd.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>

#define BUFFER_SIZE 4096
#define PROC_PATH "/proc"
#define SCAN_INTERVAL 3
#define PID_FILE "/tmp/traffic_monitor.pid"

static volatile int running = 1;
static char target_folder[BUFFER_SIZE];
static char log_file_path[BUFFER_SIZE];
static FILE *log_fp = NULL;

typedef struct {
    int pid;
    int uid;
    char username[256];
    char process_name[256];
    char action[64];
    char timestamp[64];
    char local_address[64];
} EventInfo;

void signal_handler(int sig) {
    if (sig == SIGTERM || sig == SIGINT) {
        running = 0;
    }
}

void get_timestamp(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", tm_info);
}

int get_process_name(int pid, char *name, size_t size) {
    char path[256];
    char buffer[BUFFER_SIZE];
    FILE *fp;
    
    snprintf(path, sizeof(path), "%s/%d/cmdline", PROC_PATH, pid);
    fp = fopen(path, "r");
    if (fp == NULL) {
        snprintf(path, sizeof(path), "%s/%d/comm", PROC_PATH, pid);
        fp = fopen(path, "r");
        if (fp == NULL) {
            strncpy(name, "unknown", size);
            return -1;
        }
    }
    
    if (fgets(buffer, sizeof(buffer), fp) != NULL) {
        buffer[strcspn(buffer, "\n")] = 0;
        for (size_t i = 0; i < strlen(buffer); i++) {
            if (buffer[i] == '\0') buffer[i] = ' ';
        }
        strncpy(name, buffer, size - 1);
        name[size - 1] = '\0';
    } else {
        strncpy(name, "unknown", size);
    }
    
    fclose(fp);
    return 0;
}

int get_process_uid(int pid, int *uid) {
    char path[256];
    char buffer[BUFFER_SIZE];
    FILE *fp;
    
    snprintf(path, sizeof(path), "%s/%d/status", PROC_PATH, pid);
    fp = fopen(path, "r");
    if (fp == NULL) {
        return -1;
    }
    
    while (fgets(buffer, sizeof(buffer), fp) != NULL) {
        if (strncmp(buffer, "Uid:", 4) == 0) {
            sscanf(buffer, "Uid:\t%d", uid);
            fclose(fp);
            return 0;
        }
    }
    
    fclose(fp);
    return -1;
}

void get_username_from_uid(int uid, char *username, size_t size) {
    struct passwd *pw = getpwuid(uid);
    if (pw != NULL) {
        strncpy(username, pw->pw_name, size - 1);
        username[size - 1] = '\0';
    } else {
        snprintf(username, size, "uid_%d", uid);
    }
}

int is_accessing_folder(int pid, const char *folder) {
    char fd_path[256];
    char link_target[BUFFER_SIZE];
    DIR *fd_dir;
    struct dirent *fd_entry;
    int found = 0;
    
    snprintf(fd_path, sizeof(fd_path), "%s/%d/fd", PROC_PATH, pid);
    fd_dir = opendir(fd_path);
    if (fd_dir == NULL) {
        return 0;
    }
    
    while ((fd_entry = readdir(fd_dir)) != NULL) {
        if (fd_entry->d_name[0] == '.') continue;
        
        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s/%s", fd_path, fd_entry->d_name);
        
        ssize_t len = readlink(full_path, link_target, sizeof(link_target) - 1);
        if (len != -1) {
            link_target[len] = '\0';
            
            if (strncmp(link_target, folder, strlen(folder)) == 0 ||
                strcmp(link_target, folder) == 0) {
                found = 1;
                break;
            }
        }
    }
    
    closedir(fd_dir);
    return found;
}

void detect_action_type(int pid, char *action, size_t size) {
    char fdinfo_path[256];
    char buffer[BUFFER_SIZE];
    FILE *fp;
    int has_read = 0, has_write = 0;
    
    snprintf(fdinfo_path, sizeof(fdinfo_path), "%s/%d/fdinfo", PROC_PATH, pid);
    DIR *fdinfo_dir = opendir(fdinfo_path);
    
    if (fdinfo_dir != NULL) {
        struct dirent *entry;
        while ((entry = readdir(fdinfo_dir)) != NULL) {
            if (entry->d_name[0] == '.') continue;
            
            char full_path[512];
            snprintf(full_path, sizeof(full_path), "%s/%s", fdinfo_path, entry->d_name);
            
            fp = fopen(full_path, "r");
            if (fp != NULL) {
                while (fgets(buffer, sizeof(buffer), fp) != NULL) {
                    if (strstr(buffer, "r") && !strstr(buffer, "w")) {
                        has_read = 1;
                    }
                    if (strstr(buffer, "w")) {
                        has_write = 1;
                    }
                }
                fclose(fp);
            }
        }
        closedir(fdinfo_dir);
    }
    
    if (has_write) {
        strncpy(action, "write", size);
    } else if (has_read) {
        strncpy(action, "read", size);
    } else {
        strncpy(action, "access", size);
    }
    action[size - 1] = '\0';
}

void log_event(EventInfo *event) {
    if (log_fp == NULL) {
        log_fp = fopen(log_file_path, "a");
        if (log_fp == NULL) {
            fprintf(stderr, "Error opening log file: %s\n", log_file_path);
            return;
        }
    }
    
    fprintf(log_fp, "%s | %d | %d | %s | %s | %s | %s\n",
            event->timestamp,
            event->pid,
            event->uid,
            event->username,
            event->process_name,
            event->action,
            event->local_address);
    
    fflush(log_fp);
}

void scan_processes() {
    DIR *proc_dir;
    struct dirent *entry;
    
    proc_dir = opendir(PROC_PATH);
    if (proc_dir == NULL) {
        perror("Failed to open /proc");
        return;
    }
    
    while ((entry = readdir(proc_dir)) != NULL) {
        int pid = atoi(entry->d_name);
        if (pid <= 0) continue;
        
        if (is_accessing_folder(pid, target_folder)) {
            EventInfo event;
            event.pid = pid;
            
            if (get_process_uid(pid, &event.uid) != 0) {
                event.uid = -1;
            }
            
            get_username_from_uid(event.uid, event.username, sizeof(event.username));
            get_process_name(pid, event.process_name, sizeof(event.process_name));
            get_timestamp(event.timestamp, sizeof(event.timestamp));
            detect_action_type(pid, event.action, sizeof(event.action));
            strncpy(event.local_address, "127.0.0.1", sizeof(event.local_address));
            
            log_event(&event);
        }
    }
    
    closedir(proc_dir);
}

void daemonize() {
    pid_t pid = fork();
    
    if (pid < 0) {
        perror("Fork failed");
        exit(EXIT_FAILURE);
    }
    
    if (pid > 0) {
        FILE *fp = fopen(PID_FILE, "w");
        if (fp != NULL) {
            fprintf(fp, "%d\n", pid);
            fclose(fp);
        }
        exit(EXIT_SUCCESS);
    }
    
    if (setsid() < 0) {
        perror("setsid failed");
        exit(EXIT_FAILURE);
    }
    
    signal(SIGCHLD, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
    
    pid = fork();
    if (pid < 0) {
        perror("Second fork failed");
        exit(EXIT_FAILURE);
    }
    
    if (pid > 0) {
        exit(EXIT_SUCCESS);
    }
    
    umask(0);
    if (chdir("/") != 0) {
        exit(EXIT_FAILURE);
    }
    
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
}

void print_usage(const char *prog_name) {
    fprintf(stderr, "Usage: %s <folder_path> [log_file_path]\n", prog_name);
    fprintf(stderr, "  folder_path    : Path to the folder to monitor (required)\n");
    fprintf(stderr, "  log_file_path  : Path to the log file (default: traffic.log)\n");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    
    if (realpath(argv[1], target_folder) == NULL) {
        strncpy(target_folder, argv[1], sizeof(target_folder) - 1);
        target_folder[sizeof(target_folder) - 1] = '\0';
    }
    
    struct stat st;
    if (stat(target_folder, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "Error: '%s' is not a valid directory\n", target_folder);
        return EXIT_FAILURE;
    }
    
    if (argc >= 3) {
        strncpy(log_file_path, argv[2], sizeof(log_file_path) - 1);
        log_file_path[sizeof(log_file_path) - 1] = '\0';
    } else {
        strncpy(log_file_path, "traffic.log", sizeof(log_file_path) - 1);
    }
    
    printf("Starting traffic monitor for: %s\n", target_folder);
    printf("Logging to: %s\n", log_file_path);
    printf("Daemonizing...\n");
    
    daemonize();
    
    signal(SIGTERM, signal_handler);
    signal(SIGINT, signal_handler);
    
    log_fp = fopen(log_file_path, "a");
    if (log_fp == NULL) {
        exit(EXIT_FAILURE);
    }
    
    get_timestamp(target_folder, sizeof(target_folder));
    fprintf(log_fp, "# Traffic Monitor Started: %s\n", target_folder);
    fprintf(log_fp, "# Monitoring folder: %s\n", argv[1]);
    fprintf(log_fp, "# Format: TIMESTAMP | PID | UID | USERNAME | PROCESS_NAME | ACTION | LOCAL_ADDRESS\n");
    fflush(log_fp);
    
    strncpy(target_folder, argv[1], sizeof(target_folder) - 1);
    target_folder[sizeof(target_folder) - 1] = '\0';
    if (realpath(argv[1], target_folder) == NULL) {
        strncpy(target_folder, argv[1], sizeof(target_folder) - 1);
    }
    
    while (running) {
        scan_processes();
        sleep(SCAN_INTERVAL);
    }
    
    if (log_fp != NULL) {
        char timestamp[64];
        get_timestamp(timestamp, sizeof(timestamp));
        fprintf(log_fp, "# Traffic Monitor Stopped: %s\n", timestamp);
        fclose(log_fp);
    }
    
    remove(PID_FILE);
    
    return EXIT_SUCCESS;
}
