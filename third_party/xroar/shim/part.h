#ifndef COCO2GO_XROAR_PART_H
#define COCO2GO_XROAR_PART_H

#include <stdbool.h>
#include <stddef.h>

struct ser_struct_data;

struct part {
    const void *partdb;
};

struct partdb_entry_funcs {
    struct part *(*allocate)(void);
    void (*initialise)(struct part *p, void *options);
    bool (*finish)(struct part *p);
    void (*free)(struct part *p);
    const struct ser_struct_data *ser_struct_data;
    bool (*is_a)(struct part *p, const char *name);
};

struct partdb_entry {
    const char *name;
    const char *description;
    const struct partdb_entry_funcs *funcs;
};

void *part_new(size_t sz);

#endif
