CC ?= gcc
CFLAGS ?= -Wall -Wextra -O2 -g -I./include
LDFLAGS ?= -lpthread

SRCDIR = src
OBJDIR = obj
BINDIR = bin
INCDIR = include

TARGET = $(BINDIR)/zhttpd
SOURCES = $(wildcard $(SRCDIR)/*.c)
OBJECTS = $(SOURCES:$(SRCDIR)/%.c=$(OBJDIR)/%.o)

.PHONY: all clean test run

all: $(TARGET)

$(TARGET): $(OBJECTS)
	@mkdir -p $(BINDIR)
	$(CC) $(OBJECTS) -o $@ $(LDFLAGS)

$(OBJDIR)/%.o: $(SRCDIR)/%.c
	@mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJDIR) $(BINDIR)

test:
	@echo "Running tests..."
	@# Add test commands here

run: $(TARGET)
	$(TARGET)

install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/

.PHONY: all clean test run install
