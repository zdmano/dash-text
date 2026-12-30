/* diag.c - a report of what an app sees on this unit, for finding out what apps can do.
 *
 * It only reads: Windows' version and memory, the storage that is mounted, the networks and their addresses (no hardware
 * address), whether an app gets a socket, the firewall's settings, the programs that run, and the trip computer's raw numbers.
 * No name, phone book, destination, Wi-Fi password or car number is read. The report is shown on the screen and written to
 * the app's own folder and, if a USB stick is in, to dash-text-diag.txt on it. */
#include "app.h"

enum { MOST = 14000 };
wchar_t diag_report[MOST + 700];
volatile int diag_count, diag_busy;
static int at;

#define ADD(f, ...) do { if (at < MOST) at += wsprintfW(diag_report + at, f L"\n", ##__VA_ARGS__); } while (0)

/* the Signals view has a text of its own, so that the report stays as it is while the car is listened to */
enum { SMOST = 1500 };
wchar_t diag_signals_text[SMOST + 500];
volatile int diag_signals_count;
static int sat;
#define SADD(f, ...) do { if (sat < SMOST) sat += wsprintfW(diag_signals_text + sat, f L"\n", ##__VA_ARGS__); } while (0)

static const wchar_t *wide(const char *s, int most)     /* four at a time may be in use */
{
  static wchar_t w[4][64];
  static int which;
  wchar_t *t = w[which++ & 3];
  int i = 0;
  if (most > 63) most = 63;
  for (; s[i] && i < most; i++) t[i] = (u8)s[i] >= 32 && (u8)s[i] < 127 ? (wchar_t)s[i] : L'?';
  t[i] = 0;
  return t;
}

static unsigned megabytes(unsigned long long bytes) { return (unsigned)(bytes >> 20); }

static void windows(HANDLE core)
{
  struct { DWORD size, major, minor, build, platform; wchar_t more[128]; } v = { sizeof v };
  struct { unsigned short arch, reserved; DWORD page; void *low, *high; DWORD mask, count, type, grain; unsigned short level, revision; } s = { 0 };
  struct { DWORD size, load, all, free, page_all, page_free, room_all, room_free; } m = { sizeof m };
  int (*version)(void *) = dll_function(core, "GetVersionExW");
  void (*system)(void *) = dll_function(core, "GetSystemInfo");
  void (*memory)(void *) = dll_function(core, "GlobalMemoryStatus");
  ADD(L"== Windows");
  if (version && version(&v)) ADD(L"version %u.%u build %u, platform %u %s", v.major, v.minor, v.build, v.platform, v.more);
  if (system) { system(&s); ADD(L"processor: architecture %u, level %u, revision 0x%x, %u cores, page %u", s.arch, s.level, s.revision, s.count, s.page); }
  if (memory) { memory(&m); ADD(L"memory: %u of %u MB free, %u percent in use; this program may use %u MB of addresses", m.free >> 20, m.all >> 20, m.load, m.room_all >> 20); }
  ADD(L"running for %u s; the app's folder is %s", GetTickCount() / 1000u, g_data);
}

typedef struct { DWORD attributes; DWORD times[6]; DWORD high, low, id; wchar_t name[260]; } found;

static int sticks;
static wchar_t stick[4][8];

static void storage(HANDLE core, int say)                /* say 0: only looks for the sticks */
{
  static found f;
  int (*next)(HANDLE, void *) = dll_function(core, "FindNextFileW");
  int (*room)(const wchar_t *, unsigned long long *, unsigned long long *, unsigned long long *) = dll_function(core, "GetDiskFreeSpaceExW");
  int (*done)(HANDLE) = dll_function(core, "FindClose");
  HANDLE (*first)(const wchar_t *, void *) = dll_function(core, "FindFirstFileW");
  if (say) ADD(L"== Storage (the folders at the top; a mounted one with its room)");
  sticks = 0;
  if (!first || !next || !done) return;
  HANDLE h = first(L"\\*", &f);
  if (h == INVALID_HANDLE_VALUE) { if (say) ADD(L"the top folder cannot be listed, error %u", GetLastError()); return; }
  for (int n = 0; n < 60; n++) {
    f.name[80] = 0;
    if ((f.attributes & 0x10) && !say) { if (f.name[0] == L'U' && f.name[1] == L'H' && !f.name[4] && sticks < 4) wsprintfW(stick[sticks++], L"\\%s", f.name); }
    else if (f.attributes & 0x10) {
      wchar_t path[90];
      unsigned long long mine = 0, all = 0, free = 0;
      wsprintfW(path, L"\\%s", f.name);
      if ((f.attributes & 0x100) && room && room(path, &mine, &all, &free)) ADD(L"\\%s  mounted, %u of %u MB free", f.name, megabytes(free), megabytes(all));
      else ADD(L"\\%s  %s", f.name, f.attributes & 0x100 ? L"mounted" : L"folder");
      if (f.name[0] == L'U' && f.name[1] == L'H' && !f.name[4] && sticks < 4) wsprintfW(stick[sticks++], L"\\%s", f.name);
    }
    if (!next(h, &f)) break;
  }
  done(h);
}

static void network(void)
{
  static unsigned long long room[8 * 80];
  DWORD n = sizeof room;
  char gate[16];
  u32 ip = 0;
  ADD(L"== Network");
  if (!net_start()) { ADD(L"this unit has no network calls for an app"); return; }
  DWORD r = net.adapters(room, &n);
  if (r) ADD(L"the networks cannot be listed: %u", r);
  else for (const u8 *a = (const u8 *)room; a; a = *(const u8 *const *)a)
    ADD(L"%s: type %u, addresses given by the network: %u, address %s mask %s gateway %s", wide((const char *)a + 268, 40), *(const u32 *)(a + 416), *(const u32 *)(a + 420),
        wide((const char *)a + 432, 15), wide((const char *)a + 448, 15), wide((const char *)a + 472, 15));
  u32 s = net.socket(2, 1, 0);
  ADD(L"a socket for an app: %s (error %d)", s != ~0u ? L"yes" : L"no", s != ~0u ? 0 : net.error());
  if (s == ~0u) return;
  if (net.bind && net.listen) {                        /* whether the app may wait for a caller at all; nobody is let in, it is closed at once */
    struct { short family; unsigned short port; u32 ip; char zero[8]; } here = { 2, 0x3D22, 0, { 0 } };
    int b = net.bind(s, &here, 16), be = b ? net.error() : 0, l = b ? -1 : net.listen(s, 1), le = l ? net.error() : 0;
    ADD(L"waiting at port 8765: bind %d (error %d), listen %d (error %d)", b, be, l, le);
  }
  net.close(s);
  u32 place[62];
  u8 how[62];
  int k = feed_places(place), which = 0;
  (void)gate; (void)ip;
  if (!k) { ADD(L"the feed has no place to call: no private gateway, no small private network, not on the car's inner network"); return; }
  ADD(L"the filter's exception for outgoing TCP to port 8765: %s (Windows' answer 0x%x). It is asked for while Feed is on.",
      feed_permit_state == 1 ? L"IN FORCE" : feed_permit_state ? L"refused" : L"not asked for", feed_permit_state == 2 ? feed_permit_code : 0);
  static int why[62];
  feed_call(place, k, how, why, 0, &which);
  ADD(L"the feed's calls at port 8765, %d places, 1.5 s:", k);
  for (int i = 0; i < k; i++) {                        /* one line for each outcome, with the places it was had at */
    wchar_t row[300];
    int n = 0, at_row = 0, seen = 0;
    for (int j = 0; j < i; j++) if (how[j] == how[i] && why[j] == why[i]) seen = 1;
    if (seen) continue;
    for (int j = i; j < k; j++) if (how[j] == how[i] && why[j] == why[i]) {
      char t[16];
      feed_ip_text(t, place[j]);
      if (n++ < 8) at_row += wsprintfW(row + at_row, L" %s", wide(t, 15));
    }
    row[at_row] = 0;
    if (how[i] == 1) ADD(L"  ANSWERED, a sender is there: %d,%s", n, row);
    else if (how[i] == 2) ADD(L"  turned back with Windows error %d: %d,%s%s", why[i], n, row, n > 8 ? L" ..." : L"");
    else ADD(L"  silence: %d,%s%s", n, row, n > 8 ? L" ..." : L"");
  }
  ADD(L"  (error 10061: the other side or a box on the way refused. 10013: this unit's own filter. 10051, 10065: no way there)");
}

static int lines_left;
static struct {
  long (*open)(HANDLE, const wchar_t *, DWORD, DWORD, HANDLE *), (*close)(HANDLE);
  long (*key)(HANDLE, DWORD, wchar_t *, DWORD *, DWORD *, wchar_t *, DWORD *, void *);
  long (*value)(HANDLE, DWORD, wchar_t *, DWORD *, DWORD *, DWORD *, void *, DWORD *);
} reg;

static void settings(HANDLE parent, const wchar_t *name, int depth)
{
  static const wchar_t *const lead[4] = { L"", L"  ", L"    ", L"      " };
  HANDLE k = 0;
  if (reg.open(parent, name, 0, 0, &k)) { if (!depth) ADD(L"%s: there is none", name); return; }
  ADD(L"%s[%s]", lead[depth], name);
  for (DWORD i = 0; i < 40 && lines_left > 0; i++, lines_left--) {
    wchar_t n[80];
    union { DWORD number; wchar_t text[100]; u8 bytes[200]; } d;
    DWORD nn = 80, dn = sizeof d - 2, type = 0;
    memset(&d, 0, sizeof d);
    long r = reg.value(k, i, n, &nn, 0, &type, &d, &dn);
    if (r == 234) { ADD(L"%s  %s: longer than is read here", lead[depth], n); continue; }
    if (r) break;
    n[79] = 0; d.text[60] = 0;
    if (type == 4) ADD(L"%s  %s = %u (0x%x)", lead[depth], n, d.number, d.number);
    else if (type == 1 || type == 7) ADD(L"%s  %s = \"%s\"", lead[depth], n, d.text);
    else ADD(L"%s  %s: %u bytes of type %u, first 0x%x", lead[depth], n, dn, type, d.number);
  }
  for (DWORD i = 0; depth < 3 && i < 30 && lines_left > 0; i++) {
    wchar_t n[80];
    DWORD nn = 80;
    if (reg.key(k, i, n, &nn, 0, 0, 0, 0)) break;
    n[79] = 0;
    settings(k, n, depth + 1);
  }
  reg.close(k);
}

static void firewall(HANDLE core)
{
  reg.open = dll_function(core, "RegOpenKeyExW");
  reg.close = dll_function(core, "RegCloseKey");
  reg.key = dll_function(core, "RegEnumKeyExW");
  reg.value = dll_function(core, "RegEnumValueW");
  ADD(L"== Firewall settings (HKEY_LOCAL_MACHINE)");
  if (!reg.open || !reg.close || !reg.key || !reg.value) return;
  lines_left = 90;
  settings((HANDLE)0x80000002u, L"Comm\\Firewall", 0);
  if (lines_left <= 0) ADD(L"... and more");
}

int diag_sticks(wchar_t to[4][8])                     /* for get.c, whose thread runs only when none of the ones here does */
{
  storage(dll_load(L"coredll.dll"), 0);
  memcpy(to, stick, sizeof stick);
  return sticks;
}

static DWORD seen_id[2];
static wchar_t seen_name[2][44];

static void programs(void)
{
  static struct { DWORD size, usage, id, heap, module, threads, parent; long priority; DWORD flags; wchar_t name[260]; DWORD base, key; } p;
  HANDLE t = dll_load(L"toolhelp.dll");
  HANDLE (*shot)(DWORD, DWORD) = dll_function(t, "CreateToolhelp32Snapshot");
  int (*first)(HANDLE, void *) = dll_function(t, "Process32First"), (*next)(HANDLE, void *) = dll_function(t, "Process32Next");
  int (*done)(HANDLE) = dll_function(t, "CloseToolhelp32Snapshot");
  ADD(L"== Programs that run (threads)");
  if (!shot || !first || !next || !done) return;
  HANDLE h = shot(2, 0);
  if (h == INVALID_HANDLE_VALUE) { ADD(L"they cannot be listed, error %u", GetLastError()); return; }
  wchar_t row[200];
  int k = 0, n = 0;
  p.size = sizeof p;
  for (int ok = first(h, &p); ok && n < 90; ok = next(h, &p), n++) {
    p.name[40] = 0;
    if (n == 0 || n == 2) { int w = n ? 1 : 0, j = 0; seen_id[w] = p.id; for (; p.name[j] && j < 40; j++) seen_name[w][j] = p.name[j]; seen_name[w][j] = 0; }
    k += wsprintfW(row + k, L"%s (%u)  ", p.name, p.threads);
    if (k > 90) { ADD(L"%s", row); k = 0; }
    p.size = sizeof p;
  }
  if (k) ADD(L"%s", row);
  ADD(L"%d programs", n);
  done(h);
}

/* Windows CE has no administrator and no users: every program is the same to it. What tells is what this one may do. */
static void allowed(HANDLE core)
{
  DWORD (*trust)(void) = dll_function(core, "CeGetCallerTrust");
  HANDLE (*open)(DWORD, int, DWORD) = dll_function(core, "OpenProcess");
  ADD(L"== What the app is allowed");
  ADD(L"it runs in %s mode (its code is at 0x%x; the kernel's is above 0x80000000)", (u32)(void *)allowed < 0x80000000u ? L"user" : L"kernel", (u32)(void *)allowed);
  if (trust) ADD(L"trust as Windows tells it: %u (2 is full trust, 1 may run, 0 none)", trust());
  for (int i = 0; open && i < 2; i++) if (seen_id[i]) {    /* only opened and closed again: nothing is read from it */
    HANDLE h = open(0x1F0FFF, 0, seen_id[i]);
    DWORD e = h ? 0 : GetLastError();
    ADD(L"another program's memory (%s) may be opened: %s (error %u)", seen_name[i], h ? L"yes" : L"no", e);
    if (h) CloseHandle(h);
  }
}

static void car(void)
{
  int unit = -1, avg = dim_use(0, &unit), now = dim_use(1, &unit);
  ADD(L"== What the app has from the car");
  ADD(L"trip computer, raw: average %d, current %d, unit %d (the lines show tenths, and l/100 km when the unit is 0)", avg, now, unit);
  ADD(L"driver display: lines shown %d, the car's sound is the app's %d, it is asked for %d, the car drives %d, feed %d", dim_on, dim_sound, dim_take, dim_drives, feed_on);
  wchar_t line[400];
  log_diag_line(line);
  ADD(L"%s", line);
}

static int utf8(char *to, const wchar_t *t)
{
  int n = 0;
  for (; *t; t++) {
    unsigned c = *t;
    if (c == L'\n') to[n++] = '\r';
    if (c < 0x80) to[n++] = (char)c;
    else if (c < 0x800) { to[n++] = (char)(0xC0 | c >> 6); to[n++] = (char)(0x80 | (c & 63)); }
    else { to[n++] = (char)(0xE0 | c >> 12); to[n++] = (char)(0x80 | (c >> 6 & 63)); to[n++] = (char)(0x80 | (c & 63)); }
  }
  return n;
}

static DWORD diag_thread(void *unused)
{
  static char bytes[(MOST + 700) * 3];
  struct { unsigned short year, month, weekday, day, hour, minute, second, ms; } c;
  HANDLE core = dll_load(L"coredll.dll");
  (void)unused;
  at = 0;
  GetLocalTime(&c);
  ADD(L"Dash Text %s, report of %u.%u.%u %u:%02u", APP_VERSION, c.day, c.month, c.year, c.hour, c.minute);
  windows(core);
  storage(core, 1);
  network();
  firewall(core);
  programs();
  allowed(core);
  car();
  wchar_t path[320];
  int n = utf8(bytes, diag_report);
  wsprintfW(path, L"%sdiag.txt", g_data);
  int ok = keep(path, bytes, (DWORD)n), on_stick = 0;
  for (int i = 0; i < sticks; i++) {
    wsprintfW(path, L"%s\\dash-text-diag.txt", stick[i]);
    if (keep(path, bytes, (DWORD)n)) { on_stick = 1; break; }
  }
  LOG("[diag] the report: %d characters, in the app's folder %d, on a stick %d", at, ok, on_stick);
  if (ok) log_made(0);                                 /* to the owner's log server, if that is switched on (log.c) */
  if (on_stick) ADD(L"== Saved as %s on the USB stick.", path + 6);
  else ADD(L"== No USB stick to save it on. Put one in and tap Diagnostics again.");
  diag_count++;
  diag_busy = 0;
  return 0;
}

/* ---- the whole registry, into a file on the USB stick. Read only. It holds what the unit remembers, passwords and paired phones
 * among it: the file is the owner's to keep to themselves. ---- */
static HANDLE rf;
static char rb[32768];
static int rn;
static u32 rbytes, rkeys, rvalues;
static wchar_t rpath[1200];

static void rflush(void) { DWORD put = 0; if (rn) { WriteFile(rf, rb, (DWORD)rn, &put, 0); rbytes += (u32)rn; rn = 0; } }
static void rput(const wchar_t *t)
{
  for (; *t; t++) {
    unsigned c = *t;
    if (rn > 32700) rflush();
    if (c < 0x80) rb[rn++] = (char)c;
    else if (c < 0x800) { rb[rn++] = (char)(0xC0 | c >> 6); rb[rn++] = (char)(0x80 | (c & 63)); }
    else { rb[rn++] = (char)(0xE0 | c >> 12); rb[rn++] = (char)(0x80 | (c >> 6 & 63)); rb[rn++] = (char)(0x80 | (c & 63)); }
  }
}

static void rwalk(HANDLE key, int length, int depth)
{
  static union { DWORD number; wchar_t text[8200]; u8 bytes[16400]; } d;
  static wchar_t line[80];
  rput(L"\r\n["); rput(rpath); rput(L"]\r\n");
  rkeys++;
  for (DWORD i = 0; i < 100000; i++) {
    wchar_t n[260];
    DWORD nn = 260, dn = sizeof d - 4, type = 0;
    n[0] = 0;
    long r = reg.value(key, i, n, &nn, 0, &type, &d, &dn);
    n[259] = 0;
    if (r == 234) { rput(L"\""); rput(n); rput(L"\" = (longer than 16 kB, left out)\r\n"); continue; }
    if (r) break;
    rvalues++;
    if (dn > sizeof d - 4) dn = sizeof d - 4;
    rput(L"\""); rput(n); rput(L"\" = ");
    if (type == 4 && dn >= 4) { wsprintfW(line, L"dword:%08x\r\n", d.number); rput(line); }
    else if (type == 1 || type == 2 || type == 7) {
      DWORD m = dn / 2;
      while (m && !d.text[m - 1]) m--;
      for (DWORD j = 0; j < m; j++) if (!d.text[j]) d.text[j] = L'|';      /* between the texts of a list */
      d.text[m] = 0;
      rput(L"\""); rput(d.text); rput(L"\"\r\n");
    } else {
      wsprintfW(line, L"hex(%u,%u bytes):", type, dn); rput(line);
      for (DWORD j = 0; j < dn; j++) {
        if (rn > 32700) rflush();
        rb[rn++] = "0123456789abcdef"[d.bytes[j] >> 4]; rb[rn++] = "0123456789abcdef"[d.bytes[j] & 15];
      }
      rput(L"\r\n");
    }
  }
  for (DWORD i = 0; depth < 24 && i < 100000; i++) {
    wchar_t n[260];
    DWORD nn = 260;
    HANDLE k = 0;
    if (reg.key(key, i, n, &nn, 0, 0, 0, 0)) break;
    n[259] = 0;
    int l = length, j = 0;
    while (n[j]) j++;
    if (l + j + 2 > 1190 || reg.open(key, n, 0, 0, &k)) continue;
    rpath[l++] = L'\\';
    for (j = 0; n[j]; j++) rpath[l++] = n[j];
    rpath[l] = 0;
    rwalk(k, l, depth + 1);
    rpath[length] = 0;
    reg.close(k);
  }
}

static DWORD registry_thread(void *unused)
{
  static const struct { u32 key; const wchar_t *name; } top[4] = {
    { 0x80000002u, L"HKEY_LOCAL_MACHINE" }, { 0x80000001u, L"HKEY_CURRENT_USER" }, { 0x80000003u, L"HKEY_USERS" }, { 0x80000000u, L"HKEY_CLASSES_ROOT" } };
  HANDLE core = dll_load(L"coredll.dll");
  wchar_t path[60];
  (void)unused;
  reg.open = dll_function(core, "RegOpenKeyExW");
  reg.close = dll_function(core, "RegCloseKey");
  reg.key = dll_function(core, "RegEnumKeyExW");
  reg.value = dll_function(core, "RegEnumValueW");
  at = 0;
  rf = INVALID_HANDLE_VALUE;
  DWORD why = 0;
  storage(core, 0);                                    /* finds the sticks, as for the report */
  for (int i = 0; i < sticks && rf == INVALID_HANDLE_VALUE; i++) {
    wsprintfW(path, L"%s\\dash-text-registry.txt", stick[i]);
    rf = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | 0x80000000u, 0);
    if (rf == INVALID_HANDLE_VALUE) { why = GetLastError(); LOG("[diag] %s cannot be made, error %u", path, why); }
  }
  if (!reg.open || !reg.close || !reg.key || !reg.value) ADD(L"This unit does not let an app read the registry.");
  else if (rf == INVALID_HANDLE_VALUE && sticks) ADD(L"The file cannot be made on the USB stick, error %u.", why);
  else if (rf == INVALID_HANDLE_VALUE) ADD(L"No USB stick to write the registry to. Put one in and tap Registry again.");
  else {
    u32 t0 = GetTickCount();
    rn = 0; rbytes = rkeys = rvalues = 0;
    for (int i = 0; i < 4; i++) {
      int l = 0;
      for (; top[i].name[l]; l++) rpath[l] = top[i].name[l];
      rpath[l] = 0;
      rwalk((HANDLE)top[i].key, l, 0);
    }
    rflush();
    FlushFileBuffers(rf);
    CloseHandle(rf);
    LOG("[diag] the registry: %u keys, %u values, %u bytes", rkeys, rvalues, rbytes);
    ADD(L"The registry is on the USB stick as dash-text-registry.txt:");
    ADD(L"%u keys, %u values, %u kB, in %u s.", rkeys, rvalues, rbytes >> 10, (GetTickCount() - t0) / 1000u);
    ADD(L"");
    ADD(L"It holds what the unit remembers, and that may include Wi-Fi passwords and paired phones.");
    ADD(L"Keep the file to yourself.");
  }
  diag_count++;
  diag_busy = 0;
  return 0;
}

/* ---- Signals: what the car tells a Qt app, written down as it comes. QVICIFCarSignal of the unit's QtVictoriaIF.dll: the app
 * says it listens, and reads the two blocks the library keeps (doors, windows, the trip computer and so on). Nothing is asked
 * of the car and nothing is set: the one message that goes out is to the unit's own QtArbiter, to say the power mode once more.
 * Every change goes as a line of raw bytes into dash-text-signals.txt on the USB stick, to be read at home, and into signals.txt
 * of the app's own folder. ---- */
static volatile int sig_on;
static volatile u32 heard_n[12], heard_a[12], heard_b[12];
static void heard(int slot, int a, int b) { heard_a[slot] = (u32)a; heard_b[slot] = (u32)b; heard_n[slot]++; }
#define CALL(n) static void cs_##n(void *self, int a, int b) { (void)self; heard(n, a, b); }
CALL(0) CALL(1) CALL(2) CALL(3) CALL(4) CALL(5) CALL(6) CALL(7) CALL(8) CALL(9) CALL(10) CALL(11)
static void *const cs_calls[12] = { (void *)cs_0, (void *)cs_1, (void *)cs_2, (void *)cs_3, (void *)cs_4, (void *)cs_5, (void *)cs_6, (void *)cs_7, (void *)cs_8, (void *)cs_9, (void *)cs_10, (void *)cs_11 };
static const void *const cs_listener[1] = { cs_calls };

static HANDLE sf, sf_own;                              /* on the stick; in the app's own folder, always, as that is what can be sent (log.c) */
static u32 slines, sown;
static void srec(const wchar_t *w)
{
  char b[260];
  DWORD put = 0;
  int n = 0;
  for (; w[n] && n < 256; n++) b[n] = (char)w[n];
  b[n++] = '\r'; b[n++] = '\n';
  if (sf != INVALID_HANDLE_VALUE) WriteFile(sf, b, (DWORD)n, &put, 0);
  if (sf_own != INVALID_HANDLE_VALUE && sown < 1000000u) { WriteFile(sf_own, b, (DWORD)n, &put, 0); sown += (u32)n; }      /* the folder's copy ends at 1 MB */
  slines++;
}
#define REC(f, ...) do { wchar_t w_[260]; wsprintfW(w_, f, ##__VA_ARGS__); srec(w_); } while (0)
static const wchar_t *hex(const u8 *p, int n)
{
  static wchar_t t[2][100];
  static int turn;
  wchar_t *to = t[turn ^= 1];
  for (int i = 0; i < n; i++) wsprintfW(to + 2 * i, L"%02x", p[i]);
  return to;
}
static int word(const u8 *p) { int v; memcpy(&v, p, 4); return v; }

/* the raw values for the Home and Car pages: the 40 and the 14 bytes as 108 hex digits, now and as they were at the start */
static u8 raw_now[54], raw_first[54];
static volatile int raw_have, raw_lock;
int diag_signals_get(wchar_t now[112], wchar_t first[112])
{
  u8 a[54], b[54];
  while (__sync_lock_test_and_set(&raw_lock, 1)) Sleep(1);
  memcpy(a, raw_now, 54); memcpy(b, raw_first, 54);
  __sync_lock_release(&raw_lock);
  for (int i = 0; i < 54; i++) {
    now[2 * i] = L"0123456789abcdef"[a[i] >> 4]; now[2 * i + 1] = L"0123456789abcdef"[a[i] & 15];
    first[2 * i] = L"0123456789abcdef"[b[i] >> 4]; first[2 * i + 1] = L"0123456789abcdef"[b[i] & 15];
  }
  now[108] = first[108] = 0;
  return raw_have;
}

static DWORD signals_thread(void *unused)
{
  HANDLE core = dll_load(L"coredll.dll"), q = dll_load(L"QtVictoriaIF.dll");
  void *(*get)(void) = dll_function(q, "?GetInstance@QVICIFCarSignal@@SAPAV1@XZ");
  void (*begin)(void *) = dll_function(q, "?Initialize@QVICIFCarSignal@@QAAXXZ");
  int (*listen)(void *, const void *) = dll_function(q, "?AddEventCallback@QVICIFCarSignal@@QAA_NPBVAbstractQVICIFCarSignalCallBack@@@Z");
  int (*leave)(void *, const void *) = dll_function(q, "?DeleteEventCallback@QVICIFCarSignal@@QAA_NPBVAbstractQVICIFCarSignalCallBack@@@Z");
  void (*info)(void *, void *) = dll_function(q, "?GetInfo@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info@@XZ");
  void (*more)(void *, void *) = dll_function(q, "?GetInfoExtension@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info_Extension@@XZ");
  void (*power)(void *) = dll_function(q, "?RequestPowerModeStatus@QVICIFCarSignal@@QBAXXZ");
  /* the two answers are a C++ bool: only the low byte counts, so they are taken as a whole word and cut */
  void *cs = get && begin && listen && leave && info && more ? get() : 0;
  static u8 a[2][48], b[2][16];
  u32 told[12], start = GetTickCount(), shown = 0;
  wchar_t path[320], own[320];
  int on_stick = 0, first = 1, listens = 0;
  (void)unused;
  storage(core, 0);                                    /* finds the sticks, as for the report */
  sf = INVALID_HANDLE_VALUE; slines = 0; sown = 0;
  for (int i = 0; i < sticks && sf == INVALID_HANDLE_VALUE; i++) {
    wsprintfW(path, L"%s\\dash-text-signals.txt", stick[i]);
    sf = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    on_stick = sf != INVALID_HANDLE_VALUE;
  }
  wsprintfW(own, L"%ssignals.txt", g_data);
  sf_own = CreateFileW(own, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  REC(L"Dash Text %s signals. Each line: tenths of a second since the start, what, raw bytes.", APP_VERSION);
  if (!cs) { REC(L"0 QVICIFCarSignal is not there on this unit"); sig_on = 0; }
  else {
    begin(cs);
    listens = listen(cs, cs_listener) & 0xFF;
    REC(L"0 listens %d", listens);
    if (power) power(cs);
    LOG("[signals] the car's signals are heard: %d, written to a stick: %d", listens, on_stick);
  }
  memset(told, 0, sizeof told); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
  for (; sig_on; Sleep(250)) {
    u32 t = (GetTickCount() - start) / 100;
    int news = first;
    info(cs, a[0]); more(cs, b[0]);
    if (first || memcmp(a[0], a[1], 40)) { REC(L"%u info %s", t, hex(a[0], 40)); memcpy(a[1], a[0], 40); news = 1; }
    if (first || memcmp(b[0], b[1], 14)) { REC(L"%u more %s", t, hex(b[0], 14)); memcpy(b[1], b[0], 14); news = 1; }
    for (int i = 0; i < 12; i++) { u32 n = heard_n[i]; if (n != told[i]) { told[i] = n; REC(L"%u call %d count %u args %08x %08x", t, i, n, heard_a[i], heard_b[i]); news = 1; } }
    if (news) {
      while (__sync_lock_test_and_set(&raw_lock, 1)) Sleep(1);
      memcpy(raw_now, a[0], 40); memcpy(raw_now + 40, b[0], 14);
      if (first) memcpy(raw_first, raw_now, 54);
      __sync_lock_release(&raw_lock);
      raw_have = 1;
    }
    first = 0;
    if (news && sf != INVALID_HANDLE_VALUE) FlushFileBuffers(sf);
    if (news && sf_own != INVALID_HANDLE_VALUE) FlushFileBuffers(sf_own);
    if (!news && GetTickCount() - shown < 1000) continue;
    shown = GetTickCount();
    sat = 0;
    SADD(L"Signals: what the car tells a Qt app. Listening: %s. Raw numbers, meanings still to be worked out.", listens ? L"yes" : L"REFUSED");
    SADD(L"%u lines written to %s. Open a door, a window, drive a little; then tap Stop.", slines, on_stick ? path + 6 : L"the app's folder (no USB stick)");
    SADD(L"");
    SADD(L"night mode %d, illumination %d", word(a[0]), (signed char)a[0][4]);
    SADD(L"tyres (a state, not a pressure): %d %d %d %d", a[0][5], a[0][6], a[0][7], a[0][8]);
    SADD(L"units: consumption %d, speed %d, distance %d", word(a[0] + 12), word(a[0] + 16), word(a[0] + 20));
    SADD(L"average consumption %d, current %d, average speed %d, range %d", word(a[0] + 24), word(a[0] + 32), word(a[0] + 28), word(a[0] + 36));
    SADD(L"doors: %d %d %d %d, tailgate %d", b[0][0], b[0][1], b[0][2], b[0][3], b[0][4]);
    SADD(L"windows: %d %d %d %d, sunroof %d", b[0][5], b[0][6], b[0][7], b[0][8], b[0][9]);
    SADD(L"climate %02x%02x, clean zone %d", b[0][10], b[0][11], b[0][12]);
    SADD(L"power mode: %d (told %u times)", heard_a[3] & 0xFF, heard_n[3]);
    SADD(L"messages heard: values changed %u, power mode %u, air quality %u, others %u", heard_n[1], heard_n[3], heard_n[4],
         heard_n[0] + heard_n[2] + heard_n[5] + heard_n[6] + heard_n[7] + heard_n[8] + heard_n[9] + heard_n[10] + heard_n[11]);
    diag_signals_count++;
  }
  if (cs) { int r = leave(cs, cs_listener) & 0xFF; REC(L"%u stopped, no longer listening: %d", (GetTickCount() - start) / 100, r); LOG("[signals] no longer listening: %d", r); }
  if (sf != INVALID_HANDLE_VALUE) { FlushFileBuffers(sf); CloseHandle(sf); sf = INVALID_HANDLE_VALUE; }
  if (sf_own != INVALID_HANDLE_VALUE) { FlushFileBuffers(sf_own); CloseHandle(sf_own); sf_own = INVALID_HANDLE_VALUE; }
  raw_have = 0;
  if (!cs) { sat = 0; SADD(L"Signals: this unit's library has no car signals for an app."); }
  else if (on_stick) SADD(L"== Stopped. Saved as %s on the USB stick, %u lines.", path + 6, slines);
  else SADD(L"== Stopped. No USB stick was in: the %u lines are in the app's folder only. Put one in and start again.", slines);
  diag_signals_count++;
  if (cs) log_made(1);                                 /* to the owner's log server, if that is switched on (log.c) */
  diag_busy = 0;
  return 0;
}

int diag_recording(void) { return sig_on; }

void diag_signals(int on)
{
  DWORD id;
  if (!on) { sig_on = 0; return; }
  if (diag_busy) return;
  diag_busy = 1; sig_on = 1;
  HANDLE h = CreateThread(0, 0x40000, signals_thread, 0, 0x10000, &id);
  if (h) CloseHandle(h); else { diag_busy = 0; sig_on = 0; LOG("[diag] the thread cannot be started, error %u", GetLastError()); }
}

void diag_registry(void)
{
  DWORD id;
  if (diag_busy) return;
  diag_busy = 1;
  HANDLE h = CreateThread(0, 0x40000, registry_thread, 0, 0x10000, &id);
  if (h) CloseHandle(h); else { diag_busy = 0; LOG("[diag] the thread cannot be started, error %u", GetLastError()); }
}

void diag_run(void)
{
  DWORD id;
  if (diag_busy) return;
  diag_busy = 1;
  HANDLE h = CreateThread(0, 0x40000, diag_thread, 0, 0x10000, &id);
  if (h) CloseHandle(h); else { diag_busy = 0; LOG("[diag] the thread cannot be started, error %u", GetLastError()); }
}
