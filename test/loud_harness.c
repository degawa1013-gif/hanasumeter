#include <stdio.h>
#include <stdlib.h>
#include "hana_loud.h"
int main(int argc, char **argv) {
    hana_loud_t s; int16_t b[160]; size_t n; hana_loud_reset(&s); (void)argc;
    while ((n = fread(b, 2, 160, stdin)) > 0) { hana_loud_run(&s, b, n, atoi(argv[1])); fwrite(b, 2, n, stdout); }
}
