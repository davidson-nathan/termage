#ifndef TERMAGE_PLATFORM_FILE_H
#define TERMAGE_PLATFORM_FILE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "termage.h"

#define TERMAGE_MAX_FILE_BYTES (512u * 1024u * 1024u)

/* Portable snapshot of the identity and nanosecond timestamps of an open file. */
typedef struct PlatformFileStamp
{
    uintmax_t device, inode, size;
    intmax_t modifiedSeconds, changedSeconds;
    long modifiedNanoseconds, changedNanoseconds;
    bool regular;
} PlatformFileStamp;

/* The caller owns returned data and canonical paths (free). Metadata is optional. */
termage_status File_ReadWithMetadata(const char *path, uint8_t **data, size_t *size,
                                     PlatformFileStamp *stamp);
char *Platform_CanonicalPath(const char *path);
/* Borrow inputs and output storage. Return false on any validation failure. */
bool Platform_ValidatePngPath(const char *path, const char *canonical,
                              const PlatformFileStamp *stamp, char *out, size_t capacity);
#endif
