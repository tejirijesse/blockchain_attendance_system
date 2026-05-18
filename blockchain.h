#ifndef BLOCKCHAIN_H
#define BLOCKCHAIN_H

#include <time.h>
#include <stddef.h>

#include "registry.h"

#define HASH_HEX_LEN  65   /* 64 hex chars + NUL terminator */
#define SIG_MAX_LEN   72   /* max DER-encoded ECDSA P-256 signature */
#define STATUS_LEN    10

/* One attendance record. The first eight fields are exactly the fields
 * required by the specification. sig_len is an implementation detail:
 * ECDSA/DER signatures are variable length, so the actual byte count must
 * be stored alongside the signature buffer for verification to be possible. */
typedef struct {
    int           index;
    time_t        timestamp;
    char          student_id[STUDENT_ID_LEN];
    char          full_name[FULL_NAME_LEN];
    char          course_code[COURSE_CODE_LEN];
    char          status[STATUS_LEN];
    char          previous_hash[HASH_HEX_LEN];
    unsigned char signature[SIG_MAX_LEN];
    unsigned int  sig_len;
    char          hash[HASH_HEX_LEN];
} Block;

typedef struct {
    Block  *blocks;
    size_t  count;
    size_t  capacity;
} Blockchain;

/* Initialise the cryptographic context: load the ECDSA keypair from
 * key_path, generating and persisting a new P-256 keypair if absent.
 * Returns 0 on success. Must be called before signing or verifying. */
int crypto_init(const char *key_path);
void crypto_cleanup(void);

/* Load an existing chain from path, or create a fresh chain holding only
 * the genesis block if the file does not exist. Returns 0 on success. */
int blockchain_load(Blockchain *chain, const char *path);

/* Persist the whole chain to path. Returns 0 on success. */
int blockchain_save(const Blockchain *chain, const char *path);

/* Create, sign, hash and append an attendance block. The caller must have
 * already validated student_id against the registry. Returns 0 on success. */
int blockchain_add_record(Blockchain *chain,
                          const Student *student,
                          const char *status);

/* Verify a single block's signature against the stored public key. */
int block_signature_valid(const Block *b);

/* Walk the chain verifying hashes, signatures and back-links.
 * Returns 0 if the chain is intact, non-zero if tampering is detected.
 * Diagnostic output is printed to stdout. */
int blockchain_validate(const Blockchain *chain);

void blockchain_free(Blockchain *chain);

#endif /* BLOCKCHAIN_H */
