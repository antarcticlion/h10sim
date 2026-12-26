#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static int a[16] = { 42, 7, 99, 13, 5, 88, 21, 64, 3, 77, 18, 50, 91, 2, 36, 11 };

static void quick_sort(int l, int r) {
    int p = a[(l + r) / 2];
    int i = l, j = r, t;
    if (l >= r) return;
    while (i <= j) {
        while (a[i] < p) i++;
        while (a[j] > p) j--;
        if (i <= j) {
            t = a[i]; a[i] = a[j]; a[j] = t;
            i++; j--;
        }
    }
    if (l < j) quick_sort(l, j);
    if (i < r) quick_sort(i, r);
}

int main(void) {
    int i;
    quick_sort(0, 15);
    putchar('Q'); putchar('U'); putchar('I'); putchar('C'); putchar('K'); putchar(':');
    for (i = 0; i < 16; i++) { putchar(' '); putint(a[i]); }
    putchar('\n');
    return 0;
}
