#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static int a[16] = { 42, 7, 99, 13, 5, 88, 21, 64, 3, 77, 18, 50, 91, 2, 36, 11 };
static int tmp[16];

static void merge_sort(int l, int r) {
    int m, i, j, k;
    if (l >= r) return;
    m = (l + r) / 2;
    merge_sort(l, m);
    merge_sort(m + 1, r);
    i = l; j = m + 1; k = l;
    while (i <= m && j <= r) {
        if (a[i] <= a[j]) tmp[k++] = a[i++];
        else              tmp[k++] = a[j++];
    }
    while (i <= m) tmp[k++] = a[i++];
    while (j <= r) tmp[k++] = a[j++];
    for (k = l; k <= r; k++) a[k] = tmp[k];
}

int main(void) {
    int i;
    merge_sort(0, 15);
    putchar('M'); putchar('E'); putchar('R'); putchar('G'); putchar('E'); putchar(':');
    for (i = 0; i < 16; i++) { putchar(' '); putint(a[i]); }
    putchar('\n');
    return 0;
}
