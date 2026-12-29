/* feed.c - lines for the driver display from a phone or a laptop, with nothing to tap in the car.
 *
 * The app looks for a sender at port 8765 in two places: the car's gateway (the phone or laptop whose hotspot the car is on),
 * and the devices on the car's own Wi-Fi (a small network the unit is on, or 192.168.55.2-14 behind the car's Wi-Fi box). It connects OUT to the firstI
 * that answers and reads text: one line of text per line on the display, as
 *     1:Hello
 *     3:Coffee in {time}
 * The number is the line, 1 to 4. A line that was fed stands in for the typed one until the sender goes away. Nothing is
 * listened for in the car and nothing is sent: the app only reads. Only private addresses are called
 * (10.x, 172.16-31.x, 192.168.x), so the app never knocks at a mobile network's door.
 * tools/feed.py is a sender to try it with. */
#include "app.h"

struct net_calls net;
volatile int feed_on, feed_count, feed_permit_state;
volatile u32 feed_permit_code;
static wchar_t note_now[120];
static wchar_t fed[LINES][LINE_MOST + 1];
static int has[LINES];
static volatile int busy;
static wchar_t file[320];

static void in(void) { while (__sync_lock_test_and_set(&busy, 1)) Sleep(1); }
static void out(void) { __sync_lock_release(&busy); }

int net_start(void)
{
  static int looked;
  static unsigned long long room[64];                 /* WSADATA */
  if (looked) return net.ok;
  looked = 1;
  HANDLE w = dll_load(L"ws2.dll"), h = dll_load(L"iphlpapi.dll");
  net.startup = dll_function(w, "WSAStartup");
  net.socket = dll_function(w, "socket");
  net.connect = dll_function(w, "connect");
  net.recv = dll_function(w, "recv");
  net.select = dll_function(w, "select");
  net.close = dll_function(w, "closesocket");
  net.bind = dll_function(w, "bind");
  net.listen = dll_function(w, "listen");
  net.error = dll_function(w, "WSAGetLastError");
  net.mode = dll_function(w, "ioctlsocket");
  net.option = dll_function(w, "getsockopt");
  net.adapters = dll_function(h, "GetAdaptersInfo");
  net.ok = net.startup && net.socket && net.connect && net.recv && net.select && net.close && net.error && net.adapters;
  if (net.ok) { int r = net.startup(0x0202, room); LOG("[net] the network calls are there, started: %d", r); net.ok = r == 0; }
  else LOG("[net] this unit lacks a network call");
  return net.ok;
}

u32 net_ip(const char *s)                              /* "192.168.1.1" as it goes into an address; 0 if it is none */
{
  u32 ip = 0;
  for (int i = 0; i < 4; i++) {
    unsigned v = 0, n = 0;
    for (; *s >= '0' && *s <= '9' && n < 3; s++, n++) v = v * 10 + (unsigned)(*s - '0');
    if (!n || v > 255 || *s != (i < 3 ? '.' : 0)) return 0;
    if (i < 3) s++;
    ip |= v << (8 * i);
  }
  return ip;
}

/* the gateway of the first network that has one, if it is a private address */
int net_gateway(char text[16], u32 *ip)
{
  static unsigned long long room[8 * 80];              /* eight adapters of 640 bytes */
  DWORD n = sizeof room;
  if (!net_start() || net.adapters(room, &n)) return 0;
  for (const u8 *a = (const u8 *)room; a; a = *(const u8 *const *)a) {
    const char *g = (const char *)a + 472;
    u32 v = net_ip(g);
    unsigned b0 = v & 255, b1 = v >> 8 & 255;
    if (v && (b0 == 10 || (b0 == 172 && (b1 & 0xF0) == 16) || (b0 == 192 && b1 == 168))) {
      int i = 0;
      for (; g[i] && i < 15; i++) text[i] = g[i];
      text[i] = 0;
      *ip = v;
      return 1;
    }
  }
  return 0;
}

static void note(const wchar_t *f, const char *address)
{
  wchar_t w[16], t[120];
  int i = 0;
  for (; address && address[i] && i < 15; i++) w[i] = (wchar_t)address[i];
  w[i] = 0;
  wsprintfW(t, f, w);
  in();
  int same = !memcmp(t, note_now, sizeof t);
  if (!same) memcpy(note_now, t, sizeof t);
  out();
  if (!same) { feed_count++; if (t[0]) LOG("[feed] %s", t); }
}

void feed_note_get(wchar_t *to) { in(); memcpy(to, note_now, sizeof note_now); out(); }

void feed_over(wchar_t t[LINES][LINE_MOST + 1])
{
  in();
  for (int i = 0; i < LINES; i++) if (has[i]) memcpy(t[i], fed[i], sizeof fed[i]);
  out();
}

static void drop(void) { in(); memset(has, 0, sizeof has); out(); }

/* "2:text" in UTF-8 */
static void take(const char *s, int n)
{
  wchar_t w[LINE_MOST + 1];
  int k = 0, i = 2;
  if (n < 2 || s[0] < '1' || s[0] > '0' + LINES || s[1] != ':') return;
  while (i < n && k < LINE_MOST) {
    unsigned c = (u8)s[i++];
    if (c >= 0xF0) { i += 3; c = '?'; }
    else if (c >= 0xE0) { if (i + 2 <= n) { c = (c & 15) << 12 | ((u8)s[i] & 63) << 6 | ((u8)s[i + 1] & 63); } else c = '?'; i += 2; }
    else if (c >= 0xC0) { if (i < n) c = (c & 31) << 6 | ((u8)s[i] & 63); else c = '?'; i += 1; }
    else if (c >= 0x80) c = '?';
    if (c < 32) c = ' ';
    w[k++] = (wchar_t)c;
  }
  w[k] = 0;
  in();
  memcpy(fed[s[0] - '1'], w, sizeof w);
  has[s[0] - '1'] = 1;
  out();
}

/* ---- the unit's network filter (Windows Filtering Platform) turns back every call an app makes: connect gives 10013.
 * While Feed is on, and only then, the app asks the filter for an exception: outgoing TCP to port 8765, nothing else, nothing
 * incoming. It is a "dynamic" one, which Windows takes back by itself when the app closes its session or ends; nothing is
 * written to the disk or the registry. It has to clear the unit's own block (flag 8), or that block still wins.
 * That such an exception is what lets an app out is known from the Homebrew store's notes on the unit; the layouts are those
 * of Windows' fwpmtypes.h for 32 bits. ---- */
typedef struct { u32 a; unsigned short b, c; u8 d[8]; } guid;
typedef struct { u32 type; union { u32 number; const void *pointer; } v; } fw_value;      /* 1: 8 bits, 2: 16 bits, 4: points at 64 bits */
typedef struct { guid field; u32 match; fw_value value; } fw_condition;
typedef struct { guid key; const wchar_t *name, *text; u32 flags, wait, process; const void *sid; const wchar_t *user; int kernel; } fw_session;
typedef struct { guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2]; unsigned short weight, pad; } fw_sublayer;
typedef struct {
  guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2];
  guid layer, sublayer; fw_value weight; u32 conditions; const fw_condition *condition; u32 action; guid callout;
  u32 pad; u32 context[4]; void *reserved; u32 pad2; u32 id[2]; fw_value effective;
} fw_filter;
_Static_assert(sizeof(fw_condition) == 28 && sizeof(fw_session) == 48 && sizeof(fw_sublayer) == 44 && sizeof(fw_filter) == 152, "fwpmtypes.h");
_Static_assert(__builtin_offsetof(fw_filter, weight) == 72 && __builtin_offsetof(fw_filter, action) == 88 && __builtin_offsetof(fw_filter, id) == 136, "fwpmtypes.h");

static void permit(int on)
{
  static const guid connect_v4 = { 0xc38d57d1, 0x05a7, 0x4c33, { 0x90, 0x4f, 0x7f, 0xbc, 0xee, 0xe6, 0x0e, 0x82 } };      /* FWPM_LAYER_ALE_AUTH_CONNECT_V4 */
  static const guid protocol = { 0x3971ef2b, 0x623e, 0x4f9a, { 0x8c, 0xb1, 0x6e, 0x79, 0xb8, 0x06, 0xb9, 0xa7 } };        /* FWPM_CONDITION_IP_PROTOCOL */
  static const guid remote_port = { 0xc35a604d, 0xd22b, 0x4e1a, { 0x91, 0xb4, 0x68, 0xf6, 0x74, 0xee, 0x67, 0x4b } };     /* FWPM_CONDITION_IP_REMOTE_PORT */
  static const guid ours = { 0x7d1c5e02, 0x44a7, 0x4f3b, { 0x9b, 0x60, 0x44, 0x41, 0x53, 0x48, 0x54, 0x58 } };
  static const u32 high[2] = { 0xffffffffu, 0xffffffffu };
  static HANDLE engine;
  static u32 (*open)(const wchar_t *, u32, void *, const fw_session *, HANDLE *), (*close)(HANDLE);
  static u32 (*sublayer)(HANDLE, const fw_sublayer *, void *), (*filter)(HANDLE, const fw_filter *, void *, u32 *);
  static int looked;
  if (!looked) {
    looked = 1;
    HANDLE m = dll_load(L"fwpuclnt.dll");
    open = dll_function(m, "FwpmEngineOpen0"); close = dll_function(m, "FwpmEngineClose0");
    sublayer = dll_function(m, "FwpmSubLayerAdd0"); filter = dll_function(m, "FwpmFilterAdd0");
  }
  if (!open || !close || !sublayer || !filter) { feed_permit_state = on ? 2 : 0; feed_permit_code = 0; return; }
  if (!on) {
    if (engine) { u32 r = close(engine); LOG("[feed] the filter's exception is given back: %x", r); engine = 0; }
    feed_permit_state = 0;
    return;
  }
  if (engine) return;
  fw_session s;
  fw_sublayer l;
  fw_filter f;
  fw_condition c[2];
  u32 id[2] = { 0, 0 };
  memset(&s, 0, sizeof s); memset(&l, 0, sizeof l); memset(&f, 0, sizeof f); memset(c, 0, sizeof c);
  s.name = s.text = L"Dash Text feed"; s.flags = 1;     /* FWPM_SESSION_FLAG_DYNAMIC: gone with the session */
  u32 r = open(0, 10 /* RPC_C_AUTHN_WINNT */, 0, &s, &engine);
  if (r) { engine = 0; feed_permit_state = 2; feed_permit_code = r; LOG("[feed] the filter cannot be asked: %x", r); return; }
  l.key = ours; l.name = l.text = L"Dash Text feed"; l.weight = 0xffff;
  r = sublayer(engine, &l, 0);
  if (r == 0x80320009u) r = 0;                         /* it is there already */
  if (!r) {
    c[0].field = protocol; c[0].value.type = 1; c[0].value.v.number = 6;             /* TCP */
    c[1].field = remote_port; c[1].value.type = 2; c[1].value.v.number = 8765;
    f.name = f.text = L"Dash Text feed: outgoing TCP to port 8765";
    f.flags = 8;                                       /* FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT */
    f.layer = connect_v4; f.sublayer = ours;
    f.weight.type = 4; f.weight.v.pointer = high;
    f.conditions = 2; f.condition = c;
    f.action = 0x1002;                                 /* FWP_ACTION_PERMIT */
    r = filter(engine, &f, 0, id);
  }
  LOG("[feed] the filter's exception for outgoing TCP to port 8765: %x, number %u", r, id[0]);
  if (r) { close(engine); engine = 0; feed_permit_state = 2; feed_permit_code = r; }
  else feed_permit_state = 1;
}

static int private_one(u32 v)
{
  unsigned b0 = v & 255, b1 = v >> 8 & 255;
  return v && (b0 == 10 || (b0 == 172 && (b1 & 0xF0) == 16) || (b0 == 192 && b1 == 168));
}
static u32 turned(u32 v) { return v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24; }

/* Where a sender may be: a private gateway; the other addresses of a small private network the unit is on; and, when the
 * unit sits on the car's inner network (198.18.x: the Wi-Fi is then run by another box of the car, which is the unit's
 * gateway), the addresses that box gives the devices on the car's Wi-Fi, 192.168.55.2 to .14, and the usual hotspot addresses. */
int feed_places(u32 ip[62])
{
  static unsigned long long room[8 * 80];
  DWORD n = sizeof room;
  int k = 0, inner = 0;
  if (!net_start() || net.adapters(room, &n)) return 0;
  for (const u8 *a = (const u8 *)room; a; a = *(const u8 *const *)a) {
    u32 own = net_ip((const char *)a + 432), mask = turned(net_ip((const char *)a + 448)), gate = net_ip((const char *)a + 472);
    if ((own & 0xFEFF) == 0x12C6 && gate) inner = 1;    /* 198.18.0.0/15 */
    if (private_one(gate) && k < 62) ip[k++] = gate;
    if (!private_one(own)) continue;
    u32 hosts = ~mask, first = turned(own) & mask;
    if (hosts < 3 || hosts > 63) continue;             /* a big network is not searched */
    for (u32 v = first + 1; v < first + hosts && k < 62; v++) if (turned(v) != own && turned(v) != gate) ip[k++] = turned(v);
  }
  /* and, for a car that is itself on a phone's or a laptop's hotspot, the addresses such hotspots give themselves:
   * iPhone 172.20.10.1, a Mac that shares its internet 192.168.2.1 and 192.168.3.1, Android 192.168.43.1 */
  static const u32 hotspot[4] = { 0x010A14AC, 0x0102A8C0, 0x0103A8C0, 0x012BA8C0 };
  for (int i = 0; inner && i < 4 && k < 62; i++) ip[k++] = hotspot[i];
  for (u32 v = 2; inner && v <= 14 && k < 62; v++) ip[k++] = 0x0037A8C0 | v << 24;      /* 192.168.55.v */
  return k;
}

void feed_ip_text(char to[16], u32 ip)
{
  int at = 0;
  for (int b = 0; b < 4; b++) {
    unsigned v = ip >> (8 * b) & 255;
    if (v >= 100) to[at++] = (char)('0' + v / 100);
    if (v >= 10) to[at++] = (char)('0' + v / 10 % 10);
    to[at++] = (char)('0' + v % 10);
    if (b < 3) to[at++] = '.';
  }
  to[at] = 0;
}

/* Calls all of them at once, port 8765, and waits a second and a half. how[i]: 1 it answered, 2 it said no (a device is there,
 * without a sender), 0 silence. Gives the socket to the first that answered if it is to be kept, else ~0 and all are closed. */
u32 feed_call(const u32 *ip, int k, u8 *how, int *why, int keep_it, int *which)
{
  u32 s[62], one = 1, none = 0, got = ~0u;
  struct { u32 count; u32 s[64]; } can = { 0, { 0 } }, failed = { 0, { 0 } };
  if (!net.mode) return ~0u;
  for (int i = 0; i < k; i++) {
    struct { short family; unsigned short port; u32 ip; char zero[8]; } to = { 2, 0x3D22 /* 8765 */, ip[i], { 0 } };
    how[i] = 0;
    s[i] = net.socket(2, 1, 0);
    if (s[i] == ~0u) continue;
    net.mode(s[i], 0x8004667E, &one);                  /* FIONBIO: the call does not wait */
    net.connect(s[i], &to, 16);
    can.s[can.count++] = s[i];
  }
  failed = can;
  const struct { long seconds, micro; } most = { 1, 500000 };
  int r = can.count ? net.select(0, 0, &can, &failed, &most) : 0;
  for (int i = 0; i < k; i++) {
    if (s[i] == ~0u) continue;
    for (u32 j = 0; r > 0 && j < can.count && j < 64; j++) if (can.s[j] == s[i]) how[i] = 1;
    for (u32 j = 0; r > 0 && j < failed.count && j < 64; j++) if (failed.s[j] == s[i] && !how[i]) how[i] = 2;
    if (why) { int n = sizeof(int); why[i] = 0; if (how[i] == 2 && net.option) net.option(s[i], 0xFFFF, 0x1007, &why[i], &n); }      /* SO_ERROR: Windows' reason */
    if (how[i] == 1 && keep_it && got == ~0u) { got = s[i]; *which = i; net.mode(got, 0x8004667E, &none); }
    else net.close(s[i]);
  }
  return got;
}

static u32 call_out(char found[16], int *nobody)
{
  u32 ip[62];
  u8 how[62];
  int k = feed_places(ip), which = 0;
  *nobody = !k;
  if (!k) return ~0u;
  u32 s = feed_call(ip, k, how, 0, 1, &which);
  if (s != ~0u) feed_ip_text(found, ip[which]);
  return s;
}

static DWORD feed_thread(void *unused)
{
  static char got[600];
  u32 s = ~0u;
  int n = 0;
  char gate[16];
  (void)unused;
  for (;;) {
    if (!feed_on) {
      if (s != ~0u) { net.close(s); s = ~0u; }
      drop(); note(L"", 0);
      permit(0);
      Sleep(300);
      continue;
    }
    permit(1);
    if (!net_start()) { note(L"Feed: this unit has no network calls for an app.", 0); Sleep(3000); continue; }
    if (s == ~0u) {
      int nobody = 0;
      if (!net.mode) { note(L"Feed: this unit has no network calls for an app.", 0); Sleep(3000); continue; }
      s = call_out(gate, &nobody);
      if (s == ~0u) {
        note(nobody ? L"Feed: the car is on no Wi-Fi with a phone or a laptop." : L"Feed: looking for a sender on the car's Wi-Fi, port 8765.", 0);
        Sleep(3000);
        continue;
      }
      n = 0;
      note(L"Feed: connected to %s. Its lines stand in for the typed ones.", gate);
    }
    struct { u32 count; u32 s[64]; } ready = { 1, { s } };
    const struct { long seconds, micro; } most = { 0, 300000 };
    int r = net.select(0, &ready, 0, 0, &most);
    if (r == 0) continue;
    if (r > 0) r = net.recv(s, got + n, (int)sizeof got - n, 0);
    if (r <= 0) {                                      /* the sender is gone: the typed lines are back */
      net.close(s); s = ~0u;
      drop();
      note(L"Feed: the sender at %s went away. Looking again.", gate);
      Sleep(1000);
      continue;
    }
    n += r;
    int from = 0;
    for (int i = 0; i < n; i++) if (got[i] == '\n') {
      int end = i;
      if (end > from && got[end - 1] == '\r') end--;
      take(got + from, end - from);
      from = i + 1;
    }
    if (from) { n -= from; for (int i = 0; i < n; i++) got[i] = got[from + i]; }
    else if (n == (int)sizeof got) n = 0;              /* no end of line in all of it: not for us */
  }
  return 0;
}

void feed_ask(int on)
{
  int v = on != 0;
  if (v == feed_on) return;
  feed_on = v;
  if (!keep(file, &v, sizeof v)) LOG("[feed] the choice cannot be saved, error %u", GetLastError());
}

void feed_start(void)
{
  DWORD id, n = 0;
  wsprintfW(file, L"%sfeed.bin", g_data);
  int *b = (int *)ihu_read_file(file, &n);
  if (b && n == sizeof(int)) feed_on = *b == 1;
  if (b) ihu_free(b);
  HANDLE h = CreateThread(0, 0x40000, feed_thread, 0, 0x10000, &id);
  if (h) CloseHandle(h); else LOG("[feed] the thread cannot be started, error %u", GetLastError());
}
