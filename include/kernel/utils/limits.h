#define MY_UINT_MAX (~0U)
#define MY_ULONG_MAX (~0UL)

/* Для знакового типа (например, int) */
#define MY_INT_MAX ((int)(~0U >> 1))
#define MY_INT_MIN (-MY_INT_MAX - 1)

/* Для long */
#define MY_LONG_MAX ((long)(~0UL >> 1))
#define MY_LONG_MIN (-MY_LONG_MAX - 1)