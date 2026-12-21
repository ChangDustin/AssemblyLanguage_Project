/* check.h — 測試小工具（兩人共用）：CHECK 計數 + 檢查 asm 函式有沒有遵守 cdecl 保存暫存器 */
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>

static int checks, fails;
#define CHECK(cond) do { checks++; if (!(cond)) { fails++; printf("  FAIL (line %d): %s\n", __LINE__, #cond); } } while (0)

/* 呼叫 fn(a, b)，回傳 1 = EBX/ESI/EDI 都沒被破壞。（MSVC x86 inline asm）
 * asm 函式裡用到 EBX/ESI/EDI 卻忘了寫 USES，這裡就會抓到。 */
static int preserves(void *fn, int a, int b) {
    int ok;
    __asm {
        push ebx
        push esi
        push edi
        mov  ebx, 0B0B0B0Bh
        mov  esi, 05050505h
        mov  edi, 0D0D0D0Dh
        push b
        push a
        call fn
        add  esp, 8
        xor  eax, eax
        cmp  ebx, 0B0B0B0Bh
        jne  done
        cmp  esi, 05050505h
        jne  done
        cmp  edi, 0D0D0D0Dh
        jne  done
        inc  eax
    done:
        mov  ok, eax
        pop  edi
        pop  esi
        pop  ebx
    }
    return ok;
}

static int report(const char *name) {
    printf("%s: %d/%d checks passed%s\n", name, checks - fails, checks, fails ? "  <-- FAILED" : "  OK");
    return fails != 0;
}
#endif
