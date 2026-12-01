#ifndef COCO2GO_XROAR_SERIALISE_H
#define COCO2GO_XROAR_SERIALISE_H

#include <stddef.h>

struct ser_struct {
    unsigned id;
    size_t offset;
};

struct ser_struct_data {
    const struct ser_struct *elems;
    unsigned num_elems;
};

#define SER_ID_STRUCT_ELEM(id_, type_, field_) { (id_), offsetof(type_, field_) }

#endif
