/* Item names: English builds "Quality Base Suffix" (Regular Sword of the Flame).
   Japanese wants "Quality Suffix Base" (上質な炎の剣), and no spaces between Japanese words.
   - 0x649698 / 0x64b0f5: name = quality + L" " + base + L" " + suffix (std::wstring concatenation).
     Swap the pushes of base and suffix, then strip the spaces in the result before it is stored.
   - 0x6d6ad0 (tooltip title): boost-style format "%1% %2% %3%" with (quality, base, suffix).
     Point it to a copy with "%1% %3% %2%", and strip the spaces in the formatted result. */
#include "sf2jp.h"

static int is_cjk(unsigned c)
{
    return (c >= 0x2e80 && c <= 0x9fff) || (c >= 0xf900 && c <= 0xfaff) ||
           (c >= 0xff00 && c <= 0xffef) || c == 0x2026 || c == 0x2025 || c == 0x2015;
}

/* MSVC 2005 std::wstring: +4 inline buffer or pointer, +0x14 size, +0x18 capacity */
static void __cdecl strip_ws(uint8_t *s)
{
    wchar_t *p;
    unsigned n, i, o = 0;
    unsigned prev = 0;
    if (!s) return;
    n = *(unsigned *)(s + 0x14);
    p = *(unsigned *)(s + 0x18) >= 8 ? *(wchar_t **)(s + 4) : (wchar_t *)(s + 4);
    if (!p || n > 4096) return;
    for (i = 0; i < n; i++) {
        wchar_t c = p[i];
        if (c == ' ') {
            unsigned j = i, next;
            while (j < n && p[j] == ' ') j++;
            next = j < n ? p[j] : 0;
            if ((prev == 0 || prev == '>' || is_cjk(prev)) && (next == 0 || next == '<' || is_cjk(next)))
                continue;               /* drop it */
            if (prev == ' ') continue;  /* collapse runs */
        }
        p[o++] = c;
        prev = c;
    }
    p[o] = 0;
    *(unsigned *)(s + 0x14) = o;
#ifdef SF2JP_TEST
    {
        char u[1024];
        WideCharToMultiByte(CP_UTF8, 0, p, -1, u, sizeof u, NULL, NULL);
        u[sizeof u - 1] = 0;
        dlog("itemname: %s", u);
    }
#endif
}

/* replaces "call 0x43f290" (wstring::assign(src, pos, count), thiscall) after the name concatenation */
static uintptr_t A_ASSIGN, A_FMTSTR;   /* 元の call の行き先（実行時に読む） */
static __declspec(naked) void assign_stub(void)
{
    __asm {
        push ecx
        mov eax, dword ptr [esp + 8]
        push eax
        call strip_ws
        add esp, 4
        pop ecx
        jmp dword ptr [A_ASSIGN]
    }
}

/* replaces "call 0x4884e0" (format -> wstring, cdecl(out, fmt)) in the tooltip title */
typedef void *(__cdecl *fmt_str_t)(void *out, void *fmt);
static void *__cdecl fmt_str(void *out, void *fmt)
{
    void *r = ((fmt_str_t)A_FMTSTR)(out, fmt);
    strip_ws((uint8_t *)r);
    return r;
}

static const wchar_t g_title_fmt[] = L"<span style=\"text-align:center;color:#ffe0a543\">%1% %3% %2%</span>";

void itemname_init(void)
{
    static const uint8_t ebp_ = 0x55, esi_ = 0x56, edi_ = 0x57, x_ = 'x';
    static const char res[] = "%d \xd7 %d %dHz";
    static const wchar_t title[] = L"<span style=\"text-align:center;color:#ffe0a543\">%1% %2% %3%</span>";
    uintptr_t a, b, c, fmt, slot;
    int i;
    /* resolution list "%d \xd7 %d %dHz" (2 copies): 0xd7 is "x" in cp1252 but half-width katakana in cp932 */
    for (i = 0; i < 2 && (a = data_find(res, sizeof res - 1)) != 0; i++) patch_bytes(a + 3, &x_, 1);
    /* Survival/coop map list: "Level: 0 - 30" -> "0 - 30" (the column header already says レベル) */
    {
        static const char lv[] = "Level: \0pg_menu_coop_addon3_maplevel";
        static const uint8_t z = 0;
        if ((a = data_find(lv, sizeof lv - 1)) != 0) patch_bytes(a, &z, 1);
    }
    a = g_addr[S_ITEM1]; b = a + 0x2f; c = a + 0xf0;
    if (a && check_bytes(a, "56 50") && check_bytes(b, "55 50") && check_bytes(c, "e8")) {
        A_ASSIGN = c + 5 + *(int32_t *)(c + 1);
        patch_bytes(a, &ebp_, 1);
        patch_bytes(b, &esi_, 1);
        patch_call(c, assign_stub);
        dlog("itemname: site 1");
    }
    a = g_addr[S_ITEM2]; b = a + 0x32; c = a + 0x5f;
    if (a && A_ASSIGN && check_bytes(a, "56 50") && check_bytes(b, "57 50") && check_bytes(c, "e8") &&
        c + 5 + *(int32_t *)(c + 1) == A_ASSIGN) {
        patch_bytes(a, &edi_, 1);
        patch_bytes(b, &esi_, 1);
        patch_call(c, assign_stub);
        dlog("itemname: site 2");
    }
    a = g_addr[S_TITLE]; b = a + 0x8d;
    fmt = data_find(title, sizeof title - 2);
    slot = data_ptr_to(fmt);
    if (a && slot && check_bytes(a, "e8") && check_bytes(b, "e8") &&
        a + 5 + *(int32_t *)(a + 1) == b + 5 + *(int32_t *)(b + 1)) {
        const wchar_t *p = g_title_fmt;
        A_FMTSTR = a + 5 + *(int32_t *)(a + 1);
        patch_bytes(slot, &p, 4);
        patch_call(a, fmt_str);
        patch_call(b, fmt_str);
        dlog("itemname: title");
    }
}
