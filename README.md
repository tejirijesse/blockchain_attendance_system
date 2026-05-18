# Blockchain-Based Attendance Tracking System

A command-line attendance system written in C. Every attendance record is
stored in a cryptographically linked blockchain, making the ledger tamper
evident: any modification to a past record is detected during validation.

## Features

- **Student registry** loaded from `students.txt` and validated at startup
- **Blockchain ledger** starting from a genesis block
- **SHA-256** hashing links each block to its predecessor
- **ECDSA (P-256)** digital signatures authenticate every record
- **Chain validation** verifies hashes, signatures and back-links
- **Tamper detection demo** showing that altering a past block breaks the chain
- **File-based persistence** for the ledger and the signing key

## Project structure

| File            | Responsibility                                            |
|-----------------|-----------------------------------------------------------|
| `registry.c/.h` | Load and look up students from `students.txt`             |
| `blockchain.c/.h` | Block structure, SHA-256, ECDSA, validation, persistence |
| `main.c`        | CLI menu (mark, view, validate, list, tamper demo)        |
| `students.txt`  | Student registry (`id,name,course` per line)              |
| `Makefile`      | Build configuration                                       |

## Requirements / dependencies

- A C compiler (`gcc` or `clang`) supporting C11
- `make`
- **OpenSSL ≥ 3.0** development libraries (`libcrypto`) — used for SHA-256
  and ECDSA

Install OpenSSL:

```sh
# macOS (Homebrew) — the Makefile auto-detects this location
brew install openssl@3

# Debian / Ubuntu
sudo apt-get install libssl-dev

# Fedora / RHEL
sudo dnf install openssl-devel
```

## Build and run

```sh
make          # compile -> ./attendance
make run      # compile and run
make clean    # remove build artifacts
make reset    # remove build artifacts AND the ledger + key (fresh start)
```

On macOS the `Makefile` automatically resolves the Homebrew OpenSSL include
and library paths. On Linux the system `libcrypto` is used directly.

## Usage

On first launch the program:

1. Loads `students.txt` into memory (aborts if missing or empty).
2. Generates an ECDSA P-256 keypair and saves it to `attendance_key.pem`.
3. Creates the genesis block and writes `blockchain.dat`.

Menu options:

| Option | Action                                                          |
|--------|-----------------------------------------------------------------|
| 1      | Mark attendance (ID is checked against the registry)            |
| 2      | View the full attendance ledger with signature status           |
| 3      | Validate the chain (hashes, signatures, links)                  |
| 4      | List all registered students                                    |
| 5      | Tamper demo — alter a record in memory and watch validation fail |
| 0      | Exit                                                            |

Marking an unregistered ID prints `ERROR: Student ID not found` and aborts,
as required.

## Student registry format

`students.txt`, one record per line — `student_id,full_name,course_code`:

```
ALU001,John Doe,BLK101
ALU002,Jane Smith,BLK101
ALU003,Amara Diallo,BLK101
```

Blank lines and lines beginning with `#` are ignored; malformed or duplicate
records are skipped with a warning.

## Block structure

```
+--------------------------------------------------------------+
| index          int      position in the chain (0 = genesis)  |
| timestamp      time_t    unix time the block was created      |
| student_id     char[20]  validated against the registry       |
| full_name      char[50]  copied from the registry             |
| course_code    char[10]  course attendance is marked for      |
| status         char[10]  PRESENT | ABSENT | LATE              |
| previous_hash  char[65]  SHA-256 of the previous block         |
| signature      uchar[72] ECDSA signature of the block data    |
| sig_len        uint      actual signature length (see note)   |
| hash           char[65]  SHA-256 of all fields above          |
+--------------------------------------------------------------+
```

> **Note on `sig_len`:** ECDSA/DER signatures are variable length. The
> specification's fixed `signature[72]` buffer cannot be verified without
> also recording how many of those bytes are in use, so `sig_len` is stored
> alongside it. All other fields match the specification exactly.

## System design

```
        students.txt
             |
             v
   +-------------------+      lookup / validate ID
   |  Registry (RAM)   |--------------------------+
   |  Student[]        |                          |
   +-------------------+                          v
                                        +--------------------+
                                        |  Mark Attendance   |
                                        +--------------------+
                                                  |
                          sign (ECDSA)  +  hash (SHA-256)
                                                  v
  Genesis            Block 1                Block 2
 +---------+        +-----------+          +-----------+
 | idx 0   |        | idx 1     |          | idx 2     |
 | prev=00 |<-------| prev=H(0) |<---------| prev=H(1) |  ...
 | hash H0 |        | hash H1   |          | hash H2   |
 +---------+        +-----------+          +-----------+
       \________________ blockchain.dat ________________/
```

Each block's `previous_hash` equals the SHA-256 `hash` of the block before
it. Recomputing any block's hash after a field changes — or failing the
ECDSA signature check — is how tampering is detected during validation.

## Security mechanisms

- **Integrity:** every block stores `SHA-256(fields || signature)`.
  Recomputation during validation detects any altered field.
- **Authentication:** each block is signed with an ECDSA P-256 private key;
  the signature is verified against the public key during validation.
- **Linkage:** `previous_hash` chains blocks together so a change to one
  block invalidates every block after it.
- **Access control:** attendance can only be marked for IDs present in the
  loaded registry.

## Data persistence

- `blockchain.dat` — the serialized ledger, rewritten after every new record.
- `attendance_key.pem` — the ECDSA keypair, generated once and reused so
  past signatures remain verifiable across runs.

Both are runtime artifacts and are excluded from version control. Use
`make reset` to start from a clean ledger.

## Error handling

- Missing or empty `students.txt` → descriptive error, program exits.
- Unregistered student ID → `ERROR: Student ID not found`, marking aborted.
- Invalid attendance status → rejected with guidance.
- Corrupt or truncated `blockchain.dat` → reported, program exits safely.
- All buffer writes use bounded `snprintf`; registry input is trimmed and
  length-checked.
