#ifndef TERMAGE_PLATFORM_IO_H
#define TERMAGE_PLATFORM_IO_H
#include <stddef.h>
#include <stdint.h>
#include "termage.h"

/* Borrow fd and data. written receives the exact consumed prefix, even on error. */
termage_status Platform_Write(int fd, const uint8_t *data, size_t size, size_t *written);
#endif
