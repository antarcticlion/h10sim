#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static int a[16] = { 42, 7, 99, 13, 5, 88, 21, 64, 3, 77, 18, 50, 91, 2, 36, 11 };

static void shell_sort(int *arr, int n) {
    int g, i, j, t;
    for (g = n / 2; g > 0; g /= 2) {
        for (i = g; i < n; i++) {
            t = arr[i];
            for (j = i; j >= g && arr[j - g] > t; j -= g) {
                arr[j] = arr[j - g];
            }
            arr[j] = t;
        }
    }
}

int main(void) {
    int i;
    shell_sort(a, 16);
    putchar('S'); putchar('H'); putchar('E'); putchar('L'); putchar('L'); putchar(':');
    for (i = 0; i < 16; i++) { putchar(' '); putint(a[i]); }
    putchar('\n');
    return 0;
}
