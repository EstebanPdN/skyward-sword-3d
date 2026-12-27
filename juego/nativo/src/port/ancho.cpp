// The console's C library holds a wide letter in 32 bits; the game's texts, as on the disc, take 16. These take the
// place of its functions when linking: with the library's own, "%d" would be written as it stands.
#include <cstdarg>
#include <cstddef>
#include <cstdio>

extern "C" {

std::size_t wcslen(const wchar_t* s) {
    const wchar_t* e = s;
    while (*e) ++e;
    return std::size_t(e - s);
}

wchar_t* wcsncpy(wchar_t* to, const wchar_t* from, std::size_t n) {
    std::size_t i = 0;
    for (; i < n && from[i]; ++i) to[i] = from[i];
    for (; i < n; ++i) to[i] = 0;
    return to;
}

// Whole numbers are all the game puts into its texts this way: %d, %2d, %02d.
int vswprintf(wchar_t* to, std::size_t room, const wchar_t* format, std::va_list list) {
    std::size_t n = 0;
    const auto put = [&](wchar_t c) { if (n + 1 < room) to[n] = c; ++n; };
    for (; *format; ++format) {
        if (*format != L'%') { put(*format); continue; }
        char spec[8] = {'%'}, number[32];
        unsigned k = 1;
        while (++format && ((*format >= L'0' && *format <= L'9') || *format == L'-' || *format == L'+') && k < 6) spec[k++] = char(*format);
        if (!*format) break;
        if (*format == L'%') { put(L'%'); continue; }
        spec[k] = char(*format);
        std::snprintf(number, sizeof number, spec, va_arg(list, int));
        for (const char* c = number; *c; ++c) put(wchar_t(*c));
    }
    if (room) to[n < room ? n : room - 1] = 0;
    return n < room ? int(n) : -1;
}

int swprintf(wchar_t* to, std::size_t room, const wchar_t* format, ...) {
    std::va_list list;
    va_start(list, format);
    const int n = vswprintf(to, room, format, list);
    va_end(list);
    return n;
}

} // extern "C"
