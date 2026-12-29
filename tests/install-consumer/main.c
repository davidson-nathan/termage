#include <termage.h>
int main(void)
{
    termage_context *context = NULL;
    if (!termage_version() || termage_context_create(&context, NULL) != TERMAGE_STATUS_OK) return 1;
    termage_context_destroy(context);
    return 0;
}
