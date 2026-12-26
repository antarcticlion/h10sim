#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static int a[16] = { 42, 7, 99, 13, 5, 88, 21, 64, 3, 77, 18, 50, 91, 2, 36, 11 };

static void sift_down(int p, int end) {
    for (;;) {
        int c = p * 2 + 1;
        int t;
        if (c >= end) break;
        if (c + 1 < end && a[c + 1] > a[c]) c++;
        if (a[p] >= a[c]) break;
        t = a[p]; a[p] = a[c]; a[c] = t;
        p = c;
    }
}

int main(void) {
    int i, t;
    for (i = 16 / 2 - 1; i >= 0; i--) sift_down(i, 16);
    for (i = 15; i > 0; i--) {
        t = a[0]; a[0] = a[i]; a[i] = t;
        sift_down(0, i);
    }
    putchar('H'); putchar('E'); putchar('A'); putchar('P'); putchar(':');
    for (i = 0; i < 16; i++) { putchar(' '); putint(a[i]); }
    putchar('\n');
    return 0;
}
