#ifndef REGISTRY_H
#define REGISTRY_H

#include <stddef.h>

#define STUDENT_ID_LEN   20
#define FULL_NAME_LEN    50
#define COURSE_CODE_LEN  10

typedef struct {
    char student_id[STUDENT_ID_LEN];
    char full_name[FULL_NAME_LEN];
    char course_code[COURSE_CODE_LEN];
} Student;

typedef struct {
    Student *items;
    size_t   count;
    size_t   capacity;
} Registry;

/* Loads students.txt into reg. Returns 0 on success, non-zero on error
 * (missing file, empty file, or no valid records). Prints a descriptive
 * error message to stderr on failure. */
int registry_load(Registry *reg, const char *path);

/* Returns a pointer to the matching student, or NULL if not registered. */
const Student *registry_find(const Registry *reg, const char *student_id);

void registry_free(Registry *reg);

#endif /* REGISTRY_H */
