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
static const uintptr_t A_ASSIGN = 0x43f290;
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
    void *r = ((fmt_str_t)0x4884e0)(out, fmt);
    strip_ws((uint8_t *)r);
    return r;
}

static const wchar_t g_title_fmt[] = L"<span style=\"text-align:center;color:#ffe0a543\">%1% %3% %2%</span>";

void itemname_init(void)
{
    static const uint8_t ebp_ = 0x55, esi_ = 0x56, edi_ = 0x57, x_ = 'x';
    /* resolution list "%d \xd7 %d %dHz": 0xd7 is "×" in cp1252 but half-width katakana in cp932 */
    if (check_bytes(0xb57228, "25 64 20 d7 20 25 64 20 25 64 48 7a")) patch_bytes(0xb5722b, &x_, 1);
    if (check_bytes(0xb57238, "25 64 20 d7 20 25 64 20 25 64 48 7a")) patch_bytes(0xb5723b, &x_, 1);
    const wchar_t *fmt = (const wchar_t *)0xb6add0;
    if (check_bytes(0x6496f8, "56 50") && check_bytes(0x649727, "55 50") && check_bytes(0x6497e8, "e8 a3 5a df ff")) {
        patch_bytes(0x6496f8, &ebp_, 1);
        patch_bytes(0x649727, &esi_, 1);
        patch_call(0x6497e8, assign_stub);
        dlog("itemname: site 1");
    }
    if (check_bytes(0x64b15b, "56 50") && check_bytes(0x64b18d, "57 50") && check_bytes(0x64b1ba, "e8 d1 40 df ff")) {
        patch_bytes(0x64b15b, &edi_, 1);
        patch_bytes(0x64b18d, &esi_, 1);
        patch_call(0x64b1ba, assign_stub);
        dlog("itemname: site 2");
    }
    if (check_bytes(0xca8c5c, "d0 ad b6 00") && !wcscmp(fmt + wcslen(fmt) - 18, L"%1% %2% %3%</span>") &&
        check_bytes(0x6d6c84, "e8 57 18 db ff") && check_bytes(0x6d6d11, "e8 ca 17 db ff")) {
        const wchar_t *p = g_title_fmt;
        patch_bytes(0xca8c5c, &p, 4);
        patch_call(0x6d6c84, fmt_str);
        patch_call(0x6d6d11, fmt_str);
        dlog("itemname: title");
    }
}
