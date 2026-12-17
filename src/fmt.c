/* fmt.c - tiny number formatting, no libc printf needed. */
#include "fmt.h"

char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    return p;
}

/* Write sign + digits of 'mag' right-aligned in 'width' characters. */
static char *put_digits(char *p, uint32_t mag, char sign, int min_digits, int width,
                        int point_pos)
{
    char tmp[16];
    int n = 0;

    do {                                   /* digits come out in reverse order */
        if (n == point_pos) tmp[n++] = '.';
        tmp[n++] = (char)('0' + mag % 10);
        mag /= 10;
    } while (mag || n < min_digits);
    if (sign) tmp[n++] = sign;

    while (width-- > n) *p++ = ' ';        /* pad on the left */
    while (n) *p++ = tmp[--n];
    return p;
}

char *put_int(char *p, int32_t v, int width)
{
    uint32_t mag = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
    return put_digits(p, mag, v < 0 ? '-' : 0, 1, width, -1);
}

char *put_fixed(char *p, float v, int decimals, int width)
{
    static const float scale[] = { 1, 10, 100, 1000 };
    if (decimals > 3) decimals = 3;

    char sign = (v < 0) ? '-' : '+';
    if (v < 0) v = -v;
    if (v > 999999.0f) v = 999999.0f;

    uint32_t mag = (uint32_t)(v * scale[decimals] + 0.5f);   /* round */
    /* min digits = decimals + 1 so 0.05 prints as "0.05", not ".05" */
    return put_digits(p, mag, sign, decimals + 1 + (decimals ? 1 : 0), width,
                      decimals ? decimals : -1);
}
