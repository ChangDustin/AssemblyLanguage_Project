/* loader.c — 程式載入器（組員 B，C 語言）
 * 【暫代版】組員交回自己的版本後，用 integrate.py 自動替換。
 * 把 .bin 機器碼檔讀進緩衝區，再由監控介面呼叫 ROM_Load 放進 ROM。
 */
#include <stdio.h>
#include "minipc.h"

/* 讀 path 到 buf（buf 至少 ROM_MAX*3 bytes）。回傳指令數 1..256；
   打不開、0 bytes、不是 3 的倍數、超過 768 bytes → -1 */
int load_bin(const char *path, unsigned char *buf) {
    FILE *f = fopen(path, "rb");
    size_t len;
    int extra;
    if (!f) return -1;
    len = fread(buf, 1, ROM_MAX * 3, f);
    extra = fgetc(f);                   /* 還讀得到 = 檔案超過 768 bytes */
    fclose(f);
    if (len == 0 || len % 3 || extra != EOF) return -1;
    return (int)(len / 3);
}
