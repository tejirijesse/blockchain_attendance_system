CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2
LDLIBS   = -lcrypto
LDFLAGS  =

# On macOS, OpenSSL is keg-only under Homebrew; locate it automatically.
OPENSSL_PREFIX := $(shell brew --prefix openssl@3 2>/dev/null)
ifneq ($(OPENSSL_PREFIX),)
  CFLAGS  += -I$(OPENSSL_PREFIX)/include
  LDFLAGS += -L$(OPENSSL_PREFIX)/lib
endif

SRC = main.c registry.c blockchain.c
OBJ = $(SRC:.c=.o)
BIN = attendance

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

$(OBJ): registry.h blockchain.h

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(OBJ) $(BIN)

# Remove runtime artifacts to start from a clean ledger.
reset:
	rm -f $(OBJ) $(BIN) blockchain.dat attendance_key.pem

.PHONY: all run clean reset
