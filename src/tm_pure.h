// Pure helpers: no Arduino, no WiFi, no SD - just strings and numbers.
//
// WHY THEY LIVE HERE. These three decide things that are expensive to get
// wrong and impossible to notice:
//
//   tmCmpSemver       whether a printer ever sees an update again
//   tmVersionLooksValid  what gets pasted into a URL the printer will fetch
//   tmUrlUnderBase    whether a firmware image is allowed to be flashed
//
// Inside a .ino they can only be checked by flashing a board and watching.
// Here they compile on a PC, so `pio test -e native` runs them on every push
// and CI catches a regression before it reaches anyone's printer. That is the
// whole reason for the file - keep it free of Arduino types so it stays that
// way.
//

#ifndef TM_PURE_H
#define TM_PURE_H

#include <stdio.h>
#include <string.h>

// What sscanf(s, "%d.%d.%d", ...) did here, without sscanf: pulling scanf in
// from newlib costs ~11 KB of flash for these three lines. Same rules as %d:
// leading spaces skipped, optional sign, at least one digit; parts are read in
// order and reading stops at the first one that doesn't parse, leaving the rest
// of `out` untouched. Returns how many parts it read (0-3); `end`, if given,
// points just past the last part read.
inline int tmScanSemver(const char *s, int out[3], const char **end = 0) {
  int n = 0;
  const char *p = s;
  while (n < 3) {
    const char *q = p;
    if (n > 0) {
      if (*q != '.') break;
      q++;
    }
    while (*q == ' ' || (*q >= '\t' && *q <= '\r')) q++;
    bool neg = false;
    if (*q == '+' || *q == '-') neg = (*q++ == '-');
    if (*q < '0' || *q > '9') break;
    long v = 0;
    while (*q >= '0' && *q <= '9') {
      if (v < 100000000L) v = v * 10 + (*q - '0');   // clamp: real parts are tiny
      q++;
    }
    out[n++] = (int)(neg ? -v : v);
    p = q;
  }
  if (end) *end = p;
  return n;
}

// Compare two "MAJOR.MINOR.PATCH" strings. >0 if a>b, <0 if a<b, 0 if equal.
// Tolerates a leading "v"/"V" (e.g. a version.txt copied from a git tag name) -
// without this, "v0.8.0" would parse as 0.0.0 and silently report "Up to date".
inline int tmCmpSemver(const char *a, const char *b) {
  if (!a || !b) return 0;
  if (*a == 'v' || *a == 'V') a++;
  if (*b == 'v' || *b == 'V') b++;
  int va[3] = {0, 0, 0}, vb[3] = {0, 0, 0};
  tmScanSemver(a, va);
  tmScanSemver(b, vb);
  for (int i = 0; i < 3; i++) if (va[i] != vb[i]) return va[i] - vb[i];
  return 0;
}

// Is this string safe to paste into "firmware-<X>.bin"? Exactly three numbers
// and two dots, nothing else - no slashes, no dots that could climb a path, no
// query string. The URL is built from it, so this is the only thing standing
// between a request argument and the address the printer fetches.
inline bool tmVersionLooksValid(const char *v) {
  if (!v || !*v) return false;
  size_t n = strlen(v);
  if (n > 15) return false;                  // 5.5.5 digits is already absurd
  for (size_t i = 0; i < n; i++) {
    char c = v[i];
    if (!((c >= '0' && c <= '9') || c == '.')) return false;
  }
  int parts[3];
  const char *end = v;
  return tmScanSemver(v, parts, &end) == 3 && *end == '\0';
}

// Does `url` sit under `base`? Used to decide whether a firmware image may be
// flashed. Deliberately strict and deliberately dumb: a prefix match on an
// https:// base, no parsing, no normalising, nothing clever that could be
// talked out of a "no".
inline bool tmUrlUnderBase(const char *url, const char *base) {
  if (!url || !base) return false;
  if (strncmp(base, "https://", 8) != 0) return false;   // never trust an http base
  size_t lb = strlen(base);
  if (lb == 0 || base[lb - 1] != '/') return false;       // a base is a directory
  if (strncmp(url, base, lb) != 0) return false;
  const char *tail = url + lb;
  if (*tail == '\0') return false;                        // must name a file
  /* Whitelist the tail, do not blacklist it. A ".." test alone was not enough:
     GitHub Pages DECODES percent-escapes, so ".../TinyMakerWifi/%2e%2e/..."
     climbs out of the release directory while containing no literal ".."
     (maintainer review, PR #146). Allowing only these characters also rejects
     "/", "\", whitespace and a stray line break left in otaBinUrl when
     version.txt has more than two lines. */
  for (const char *c = tail; *c; c++) {
    bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
              (*c >= '0' && *c <= '9') || *c == '.' || *c == '_' || *c == '-';
    if (!ok) return false;
  }
  return true;
}

#endif  // TM_PURE_H
