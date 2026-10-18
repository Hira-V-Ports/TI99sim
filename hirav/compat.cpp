// compat.cpp -- the C and C++ library ti99sim's chips call, for Hira-V (Hira-V;
// not part of ti99sim).
//
// The chips are hosted C++20, compiled against newlib's and libstdc++'s
// HEADERS with neither library linked: their code addresses its data
// absolutely, which a program the loader moves cannot have (hvlink refuses
// it). FrodoC64's compat.cpp is the fuller model of this; the chips need much
// less, since the frontend reads every file itself:
//
//   - stdio: fprintf/printf/puts/fwrite to the app's console (the chips' few
//     messages), sprintf/snprintf (ti99sim's debugging text).
//   - rand: the speech chip's unvoiced excitation.
//   - <math.h> (double): sin (the speech chip's resampling filter, made once
//     at start-up), floor, ceil and fmod (its resampling, per sample).
//   - the std::__throw_* the containers name (there are no exceptions: a
//     report and exit), and newlib's _impure_ptr (what stdout and stderr read).
//
// Built with -fno-builtin, so these loops stay loops rather than becoming calls
// to themselves.
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" [[noreturn]] void hirav_sys_exit(int code);

// The frontend's console (ti99sim.cpp, through ti99_init): where the chips'
// messages go.
void (*hirav_compat_log)(const char *) = nullptr;

[[noreturn]] static void fatal(const char * what)
{
	if (hirav_compat_log) hirav_compat_log(what);
	hirav_sys_exit(1);
}

extern "C" {

// stdout and stderr are _impure_ptr->_stdout and ->_stderr, read before the
// call: something they can be read from. The FILE pointers are never used.
static struct _reent s_reent;
struct _reent * _impure_ptr = &s_reent;


/*
 *  stdio
 */

// The formats ti99sim uses: %d %i %u %x %X %c %s %p %%, with '-', '0' and a
// width, a precision for %s, and the l/ll/z/h length modifiers; %f prints as
// an integer (debugging text only).
int vsnprintf(char * out, size_t cap, const char * fmt, va_list ap)
{
	size_t n = 0;
	auto put = [&](char c) { if (n + 1 < cap) out[n] = c; ++n; };
	for (; *fmt; ++fmt) {
		if (*fmt != '%') { put(*fmt); continue; }
		++fmt;
		bool left = false, zero = false;
		for (;; ++fmt) {
			if (*fmt == '-') left = true;
			else if (*fmt == '0') zero = true;
			else break;
		}
		int width = 0, prec = -1;
		while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
		if (*fmt == '.') { prec = 0; ++fmt; while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0'); }
		int lng = 0;
		while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h') { if (*fmt != 'h') ++lng; ++fmt; }
		char tmp[24];
		const char * s = tmp;
		size_t len = 0;
		const char conv = *fmt;
		if (conv == '%') { put('%'); continue; }
		if (conv == 'c') { tmp[0] = char(va_arg(ap, int)); len = 1; }
		else if (conv == 's') { s = va_arg(ap, const char *); if (!s) s = "(null)"; len = strlen(s); if (prec >= 0 && size_t(prec) < len) len = size_t(prec); }
		else if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'x' || conv == 'X' || conv == 'p' || conv == 'f') {
			unsigned long long v;
			bool neg = false;
			if (conv == 'p') { v = uintptr_t(va_arg(ap, void *)); }
			else if (conv == 'f') { const double x = va_arg(ap, double); neg = x < 0; v = (unsigned long long)(int32_t(neg ? -x : x)); }
			else if (conv == 'd' || conv == 'i') {
				long long x = lng >= 2 ? va_arg(ap, long long) : lng ? va_arg(ap, long) : va_arg(ap, int);
				neg = x < 0; v = neg ? 0ull - (unsigned long long)x : (unsigned long long)x;
			} else {
				v = lng >= 2 ? va_arg(ap, unsigned long long) : lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
			}
			const unsigned base = (conv == 'x' || conv == 'X' || conv == 'p') ? 16 : 10;
			const char * digits = conv == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
			char rev[24]; size_t k = 0;
			// 32 bits: the chips print nothing wider, and 64-bit division is libgcc's
			uint32_t w = uint32_t(v);
			do { rev[k++] = digits[w % base]; w /= base; } while (w);
			if (neg) tmp[len++] = '-';
			if (zero && !left) while (len + k < size_t(width)) tmp[len++] = '0';
			while (k) tmp[len++] = rev[--k];
		} else { put('%'); if (conv) put(conv); else break; continue; }
		if (!left) for (size_t i = len; i < size_t(width); ++i) put(' ');
		for (size_t i = 0; i < len; ++i) put(s[i]);
		if (left) for (size_t i = len; i < size_t(width); ++i) put(' ');
	}
	if (cap) out[n < cap ? n : cap - 1] = 0;
	return int(n);
}

int snprintf(char * out, size_t cap, const char * fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	const int n = vsnprintf(out, cap, fmt, ap);
	va_end(ap);
	return n;
}

int sprintf(char * out, const char * fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	const int n = vsnprintf(out, size_t(-1) / 2, fmt, ap);
	va_end(ap);
	return n;
}

static void log_line(char * buf)
{
	size_t len = strlen(buf);
	while (len && buf[len - 1] == '\n') buf[--len] = 0;
	if (hirav_compat_log && len) hirav_compat_log(buf);
}

int fprintf(FILE *, const char * fmt, ...)
{
	char buf[256];
	va_list ap; va_start(ap, fmt);
	const int n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	log_line(buf);
	return n;
}

int printf(const char * fmt, ...)
{
	char buf[256];
	va_list ap; va_start(ap, fmt);
	const int n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	log_line(buf);
	return n;
}

// What GCC makes of fprintf(f, "constant text\n"), and of puts.
size_t fwrite(const void * data, size_t size, size_t n, FILE *)
{
	char buf[256];
	size_t len = size * n < sizeof buf - 1 ? size * n : sizeof buf - 1;
	memcpy(buf, data, len);
	buf[len] = 0;
	log_line(buf);
	return n;
}
int fputs(const char * s, FILE * f) { fwrite(s, 1, strlen(s), f); return 0; }
int puts(const char * s) { return fputs(s, nullptr); }
int fputc(int c, FILE *) { return c; }
int putchar(int c) { return c; }


/*
 *  <string.h>, rand
 */

size_t strlen(const char * s) { const char * p = s; while (*p) ++p; return size_t(p - s); }

static uint32_t s_rand = 1;
int rand(void) { s_rand = s_rand * 1103515245u + 12345u; return int((s_rand >> 16) & 0x7fff); }
void srand(unsigned seed) { s_rand = seed; }

void abort(void) { fatal("ti99: abort()"); }


/*
 *  <math.h> (double)
 */

static const double kHalfPi = 1.57079632679489661923;
static const double kMagic = 6755399441055744.0;		// 1.5 x 2^52: adding and taking it away rounds to an integer

double fabs(double x) { return x < 0 ? -x : x; }

// Whole numbers, without libm's floor or a conversion to a 64-bit integer
// (libgcc): round to nearest by kMagic, then step to the side wanted. Values
// past 2^52 are whole already.
double floor(double x)
{
	if (!(fabs(x) < 4503599627370496.0)) return x;
	const double r = (x + kMagic) - kMagic;
	return r > x ? r - 1.0 : r;
}
double ceil(double x)
{
	if (!(fabs(x) < 4503599627370496.0)) return x;
	const double r = (x + kMagic) - kMagic;
	return r < x ? r + 1.0 : r;
}
// x - y * trunc(x / y): for the resampler's small positive values
double fmod(double x, double y)
{
	const double q = x / y;
	const double t = q < 0 ? ceil(q) : floor(q);
	return x - t * y;
}

// sin and cos of x in [-pi/4, pi/4]: Taylor series to x^17 and x^16 (error
// below 1e-16 there). FrodoC64's.
static double sin_r(double x)
{
	const double x2 = x * x;
	double t = x, s = x;
	for (int k = 1; k <= 8; ++k) { t *= -x2 / ((2 * k) * (2 * k + 1)); s += t; }
	return s;
}
static double cos_r(double x)
{
	const double x2 = x * x;
	double t = 1, s = 1;
	for (int k = 1; k <= 8; ++k) { t *= -x2 / ((2 * k - 1) * (2 * k)); s += t; }
	return s;
}
double sin(double x)
{
	// x = q * pi/2 + r, |r| <= pi/4 (|x| far below 2^31 * pi/2 here: the
	// resampling filter's table, |x| <= 5 pi)
	const double q = (x / kHalfPi + kMagic) - kMagic;
	const double r = (x - q * 1.57079632679489655800) - q * 6.12323399573676603587e-17;
	switch (int32_t(q) & 3) {
		case 0: return sin_r(r);
		case 1: return cos_r(r);
		case 2: return -sin_r(r);
		default: return -cos_r(r);
	}
}


/*
 *  libgcc's 64-bit division (its version reads __clz_tab absolutely): shift
 *  and subtract, the hardware's 32-bit divide when both fit. FrodoC64's. The
 *  frontend's averages divide 64-bit totals.
 */

unsigned long long __udivdi3(unsigned long long n, unsigned long long d)
{
	if (!d) return ~0ull;
	if (!(n >> 32) && !(d >> 32)) return unsigned(n) / unsigned(d);
	unsigned long long q = 0, r = 0;
	for (int i = 63; i >= 0; --i) {
		r = (r << 1) | ((n >> i) & 1u);
		if (r >= d) { r -= d; q |= 1ull << i; }
	}
	return q;
}
unsigned long long __umoddi3(unsigned long long n, unsigned long long d) { return n - __udivdi3(n, d) * d; }
long long __divdi3(long long n, long long d)
{
	const bool neg = (n < 0) != (d < 0);
	const unsigned long long q = __udivdi3(n < 0 ? 0ull - (unsigned long long)n : (unsigned long long)n,
	                                       d < 0 ? 0ull - (unsigned long long)d : (unsigned long long)d);
	return neg ? -(long long)q : (long long)q;
}
long long __moddi3(long long n, long long d) { return n - __divdi3(n, d) * d; }

}  // extern "C"


/*
 *  The C++ library's few out-of-line pieces
 */

namespace std {
[[noreturn]] void __throw_bad_alloc() { fatal("ti99: out of memory"); }
[[noreturn]] void __throw_length_error(const char * s) { fatal(s); }
[[noreturn]] void __throw_logic_error(const char * s) { fatal(s); }
[[noreturn]] void __throw_out_of_range_fmt(const char * s, ...) { fatal(s); }
[[noreturn]] void __throw_bad_function_call() { fatal("ti99: bad function call"); }
}

// std::string's members the headers leave to the library (extern template).
#include <string>
template class std::basic_string<char>;
