/* fmt.h - tiny number-to-text helpers (instead of the large printf/sprintf).
 * Each function writes at p and returns the new end, so calls chain:
 *     char line[40], *p = line;
 *     p = put_str(p, "X=");  p = put_fixed(p, 12.34f, 1, 7);  *p = 0;   */
#ifndef FMT_H
#define FMT_H

#include <stdint.h>

char *put_str(char *p, const char *s);
char *put_int(char *p, int32_t v, int width);               /* right-aligned */
char *put_fixed(char *p, float v, int decimals, int width); /* "+12.3", right-aligned */

#endif
