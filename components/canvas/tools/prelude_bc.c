// prelude_bc prelude.js out.bin : compiles a script to quickjs bytecode on the PC, for JS_ReadObject() + JS_EvalFunction() on the chip.
// Build it from the very same quickjs sources as the firmware; the format has no pointers or word sizes in it, so a 64-bit PC is fine.
#include "quickjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v)
{
    if (c < 3) return 2;
    FILE *f = fopen(v[1], "rb"); if (!f) return perror(v[1]), 2;
    static char s[1 << 20]; size_t n = fread(s, 1, sizeof s - 1, f); fclose(f);
    JSRuntime *rt = JS_NewRuntime(); JSContext *cx = JS_NewContext(rt);
    JSValue o = JS_Eval(cx, s, n, c > 3 ? v[3] : "prelude.js", JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(o)) { JSValue e = JS_GetException(cx); fprintf(stderr, "%s\n", JS_ToCString(cx, e)); return 1; }
    size_t k; uint8_t *b = JS_WriteObject(cx, &k, o, JS_WRITE_OBJ_BYTECODE | JS_WRITE_OBJ_STRIP_SOURCE); if (!b) return 1;
    f = fopen(v[2], "wb"); fwrite(b, 1, k, f); fclose(f); printf("%zu bytes of source -> %zu bytes of bytecode\n", n, k); return 0;
}
