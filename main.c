#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "registry.h"
#include "blockchain.h"

#define STUDENTS_FILE  "students.txt"
#define CHAIN_FILE     "blockchain.dat"
#define KEY_FILE       "attendance_key.pem"

static Registry   g_registry;
static Blockchain g_chain;

static void read_line(const char *prompt, char *buf, size_t bufsz)
{
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, (int)bufsz, stdin)) {
        buf[0] = '\0';
        return;
    }
    buf[strcspn(buf, "\r\n")] = '\0';
}

static void fmt_time(time_t t, char *buf, size_t bufsz)
{
    struct tm *tm = localtime(&t);
    if (tm)
        strftime(buf, bufsz, "%Y-%m-%d %H:%M:%S", tm);
    else
        snprintf(buf, bufsz, "(invalid time)");
}

static void mark_attendance(void)
{
    char id[64];
    read_line("\nEnter student ID: ", id, sizeof(id));
    if (id[0] == '\0') {
        printf("ERROR: no student ID entered.\n");
        return;
    }

    const Student *st = registry_find(&g_registry, id);
    if (!st) {
        printf("ERROR: Student ID not found\n");
        return;
    }

    printf("Student: %s  |  Course: %s\n", st->full_name, st->course_code);

    char choice[16];
    read_line("Status [1=PRESENT  2=ABSENT  3=LATE]: ", choice, sizeof(choice));

    const char *status = NULL;
    if (strcmp(choice, "1") == 0 || strcmp(choice, "PRESENT") == 0)
        status = "PRESENT";
    else if (strcmp(choice, "2") == 0 || strcmp(choice, "ABSENT") == 0)
        status = "ABSENT";
    else if (strcmp(choice, "3") == 0 || strcmp(choice, "LATE") == 0)
        status = "LATE";

    if (!status) {
        printf("ERROR: invalid status. Choose PRESENT, ABSENT or LATE.\n");
        return;
    }

    if (blockchain_add_record(&g_chain, st, status) != 0) {
        printf("ERROR: failed to record attendance.\n");
        return;
    }
    if (blockchain_save(&g_chain, CHAIN_FILE) != 0) {
        printf("ERROR: attendance recorded in memory but could not be saved.\n");
        return;
    }

    const Block *b = &g_chain.blocks[g_chain.count - 1];
    printf("Attendance recorded in block #%d.\n", b->index);
    printf("  Hash: %s\n", b->hash);
}

static void view_records(void)
{
    printf("\n===== Attendance Ledger (%zu block(s)) =====\n", g_chain.count);

    for (size_t i = 0; i < g_chain.count; i++) {
        const Block *b = &g_chain.blocks[i];
        char ts[32];
        fmt_time(b->timestamp, ts, sizeof(ts));

        if (b->index == 0) {
            printf("\n[Block %d] GENESIS  (%s)\n", b->index, ts);
            printf("  hash: %.32s...\n", b->hash);
            continue;
        }

        printf("\n[Block %d] %s\n", b->index, ts);
        printf("  Student : %s (%s)\n", b->full_name, b->student_id);
        printf("  Course  : %s\n", b->course_code);
        printf("  Status  : %s\n", b->status);
        printf("  Signature: %s\n",
               block_signature_valid(b) ? "VALID" : "INVALID");
        printf("  prev: %.16s...  hash: %.16s...\n",
               b->previous_hash, b->hash);
    }
    printf("\n============================================\n");
}

static void validate_chain(void)
{
    printf("\nValidating chain...\n");
    int problems = blockchain_validate(&g_chain);
    if (problems == 0)
        printf("Chain is VALID. All hashes, signatures and links verified.\n");
    else
        printf("Chain is INVALID: %d problem(s) detected.\n", problems);
}

static void list_students(void)
{
    printf("\n===== Registered Students (%zu) =====\n", g_registry.count);
    for (size_t i = 0; i < g_registry.count; i++) {
        const Student *s = &g_registry.items[i];
        printf("  %-10s  %-30s  %s\n",
               s->student_id, s->full_name, s->course_code);
    }
    printf("====================================\n");
}

static void tamper_demo(void)
{
    if (g_chain.count < 2) {
        printf("\nMark at least one attendance record before running this demo.\n");
        return;
    }

    printf("\n--- Tamper Detection Demonstration ---\n");
    printf("This will alter a record IN MEMORY (not saved) to show that\n"
           "any change breaks hash, signature and chain validation.\n");

    char in[16];
    read_line("Block index to tamper with: ", in, sizeof(in));
    int idx = atoi(in);
    if (idx <= 0 || (size_t)idx >= g_chain.count) {
        printf("ERROR: pick a block index between 1 and %zu.\n",
               g_chain.count - 1);
        return;
    }

    Block *b = &g_chain.blocks[idx];
    char old[STATUS_LEN];
    snprintf(old, sizeof(old), "%s", b->status);

    const char *forged = (strcmp(b->status, "ABSENT") == 0) ? "PRESENT" : "ABSENT";
    snprintf(b->status, sizeof(b->status), "%s", forged);
    printf("\nForged block %d status: %s -> %s (signature/hash NOT updated)\n",
           idx, old, forged);

    printf("\nRe-validating tampered chain:\n");
    int problems = blockchain_validate(&g_chain);
    printf("Result: %d problem(s) detected -- tampering caught.\n", problems);

    snprintf(b->status, sizeof(b->status), "%s", old);
    printf("\nIn-memory change reverted. On-disk ledger was never modified.\n");
}

static void menu(void)
{
    for (;;) {
        printf("\n=== Blockchain Attendance Tracking System ===\n");
        printf("1. Mark attendance\n");
        printf("2. View attendance records\n");
        printf("3. Validate chain integrity\n");
        printf("4. List registered students\n");
        printf("5. Tamper detection demo\n");
        printf("0. Exit\n");

        char choice[16];
        read_line("Select an option: ", choice, sizeof(choice));

        if (strcmp(choice, "1") == 0)      mark_attendance();
        else if (strcmp(choice, "2") == 0) view_records();
        else if (strcmp(choice, "3") == 0) validate_chain();
        else if (strcmp(choice, "4") == 0) list_students();
        else if (strcmp(choice, "5") == 0) tamper_demo();
        else if (strcmp(choice, "0") == 0) { printf("Goodbye.\n"); return; }
        else printf("Invalid option.\n");
    }
}

int main(void)
{
    if (registry_load(&g_registry, STUDENTS_FILE) != 0)
        return EXIT_FAILURE;

    if (crypto_init(KEY_FILE) != 0) {
        registry_free(&g_registry);
        return EXIT_FAILURE;
    }

    if (blockchain_load(&g_chain, CHAIN_FILE) != 0) {
        crypto_cleanup();
        registry_free(&g_registry);
        return EXIT_FAILURE;
    }

    if (blockchain_save(&g_chain, CHAIN_FILE) != 0) {
        fprintf(stderr, "WARNING: could not persist initial chain.\n");
    }

    printf("Loaded %zu student(s) from %s\n",
           g_registry.count, STUDENTS_FILE);
    printf("Chain ready with %zu block(s).\n", g_chain.count);

    menu();

    blockchain_free(&g_chain);
    crypto_cleanup();
    registry_free(&g_registry);
    return EXIT_SUCCESS;
}
