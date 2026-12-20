#ifndef SYSTEMFONTS_H
#define SYSTEMFONTS_H

// System-font loading hooks for the shared MuPDF context.
//
// The trimmed libmupdf overlay embeds only the Base-14 + SIL fonts, so any
// document without embedded glyphs (reflowable EPUB/MOBI/HTML, CHM) needs
// MuPDF's system-font callbacks for CJK/emoji/other scripts. Stock MuPDF
// ships no platform loader (only its murun tool installs JS-backed ones), so
// this header provides clean-room implementations:
//
//   Windows: DirectWrite (dwrite.dll, loaded at runtime) — family/style
//            matching plus per-script coverage search via HasCharacter().
//   Linux:   fontconfig (libfontconfig.so.1, loaded via dlopen) — pattern
//            matching with family/lang/charset constraints.
//
// Both are resolved dynamically: no new link dependencies, and a missing
// library simply leaves the hooks returning NULL (the pre-existing
// behaviour). The hooks are installed once on the process-wide shared
// context (see mupdfcontext.h) and only ever run under the shared MuPDF
// lock, like every other fz_* entry point.

#include <mupdf/fitz.h>
#include <mupdf/ucdn.h>

#include <string>
#include <vector>

// Platform headers must stay at file scope (never inside the namespace):
// windows.h/dwrite.h would otherwise declare everything inside
// systemfonts:: and its min/max macros would break unrelated headers
// included afterwards (e.g. documenttheme.h's std::max).
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwrite.h>
#include <string.h>
#elif defined(__linux__)
#include <dlfcn.h>
#endif

namespace systemfonts {
namespace detail {

// ---------------------------------------------------------------------------
// Shared tables
// ---------------------------------------------------------------------------

// One representative codepoint per script, used by the fallback hook to find
// a system font covering the script. Scripts absent here (and COMMON/LATIN,
// which the builtin fonts cover) return NULL.
struct ScriptSample {
    int script;
    unsigned codepoint;
};

inline const ScriptSample* scriptSamples(size_t& count)
{
    static const ScriptSample samples[] = {
        { UCDN_SCRIPT_HAN, 0x6F22 }, { UCDN_SCRIPT_HIRAGANA, 0x3042 },
        { UCDN_SCRIPT_KATAKANA, 0x30A2 }, { UCDN_SCRIPT_HANGUL, 0xAC00 },
        { UCDN_SCRIPT_ARABIC, 0x0633 }, { UCDN_SCRIPT_HEBREW, 0x05D0 },
        { UCDN_SCRIPT_CYRILLIC, 0x0436 }, { UCDN_SCRIPT_GREEK, 0x03B1 },
        { UCDN_SCRIPT_ARMENIAN, 0x0561 }, { UCDN_SCRIPT_GEORGIAN, 0x10D0 },
        { UCDN_SCRIPT_DEVANAGARI, 0x0905 }, { UCDN_SCRIPT_BENGALI, 0x0985 },
        { UCDN_SCRIPT_TAMIL, 0x0B85 }, { UCDN_SCRIPT_TELUGU, 0x0C05 },
        { UCDN_SCRIPT_KANNADA, 0x0C85 }, { UCDN_SCRIPT_MALAYALAM, 0x0D05 },
        { UCDN_SCRIPT_GUJARATI, 0x0A85 }, { UCDN_SCRIPT_GURMUKHI, 0x0A05 },
        { UCDN_SCRIPT_ORIYA, 0x0B05 }, { UCDN_SCRIPT_SINHALA, 0x0D85 },
        { UCDN_SCRIPT_THAI, 0x0E01 }, { UCDN_SCRIPT_LAO, 0x0E81 },
        { UCDN_SCRIPT_TIBETAN, 0x0F00 }, { UCDN_SCRIPT_MYANMAR, 0x1000 },
        { UCDN_SCRIPT_KHMER, 0x1780 }, { UCDN_SCRIPT_MONGOLIAN, 0x1820 },
        { UCDN_SCRIPT_ETHIOPIC, 0x1200 }, { UCDN_SCRIPT_SYRIAC, 0x0710 },
        { UCDN_SCRIPT_THAANA, 0x0780 }, { UCDN_SCRIPT_NKO, 0x07C0 },
        { UCDN_SCRIPT_CHEROKEE, 0x13A0 },
        { UCDN_SCRIPT_CANADIAN_ABORIGINAL, 0x1401 },
        { UCDN_SCRIPT_OGHAM, 0x1681 }, { UCDN_SCRIPT_RUNIC, 0x16A0 },
        { UCDN_SCRIPT_SAMARITAN, 0x0800 }, { UCDN_SCRIPT_MANDAIC, 0x0840 },
    };
    count = sizeof(samples) / sizeof(samples[0]);
    return samples;
}

inline unsigned sampleForScript(int script)
{
    size_t count = 0;
    const ScriptSample* samples = scriptSamples(count);
    for (size_t i = 0; i < count; ++i)
        if (samples[i].script == script)
            return samples[i].codepoint;
    return 0;
}

// Preferred system families per CJK ordering/language. Substring-matched
// (case-insensitive) against family names, best first. Windows uses wide
// literals; Linux passes the ASCII spellings to fontconfig.
inline const char* const* jaSerifPrefs(size_t& n)
{
    static const char* const p[] = { "Yu Mincho", "MS Mincho", "Noto Serif JP",
                                     "Noto Serif CJK JP", "Source Han Serif JP",
                                     "Hiragino Mincho" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* jaSansPrefs(size_t& n)
{
    static const char* const p[] = { "Yu Gothic", "MS Gothic", "Meiryo",
                                     "Noto Sans JP", "Noto Sans CJK JP",
                                     "Hiragino Sans", "Takao" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* koSerifPrefs(size_t& n)
{
    static const char* const p[] = { "Batang", "Noto Serif KR",
                                     "Source Han Serif KR", "Gungsuh" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* koSansPrefs(size_t& n)
{
    static const char* const p[] = { "Malgun Gothic", "Noto Sans KR",
                                     "Source Han Sans KR", "AppleGothic" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* scSerifPrefs(size_t& n)
{
    static const char* const p[] = { "SimSun", "Noto Serif SC",
                                     "Noto Serif CJK SC", "Source Han Serif SC" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* scSansPrefs(size_t& n)
{
    static const char* const p[] = { "Microsoft YaHei", "SimHei", "Noto Sans SC",
                                     "Noto Sans CJK SC", "Source Han Sans SC" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* tcSerifPrefs(size_t& n)
{
    static const char* const p[] = { "PMingLiU", "MingLiU", "Noto Serif TC",
                                     "Noto Serif CJK TC", "Source Han Serif TC" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* tcSansPrefs(size_t& n)
{
    static const char* const p[] = { "Microsoft JhengHei", "Noto Sans TC",
                                     "Noto Sans CJK TC", "Source Han Sans TC" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}
inline const char* const* urduPrefs(size_t& n)
{
    static const char* const p[] = { "Noto Nastaliq Urdu", "Traditional Arabic" };
    n = sizeof(p) / sizeof(p[0]);
    return p;
}

// Preference list for a CJK ordering (assertion-free: unknown ordering gets
// the Japanese lists as the historical default).
inline const char* const* cjkPrefs(int ordering, int serif, size_t& n)
{
    switch (ordering) {
    case FZ_ADOBE_KOREA:
        return serif ? koSerifPrefs(n) : koSansPrefs(n);
    case FZ_ADOBE_GB:
        return serif ? scSerifPrefs(n) : scSansPrefs(n);
    case FZ_ADOBE_CNS:
        return serif ? tcSerifPrefs(n) : tcSansPrefs(n);
    case FZ_ADOBE_JAPAN:
    default:
        return serif ? jaSerifPrefs(n) : jaSansPrefs(n);
    }
}

// fontconfig language tag for a CJK ordering.
inline const char* cjkLangTag(int ordering)
{
    switch (ordering) {
    case FZ_ADOBE_KOREA:
        return "ko";
    case FZ_ADOBE_GB:
        return "zh-cn";
    case FZ_ADOBE_CNS:
        return "zh-tw";
    case FZ_ADOBE_JAPAN:
    default:
        return "ja";
    }
}

// fontconfig language tag for a MuPDF fallback (script, language) pair, or
// nullptr when the script alone (via its sample codepoint) must decide.
inline const char* fallbackLangTag(int script, int language)
{
    switch (language) {
    case FZ_LANG_ja:
        return "ja";
    case FZ_LANG_ko:
        return "ko";
    case FZ_LANG_zh_Hans:
        return "zh-cn";
    case FZ_LANG_zh_Hant:
        return "zh-tw";
    case FZ_LANG_ur:
    case FZ_LANG_urd:
        return "ur";
    default:
        break;
    }
    switch (script) {
    case UCDN_SCRIPT_HIRAGANA:
    case UCDN_SCRIPT_KATAKANA:
        return "ja";
    case UCDN_SCRIPT_HANGUL:
        return "ko";
    case UCDN_SCRIPT_HAN:
        return "zh-cn";
    case UCDN_SCRIPT_ARABIC:
        return "ar";
    case UCDN_SCRIPT_HEBREW:
        return "he";
    case UCDN_SCRIPT_CYRILLIC:
        return "ru";
    case UCDN_SCRIPT_GREEK:
        return "el";
    case UCDN_SCRIPT_ARMENIAN:
        return "hy";
    case UCDN_SCRIPT_GEORGIAN:
        return "ka";
    case UCDN_SCRIPT_DEVANAGARI:
        return "hi";
    case UCDN_SCRIPT_BENGALI:
        return "bn";
    case UCDN_SCRIPT_TAMIL:
        return "ta";
    case UCDN_SCRIPT_THAI:
        return "th";
    default:
        return nullptr;
    }
}

} // namespace detail

#if defined(_WIN32)

// ---------------------------------------------------------------------------
// Windows / DirectWrite implementation (dwrite.dll loaded at runtime)
// ---------------------------------------------------------------------------

namespace detail {

struct DwEnv {
    bool tried = false;
    bool ok = false;
    IDWriteFactory* factory = nullptr;
    IDWriteFontCollection* collection = nullptr;
};

inline DwEnv& dwEnv()
{
    static DwEnv env;
    if (!env.tried) {
        env.tried = true;
        typedef HRESULT(WINAPI * PFN_DirectWriteCreateFactory)(
            DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
        HMODULE lib = LoadLibraryW(L"dwrite.dll");
        if (!lib)
            return env;
        auto createFactory =
            reinterpret_cast<PFN_DirectWriteCreateFactory>(
                // The dwrite.dll export is spelled DWriteCreateFactory.
                GetProcAddress(lib, "DWriteCreateFactory"));
        if (!createFactory)
            return env;
        if (SUCCEEDED(createFactory(DWRITE_FACTORY_TYPE_SHARED,
                                      __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown**>(&env.factory))) &&
            env.factory) {
            if (SUCCEEDED(env.factory->GetSystemFontCollection(
                    &env.collection, FALSE)) &&
                env.collection)
                env.ok = true;
        }
    }
    return env;
}

template <typename T>
inline void dwRelease(T* p)
{
    if (p)
        p->Release();
}

inline std::wstring wideFromUtf8(const char* s)
{
    if (!s || !*s)
        return std::wstring();
    int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (need <= 0)
        return std::wstring();
    std::wstring out(static_cast<size_t>(need - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out.data(), need);
    return out;
}

// Case-insensitive substring test (ASCII needle).
inline bool containsCi(const std::wstring& haystack, const char* needleAscii)
{
    if (!needleAscii || !*needleAscii)
        return false;
    const size_t nlen = std::string(needleAscii).size();
    if (haystack.size() < nlen)
        return false;
    for (size_t i = 0; i + nlen <= haystack.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < nlen; ++j) {
            wchar_t a = haystack[i + j];
            wchar_t b = static_cast<wchar_t>(needleAscii[j]);
            if (a >= L'A' && a <= L'Z')
                a = static_cast<wchar_t>(a - L'A' + L'a');
            if (b >= L'A' && b <= L'Z')
                b = static_cast<wchar_t>(b - L'A' + L'a');
            if (a != b) {
                match = false;
                break;
            }
        }
        if (match)
            return true;
    }
    return false;
}

inline std::wstring familyNameOf(IDWriteFontFamily* family)
{
    IDWriteLocalizedStrings* names = nullptr;
    if (FAILED(family->GetFamilyNames(&names)) || !names)
        return std::wstring();
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (SUCCEEDED(names->FindLocaleName(L"en-us", &index, &exists)) && !exists)
        index = 0;
    UINT32 len = 0;
    std::wstring out;
    if (SUCCEEDED(names->GetStringLength(index, &len))) {
        std::vector<wchar_t> buf(static_cast<size_t>(len) + 1);
        if (SUCCEEDED(names->GetString(index, buf.data(), len + 1)))
            out.assign(buf.data(), len);
    }
    dwRelease(names);
    return out;
}

// Load an fz_font from a DirectWrite face: resolve its on-disk path through
// the local font file loader and hand MuPDF an owned buffer.
inline fz_font* fontFromFace(fz_context* ctx, IDWriteFontFace* face)
{
    // IDWriteFontFace::GetFiles takes an in/out count: probe with no buffer,
    // then fetch exactly what is there (a face is normally one file).
    UINT32 fileCount = 0;
    if (FAILED(face->GetFiles(&fileCount, nullptr)) || fileCount < 1)
        return nullptr;
    std::vector<IDWriteFontFile*> files(fileCount, nullptr);
    if (FAILED(face->GetFiles(&fileCount, files.data())) || files.empty() ||
        !files[0])
        return nullptr;

    IDWriteLocalFontFileLoader* loader = nullptr;
    std::wstring path;
    bool havePath = false;
    {
        // Resolve the file's own loader and narrow it to the local loader.
        IDWriteFontFileLoader* genericLoader = nullptr;
        if (SUCCEEDED(files[0]->GetLoader(&genericLoader)) && genericLoader) {
            genericLoader->QueryInterface(__uuidof(IDWriteLocalFontFileLoader),
                                          reinterpret_cast<void**>(&loader));
            dwRelease(genericLoader);
        }
    }
    if (loader) {
        const void* key = nullptr;
        UINT32 keySize = 0;
        UINT32 pathLen = 0;
        if (SUCCEEDED(files[0]->GetReferenceKey(&key, &keySize)) &&
            SUCCEEDED(loader->GetFilePathLengthFromKey(key, keySize, &pathLen))) {
            std::vector<wchar_t> buf(static_cast<size_t>(pathLen) + 1);
            if (SUCCEEDED(loader->GetFilePathFromKey(key, keySize, buf.data(),
                                                     pathLen + 1))) {
                path.assign(buf.data(), pathLen);
                havePath = true;
            }
        }
    }
    dwRelease(loader);
    for (IDWriteFontFile* f : files)
        dwRelease(f);
    if (!havePath || path.empty())
        return nullptr;

    fz_font* font = nullptr;
    fz_stream* stm = nullptr;
    fz_buffer* buffer = nullptr;
    fz_var(stm);
    fz_var(buffer);
    fz_var(font);
    fz_try(ctx) {
        stm = fz_open_file_w(ctx, path.c_str());
        buffer = fz_read_all(ctx, stm, 0);
        font = fz_new_font_from_buffer(ctx, nullptr, buffer,
                                       static_cast<int>(face->GetIndex()), 0);
    }
    fz_catch(ctx) { font = nullptr; }
    if (buffer)
        fz_drop_buffer(ctx, buffer);
    if (stm)
        fz_drop_stream(ctx, stm);
    return font;
}

// Best system font whose face covers `codepoint`. Preference rank dominates;
// style mismatches break ties. Returns an owned (AddRef'ed) font or NULL.
inline IDWriteFont* findFontForChar(unsigned codepoint,
                                    const char* const* prefs, size_t prefCount,
                                    int bold, int italic)
{
    DwEnv& env = dwEnv();
    if (!env.ok || !env.collection)
        return nullptr;
    const UINT32 wantWeight = bold ? 700u : 400u;
    const DWRITE_FONT_STYLE wantStyle =
        italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
    const long long kNoPref = 1000000;
    long long bestScore = kNoPref * 2;
    IDWriteFont* best = nullptr;

    const UINT32 familyCount = env.collection->GetFontFamilyCount();
    for (UINT32 fi = 0; fi < familyCount; ++fi) {
        IDWriteFontFamily* family = nullptr;
        if (FAILED(env.collection->GetFontFamily(fi, &family)) || !family)
            continue;
        const std::wstring name = familyNameOf(family);
        long long rank = kNoPref;
        for (size_t pi = 0; pi < prefCount; ++pi) {
            if (containsCi(name, prefs[pi])) {
                rank = static_cast<long long>(pi);
                break;
            }
        }
        const UINT32 fontCount = family->GetFontCount();
        for (UINT32 ji = 0; ji < fontCount; ++ji) {
            IDWriteFont* font = nullptr;
            if (FAILED(family->GetFont(ji, &font)) || !font)
                continue;
            BOOL has = FALSE;
            long long score = -1;
            if (SUCCEEDED(font->HasCharacter(codepoint, &has)) && has) {
                const int weightDiff =
                    static_cast<int>(font->GetWeight()) <
                            static_cast<int>(wantWeight)
                        ? static_cast<int>(wantWeight) -
                              static_cast<int>(font->GetWeight())
                        : static_cast<int>(font->GetWeight()) -
                              static_cast<int>(wantWeight);
                const int stylePenalty =
                    (font->GetStyle() == wantStyle) ? 0 : 10000;
                score = rank * 100000LL + stylePenalty + weightDiff * 10;
            }
            if (score >= 0 && score < bestScore) {
                dwRelease(best);
                best = font; // take ownership of the AddRef'ed pointer
                bestScore = score;
                if (score == 0)
                    break;
            } else {
                dwRelease(font);
            }
        }
        dwRelease(family);
        if (bestScore == 0)
            break;
    }
    return best;
}

inline fz_font* loadByFamily(fz_context* ctx, const std::wstring& familyName,
                             int bold, int italic)
{
    DwEnv& env = dwEnv();
    if (!env.ok || !env.collection)
        return nullptr;
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (FAILED(env.collection->FindFamilyName(familyName.c_str(), &index,
                                               &exists)) ||
        !exists)
        return nullptr;
    IDWriteFontFamily* family = nullptr;
    if (FAILED(env.collection->GetFontFamily(index, &family)) || !family)
        return nullptr;
    IDWriteFontList* matching = nullptr;
    fz_font* result = nullptr;
    const DWRITE_FONT_WEIGHT weight =
        bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
    const DWRITE_FONT_STYLE style =
        italic ? DWRITE_FONT_STYLE_OBLIQUE : DWRITE_FONT_STYLE_NORMAL;
    if (SUCCEEDED(family->GetMatchingFonts(weight, DWRITE_FONT_STRETCH_NORMAL,
                                           style, &matching)) &&
        matching &&
        matching->GetFontCount() > 0) {
        IDWriteFont* font = nullptr;
        if (SUCCEEDED(matching->GetFont(0, &font)) && font) {
            IDWriteFontFace* face = nullptr;
            if (SUCCEEDED(font->CreateFontFace(&face)) && face) {
                result = fontFromFace(ctx, face);
                dwRelease(face);
            }
            dwRelease(font);
        }
    }
    dwRelease(matching);
    dwRelease(family);
    return result;
}

inline fz_font* loadFontImpl(fz_context* ctx, const char* name, int bold,
                             int italic)
{
    if (!name || !*name)
        return nullptr;
    // CSS generic families have no DirectWrite family by that name.
    const char* family = name;
    if (_stricmp(name, "serif") == 0)
        family = "Times New Roman";
    else if (_stricmp(name, "sans-serif") == 0)
        family = "Arial";
    else if (_stricmp(name, "monospace") == 0)
        family = "Consolas";
    return loadByFamily(ctx, wideFromUtf8(family), bold, italic);
}

inline fz_font* loadCjkImpl(fz_context* ctx, int ordering, int serif)
{
    size_t n = 0;
    const char* const* prefs = cjkPrefs(ordering, serif, n);
    IDWriteFont* font = findFontForChar(0x6F22, prefs, n, 0, 0);
    if (!font)
        return nullptr;
    IDWriteFontFace* face = nullptr;
    fz_font* result = nullptr;
    if (SUCCEEDED(font->CreateFontFace(&face)) && face) {
        result = fontFromFace(ctx, face);
        dwRelease(face);
    }
    dwRelease(font);
    return result;
}

inline fz_font* loadFallbackImpl(fz_context* ctx, int script, int language,
                                 int serif, int bold, int italic)
{
    const unsigned cp = sampleForScript(script);
    if (!cp)
        return nullptr;
    const char* const* prefs = nullptr;
    size_t n = 0;
    if (language == FZ_LANG_ja || script == UCDN_SCRIPT_HIRAGANA ||
        script == UCDN_SCRIPT_KATAKANA)
        prefs = serif ? jaSerifPrefs(n) : jaSansPrefs(n);
    else if (language == FZ_LANG_ko || script == UCDN_SCRIPT_HANGUL)
        prefs = serif ? koSerifPrefs(n) : koSansPrefs(n);
    else if (language == FZ_LANG_zh_Hans || language == FZ_LANG_zh)
        prefs = serif ? scSerifPrefs(n) : scSansPrefs(n);
    else if (language == FZ_LANG_zh_Hant)
        prefs = serif ? tcSerifPrefs(n) : tcSansPrefs(n);
    else if (language == FZ_LANG_ur || language == FZ_LANG_urd)
        prefs = urduPrefs(n);
    else if (script == UCDN_SCRIPT_HAN)
        prefs = serif ? scSerifPrefs(n) : scSansPrefs(n);
    IDWriteFont* font = findFontForChar(cp, prefs, n, bold, italic);
    if (!font)
        return nullptr;
    IDWriteFontFace* face = nullptr;
    fz_font* result = nullptr;
    if (SUCCEEDED(font->CreateFontFace(&face)) && face) {
        result = fontFromFace(ctx, face);
        dwRelease(face);
    }
    dwRelease(font);
    return result;
}

} // namespace detail

inline fz_font* loadSystemFont(fz_context* ctx, const char* name, int bold,
                               int italic, int needs_exact_metrics)
{
    (void)needs_exact_metrics;
    return detail::loadFontImpl(ctx, name, bold, italic);
}
inline fz_font* loadSystemCjkFont(fz_context* ctx, const char* name,
                                  int ordering, int serif)
{
    (void)name;
    return detail::loadCjkImpl(ctx, ordering, serif);
}
inline fz_font* loadSystemFallbackFont(fz_context* ctx, int script,
                                       int language, int serif, int bold,
                                       int italic)
{
    return detail::loadFallbackImpl(ctx, script, language, serif, bold,
                                    italic);
}

#elif !defined(_WIN32)

// ---------------------------------------------------------------------------
// Linux / fontconfig implementation (libfontconfig.so.1 loaded via dlopen)
// ---------------------------------------------------------------------------

namespace detail {

struct FcEnv {
    bool tried = false;
    bool ok = false;
    void* lib = nullptr;
    int (*FcInit)(void) = nullptr;
    void* (*FcPatternCreate)(void) = nullptr;
    void (*FcPatternDestroy)(void*) = nullptr;
    int (*FcPatternAddString)(void*, const char*, const unsigned char*) =
        nullptr;
    int (*FcPatternAddInteger)(void*, const char*, int) = nullptr;
    void* (*FcCharSetCreate)(void) = nullptr;
    int (*FcCharSetAddChar)(void*, unsigned) = nullptr;
    void* (*FcLangSetCreate)(void) = nullptr;
    int (*FcLangSetAdd)(void*, const unsigned char*) = nullptr;
    void* (*FcFontMatch)(void*, void*, int*) = nullptr;
    int (*FcPatternGetString)(void*, const char*, int,
                              const unsigned char**) = nullptr;
    int (*FcPatternGetInteger)(void*, const char*, int, int*) = nullptr;
};

inline FcEnv& fcEnv()
{
    static FcEnv env;
    if (!env.tried) {
        env.tried = true;
        env.lib = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!env.lib)
            env.lib = dlopen("libfontconfig.so", RTLD_NOW | RTLD_LOCAL);
        if (!env.lib)
            return env;
        auto sym = [&](const char* name) {
            return dlsym(env.lib, name);
        };
        env.FcInit = reinterpret_cast<decltype(env.FcInit)>(sym("FcInit"));
        env.FcPatternCreate =
            reinterpret_cast<decltype(env.FcPatternCreate)>(
                sym("FcPatternCreate"));
        env.FcPatternDestroy =
            reinterpret_cast<decltype(env.FcPatternDestroy)>(
                sym("FcPatternDestroy"));
        env.FcPatternAddString =
            reinterpret_cast<decltype(env.FcPatternAddString)>(
                sym("FcPatternAddString"));
        env.FcPatternAddInteger =
            reinterpret_cast<decltype(env.FcPatternAddInteger)>(
                sym("FcPatternAddInteger"));
        env.FcCharSetCreate =
            reinterpret_cast<decltype(env.FcCharSetCreate)>(
                sym("FcCharSetCreate"));
        env.FcCharSetAddChar =
            reinterpret_cast<decltype(env.FcCharSetAddChar)>(
                sym("FcCharSetAddChar"));
        env.FcLangSetCreate =
            reinterpret_cast<decltype(env.FcLangSetCreate)>(
                sym("FcLangSetCreate"));
        env.FcLangSetAdd =
            reinterpret_cast<decltype(env.FcLangSetAdd)>(
                sym("FcLangSetAdd"));
        env.FcFontMatch =
            reinterpret_cast<decltype(env.FcFontMatch)>(sym("FcFontMatch"));
        env.FcPatternGetString =
            reinterpret_cast<decltype(env.FcPatternGetString)>(
                sym("FcPatternGetString"));
        env.FcPatternGetInteger =
            reinterpret_cast<decltype(env.FcPatternGetInteger)>(
                sym("FcPatternGetInteger"));
        env.ok = env.FcInit && env.FcPatternCreate && env.FcPatternDestroy &&
                 env.FcPatternAddString && env.FcPatternAddInteger &&
                 env.FcCharSetCreate && env.FcCharSetAddChar &&
                 env.FcLangSetCreate && env.FcLangSetAdd && env.FcFontMatch &&
                 env.FcPatternGetString && env.FcPatternGetInteger;
        if (env.ok)
            env.FcInit();
    }
    return env;
}

// Match the pattern and load the winning face from its file. Takes ownership
// of `pattern` (destroyed here). Charset/langset objects handed to the
// pattern are intentionally leaked: fontconfig patterns reference them, and
// the sets are tiny and few (MuPDF caches the resulting font per script).
inline fz_font* loadMatched(fz_context* ctx, void* pattern)
{
    FcEnv& env = fcEnv();
    if (!pattern)
        return nullptr;
    int result = -1;
    void* matched = env.FcFontMatch(nullptr, pattern, &result);
    env.FcPatternDestroy(pattern);
    if (!matched || result != 0) { // FcResultMatch == 0
        if (matched)
            env.FcPatternDestroy(matched);
        return nullptr;
    }
    const unsigned char* file = nullptr;
    int index = 0;
    const bool haveFile =
        env.FcPatternGetString(matched, "file", 0, &file) == 0 && file;
    if (env.FcPatternGetInteger(matched, "index", 0, &index) != 0)
        index = 0;
    std::string path = haveFile ? reinterpret_cast<const char*>(file) : "";
    env.FcPatternDestroy(matched);
    if (path.empty())
        return nullptr;
    fz_font* font = nullptr;
    fz_var(font);
    fz_try(ctx) {
        font = fz_new_font_from_file(ctx, nullptr, path.c_str(), index, 0);
    }
    fz_catch(ctx) { font = nullptr; }
    return font;
}

inline void addLang(void* pattern, const char* lang)
{
    FcEnv& env = fcEnv();
    void* set = env.FcLangSetCreate();
    if (!set)
        return;
    env.FcLangSetAdd(set,
                     reinterpret_cast<const unsigned char*>(lang));
    // Pattern takes ownership (leaked set, see loadMatched note).
    typedef int (*PFN_AddLangSet)(void*, const char*, const void*);
    auto addLangSet = reinterpret_cast<PFN_AddLangSet>(
        dlsym(env.lib, "FcPatternAddLangSet"));
    if (addLangSet)
        addLangSet(pattern, "lang", set);
    // If the symbol is unavailable the constraint is simply dropped.
}

inline void addCharset(void* pattern, unsigned codepoint)
{
    FcEnv& env = fcEnv();
    void* set = env.FcCharSetCreate();
    if (!set)
        return;
    env.FcCharSetAddChar(set, codepoint);
    typedef int (*PFN_AddCharSet)(void*, const char*, const void*);
    auto addCharSet = reinterpret_cast<PFN_AddCharSet>(
        dlsym(env.lib, "FcPatternAddCharSet"));
    if (addCharSet)
        addCharSet(pattern, "charset", set);
}

inline void* newPattern(const char* family, int bold, int italic)
{
    FcEnv& env = fcEnv();
    void* pattern = env.FcPatternCreate();
    if (!pattern)
        return nullptr;
    if (family && *family)
        env.FcPatternAddString(
            pattern, "family",
            reinterpret_cast<const unsigned char*>(family));
    if (bold)
        env.FcPatternAddInteger(pattern, "weight", 200); // FC_WEIGHT_BOLD
    if (italic)
        env.FcPatternAddInteger(pattern, "slant", 100); // FC_SLANT_ITALIC
    return pattern;
}

inline fz_font* loadFontImpl(fz_context* ctx, const char* name, int bold,
                             int italic)
{
    if (!fcEnv().ok || !name || !*name)
        return nullptr;
    // fontconfig resolves the CSS generic names itself via its alias config.
    return loadMatched(ctx, newPattern(name, bold, italic));
}

inline fz_font* loadCjkImpl(fz_context* ctx, int ordering, int serif)
{
    if (!fcEnv().ok)
        return nullptr;
    void* pattern = newPattern(serif ? "serif" : "sans-serif", 0, 0);
    addLang(pattern, cjkLangTag(ordering));
    addCharset(pattern, 0x6F22);
    return loadMatched(ctx, pattern);
}

inline fz_font* loadFallbackImpl(fz_context* ctx, int script, int language,
                                 int serif, int bold, int italic)
{
    if (!fcEnv().ok)
        return nullptr;
    const unsigned cp = sampleForScript(script);
    if (!cp)
        return nullptr;
    void* pattern =
        newPattern(serif ? "serif" : "sans-serif", bold, italic);
    if (const char* lang = fallbackLangTag(script, language))
        addLang(pattern, lang);
    addCharset(pattern, cp);
    return loadMatched(ctx, pattern);
}

} // namespace detail

inline fz_font* loadSystemFont(fz_context* ctx, const char* name, int bold,
                               int italic, int needs_exact_metrics)
{
    (void)needs_exact_metrics;
    return detail::loadFontImpl(ctx, name, bold, italic);
}
inline fz_font* loadSystemCjkFont(fz_context* ctx, const char* name,
                                  int ordering, int serif)
{
    (void)name;
    return detail::loadCjkImpl(ctx, ordering, serif);
}
inline fz_font* loadSystemFallbackFont(fz_context* ctx, int script,
                                       int language, int serif, int bold,
                                       int italic)
{
    return detail::loadFallbackImpl(ctx, script, language, serif, bold,
                                    italic);
}

#else

inline fz_font* loadSystemFont(fz_context*, const char*, int, int, int)
{
    return nullptr;
}
inline fz_font* loadSystemCjkFont(fz_context*, const char*, int, int)
{
    return nullptr;
}
inline fz_font* loadSystemFallbackFont(fz_context*, int, int, int, int, int)
{
    return nullptr;
}

#endif

// Install the platform system-font hooks on a MuPDF context. Callers must
// hold the shared MuPDF lock (as every other fz_* call does); the hooks
// themselves run inside later fz_* calls under that same guarantee.
inline void install(fz_context* ctx)
{
    if (!ctx)
        return;
    // On platforms without an implementation the hooks above are stubs
    // returning NULL, which preserves the historical behaviour.
    fz_install_load_system_font_funcs(ctx, &loadSystemFont, &loadSystemCjkFont,
                                      &loadSystemFallbackFont);
}

} // namespace systemfonts

#endif // SYSTEMFONTS_H
