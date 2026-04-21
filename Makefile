CC ?= gcc
CFLAGS ?= -Wall -Wextra -O2 -g
LDFLAGS ?=

SRCDIR = src
OBJDIR = obj
BINDIR = bin

TARGET = $(BINDIR)/$(notdir $(shell pwd))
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
	@# 添加测试命令

run: $(TARGET)
	$(TARGET)
