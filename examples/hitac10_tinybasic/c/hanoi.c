#ifdef __HITAC10__
int putchar(int c);
int puts(const char *s);
void putint(int v);
#else
#include <stdio.h>
static void putint(int v) { printf("%d", v); }
#endif

static int moves;

static void hanoi(int n, int a, int b, int c) {
    if (n <= 0) return;
    hanoi(n - 1, a, c, b);
    moves++;
    putchar(a); putchar('-'); putchar('>'); putchar(c); putchar(' ');
    if (moves % 5 == 0) putchar('\n');
    hanoi(n - 1, b, a, c);
}

int main(void) {
    puts("HANOI:");
    hanoi(4, 'A', 'B', 'C');
    putchar('M'); putchar('O'); putchar('V'); putchar('E'); putchar('S'); putchar('=');
    putint(moves);
    putchar('\n');
    return 0;
}
