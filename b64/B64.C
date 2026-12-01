/*
 * B64.C - Base64 encoder/decoder for DOS (and anything with a C89 compiler)
 *
 * Clean-room: written from RFC 4648 only. No third-party source consulted.
 * Target: real-mode DOS, small model (Open Watcom), 8086-safe: no int
 * wider than 16 bits assumed, no malloc, no non-C89 calls.
 *
 * Usage:  B64 E|D infile outfile [/U] [/S] [/W:n]
 *   E      encode binary -> Base64 text (CRLF line ends)
 *   D      decode Base64 text -> binary
 *   /U     URL-safe alphabet (- and _)
 *   /S     strict decode: reject bad chars, padding, lengths, trailing bits
 *   /W:n   encode line width (default 76, 0 = one line)
 *
 * ERRORLEVEL (for batch files):
 *   0 ok   1 usage   2 file I/O error   3 invalid Base64 input
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define EXIT_OK    0
#define EXIT_USAGE 1
#define EXIT_IO    2
#define EXIT_BAD   3

#define CHUNK 768                    /* multiple of 3 */

static const char STD_ALPHA[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char URL_ALPHA[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

static unsigned char buf[CHUNK];

static int put_line_end(FILE *out)
{
    return fputs("\r\n", out) == EOF ? EXIT_IO : EXIT_OK;
}

static int encode(FILE *in, FILE *out, const char *alpha, long width)
{
    long col = 0;
    size_t n, i;
    unsigned long v;
    char q[4];
    int k;

    for (;;) {
        n = fread(buf, 1, CHUNK, in);
        if (n == 0)
            break;
        for (i = 0; i < n; i += 3) {
            size_t left = n - i;
            v = (unsigned long)buf[i] << 16;
            if (left > 1) v |= (unsigned long)buf[i + 1] << 8;
            if (left > 2) v |= buf[i + 2];
            q[0] = alpha[(int)((v >> 18) & 63)];
            q[1] = alpha[(int)((v >> 12) & 63)];
            q[2] = left > 1 ? alpha[(int)((v >> 6) & 63)] : '=';
            q[3] = left > 2 ? alpha[(int)(v & 63)] : '=';
            for (k = 0; k < 4; k++) {
                if (putc(q[k], out) == EOF)
                    return EXIT_IO;
                col++;
                if (width > 0 && col == width) {
                    if (put_line_end(out)) return EXIT_IO;
                    col = 0;
                }
            }
        }
        if (n < CHUNK)
            break;
    }
    if (ferror(in))
        return EXIT_IO;
    if (col > 0 && put_line_end(out))
        return EXIT_IO;
    return EXIT_OK;
}

/* write the bytes of one group of n sextets (n = 2,3,4) */
static int emit(FILE *out, const int *s, int n, int strict)
{
    unsigned long v = ((unsigned long)s[0] << 18) | ((unsigned long)s[1] << 12);
    if (n > 2) v |= (unsigned long)s[2] << 6;
    if (n > 3) v |= (unsigned long)s[3];
    if (strict) {
        if (n == 2 && (s[1] & 15)) return EXIT_BAD;
        if (n == 3 && (s[2] & 3))  return EXIT_BAD;
    }
    if (putc((int)((v >> 16) & 255), out) == EOF) return EXIT_IO;
    if (n > 2 && putc((int)((v >> 8) & 255), out) == EOF) return EXIT_IO;
    if (n > 3 && putc((int)(v & 255), out) == EOF) return EXIT_IO;
    return EXIT_OK;
}

static int decode(FILE *in, FILE *out, const char *alpha, int strict)
{
    signed char tab[256];
    int s[4], n = 0, pad = 0, done = 0, c, i, rc;

    for (i = 0; i < 256; i++) tab[i] = -1;
    for (i = 0; i < 64; i++) tab[(unsigned char)alpha[i]] = (signed char)i;

    while ((c = getc(in)) != EOF) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x1A)
            continue;                       /* 0x1A = DOS Ctrl-Z */
        if (c == '=') {
            if (n < 2) {                    /* misplaced padding */
                if (strict) return EXIT_BAD;
                continue;
            }
            pad++;
            if (n + pad == 4) {
                if (pad > 2 && strict) return EXIT_BAD;
                if ((rc = emit(out, s, n, strict)) != EXIT_OK) return rc;
                n = 0; pad = 0; done = 1;
            }
            continue;
        }
        if (tab[c] < 0) {
            if (strict) return EXIT_BAD;
            continue;
        }
        if (pad > 0 || done) {              /* data after padding */
            if (strict) return EXIT_BAD;
            if (pad > 0) { pad = 0; }
            done = 0;
        }
        s[n++] = tab[c];
        if (n == 4) {
            if ((rc = emit(out, s, 4, strict)) != EXIT_OK) return rc;
            n = 0;
        }
    }
    if (ferror(in))
        return EXIT_IO;
    if (n > 0) {
        if (strict) return EXIT_BAD;        /* incomplete quad */
        if (n >= 2 && (rc = emit(out, s, n, 0)) != EXIT_OK) return rc;
    }
    return EXIT_OK;
}

static void usage(void)
{
    fputs("B64 - Base64 for DOS (RFC 4648)\r\n"
          "Usage: B64 E|D infile outfile [/U] [/S] [/W:n]\r\n"
          "  E encode   D decode   /U url-safe   /S strict   /W:n wrap (76)\r\n"
          "ERRORLEVEL: 0 ok, 1 usage, 2 I/O error, 3 invalid input\r\n",
          stderr);
}

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
    }
    return *a == *b;
}

int main(int argc, char **argv)
{
    const char *alpha = STD_ALPHA;
    const char *inname = NULL, *outname = NULL;
    int mode = 0, strict = 0, i, rc;
    long width = 76;
    FILE *in, *out;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '/' || (a[0] == '-' && a[1] != '\0')) {
            if (ieq(a + 1, "U")) alpha = URL_ALPHA;
            else if (ieq(a + 1, "S")) strict = 1;
            else if ((a[1] == 'W' || a[1] == 'w') && a[2] == ':') {
                char *e;
                width = strtol(a + 3, &e, 10);
                if (*e || width < 0) { usage(); return EXIT_USAGE; }
            } else { usage(); return EXIT_USAGE; }
        } else if (!mode && (ieq(a, "E") || ieq(a, "D"))) {
            mode = (a[0] == 'E' || a[0] == 'e') ? 'E' : 'D';
        } else if (!inname) inname = a;
        else if (!outname) outname = a;
        else { usage(); return EXIT_USAGE; }
    }
    if (!mode || !inname || !outname) { usage(); return EXIT_USAGE; }

    in = fopen(inname, "rb");
    if (!in) { fprintf(stderr, "B64: cannot open %s\r\n", inname); return EXIT_IO; }
    out = fopen(outname, "wb");
    if (!out) { fclose(in); fprintf(stderr, "B64: cannot create %s\r\n", outname); return EXIT_IO; }

    rc = (mode == 'E') ? encode(in, out, alpha, width)
                       : decode(in, out, alpha, strict);
    fclose(in);
    if (fclose(out) == EOF && rc == EXIT_OK) rc = EXIT_IO;
    if (rc == EXIT_BAD) fputs("B64: invalid Base64 input\r\n", stderr);
    else if (rc == EXIT_IO) fputs("B64: I/O error\r\n", stderr);
    if (rc != EXIT_OK) remove(outname);
    return rc;
}
