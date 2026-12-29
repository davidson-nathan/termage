#include "codec.h"

termage_status File_Read(const char *path, uint8_t **outData, size_t *outSize)
{
    return File_ReadWithMetadata(path, outData, outSize, NULL);
}
