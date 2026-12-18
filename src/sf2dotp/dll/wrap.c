/* Line breaking between Japanese characters.
   The rich-text layout (0x48ea..) takes words from the tokenizer 0x4ddd60,
   which only ends a word at a char <= 0x20, '<' or '&'. We also end it between
   two characters where a Japanese line break is allowed (with kinsoku rules). */
#include "sf2jp.h"

static int is_cjk(unsigned c)
{
    return (c >= 0x2e80 && c <= 0x9fff) || (c >= 0xf900 && c <= 0xfaff) ||
           (c >= 0xff00 && c <= 0xffef) || c == 0x2026 || c == 0x2025 || c == 0x2015 || c == 0x2014;
}

/* may not start a line */
static int no_start(unsigned c)
{
    static const wchar_t s[] =
        L"、。，．・：；？！ー」』）】〕〉》〙〗ゝゞヽヾ々〻…‥―～〜"
        L"ぁぃぅぇぉっゃゅょゎゕゖァィゥェォッャュョヮヵヶㇰㇱㇲㇳㇴㇵㇶㇷㇸㇹㇺㇻㇼㇽㇾㇿ"
        L"！），．：；？］｝｡｣､･ｰ゛゜"
        L")]},.!?:;'\"%";
    const wchar_t *p;
    for (p = s; *p; p++) if (*p == c) return 1;
    return 0;
}
/* may not end a line */
static int no_end(unsigned c)
{
    static const wchar_t s[] = L"「『（【〔〈《〘〖（［｛｢([{";
    const wchar_t *p;
    for (p = s; *p; p++) if (*p == c) return 1;
    return 0;
}

static int is_kata(unsigned c)
{
    return (c >= 0x30a1 && c <= 0x30fa) || c == 0x30fc || c == 0x30fd || c == 0x30fe;
}

static int __cdecl can_break(unsigned prev, unsigned next)
{
    if (!is_cjk(prev) && !is_cjk(next)) return 0;
    /* keep katakana words (names) whole: "ヤンドリム・ウィンドハンマー" breaks only after the dot */
    if (is_kata(prev) && is_kata(next)) return 0;
    if (no_start(next) || no_end(prev)) return 0;
    /* keep runs of dashes / ellipses together */
    if (prev == next && (prev == 0x2015 || prev == 0x2014 || prev == 0x2026 || prev == 0x2025)) return 0;
    return 1;
}

/* replaces 0x4dde05: mov ax,[ecx]; cmp ax,0x20; ja 0x4dddb7 (falls to 0x4dde0e) */
static uintptr_t A_LOOP, A_DONE;   /* ja の行き先、ja の次 */
static __declspec(naked) void word_end_stub(void)
{
    __asm {
        push ecx
        push edx
        movzx eax, word ptr [ecx]
        movzx edx, word ptr [ecx - 2]
        push eax
        push edx
        call can_break
        add esp, 8
        pop edx
        pop ecx
        test eax, eax
        jnz done
        mov ax, word ptr [ecx]
        cmp ax, 0x20
        jbe done
        jmp dword ptr [A_LOOP]
    done:
        jmp dword ptr [A_DONE]
    }
}

void wrap_init(void)
{
    uintptr_t a = g_addr[S_WRAP];
    if (!a || !check_bytes(a, "66 8b 01 66 3d 20 00 77")) { dlog("wrap: bytes differ"); return; }
    A_DONE = a + 9;
    A_LOOP = A_DONE + *(int8_t *)(a + 8);
    patch_jmp(a, word_end_stub);
    dlog("wrap: hooked");
}
