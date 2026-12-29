#ifndef TERMAGE_TEST_CLEANUP_H
#define TERMAGE_TEST_CLEANUP_H

/* Tests using this check must release owned resources at the cleanup label. */
#define CHECK_CLEANUP(cond)                                                                        \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);                       \
            goto cleanup;                                                                          \
        }                                                                                          \
    } while (0)

#endif
