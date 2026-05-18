#include "blockchain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/err.h>

#define EC_CURVE     "P-256"
#define CHAIN_MAGIC  "ATBC1\n"

static EVP_PKEY *g_keypair = NULL;

/* ---------- low-level crypto helpers ---------- */

static void bin2hex(const unsigned char *in, size_t len, char *out)
{
    static const char hexd[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out[i * 2]     = hexd[(in[i] >> 4) & 0xF];
        out[i * 2 + 1] = hexd[in[i] & 0xF];
    }
    out[len * 2] = '\0';
}

static int sha256_hex(const char *data, size_t len, char *out_hex)
{
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int  md_len = 0;

    if (EVP_Digest(data, len, md, &md_len, EVP_sha256(), NULL) != 1)
        return -1;

    bin2hex(md, md_len, out_hex);
    return 0;
}

/* Deterministic serialisation of the signable fields of a block. The hash
 * and signature themselves are deliberately excluded. */
static int block_signable(const Block *b, char *buf, size_t bufsz)
{
    int n = snprintf(buf, bufsz, "%d|%lld|%s|%s|%s|%s|%s",
                     b->index,
                     (long long)b->timestamp,
                     b->student_id,
                     b->full_name,
                     b->course_code,
                     b->status,
                     b->previous_hash);
    return (n > 0 && (size_t)n < bufsz) ? n : -1;
}

/* hash = SHA256( signable || "|" || hex(signature) ) */
static int block_compute_hash(const Block *b, char *out_hex)
{
    char payload[1024];
    char sighex[SIG_MAX_LEN * 2 + 1];

    int n = block_signable(b, payload, sizeof(payload));
    if (n < 0)
        return -1;

    bin2hex(b->signature, b->sig_len, sighex);

    int m = snprintf(payload + n, sizeof(payload) - n, "|%s", sighex);
    if (m < 0 || (size_t)(n + m) >= sizeof(payload))
        return -1;

    return sha256_hex(payload, (size_t)(n + m), out_hex);
}

static int block_sign(Block *b)
{
    char data[1024];
    int n = block_signable(b, data, sizeof(data));
    if (n < 0)
        return -1;

    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx)
        return -1;

    int rc = -1;
    size_t siglen = sizeof(b->signature);

    if (EVP_DigestSignInit(ctx, NULL, EVP_sha256(), NULL, g_keypair) == 1 &&
        EVP_DigestSign(ctx, b->signature, &siglen,
                       (const unsigned char *)data, (size_t)n) == 1) {
        b->sig_len = (unsigned int)siglen;
        rc = 0;
    }

    EVP_MD_CTX_free(ctx);
    return rc;
}

int block_signature_valid(const Block *b)
{
    char data[1024];
    int n = block_signable(b, data, sizeof(data));
    if (n < 0)
        return 0;

    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx)
        return 0;

    int ok = 0;
    if (EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, g_keypair) == 1 &&
        EVP_DigestVerify(ctx, b->signature, b->sig_len,
                         (const unsigned char *)data, (size_t)n) == 1) {
        ok = 1;
    }

    EVP_MD_CTX_free(ctx);
    return ok;
}

/* ---------- key management ---------- */

int crypto_init(const char *key_path)
{
    FILE *fp = fopen(key_path, "r");
    if (fp) {
        g_keypair = PEM_read_PrivateKey(fp, NULL, NULL, NULL);
        fclose(fp);
        if (!g_keypair) {
            fprintf(stderr, "ERROR: failed to read keypair from '%s'\n", key_path);
            return -1;
        }
        return 0;
    }

    g_keypair = EVP_EC_gen(EC_CURVE);
    if (!g_keypair) {
        fprintf(stderr, "ERROR: ECDSA key generation failed\n");
        return -1;
    }

    fp = fopen(key_path, "w");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot write keypair to '%s'\n", key_path);
        return -1;
    }
    if (PEM_write_PrivateKey(fp, g_keypair, NULL, NULL, 0, NULL, NULL) != 1) {
        fprintf(stderr, "ERROR: failed to persist keypair\n");
        fclose(fp);
        return -1;
    }
    fclose(fp);
    return 0;
}

void crypto_cleanup(void)
{
    EVP_PKEY_free(g_keypair);
    g_keypair = NULL;
}

/* ---------- chain operations ---------- */

static int chain_push(Blockchain *chain, const Block *b)
{
    if (chain->count == chain->capacity) {
        size_t new_cap = chain->capacity ? chain->capacity * 2 : 16;
        Block *grown = realloc(chain->blocks, new_cap * sizeof(Block));
        if (!grown)
            return -1;
        chain->blocks = grown;
        chain->capacity = new_cap;
    }
    chain->blocks[chain->count++] = *b;
    return 0;
}

static int make_genesis(Block *b)
{
    memset(b, 0, sizeof(*b));
    b->index = 0;
    b->timestamp = time(NULL);
    snprintf(b->student_id, sizeof(b->student_id), "%s", "GENESIS");
    snprintf(b->full_name, sizeof(b->full_name), "%s", "Genesis Block");
    snprintf(b->course_code, sizeof(b->course_code), "%s", "-");
    snprintf(b->status, sizeof(b->status), "%s", "-");
    memset(b->previous_hash, '0', HASH_HEX_LEN - 1);
    b->previous_hash[HASH_HEX_LEN - 1] = '\0';

    if (block_sign(b) != 0)
        return -1;
    if (block_compute_hash(b, b->hash) != 0)
        return -1;
    return 0;
}

int blockchain_load(Blockchain *chain, const char *path)
{
    chain->blocks = NULL;
    chain->count = 0;
    chain->capacity = 0;

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        Block genesis;
        if (make_genesis(&genesis) != 0) {
            fprintf(stderr, "ERROR: failed to create genesis block\n");
            return -1;
        }
        return chain_push(chain, &genesis);
    }

    char magic[sizeof(CHAIN_MAGIC)] = {0};
    size_t count = 0;

    if (fread(magic, 1, strlen(CHAIN_MAGIC), fp) != strlen(CHAIN_MAGIC) ||
        memcmp(magic, CHAIN_MAGIC, strlen(CHAIN_MAGIC)) != 0 ||
        fread(&count, sizeof(count), 1, fp) != 1) {
        fprintf(stderr, "ERROR: '%s' is corrupt or not a chain file\n", path);
        fclose(fp);
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        Block b;
        if (fread(&b, sizeof(Block), 1, fp) != 1) {
            fprintf(stderr, "ERROR: truncated chain file at block %zu\n", i);
            fclose(fp);
            blockchain_free(chain);
            return -1;
        }
        if (chain_push(chain, &b) != 0) {
            fprintf(stderr, "ERROR: out of memory loading chain\n");
            fclose(fp);
            blockchain_free(chain);
            return -1;
        }
    }

    fclose(fp);
    return 0;
}

int blockchain_save(const Blockchain *chain, const char *path)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot write chain to '%s'\n", path);
        return -1;
    }

    if (fwrite(CHAIN_MAGIC, 1, strlen(CHAIN_MAGIC), fp) != strlen(CHAIN_MAGIC) ||
        fwrite(&chain->count, sizeof(chain->count), 1, fp) != 1 ||
        fwrite(chain->blocks, sizeof(Block), chain->count, fp) != chain->count) {
        fprintf(stderr, "ERROR: failed while writing chain file\n");
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return 0;
}

int blockchain_add_record(Blockchain *chain,
                          const Student *student,
                          const char *status)
{
    if (chain->count == 0) {
        fprintf(stderr, "ERROR: chain has no genesis block\n");
        return -1;
    }

    const Block *prev = &chain->blocks[chain->count - 1];

    Block b;
    memset(&b, 0, sizeof(b));
    b.index = prev->index + 1;
    b.timestamp = time(NULL);
    snprintf(b.student_id, sizeof(b.student_id), "%s", student->student_id);
    snprintf(b.full_name, sizeof(b.full_name), "%s", student->full_name);
    snprintf(b.course_code, sizeof(b.course_code), "%s", student->course_code);
    snprintf(b.status, sizeof(b.status), "%s", status);
    snprintf(b.previous_hash, sizeof(b.previous_hash), "%s", prev->hash);

    if (block_sign(&b) != 0) {
        fprintf(stderr, "ERROR: failed to sign attendance block\n");
        return -1;
    }
    if (block_compute_hash(&b, b.hash) != 0) {
        fprintf(stderr, "ERROR: failed to hash attendance block\n");
        return -1;
    }

    return chain_push(chain, &b);
}

int blockchain_validate(const Blockchain *chain)
{
    int problems = 0;

    for (size_t i = 0; i < chain->count; i++) {
        const Block *b = &chain->blocks[i];

        char recomputed[HASH_HEX_LEN];
        if (block_compute_hash(b, recomputed) != 0) {
            printf("  [Block %d] ERROR: unable to recompute hash\n", b->index);
            problems++;
            continue;
        }

        if (strcmp(recomputed, b->hash) != 0) {
            printf("  [Block %d] TAMPERED: stored hash does not match contents\n",
                   b->index);
            problems++;
        }

        if (!block_signature_valid(b)) {
            printf("  [Block %d] TAMPERED: invalid digital signature\n", b->index);
            problems++;
        }

        if (i == 0) {
            int zeros = 1;
            for (int k = 0; k < HASH_HEX_LEN - 1; k++)
                if (b->previous_hash[k] != '0') { zeros = 0; break; }
            if (!zeros) {
                printf("  [Block 0] TAMPERED: genesis previous_hash is not all zeros\n");
                problems++;
            }
        } else {
            const Block *prev = &chain->blocks[i - 1];
            if (strcmp(b->previous_hash, prev->hash) != 0) {
                printf("  [Block %d] BROKEN LINK: previous_hash does not match "
                       "block %d\n", b->index, prev->index);
                problems++;
            }
        }
    }

    return problems;
}

void blockchain_free(Blockchain *chain)
{
    free(chain->blocks);
    chain->blocks = NULL;
    chain->count = 0;
    chain->capacity = 0;
}
