#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static const char ramp16[16] = {
    ' ', '.', '\'', '`', ':', '-', '~', '=',
    '+', '*', 'o', '#', '%', '&', '$', '@'
};

int main(void) {
    int r, m;
    for (r = 0; r < 24; r++) {
        int y = -120 + r * 10;
        for (m = 0; m < 80; m++) {
            int x = -208 + m * 4;
            int a = x, b = y, k = 0;
            while (k < 15) {
                int u, v;
                if (a > 180 || a < -180 || b > 180 || b < -180) break;
                u = (a * a) / 90;
                v = (b * b) / 90;
                if (u + v > 360) break;
                b = (a * b) / 45 + y;
                a = u - v + x;
                k++;
            }
            putchar((unsigned char)ramp16[k]);
        }
        putchar('\n');
    }
    return 0;
}
