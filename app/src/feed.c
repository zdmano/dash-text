/* feed.c - lines for the driver display from a phone or a laptop, with nothing to tap in the car.
 *
 * The car is on the phone's (or the laptop's) Wi-Fi hotspot, so that device is the car's gateway. The app connects OUT to it,
 * port 8765, and reads text: one line of text per line on the display, as
 *     1:Hello
 *     3:Coffee in {time}
 * The number is the line, 1 to 4. A line that was fed stands in for the typed one until the sender goes away. Nothing is
 * listened for in the car and nothing is sent: the app only reads. The address is the gateway's and only a private one
 * (10.x, 172.16-31.x, 192.168.x), so the app never knocks at a mobile network's door.
 * tools/feed.py is a sender to try it with. */
#include "app.h"

struct net_calls net;
volatile int feed_on, feed_count;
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
      Sleep(300);
      continue;
    }
    if (!net_start()) { note(L"Feed: this unit has no network calls for an app.", 0); Sleep(3000); continue; }
    if (s == ~0u) {
      struct { short family; unsigned short port; u32 ip; char zero[8]; } to = { 2, 0x3D22 /* 8765 */, 0, { 0 } };
      if (!net_gateway(gate, &to.ip)) { note(L"Feed: the car is on no hotspot of a phone or a laptop.", 0); Sleep(3000); continue; }
      note(L"Feed: looking for a sender at %s, port 8765.", gate);
      s = net.socket(2, 1, 0);
      if (s == ~0u) { LOG("[feed] no socket, error %d", net.error()); Sleep(3000); continue; }
      if (net.connect(s, &to, 16)) {
        LOG("[feed] nothing answers, error %d", net.error());
        net.close(s); s = ~0u;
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
