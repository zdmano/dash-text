/* log.c - reports to the owner's own log server (the Logging page).
 *
 * The owner types the server's address and taps Check. Only then does anything here touch the network:
 *   1. the name is looked up (the unit's own DNS server), on a thread of its own;
 *   2. the unit's network filter is asked for an exception, as narrow as it can be made (see allow() below);
 *   3. the host is registered with the unit as a stream (QVICIFStreamCore), on the screen's thread;
 *   4. the screen makes one request (QML XMLHttpRequest, https only) and hands the answer back here;
 *   5. the exception is closed again: right after the answer, after a failure, or after 30 seconds, whichever is first.
 * Every step says in plain words how it went, on the page and in the log.
 *
 * What is sent: the Diagnose report (the file diag.txt of the app's folder), the last Signals recording (signals.txt) and the
 * last Getters report (getters.txt, see get.c: that one holds the car's identification number, profile names and stored routes),
 * each as text in a small JSON envelope with the car's logging id. Nothing else is ever read for sending: not the registry
 * dump, not another app's file. A file that the server has taken whole is deleted from the app's folder, so that it is not sent a
 * second time; the copy on a USB stick is never touched. The logging id is made from random bytes at the first start; it is not the car's
 * identification number and is made from nothing of the car.
 *
 * Certificates are checked, always: there is no way here to switch that off. The unit's own list of authorities is from 2013,
 * so a current list (cacert.pem in the package, Mozilla's, by way of certifi) is added to Qt's before the first request. */
#include "fw.h"

enum { S_IDLE, S_WORK, S_READY, S_GRANT, S_ASK, S_DONE };
enum { K_CHECK, K_DIAG, K_SIGNALS, K_GETTERS };
enum { OPEN_MOST = 30000, GRANT_MOST = 2000, OWN_MOST = 200000, BODY_ROOM = OWN_MOST + 1200, MAGIC = 0x31474F4C };

volatile int log_count, log_req;
static volatile int state, lock, want_close, pending, timed_out, can_save, typed_at;
static volatile int op_id, op_kind;
static char op_host[128];
static u32 op_ip[8];
static int op_ips;
static HANDLE engine;
static volatile u32 opened_at;
static int threads_run;
static void *qml_engine;

static struct { u32 magic; int send, needs; u32 max; wchar_t host[128], checked[24], token[80], last[160]; } cfg;
static wchar_t cfg_file[320], id_file[320], seq_file[320];
static wchar_t car[32], steps[3000], found_host[128], typed_token[80];
static u32 found_max;
static int found_needs;
static wchar_t body[BODY_ROOM];
static wchar_t req_url[220];
static int req_post;

static void in(void) { while (__sync_lock_test_and_set(&lock, 1)) Sleep(1); }
static void out(void) { __sync_lock_release(&lock); }
static u32 turned(u32 v) { return v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24; }
u32 net_ip(const char *s);                             /* feed.c */

typedef struct { unsigned short year, month, weekday, day, hour, minute, second, ms; } clock_time;

static void copy(wchar_t *to, const wchar_t *from, int room)
{
  int i = 0;
  for (; from && from[i] && i < room - 1; i++) to[i] = from[i];
  to[i] = 0;
}

static const wchar_t *wide(const char *s)              /* four at a time may be in use */
{
  static wchar_t w[4][132];
  static int which;
  wchar_t *t = w[which++ & 3];
  int i = 0;
  for (; s[i] && i < 130; i++) t[i] = (u8)s[i] >= 32 && (u8)s[i] < 127 ? (wchar_t)s[i] : L'?';
  t[i] = 0;
  return t;
}

static const wchar_t *ipw(u32 ip) { char t[16]; feed_ip_text(t, ip); return wide(t); }

/* one more line of what happened, for the page and for the log */
static void step(const wchar_t *f, ...)
{
  wchar_t t[400];
  u32 a[4];                                            /* at most four words follow: numbers and texts */
  __builtin_va_list more;
  __builtin_va_start(more, f);
  for (int i = 0; i < 4; i++) a[i] = __builtin_va_arg(more, u32);
  __builtin_va_end(more);
  int n = wsprintfW(t, f, a[0], a[1], a[2], a[3]);
  LOG("[log] %s", t);
  in();
  int at = (int)ihu_wcslen(steps);
  if (at + n + 2 < (int)(sizeof steps / sizeof *steps)) { memcpy(steps + at, t, (size_t)n * 2); steps[at + n] = L'\n'; steps[at + n + 1] = 0; }
  out();
  log_count++;
}

static void save(void) { if (!keep(cfg_file, &cfg, sizeof cfg)) LOG("[log] the server's address cannot be saved, error %u", GetLastError()); }
static int saved(void) { return cfg.magic == MAGIC && cfg.host[0]; }

/* ---- the car's logging id: random, made once, kept in the app's folder ---- */
static int id_good(const char *s, DWORD n)
{
  if (n != 28 || memcmp(s, "car-", 4)) return 0;
  for (int i = 4; i < 28; i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
  return 1;
}

static void car_id(void)
{
  DWORD n = 0;
  char *b = (char *)ihu_read_file(id_file, &n), id[28];
  u8 r[12];
  if (b && id_good(b, n)) { for (int i = 0; i < 28; i++) car[i] = (wchar_t)b[i]; car[28] = 0; ihu_free(b); return; }
  if (b) ihu_free(b);
  HANDLE core = dll_load(L"coredll.dll");
  int (*random)(DWORD, u8 *) = dll_function(core, "CeGenRandom");
  int from_windows = random && random(sizeof r, r);
  if (!from_windows) {                                 /* no random numbers from Windows: the clocks, stirred. Nothing of the car goes in */
    int (*fine)(u32 *) = dll_function(core, "QueryPerformanceCounter");
    clock_time c;
    u32 x = 0x9E3779B9u, q[2] = { 0, 0 };
    GetLocalTime(&c);
    x ^= (u32)c.ms << 20 ^ (u32)c.second << 14 ^ (u32)c.minute << 8 ^ (u32)c.hour << 3 ^ (u32)c.day << 26 ^ (u32)c.year;
    for (int i = 0; i < (int)sizeof r; i++) {
      for (int k = 0; k < 64; k++) {
        if (fine) fine(q);
        x ^= GetTickCount() + q[0] * 0x85EBCA6Bu + q[1] + (u32)(size_t)&x + (u32)i * 0xC2B2AE35u;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
      }
      r[i] = (u8)(x >> 11);
    }
  }
  memcpy(id, "car-", 4);
  for (int i = 0; i < 12; i++) { id[4 + 2 * i] = "0123456789abcdef"[r[i] >> 4]; id[5 + 2 * i] = "0123456789abcdef"[r[i] & 15]; }
  for (int i = 0; i < 28; i++) car[i] = (wchar_t)id[i];
  car[28] = 0;
  LOG("[log] a logging id for this car was made from %s, kept: %d", from_windows ? L"Windows' random numbers" : L"the clocks", keep(id_file, id, 28));
}

static u32 seq_next(void)
{
  DWORD n = 0;
  u32 v = 0, *b = (u32 *)ihu_read_file(seq_file, &n);
  if (b && n == sizeof v) v = *b;
  if (b) ihu_free(b);
  v++;
  keep(seq_file, &v, sizeof v);
  return v;
}

/* ---- the address as typed: https, a name, port 443, nothing more. 1: op_host is set ---- */
static int outside(u32 ip)                             /* an address of the open internet: not a private one, not the car's inner network, not this unit */
{
  unsigned a = ip & 255, b = ip >> 8 & 255;
  return !(a == 0 || a == 10 || a == 127 || a >= 224 || (a == 172 && (b & 0xF0) == 16) || (a == 192 && b == 168) || (a == 169 && b == 254) || (a == 198 && (b & 0xFE) == 18) || (a == 100 && (b & 0xC0) == 64));
}

static int starts(const wchar_t *t, const char *word)
{
  int i = 0;
  for (; word[i]; i++) if ((t[i] | 32) != (wchar_t)word[i]) return 0;
  return i;
}

static const wchar_t *address(const wchar_t *t, char host[128])
{
  int n = 0, dots = 0, digits = 1;
  while (*t == L' ') t++;
  if (starts(t, "http://")) return L"Refused: only https:// addresses are taken, and this one starts with http://. Nothing was sent.";
  if (!starts(t, "https://")) return L"Refused: the address has to start with https://. Nothing was sent.";
  for (t += 8; *t && *t != L':' && *t != L'/' && *t != L' '; t++) {
    wchar_t c = *t >= L'A' && *t <= L'Z' ? *t + 32 : *t;
    if (n >= 100 || !((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'.' || c == L'-')) return L"Refused: the server's name may hold letters, digits, dots and hyphens only. Nothing was sent.";
    if (c == L'.') dots++; else if (c < L'0' || c > L'9') digits = 0;
    host[n++] = (char)c;
  }
  host[n] = 0;
  if (!n || !dots || host[0] == '.' || host[0] == '-' || host[n - 1] == '.' || host[n - 1] == '-') return L"Refused: that is not a server's name. Nothing was sent.";
  if (*t == L':') { if (t[1] != L'4' || t[2] != L'4' || t[3] != L'3') return L"Refused: only port 443 is used. Nothing was sent."; t += 4; }
  if (*t == L'/') t++;
  while (*t == L' ') t++;
  if (*t) return L"Refused: type the server's address only, as https://name with nothing after it. Nothing was sent.";
  if (digits && (!net_ip(host) || !outside(net_ip(host)))) return L"Refused: a private address or one of the car's own. Nothing was sent.";
  return 0;
}

/* ---- the unit's network filter. Everything the app asks of it for logging is here, and it is all of this:
 *   - a "dynamic" session: Windows takes back what was added when the session is closed or the app ends; nothing is written
 *     to the disk or the registry;
 *   - outgoing UDP to port 53 of the unit's own DNS server (one rule for each address the unit has configured), so that the
 *     name can be looked up;
 *   - outgoing TCP to port 443 of each address the name led to (one rule for each).
 * Nothing incoming, no other port, no rule without an address. The session is closed by shut() below. ---- */
static struct {
  int looked;
  u32 (*open)(const wchar_t *, u32, void *, const fw_session *, HANDLE *), (*close)(HANDLE);
  u32 (*sublayer)(HANDLE, const fw_sublayer *, void *), (*filter)(HANDLE, const fw_filter *, void *, u32 *);
} fw;
static const guid log_layer = { 0x7d1c5e03, 0x44a7, 0x4f3b, { 0x9b, 0x60, 0x44, 0x41, 0x53, 0x48, 0x4c, 0x47 } };

static u32 allow(HANDLE h, int protocol, int port, u32 ip, const wchar_t *name)
{
  static const guid connect_v4 = { 0xc38d57d1, 0x05a7, 0x4c33, { 0x90, 0x4f, 0x7f, 0xbc, 0xee, 0xe6, 0x0e, 0x82 } };      /* FWPM_LAYER_ALE_AUTH_CONNECT_V4 */
  static const guid f_protocol = { 0x3971ef2b, 0x623e, 0x4f9a, { 0x8c, 0xb1, 0x6e, 0x79, 0xb8, 0x06, 0xb9, 0xa7 } };      /* FWPM_CONDITION_IP_PROTOCOL */
  static const guid f_port = { 0xc35a604d, 0xd22b, 0x4e1a, { 0x91, 0xb4, 0x68, 0xf6, 0x74, 0xee, 0x67, 0x4b } };          /* FWPM_CONDITION_IP_REMOTE_PORT */
  static const guid f_address = { 0xb235ae9a, 0x1d64, 0x49b8, { 0xa4, 0x4c, 0x5f, 0xf3, 0xd9, 0x09, 0x50, 0x45 } };       /* FWPM_CONDITION_IP_REMOTE_ADDRESS */
  static const u32 high[2] = { 0xffffffffu, 0xffffffffu };
  fw_filter f;
  fw_condition c[3];
  u32 id[2] = { 0, 0 }, r = 0x80320003u;               /* as if it were not there */
  if (!ip) return r;                                   /* never a rule without an address */
  memset(&f, 0, sizeof f); memset(c, 0, sizeof c);
  c[0].field = f_protocol; c[0].value.type = 1; c[0].value.v.number = (u32)protocol;
  c[1].field = f_port; c[1].value.type = 2; c[1].value.v.number = (u32)port;
  c[2].field = f_address; c[2].value.type = 3; c[2].value.v.number = turned(ip);      /* as a number, the first part of the address on top */
  f.name = f.text = name;
  f.flags = 8;                                         /* FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT: or the unit's own block still wins */
  f.layer = connect_v4; f.sublayer = log_layer;
  f.weight.type = 4; f.weight.v.pointer = high;
  f.conditions = 3; f.condition = c;
  f.action = 0x1002;                                   /* FWP_ACTION_PERMIT */
  in();
  if (engine == h) r = fw.filter(h, &f, 0, id);        /* not when the 30 seconds were over in between */
  out();
  return r;
}

static HANDLE session(void)
{
  fw_session s;
  fw_sublayer l;
  HANDLE h = 0;
  if (!fw.looked) {
    fw.looked = 1;
    HANDLE m = dll_load(L"fwpuclnt.dll");
    fw.open = dll_function(m, "FwpmEngineOpen0"); fw.close = dll_function(m, "FwpmEngineClose0");
    fw.sublayer = dll_function(m, "FwpmSubLayerAdd0"); fw.filter = dll_function(m, "FwpmFilterAdd0");
  }
  if (!fw.open || !fw.close || !fw.sublayer || !fw.filter) { step(L"Filter: this unit has no way to ask for an exception. Going on without one."); return 0; }
  memset(&s, 0, sizeof s); memset(&l, 0, sizeof l);
  s.name = s.text = L"Dash Text logging"; s.flags = 1;  /* FWPM_SESSION_FLAG_DYNAMIC: gone with the session */
  u32 r = fw.open(0, 10 /* RPC_C_AUTHN_WINNT */, 0, &s, &h);
  if (r || !h) { step(L"Filter: it cannot be asked (Windows 0x%x). Going on without an exception.", r); return 0; }
  in(); engine = h; opened_at = GetTickCount(); out();
  l.key = log_layer; l.name = l.text = L"Dash Text logging"; l.weight = 0xffff;
  r = fw.sublayer(h, &l, 0);
  if (r && r != 0x80320009u) step(L"Filter: no place for the exception (Windows 0x%x).", r);
  return h;
}

/* closes the session, and with it every rule of it. Only the guard thread calls this. */
static void shut(const wchar_t *why)
{
  in();
  HANDLE h = engine;
  engine = 0;
  out();
  if (!h) return;
  u32 r = fw.close(h);
  step(L"Filter: the exception is closed again, %s (Windows 0x%x).", why, r);
}

static DWORD guard_thread(void *unused)
{
  (void)unused;
  for (;; Sleep(100)) {
    int late = engine && GetTickCount() - opened_at >= OPEN_MOST;
    if (late) timed_out = op_id;
    if (late || want_close) { shut(late ? L"as 30 seconds are over" : L"as the request is over"); want_close = 0; }
  }
  return 0;
}

/* ---- the unit's DNS servers, as Windows has them (FIXED_INFO of iphlpapi) ---- */
static int dns_servers(u32 ip[4])
{
  static unsigned long long room[400];
  static DWORD (*params)(void *, DWORD *);
  static int looked;
  DWORD n = sizeof room;
  int k = 0;
  if (!looked) { looked = 1; params = dll_function(dll_load(L"iphlpapi.dll"), "GetNetworkParams"); }
  if (!params || params(room, &n)) return 0;
  for (const u8 *a = (const u8 *)room + 268; a && k < 4; a = *(const u8 *const *)a) {      /* DnsServerList: next, address as text */
    u32 v = net_ip((const char *)a + 4);
    if (v) ip[k++] = v;
  }
  return k;
}

static int lookup(const char *host, u32 ip[8], int *why)
{
  static int (*find)(const char *, const char *, const void *, void **);
  static void (*drop)(void *);
  static int looked;
  struct { int flags, family, type, protocol; u32 length; char *name; void *address; void *next; } hint, *got = 0, *a;
  int k = 0;
  if (!looked) { looked = 1; HANDLE w = dll_load(L"ws2.dll"); find = dll_function(w, "getaddrinfo"); drop = dll_function(w, "freeaddrinfo"); }
  *why = -1;
  if (!find) return 0;
  memset(&hint, 0, sizeof hint);
  hint.family = 2; hint.type = 1;                      /* IPv4, TCP */
  *why = find(host, 0, &hint, (void **)&got);
  if (*why) return 0;
  for (a = got; a; a = a->next) {
    u32 v = a->family == 2 && a->address ? *(const u32 *)((const u8 *)a->address + 4) : 0;
    int have = 0;
    for (int i = 0; i < k; i++) if (ip[i] == v) have = 1;
    if (v && !have && k < 8) ip[k++] = v;
  }
  if (drop && got) drop(got);
  return k;
}

/* one call to port 443 of the address, to tell a closed way from a certificate that is not taken. Nothing is sent over it. */
static int probe(u32 ip, int *why)
{
  struct { short family; unsigned short port; u32 ip; char zero[8]; } to = { 2, 0xBB01 /* 443 */, ip, { 0 } };
  struct { u32 count; u32 s[64]; } can = { 0, { 0 } }, failed = { 0, { 0 } };
  const struct { long seconds, micro; } most = { 4, 0 };
  u32 one = 1, s;
  int how = 0, n = sizeof(int);
  *why = 0;
  if (!net.mode || (s = net.socket(2, 1, 0)) == ~0u) return -1;
  net.mode(s, 0x8004667E, &one);                       /* FIONBIO: the call does not wait */
  net.connect(s, &to, 16);
  can.count = failed.count = 1; can.s[0] = failed.s[0] = s;
  if (net.select(0, 0, &can, &failed, &most) > 0) {
    if (can.count) how = 1;
    else if (failed.count) { how = 2; if (net.option) net.option(s, 0xFFFF, 0x1007, why, &n); }
  }
  net.close(s);
  return how;
}

/* ---- what is sent: the file as text in a JSON envelope. 0: there is no such file ---- */
static int put_char(wchar_t *to, unsigned c)           /* one character as it stands in a JSON text; how many it takes */
{
  if (c == L'"' || c == L'\\') { to[0] = L'\\'; to[1] = (wchar_t)c; return 2; }
  if (c == L'\n' || c == L'\r' || c == L'\t') { to[0] = L'\\'; to[1] = c == L'\n' ? L'n' : c == L'\r' ? L'r' : L't'; return 2; }
  if (c < 32) { to[0] = L'\\'; to[1] = L'u'; to[2] = L'0'; to[3] = L'0'; to[4] = L"0123456789abcdef"[c >> 4]; to[5] = L"0123456789abcdef"[c & 15]; return 6; }
  to[0] = (wchar_t)c;
  return 1;
}

static int next_char(const u8 *s, int n, int *at)      /* the next character of a UTF-8 text */
{
  unsigned c = s[(*at)++];
  if (c >= 0xF0) { *at += 3; c = '?'; }
  else if (c >= 0xE0) { c = *at + 2 <= n ? (c & 15) << 12 | (s[*at] & 63) << 6 | (s[*at + 1] & 63) : '?'; *at += 2; }
  else if (c >= 0xC0) { c = *at < n ? (c & 31) << 6 | (s[*at] & 63) : '?'; *at += 1; }
  else if (c >= 0x80) c = '?';
  if (*at > n) *at = n;
  return (int)c;
}

static int sent_size(unsigned c)                       /* how many bytes it is on the wire */
{
  wchar_t t[6];
  int k = put_char(t, c);
  return k > 1 ? k : c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
}

/* the three files, and for each a small one that says "the last one was sent, and taken away" */
static const wchar_t *const own_file[4] = { L"", L"%sdiag.txt", L"%ssignals.txt", L"%sgetters.txt" };
static const wchar_t *const sent_note[4] = { L"", L"diag.sent", L"signals.sent", L"getters.sent" };
static u32 read_size, read_sum;                        /* of the file as it was read for sending */
static int read_cut;
static int marked(const wchar_t *name, int set);
static u32 sum(const u8 *b, u32 n) { u32 h = 2166136261u; for (u32 i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u; return h; }

static int payload(int kind, u32 most)
{
  wchar_t path[320];
  clock_time c;
  DWORD size = 0;
  int n, at = 0, o, all = 0, room, cut = 0;
  wsprintfW(path, own_file[kind], g_data);             /* these three files of the app's own folder, and no other */
  u8 *b = (u8 *)ihu_read_file(path, &size);
  if (!b) return 0;
  n = (int)size;
  read_size = size; read_sum = sum(b, size);
  GetLocalTime(&c);
  o = wsprintfW(body, L"{\"carId\":\"%s\",\"type\":\"%s\",\"app\":{\"name\":\"%s\",\"version\":\"%s\"},", car, kind == K_DIAG ? L"diag" : kind == K_SIGNALS ? L"signals" : L"getters", APP_NAME, APP_VERSION);
  o += wsprintfW(body + o, L"\"createdAt\":\"%u-%02u-%02uT%02u:%02u:%02u\",\"seq\":%u,\"data\":{\"text\":\"", c.year, c.month, c.day, c.hour, c.minute, c.second, seq_next());
  if (!most) most = OWN_MOST;
  if (most < 2048) most = 2048;
  room = (int)(most > OWN_MOST ? OWN_MOST : most) - o - 300;
  while (at < n) all += sent_size((unsigned)next_char(b, n, &at));
  at = 0;
  if (all <= room) while (at < n) o += put_char(body + o, (unsigned)next_char(b, n, &at));
  else {                                               /* too long for the server or for one request: the beginning and the end, and a line that says so */
    int head = 0, tail = 0, from = n;
    cut = 1;
    while (at < n) { int was = at, k = sent_size((unsigned)next_char(b, n, &at)); if (head + k > room / 2) { at = was; break; } head += k; }
    while (from > at) {
      int p = from - 1, q, k;
      while (p > at && (b[p] & 0xC0) == 0x80) p--;
      q = p; k = sent_size((unsigned)next_char(b, n, &q));
      if (tail + k > room / 2) break;
      tail += k; from = p;
    }
    for (int i = 0; i < at; ) { o += put_char(body + o, (unsigned)next_char(b, n, &i)); }
    o += wsprintfW(body + o, L"\\n[... cut here by Dash Text: %u of %u bytes are left out ...]\\n", (u32)(all - head - tail), (u32)all);
    for (int i = from; i < n; ) o += put_char(body + o, (unsigned)next_char(b, n, &i));
  }
  o += wsprintfW(body + o, cut ? L"\",\"cut\":true}}" : L"\"}}");
  read_cut = cut;
  body[o] = 0;
  ihu_free(b);
  return 1;
}

static void result(const wchar_t *what)                /* of a report that was to be sent: kept, with the car's clock */
{
  clock_time c;
  GetLocalTime(&c);
  in();
  wsprintfW(cfg.last, L"%u.%u.%u %u:%02u  %s: ", c.day, c.month, c.year, c.hour, c.minute, op_kind == K_DIAG ? L"Diagnose report" : op_kind == K_SIGNALS ? L"Signals recording" : L"Getters report");
  copy(cfg.last + ihu_wcslen(cfg.last), what, 100);
  out();
  if (saved()) save();
  log_count++;
}

/* the server has it: the file is taken out of the app's folder, unless it is no longer the one that was read (a newer report was
 * made while this one was on its way) or was too long to go whole. Only this one file; the stick's copy stays. */
static void taken(int kind)
{
  wchar_t path[320];
  DWORD size = 0;
  if (read_cut) { step(L"The file stays in the app's folder: it was too long to go whole."); return; }
  wsprintfW(path, own_file[kind], g_data);
  u8 *b = (u8 *)ihu_read_file(path, &size);
  int same = b && size == read_size && sum(b, size) == read_sum;
  if (b) ihu_free(b);
  if (!same) { step(L"A newer one was made meanwhile: its file stays, to be sent next."); return; }
  if (!DeleteFileW(path)) { step(L"Its file in the app's folder could not be taken away (Windows error %u).", GetLastError()); return; }
  marked(sent_note[kind], 1);
  step(L"Its file in the app's folder is taken away, so that it is not sent twice.");
}

static void finish(const wchar_t *what)                /* what: for a report, how it ended */
{
  if (op_kind != K_CHECK && what) result(what);
  want_close = 1;
  state = S_DONE;
  log_count++;
}

/* ---- the thread that looks the name up and asks the filter ---- */
static DWORD work_thread(void *unused)
{
  (void)unused;
  for (;; Sleep(100)) {
    u32 dns[4];
    int why = 0, id = op_id, literal;
    if (state != S_WORK) continue;
    int have = op_kind == K_CHECK || payload(op_kind, cfg.max);
    if (!have && marked(sent_note[op_kind], 0)) {
      step(op_kind == K_DIAG ? L"The last Diagnose report was sent already, and its file taken away: make a new one on the Diagnose page first." : op_kind == K_SIGNALS ? L"The last Signals recording was sent already, and its file taken away: make a new one on the Car page first."
           : L"The last Getters report was sent already, and its file taken away: tap Getters on the Diagnose page for a new one.");
      finish(L"nothing to send: the last one was sent already");
      continue;
    }
    if (!have) {
      step(op_kind == K_DIAG ? L"There is no Diagnose report yet: make one on the Diagnose page first." : op_kind == K_SIGNALS ? L"There is no Signals recording yet: make one on the Car page first."
           : L"There is no Getters report yet: tap Getters on the Diagnose page first.");
      finish(L"nothing to send yet");
      continue;
    }
    if (!net_start()) { step(L"This unit has no network calls for an app."); finish(L"no network calls on this unit"); continue; }
    literal = net_ip(op_host) != 0;
    int servers = literal ? 0 : dns_servers(dns);
    HANDLE h = session();
    op_ips = 0;
    if (literal) op_ip[op_ips++] = net_ip(op_host);
    else {
      if (!servers) step(L"Lookup: the unit has no DNS server configured. No exception is asked for the lookup.");
      for (int i = 0; h && i < servers; i++) {
        u32 r = allow(h, 17, 53, dns[i], L"Dash Text logging: the name lookup, UDP to port 53 of the unit's DNS server");
        step(L"Filter: outgoing UDP to port 53 of the unit's DNS server %s only: %s (Windows 0x%x).", ipw(dns[i]), r ? L"REFUSED" : L"in force", r);
      }
      op_ips = lookup(op_host, op_ip, &why);
      if (!op_ips) {
        step(why == -1 ? L"Lookup: this unit has no call to look a name up." : L"Lookup: %s was not found (Windows error %d).", wide(op_host), why);
        finish(L"the server's name was not found");
        continue;
      }
      int k = 0;                                       /* a name that leads into the car or a private network is not followed */
      for (int i = 0; i < op_ips; i++) {
        if (outside(op_ip[i])) op_ip[k++] = op_ip[i];
        else step(L"Lookup: %s is a private address or one of the car's own, and is left out.", ipw(op_ip[i]));
      }
      op_ips = k;
      if (!op_ips) { finish(L"the server's name leads to no public address"); continue; }
      for (int i = 0; i < op_ips; i++) step(L"Lookup: %s is at %s.", wide(op_host), ipw(op_ip[i]));
    }
    for (int i = 0; h && i < op_ips; i++) {
      u32 r = allow(h, 6, 443, op_ip[i], L"Dash Text logging: outgoing TCP to port 443 of the log server");
      step(L"Filter: outgoing TCP to port 443 of %s only: %s (Windows 0x%x).", ipw(op_ip[i]), r ? L"REFUSED" : L"in force", r);
    }
    if (timed_out == id) { step(L"That took more than 30 seconds: given up."); finish(L"no answer within 30 seconds"); continue; }
    int how = probe(op_ip[0], &why);
    if (how == 1) step(L"Test call: TCP to %s port 443 connected.", ipw(op_ip[0]));
    else if (how == 2) step(L"Test call: TCP to %s port 443 was turned back, Windows error %d (10013: this unit's filter; 10061: the server; 10051, 10065: no way there).", ipw(op_ip[0]), why);
    else if (how == 0) step(L"Test call: TCP to %s port 443 had no answer in 4 seconds.", ipw(op_ip[0]));
    state = S_READY;                                   /* the rest is the screen's thread's: log_tick */
  }
  return 0;
}

/* ---- the screen's thread: Qt's part ---- */
static int marked(const wchar_t *name, int set)        /* a file that says "this step was begun": still there at the next start, the step ended the app */
{
  wchar_t path[320];
  wsprintfW(path, L"%s%s", g_data, name);
  if (set < 0) return DeleteFileW(path);
  if (set) return keep(path, "1", 1);
  return ihu_file_exists(path);
}

static void qt_ready(void)
{
  static int done;
  static unsigned long long proxy[4], bytes[4], list[4], empty[4];
  if (done) return;
  done = 1;
  HANDLE n = dll_load(L"Qt5Network.dll"), q = dll_load(L"Qt5Qml.dll"), core = dll_load(L"Qt5Core.dll");
  void (*words)(void *, const wchar_t *, int) = dll_function(core, "?fromWCharArray@QString@@SA?AV1@PBGH@Z");
  void (*proxy_make)(void *, int, const void *, int, const void *, const void *) = dll_function(n, "??0QNetworkProxy@@QAA@W4ProxyType@0@ABVQString@@G11@Z");
  void (*proxy_all)(const void *) = dll_function(n, "?setApplicationProxy@QNetworkProxy@@SAXABV1@@Z");
  void (*proxy_one)(void *, const void *) = dll_function(n, "?setProxy@QNetworkAccessManager@@QAAXABVQNetworkProxy@@@Z");
  void *(*manager)(void *) = dll_function(q, "?networkAccessManager@QQmlEngine@@QBAPAVQNetworkAccessManager@@XZ");
  int (*tls)(void) = dll_function(n, "?supportsSsl@QSslSocket@@SA_NXZ");
  void (*bytes_make)(void *, const char *, int) = dll_function(core, "??0QByteArray@@QAA@PBDH@Z");
  void (*read)(void *, const void *, int) = dll_function(n, "?fromData@QSslCertificate@@SA?AV?$QList@VQSslCertificate@@@@ABVQByteArray@@W4EncodingFormat@QSsl@@@Z");
  void (*add)(const void *) = dll_function(n, "?addDefaultCaCertificates@QSslSocket@@SAXABV?$QList@VQSslCertificate@@@@@Z");
  if (words && proxy_make && proxy_all) {
    void *m = manager && proxy_one && qml_engine ? manager(qml_engine) : 0;
    words(empty, L"", 0);
    proxy_make(proxy, 2, empty, 0, empty, empty);      /* QNetworkProxy::NoProxy, and no name, port, user or password */
    proxy_all(proxy);
    if (m) proxy_one(m, proxy);
    step(L"Proxy: switched off for this app%s.", m ? L"" : L" (not for the screen's own requests: the unit lacks that call)");
  } else step(L"Proxy: this unit's Qt has no call to switch it off.");
  step(L"TLS: this unit's Qt %s.", tls && (tls() & 0xFF) ? L"has it" : L"says it has NONE: an https request cannot work");
  if (!bytes_make || !read || !add) { step(L"Certificates: this unit's Qt has no call to add any. The unit's own list from 2013 is used."); return; }
  if (marked(L"certs.try", 0)) { step(L"Certificates: adding them ended the app the last time, so it is not tried again. The unit's own list from 2013 is used."); return; }
  wchar_t path[320];
  DWORD size = 0;
  wsprintfW(path, L"%sapp\\cacert.pem", g_base);
  char *pem = (char *)ihu_read_file(path, &size);
  if (!pem || !size) { step(L"Certificates: cacert.pem is not in the app's package. The unit's own list from 2013 is used."); return; }
  marked(L"certs.try", 1);
  bytes_make(bytes, pem, (int)size);
  read(list, bytes, 0);                                /* QSsl::Pem */
  const int *d = *(const int *const *)list;            /* QList's count: begin and end */
  int count = d ? d[3] - d[2] : 0;
  add(list);
  ihu_free(pem);
  marked(L"certs.try", -1);
  step(L"Certificates: %d current authorities added to the unit's own. They are checked, always.", count);
}

/* The unit wants to be told which host a program streams from. QVICIFStreamCore of QtVictoriaIF.dll: the host as
 * https://name:443/, then "start"; the answer comes to a listener, and when none comes within two seconds the request is made all
 * the same. Whether the unit needs this at all for an app's own request is not known. Released when the request is over. */
typedef struct { const char *p; u32 n; } text;         /* QVICIF_Common_String, handed over by address; the count without the 0 at the end */
static volatile int granted, granted_how;
static void st_other(void *self, int a, int b, int c) { (void)self; (void)a; (void)b; (void)c; }
static void st_answer(void *self, int status, void *p, u32 n) { (void)self; (void)p; (void)n; granted_how = status; granted = status ? 2 : 1; }
static void *const st_calls[8] = { (void *)st_other, (void *)st_other, (void *)st_answer, (void *)st_other, (void *)st_other, (void *)st_other, (void *)st_other, (void *)st_other };
static const void *const st_listener[1] = { st_calls };
static struct { int looked, held; void *self; int (*on)(void *, const void *, int), (*off)(void *), (*connect)(void *, const text *, int, int, const text *), (*control)(void *, int); } st;
static u32 grant_at;

static void stream_release(void)
{
  if (!st.held) return;
  st.held = 0;
  int a = st.control(st.self, 1), b = st.off(st.self) & 0xFF;
  LOG("[log] the registration with the unit is given back: %d, %d", a, b);
}

static int stream_ask(void)                            /* 1: asked, an answer may come */
{
  static char url[160];
  text u, none = { "", 0 };
  if (!st.looked) {
    st.looked = 1;
    HANDLE q = dll_load(L"QtVictoriaIF.dll");
    void *(*get)(void) = dll_function(q, "?GetInstance@QVICIFStreamCore@@SAPAV1@XZ");
    st.on = dll_function(q, "?SetOnEventCallback@QVICIFStreamCore@@QAA_NPAVAbstractQVICIFStreamCoreCallback@@G@Z");
    st.off = dll_function(q, "?SetOffEventCallback@QVICIFStreamCore@@QAA_NXZ");
    st.connect = dll_function(q, "?RequestStreamConnection@QVICIFStreamCore@@QBA?AW4QVICIF_RES_TYPE@1@UQVICIF_Common_String@@GW4QVICIF_STREAM_TYPE@1@0@Z");
    st.control = dll_function(q, "?RequestStreamControl@QVICIFStreamCore@@QBA?AW4QVICIF_RES_TYPE@1@W4QVICIF_CONTROL_TYPE@1@@Z");
    if (get && st.on && st.off && st.connect && st.control && !marked(L"stream.try", 0)) st.self = get();
  }
  if (!st.self) {
    step(marked(L"stream.try", 0) ? L"Registration with the unit: it ended the app the last time, so it is left out." : L"Registration with the unit: this unit has no such call, so it is left out.");
    return 0;
  }
  int n = 0;
  for (const char *p = "https://"; *p; p++) url[n++] = *p;
  for (const char *p = op_host; *p && n < 140; p++) url[n++] = *p;
  for (const char *p = ":443/"; *p; p++) url[n++] = *p;
  url[n] = 0;
  u.p = url; u.n = (u32)n;
  granted = 0;
  marked(L"stream.try", 1);
  int heard = st.on(st.self, st_listener, 100) & 0xFF;
  int a = st.connect(st.self, &u, 1, 0, &none), b = a == 1 ? st.control(st.self, 0) : -1;
  marked(L"stream.try", -1);
  st.held = 1;
  if (a != 1 || b != 1) {
    step(L"Registration with the unit: not taken (listener %d, host %d, start %d). Going on without it.", heard, a, b);
    stream_release();
    return 0;
  }
  grant_at = GetTickCount();
  return 1;
}

static void request(void)                              /* the screen is to make it */
{
  in();
  wsprintfW(req_url, op_kind == K_CHECK ? L"https://%s/api/v1/hello" : L"https://%s/api/v1/reports", wide(op_host));
  req_post = op_kind != K_CHECK;
  out();
  step(req_post ? L"Request: the report is on its way to %s." : L"Request: asking %s who it is.", wide(op_host));
  state = S_ASK;
  log_req++;
}

static void begin(int kind)
{
  DWORD id;
  if (!threads_run) {                                  /* only now: until the first Check or the first report nothing of this runs */
    threads_run = 1;
    HANDLE a = CreateThread(0, 0x40000, work_thread, 0, 0x10000, &id), b = CreateThread(0, 0x20000, guard_thread, 0, 0x10000, &id);
    if (a) CloseHandle(a);
    if (b) CloseHandle(b);
    if (!a || !b) LOG("[log] a thread cannot be started, error %u", GetLastError());
  }
  in(); steps[0] = 0; out();
  op_kind = kind;
  op_id++;
  state = S_WORK;
  log_count++;
}

/* five times a second, from the screen's thread */
void log_tick(void)
{
  if (state == S_READY) {
    qt_ready();
    if (stream_ask()) state = S_GRANT; else request();
  } else if (state == S_GRANT && (granted || GetTickCount() - grant_at >= GRANT_MOST)) {
    if (granted == 1) step(L"Registration with the unit: granted.");
    else if (granted == 2) step(L"Registration with the unit: refused (%d). Going on all the same.", granted_how);
    else step(L"Registration with the unit: no answer in 2 seconds. Going on all the same.");
    request();
  } else if (state == S_ASK && timed_out == op_id) {
    step(L"No answer within 30 seconds: given up.");
    finish(L"no answer within 30 seconds");
  } else if (state == S_DONE) {
    stream_release();
    state = S_IDLE;
    log_count++;
  } else if (state == S_IDLE && !engine && !want_close && pending) {
    int kind = pending & 1 ? K_DIAG : pending & 2 ? K_SIGNALS : K_GETTERS;
    __sync_fetch_and_and(&pending, kind == K_DIAG ? ~1 : kind == K_SIGNALS ? ~2 : ~4);
    if (!saved()) return;
    for (int i = 0; cfg.host[i] && i < 127; i++) { op_host[i] = (char)cfg.host[i]; op_host[i + 1] = 0; }
    begin(kind);
  }
}

/* ---- the server's answer: a flat JSON text, read just far enough ---- */
static const wchar_t *value(const wchar_t *t, const char *key)
{
  for (; t && *t; t++) {
    int i = 0;
    if (*t != L'"') continue;
    while (key[i] && t[1 + i] == (wchar_t)key[i]) i++;
    if (key[i] || t[1 + i] != L'"') continue;
    const wchar_t *v = t + i + 2;
    while (*v == L' ' || *v == L'\t' || *v == L'\r' || *v == L'\n') v++;
    if (*v != L':') continue;
    for (v++; *v == L' ' || *v == L'\t' || *v == L'\r' || *v == L'\n'; v++) ;
    return v;
  }
  return 0;
}
static int word(const wchar_t *v, const char *w)
{
  int i = 0;
  if (!v) return 0;
  for (; w[i]; i++) if (v[i] != (wchar_t)w[i]) return 0;
  return !((v[i] >= L'a' && v[i] <= L'z') || (v[i] >= L'0' && v[i] <= L'9') || v[i] == L'.' || v[i] == L'_');
}
static u32 number(const wchar_t *v) { u32 n = 0; for (; v && *v >= L'0' && *v <= L'9' && n < 400000000u; v++) n = n * 10 + (u32)(*v - L'0'); return n; }

/* the screen's request is over. status: HTTP's; 0 no answer at all; -1 the screen gave up waiting */
void log_done(int id, int status, const wchar_t *answer)
{
  if (id != op_id || state != S_ASK) return;
  if (status == -1) step(L"Answer: none within 20 seconds.");
  else if (status == 0) step(L"Answer: none. The connection or its certificate was not taken (if the test call above connected, it is TLS or the proxy; Qt's own words are in the log).");
  else step(L"Answer: HTTP %d.", status);
  if (op_kind == K_CHECK) {
    int good = status == 200 && typed_at != id && word(value(answer, "ok"), "true") && word(value(answer, "service"), "\"ihu-log\"") && word(value(answer, "api"), "1");
    if (good) {
      in();
      copy(found_host, wide(op_host), 128);
      found_max = number(value(answer, "maxBytes"));
      found_needs = word(value(answer, "needsToken"), "true");
      out();
      can_save = 1;
      step(L"It is a log server (ihu-log, api 1). It takes up to %u kB a report.%s", found_max >> 10, found_needs ? L" This server wants a token." : L"");
      if (saved() && !memcmp(cfg.host, found_host, sizeof cfg.host)) { cfg.max = found_max; cfg.needs = found_needs; save(); }
    } else if (status == 200 && typed_at == id) step(L"The address was typed at since: tap Check again.");
    else if (status > 0) step(L"That is not a log server this app knows: the address is not saved.");
    finish(0);
    return;
  }
  if ((status == 201 || status == 200) && word(value(answer, "ok"), "true")) taken(op_kind);
  if ((status == 201 || status == 200) && word(value(answer, "ok"), "true")) finish(word(value(answer, "repeated"), "true") ? L"the server had it already" : L"sent");
  else if (status == 401) finish(L"refused: this server wants a token, or another one");
  else if (status == 413) finish(L"refused: too large for the server");
  else if (status == 429) finish(L"refused: too many reports in a minute");
  else if (status == 507) finish(L"refused: the server is full");
  else if (status > 0) { wchar_t t[60]; wsprintfW(t, L"not taken, HTTP %d", status); finish(t); }
  else finish(status ? L"no answer within 20 seconds" : L"no answer (connection or certificate)");
}

/* ---- from the page's buttons. 1 Check (the address), 2 Save, 3 Forget, 4 the token, 5 and 6 "Send reports" on and off,
 * 7, 8 and 9 send the Diagnose report, the Signals recording, the Getters report now, 10 the address was typed at ---- */
void log_ask(int what, const wchar_t *t)
{
  if ((what == 1 || what == 4) && dim_drives) return;  /* nothing is typed while the car drives */
  if (what == 1) {
    char host[128];
    const wchar_t *no;
    can_save = 0;
    if (state != S_IDLE || engine || want_close) return;
    no = address(t ? t : L"", host);
    if (no) { in(); steps[0] = 0; out(); step(L"%s", no); return; }
    memcpy(op_host, host, sizeof host);
    begin(K_CHECK);
  } else if (what == 2) {
    clock_time c;
    if (!can_save) return;                             /* only an address whose server has answered as a log server */
    GetLocalTime(&c);
    in();
    int send = saved() && !memcmp(cfg.host, found_host, sizeof cfg.host) ? cfg.send : 0;
    cfg.magic = MAGIC; cfg.send = send; cfg.max = found_max; cfg.needs = found_needs;
    memcpy(cfg.host, found_host, sizeof cfg.host);
    memcpy(cfg.token, typed_token, sizeof cfg.token);
    wsprintfW(cfg.checked, L"%u.%u.%u %u:%02u", c.day, c.month, c.year, c.hour, c.minute);
    cfg.last[0] = 0;
    out();
    save();
    can_save = 0;
    LOG("[log] the server's address is saved: %s", cfg.host);
  } else if (what == 3) {
    in(); memset(&cfg, 0, sizeof cfg); memset(typed_token, 0, sizeof typed_token); steps[0] = 0; out();
    pending = 0; can_save = 0;
    DeleteFileW(cfg_file);
    LOG("[log] the server's address is forgotten");
  } else if (what == 4) {
    int n = 0;
    in();
    memset(typed_token, 0, sizeof typed_token);
    for (; t && *t && n < 79; t++) if (*t > 32 && *t < 127) typed_token[n++] = *t;
    if (saved()) memcpy(cfg.token, typed_token, sizeof cfg.token);
    out();
    if (saved()) save();
  } else if (what == 5 || what == 6) {
    if (!saved()) return;
    cfg.send = what == 5;
    save();
  } else if (what >= 7 && what <= 9) {
    if (what == 8 && diag_recording()) { in(); steps[0] = 0; out(); step(L"The car is being listened to: stop the recording on the Car page first, then send it."); }
    else if (what == 9 && get_running()) { in(); steps[0] = 0; out(); step(L"The getters are being read: send the report when that is done."); }
    else if (saved()) __sync_fetch_and_or(&pending, what == 7 ? 1 : what == 8 ? 2 : 4);
  } else if (what == 10) { can_save = 0; typed_at = op_id; }
  log_count++;
}

/* a report (0), a recording (1) or a Getters report (2) was just made: sent once, if the owner has switched "Send reports" on */
void log_made(int what)
{
  marked(sent_note[what + 1], -1);                     /* there is a new one: "the last one was sent" is no longer so */
  if (saved() && cfg.send) __sync_fetch_and_or(&pending, what == 2 ? 4 : what ? 2 : 1);
}

void log_show_get(struct log_show *to)
{
  in();
  memcpy(to->car, car, sizeof to->car);
  memcpy(to->host, cfg.host, sizeof to->host);
  memcpy(to->checked, cfg.checked, sizeof to->checked);
  memcpy(to->last, cfg.last, sizeof to->last);
  to->found[0] = 0;
  if (can_save) memcpy(to->found, found_host, sizeof to->found);
  memcpy(to->steps, steps, sizeof to->steps);
  to->saved = saved(); to->send = cfg.send;
  to->needs = can_save ? found_needs : cfg.needs;
  to->token = (saved() ? cfg.token[0] : typed_token[0]) != 0;
  to->busy = state != S_IDLE || pending;
  out();
}

int log_request_get(struct log_request *to)
{
  in();
  to->id = op_id; to->post = req_post; to->body = req_post ? body : L"";
  memcpy(to->url, req_url, sizeof to->url);
  memcpy(to->token, cfg.token, sizeof to->token);
  if (!req_post || !saved() || !cfg.needs) to->token[0] = 0;
  out();
  return state == S_ASK;
}

void log_diag_line(wchar_t *to)                        /* for the Diagnose report: the server's name, never more of the address */
{
  in();
  if (saved()) wsprintfW(to, L"log server: an address is saved (%s), \"Send reports\" is %s; last: %s", cfg.host, cfg.send ? L"on" : L"off", cfg.last[0] ? cfg.last : L"nothing sent yet");
  else wsprintfW(to, L"log server: no address is saved, nothing is sent");
  out();
}

/* at the start: what the last run kept. Nothing of the network is touched here */
void log_start(void *engine_of_the_screen)
{
  DWORD n = 0;
  qml_engine = engine_of_the_screen;
  wsprintfW(cfg_file, L"%slog-server.bin", g_data);
  wsprintfW(id_file, L"%scar-id.txt", g_data);
  wsprintfW(seq_file, L"%slog-seq.bin", g_data);
  void *b = ihu_read_file(cfg_file, &n);
  if (b && n == sizeof cfg) {
    memcpy(&cfg, b, sizeof cfg);
    cfg.host[127] = 0; cfg.checked[23] = 0; cfg.token[79] = 0; cfg.last[159] = 0;
    if (cfg.magic != MAGIC) memset(&cfg, 0, sizeof cfg);
  }
  if (b) ihu_free(b);
  memcpy(typed_token, cfg.token, sizeof typed_token);
  car_id();
  log_count++;
}
