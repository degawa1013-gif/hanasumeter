/* 標準入力の声を 20 ms ずつ処理。終わりを見つけた時刻（ms）と理由を標準エラーへ、処理後の声を標準出力へ。引数: 先に聞かせておく音（前の会話） */
#include <stdio.h>
#include "hana_hear.h"
static hana_hear_t s;
static float hp, last;
static bool read20(FILE *f, int16_t *b) {
    if (fread(b, 2, 320, f) != 320) return false;
    for (int i = 0; i < 320; i++) { float x = b[i]; hp = 0.955f * (hp + x - last); last = x; b[i] = (short)hp; }   /* 実機と同じ低音切り（hana_voice.c） */
    return true;
}
int main(int c, char **v) {
    int16_t b[320]; int t = 0, at = -1, how = 0;
    if (c > 1) { FILE *f = fopen(v[1], "rb"); if (!f) return 1; hana_hear_start(&s); while (read20(f, b)) hana_hear_run(&s, b, 320); fclose(f); hp = last = 0; }
    hana_hear_start(&s);
    while (read20(stdin, b)) {
        hana_hear_end_t e = hana_hear_run(&s, b, 320); t += 20;
        if (e && at < 0) { at = t; how = e; }
        fwrite(b, 2, 320, stdout);
    }
    fprintf(stderr, "%d %d %d\n", at, how, hana_hear_speech(&s));
}
