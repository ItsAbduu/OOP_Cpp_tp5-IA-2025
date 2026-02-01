# Makefile for Traffic Monitor

CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c99
LDFLAGS = 
TARGET = traffic_monitor
SRC = traffic_monitor.c
SCRIPT = traffic_monitor.sh
PREFIX = /usr/local
BINDIR = $(PREFIX)/bin

.PHONY: all clean install uninstall

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(TARGET)

install: $(TARGET)
	@echo "Installing $(TARGET) to $(BINDIR)..."
	install -d $(BINDIR)
	install -m 755 $(TARGET) $(BINDIR)/
	install -m 755 $(SCRIPT) $(BINDIR)/
	@echo "Installation complete."
	@echo "Usage: $(SCRIPT) start -f <folder_path> [-l <log_file>]"

uninstall:
	@echo "Removing $(TARGET) from $(BINDIR)..."
	rm -f $(BINDIR)/$(TARGET)
	rm -f $(BINDIR)/$(SCRIPT)
	@echo "Uninstallation complete."

help:
	@echo "Traffic Monitor Makefile"
	@echo ""
	@echo "Targets:"
	@echo "  all       - Build the traffic_monitor binary (default)"
	@echo "  clean     - Remove build artifacts"
	@echo "  install   - Install binary and script to $(BINDIR)"
	@echo "  uninstall - Remove installed files"
	@echo "  help      - Show this help message"
