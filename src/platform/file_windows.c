#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/file.h"
#include "platform/win_internal.h"
#include <stdlib.h>
#include <string.h>

static wchar_t *File_WidePath(const char *path)
{
    int n;
    wchar_t *wide;
    if (!path || !(n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0))) return NULL;
    wide = malloc((size_t)n * sizeof *wide);
    if (!wide) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, n))
    { free(wide); return NULL; }
    return wide;
}

static HANDLE File_Open(const char *path)
{
    wchar_t *wide = File_WidePath(path);
    HANDLE handle;
    if (!wide) return INVALID_HANDLE_VALUE;
    handle = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(wide);
    return handle;
}

char *Platform_CanonicalPath(const char *path)
{
    HANDLE handle = File_Open(path);
    wchar_t *wide;
    char *utf8 = NULL;
    DWORD n;
    int bytes;
    if (handle == INVALID_HANDLE_VALUE) return NULL;
    n = GetFinalPathNameByHandleW(handle, NULL, 0, FILE_NAME_NORMALIZED);
    wide = n ? malloc(((size_t)n + 1) * sizeof *wide) : NULL;
    DWORD actual = wide ? GetFinalPathNameByHandleW(handle, wide, n + 1, FILE_NAME_NORMALIZED) : 0;
    if (actual > 0 && actual <= n)
    {
        bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, NULL, 0, NULL, NULL);
        if (bytes > 0 && (utf8 = malloc((size_t)bytes)) != NULL &&
            !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, utf8, bytes, NULL, NULL))
        { free(utf8); utf8 = NULL; }
    }
    free(wide);
    CloseHandle(handle);
    return utf8;
}

termage_status File_ReadWithMetadata(const char *path, uint8_t **data, size_t *size,
                                     PlatformFileStamp *stamp)
{
    HANDLE handle;
    LARGE_INTEGER length;
    uint8_t *buffer = NULL;
    size_t offset = 0, capacity;
    termage_status status = TERMAGE_STATUS_IO;
    if (!path || !data || !size) return TERMAGE_STATUS_INVALID_ARGUMENT;
    handle = File_Open(path);
    if (handle == INVALID_HANDLE_VALUE) return TERMAGE_STATUS_IO;
    if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileSizeEx(handle, &length) ||
        length.QuadPart < 0 || (uint64_t)length.QuadPart > TERMAGE_MAX_FILE_BYTES) goto done;
    capacity = (size_t)length.QuadPart;
    if (capacity && !(buffer = malloc(capacity))) { status = TERMAGE_STATUS_OUT_OF_MEMORY; goto done; }
    while (offset < capacity)
    {
        DWORD n, chunk = capacity - offset > 0x7fffffffu ? 0x7fffffffu : (DWORD)(capacity - offset);
        if (!ReadFile(handle, buffer + offset, chunk, &n, NULL)) goto done;
        if (!n) break;
        offset += n;
    }
    /* Reject growth after the size check instead of silently truncating. */
    {
        uint8_t extra;
        DWORD n;
        if (!ReadFile(handle, &extra, 1, &n, NULL) || n) goto done;
    }
    if (stamp) memset(stamp, 0, sizeof *stamp); /* Windows has no local Kitty transport. */
    *data = buffer; *size = offset;
    buffer = NULL;
    status = TERMAGE_STATUS_OK;
done:
    free(buffer);
    CloseHandle(handle);
    return status;
}

bool Platform_ValidatePngPath(const char *path, const char *canonical,
                              const PlatformFileStamp *stamp, char *out, size_t capacity)
{
    (void)path; (void)canonical; (void)stamp; (void)out; (void)capacity;
    return false;
}
#endif
