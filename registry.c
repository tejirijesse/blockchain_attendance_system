#include "registry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s))
        s++;
    if (*s == '\0')
        return s;

    char *end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end))
        *end-- = '\0';
    return s;
}

static int registry_push(Registry *reg, const Student *st)
{
    if (reg->count == reg->capacity) {
        size_t new_cap = reg->capacity ? reg->capacity * 2 : 16;
        Student *grown = realloc(reg->items, new_cap * sizeof(Student));
        if (!grown)
            return -1;
        reg->items = grown;
        reg->capacity = new_cap;
    }
    reg->items[reg->count++] = *st;
    return 0;
}

int registry_load(Registry *reg, const char *path)
{
    reg->items = NULL;
    reg->count = 0;
    reg->capacity = 0;

    FILE *fp = fopen(path, "r");
    if (!fp) {
        fprintf(stderr, "ERROR: '%s' not found. Create the student registry first.\n", path);
        return -1;
    }

    char line[256];
    size_t line_no = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_no++;
        line[strcspn(line, "\r\n")] = '\0';

        char *trimmed = trim(line);
        if (*trimmed == '\0' || *trimmed == '#')
            continue;

        char buf[256];
        snprintf(buf, sizeof(buf), "%s", trimmed);

        char *id = strtok(buf, ",");
        char *name = strtok(NULL, ",");
        char *course = strtok(NULL, ",");

        if (!id || !name || !course) {
            fprintf(stderr, "WARNING: skipping malformed record at line %zu\n", line_no);
            continue;
        }

        id = trim(id);
        name = trim(name);
        course = trim(course);

        if (*id == '\0' || *name == '\0' || *course == '\0') {
            fprintf(stderr, "WARNING: skipping record with empty field at line %zu\n", line_no);
            continue;
        }

        Student st;
        memset(&st, 0, sizeof(st));
        snprintf(st.student_id, sizeof(st.student_id), "%s", id);
        snprintf(st.full_name, sizeof(st.full_name), "%s", name);
        snprintf(st.course_code, sizeof(st.course_code), "%s", course);

        if (registry_find(reg, st.student_id)) {
            fprintf(stderr, "WARNING: duplicate student ID '%s' at line %zu skipped\n",
                    st.student_id, line_no);
            continue;
        }

        if (registry_push(reg, &st) != 0) {
            fprintf(stderr, "ERROR: out of memory while loading registry\n");
            fclose(fp);
            registry_free(reg);
            return -1;
        }
    }

    fclose(fp);

    if (reg->count == 0) {
        fprintf(stderr, "ERROR: '%s' is empty or contains no valid student records.\n", path);
        registry_free(reg);
        return -1;
    }

    return 0;
}

const Student *registry_find(const Registry *reg, const char *student_id)
{
    for (size_t i = 0; i < reg->count; i++) {
        if (strcmp(reg->items[i].student_id, student_id) == 0)
            return &reg->items[i];
    }
    return NULL;
}

void registry_free(Registry *reg)
{
    free(reg->items);
    reg->items = NULL;
    reg->count = 0;
    reg->capacity = 0;
}
