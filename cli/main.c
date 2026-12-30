#include "cli.h"
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>

int wmain(int argc, wchar_t **wide)
{
    char **argv = calloc((size_t)argc + 1U, sizeof *argv);
    int i, result = 1;
    if (!argv) return 1;
    for (i = 0; i < argc; ++i)
    {
        int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, NULL, 0, NULL, NULL);
        if (!n || !(argv[i] = malloc((size_t)n)) ||
            !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, argv[i], n, NULL, NULL))
            goto done;
    }
    if (!_isatty(1)) (void)_setmode(1, _O_BINARY);
    (void)_setmode(0, _O_BINARY);
    {
        CliOptions options;
        result = cli_parse(argc, argv, &options);
        if (!result) result = cli_run(&options);
    }
done:
    for (i = 0; i < argc; ++i) free(argv[i]);
    free(argv);
    return result;
}
#else
int main(int argc, char **argv)
{
    CliOptions options;
    int result = cli_parse(argc, argv, &options);
    return result ? result : cli_run(&options);
}
#endif
