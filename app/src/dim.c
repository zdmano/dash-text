/* dim.c - four lines of text on the driver display.
 *
 * The car has a place there for what is playing: four lines and a picture. Every app with a tile may fill it, through
 * QVICIFBuiltInDIM of the unit's QtVictoriaIF.dll, and the car shows the lines of the app that has its sound
 * ("entertainment"). So the sound is asked for first, and nothing is played: the radio is silent while the lines are up.
 * Nothing else of the driver display is touched: not the dials, not the map, no warning.
 *
 * The names of the calls and how their arguments are handed over are those the unit's own DLL exports; that they work
 * this way in cars is known from Lysview (github.com/toyomsk/Lysview), which shows the phone's song with them.
 *
 * In a line as it is typed, these are replaced each time it is sent:
 *   {time} 14:05   {date} 29.12.2026   {avg} the trip computer's average   {now} what the engine uses at the moment
 * Lines that a phone or a laptop feeds (feed.c) stand in for the typed ones, and are sent as soon as they change. */
#include "app.h"

typedef struct { const char *p; u32 n; } text;       /* QVICIF_Common_String, handed over by address */
typedef struct { unsigned short year, month, weekday, day, hour, minute, second, ms; } clock_time;

wchar_t dim_typed[LINES][LINE_MOST + 1];
wchar_t dim_sent[LINES][LINE_MOST * 2];
volatile int dim_sent_count, dim_on, dim_sound, dim_take = 1, dim_drives;
const wchar_t *volatile dim_note;
static volatile int asked, typed_new, busy;

static void in(void) { while (__sync_lock_test_and_set(&busy, 1)) Sleep(1); }
static void out(void) { __sync_lock_release(&busy); }

/* ---- from the screen's thread ---- */
void dim_line(int which, const wchar_t *t)
{
  int i = 0;
  if (which < 0 || which >= LINES) return;
  in();
  for (; t[i] && i < LINE_MOST; i++) dim_typed[which][i] = t[i];
  dim_typed[which][i] = 0;
  typed_new = 1;
  out();
}

void dim_ask(int what)
{
  if (what == 2 || what == 3) { dim_take = what == 2; return; }
  if (what == 1) dim_note = 0;
  asked = what == 1;
}

/* ---- the lines are kept on the disk, so that they are there again at the next start ---- */
static wchar_t file[320];
static void lines_read(void)
{
  DWORD n = 0;
  wchar_t *b = (wchar_t *)ihu_read_file(file, &n);
  if (b && n == sizeof dim_typed) { memcpy(dim_typed, b, n); for (int i = 0; i < LINES; i++) dim_typed[i][LINE_MOST] = 0; }
  else {
    static const wchar_t *const first[LINES] = { L"Dash Text", L"{time}  {date}", L"Average {avg}", L"" };
    for (int i = 0; i < LINES; i++) { int k = 0; for (; first[i][k]; k++) dim_typed[i][k] = first[i][k]; dim_typed[i][k] = 0; }
  }
  if (b) ihu_free(b);
}

/* ---- what the car knows ---- */
static struct { void (*make)(void *), (*drop)(void *); int (*avg)(void *), (*now)(void *), (*unit)(void *); int ok; } trip;

/* The trip computer's numbers, as the unit's own programs read them: APS_UserDataSetting of AppSettingLib.dll, which looks into
 * the unit's shared memory and changes nothing. Tenths are taken for granted, as the Fuel app of the Homebrew store does;
 * "l/100 km" is written only when the car is set to that (unit 0). */
int dim_use(int current, int *unit)
{
  static unsigned long long room[64];                 /* the unit's own programs give the object 72 bytes */
  static int looked;
  if (!looked) {
    looked = 1;
    HANDLE m = dll_load(L"AppSettingLib.dll");
    trip.make = dll_function(m, "??0APS_UserDataSetting@@QAA@XZ");
    trip.drop = dll_function(m, "??1APS_UserDataSetting@@UAA@XZ");
    trip.avg = dll_function(m, "?GetAvgFuelConsumption@APS_UserDataSetting@@QAAHXZ");
    trip.now = dll_function(m, "?GetCurrentFuelConsumption@APS_UserDataSetting@@QAAHXZ");
    trip.unit = dll_function(m, "?GetFuelConsumptionUnit@APS_UserDataSetting@@QAAEXZ");
    trip.ok = trip.make && trip.drop && trip.avg && trip.now && trip.unit;
    if (!trip.ok) LOG("[car] this unit does not tell what the engine uses");
  }
  if (!trip.ok) return -1;
  trip.make(room);
  int v = current ? trip.now(room) : trip.avg(room);
  *unit = trip.unit(room) & 0xFF;
  trip.drop(room);
  static int told[2] = { -2, -2 };
  if (told[current] != v) { told[current] = v; LOG("[car] %s consumption as the unit has it: %d, unit %d", current ? L"current" : L"average", v, *unit); }
  return v;
}

/* whether the car drives: the third call of the listener tells the speed level and whether the driver's use of the screen is restricted */
static void hu_other(void *self, int a, int b) { (void)self; (void)a; (void)b; }
static void hu_speed(void *self, int level, int restricted) { (void)self; (void)level; dim_drives = (restricted & 0xFF) != 0; }
#define FOUR (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other
static void *const hu_calls[20] = { (void *)hu_other, (void *)hu_other, (void *)hu_speed, (void *)hu_other, FOUR, FOUR, FOUR, FOUR };
static const void *const hu_listener[1] = { hu_calls };

/* ---- whose the car's sound is. AbstractQVICIFResourceStatCallBack: a destructor and 13 calls with one answer each, on any thread ---- */
static void so_other(void *self, int a) { (void)self; (void)a; }
static void so_is(void *self, int a) { (void)self; dim_sound = (a & 0xFF) != 0; }      /* the answer to our question, and "it has changed" */
static void so_back(void *self, int a) { (void)self; (void)a; dim_sound = 0; }         /* given back */
static void *const so_calls[14] = { (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_is, (void *)so_back, (void *)so_is,
                                    (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_other, (void *)so_other };
static const void *const so_listener[1] = { so_calls };

static HANDLE qvi;
static void *sound;
static unsigned char (*sound_ask)(void *), (*sound_release)(void *);

static void sound_find(void)
{
  static int looked;
  if (looked) return;
  looked = 1;
  void *(*get)(void) = dll_function(qvi, "?GetInstance@QVICIFResourceStat@@SAPAV1@XZ");
  unsigned char (*listen)(void *, const void *) = dll_function(qvi, "?SetOnEventCallback@QVICIFResourceStat@@QAA_NPAVAbstractQVICIFResourceStatCallBack@@@Z");
  int (*priority)(void *) = dll_function(qvi, "?GetAudioPriority@QVICIFResourceStat@@QBA?AW4QVICIF_AUDIO_PRIORITY@QtVictoriaIF_Common@@XZ");
  sound_ask = dll_function(qvi, "?RequestAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
  sound_release = dll_function(qvi, "?ReleaseAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
  if (!get || !listen || !sound_ask || !(sound = get())) { sound = 0; LOG("[sound] nobody to ask for the car's sound"); return; }
  int heard = listen(sound, so_listener) & 0xFF;
  LOG("[sound] audio priority %d (0 is media), the car's answers are heard: %d", priority ? priority(sound) : -1, heard);
  if (!heard) sound = 0;
}

/* ---- a line as it is sent ---- */
static int put(char *to, int at, int cap, unsigned c)      /* one character as UTF-8 */
{
  if (c < 0x80) { if (at + 1 < cap) to[at++] = (char)c; }
  else if (c < 0x800) { if (at + 2 < cap) { to[at++] = (char)(0xC0 | c >> 6); to[at++] = (char)(0x80 | (c & 63)); } }
  else if (at + 3 < cap) { to[at++] = (char)(0xE0 | c >> 12); to[at++] = (char)(0x80 | (c >> 6 & 63)); to[at++] = (char)(0x80 | (c & 63)); }
  return at;
}
static int put_text(char *to, int at, int cap, const char *s) { for (; *s; s++) at = put(to, at, cap, (u8)*s); return at; }
static int put_number(char *to, int at, int cap, unsigned v, int digits)
{
  char d[12];
  int n = 0;
  do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < digits);
  while (n) at = put(to, at, cap, (u8)d[--n]);
  return at;
}
static int is(const wchar_t *t, const char *word) { int i = 0; for (; word[i]; i++) if (t[i] != (wchar_t)word[i]) return 0; return i; }

static int put_use(char *to, int at, int cap, int current)
{
  int unit = 0, v = dim_use(current, &unit);
  if (v < 0 || v > 9999) return put_text(to, at, cap, "--");
  at = put_number(to, at, cap, (unsigned)v / 10, 1);
  at = put(to, at, cap, '.');
  at = put_number(to, at, cap, (unsigned)v % 10, 1);
  return unit == 0 ? put_text(to, at, cap, " l/100 km") : at;
}

static void expand(char *to, int cap, const wchar_t *t)
{
  clock_time c;
  int at = 0, n;
  GetLocalTime(&c);
  while (*t) {
    if ((n = is(t, "{time}"))) { at = put_number(to, at, cap, c.hour, 2); at = put(to, at, cap, ':'); at = put_number(to, at, cap, c.minute, 2); }
    else if ((n = is(t, "{date}"))) { at = put_number(to, at, cap, c.day, 2); at = put(to, at, cap, '.'); at = put_number(to, at, cap, c.month, 2); at = put(to, at, cap, '.'); at = put_number(to, at, cap, c.year, 4); }
    else if ((n = is(t, "{avg}"))) at = put_use(to, at, cap, 0);
    else if ((n = is(t, "{now}"))) at = put_use(to, at, cap, 1);
    else { at = put(to, at, cap, *t); n = 1; }
    t += n;
  }
  to[at] = 0;
}

/* The 0 at the end counts: the car copies just so many bytes and then reads on to a 0. An empty line has none. */
static text text_of(const char *s) { text t = { s, 0 }; while (s[t.n]) t.n++; if (t.n) t.n++; return t; }

typedef struct { char line[LINES][LINE_MOST * 4]; } view;
static int same(const view *a, const view *b) { return !memcmp(a, b, sizeof *a); }

static void tell_screen(const view *v)                 /* plain letters are enough for the preview: the lines are typed with the app's own keys */
{
  in();
  for (int i = 0; i < LINES; i++) { int k = 0; for (; v->line[i][k] && k < LINE_MOST * 2 - 1; k++) dim_sent[i][k] = (u8)v->line[i][k] < 128 ? (wchar_t)v->line[i][k] : L'?'; dim_sent[i][k] = 0; }
  out();
  dim_sent_count++;
}

static DWORD dim_thread(void *unused)
{
  static view now, shown, blank;
  static wchar_t typed[LINES][LINE_MOST + 1];
  static const char none[1] = "";
  void *dim = 0;
  int (*tell)(const void *, const text *, const text *, const text *, const text *, const text *) = 0;
  int reached = 0, had = 0, once_more = 0, good = -1;
  u32 at = 0, wait = 0, sent = 0;
  (void)unused;
  Sleep(500);
  qvi = dll_load(L"QtVictoriaIF.dll");
  {
    void *(*info)(void) = dll_function(qvi, "?GetInstance@QVICIFHUInfo@@SAPAV1@XZ");
    unsigned char (*listen)(void *, const void *) = dll_function(qvi, "?AddEventCallback@QVICIFHUInfo@@QAA_NPBVAbstractQVICIFHUInfoCallBack@@@Z");
    void *hu = info ? info() : 0;
    LOG("[car] the car's speed messages are heard: %d", hu && listen ? listen(hu, hu_listener) & 0xFF : 0);
  }
  for (;; Sleep(200)) {
    if (typed_new) {                                   /* onto the disk a moment after the last key, not with every one */
      static u32 since;
      if (!since) since = GetTickCount() | 1;
      else if (GetTickCount() - since > 1500) {
        in(); typed_new = 0; memcpy(typed, dim_typed, sizeof typed); out();
        since = 0;
        if (!keep(file, typed, sizeof typed)) LOG("[dim] the lines cannot be saved, error %u", GetLastError());
      }
    }
    if (!asked) {
      if (!dim_on) continue;
      /* off: empty lines, twice as the car may drop one, and the sound goes back. (When another source has taken the sound, the app
       * has stopped by itself further down, and this is not reached: that one's lines stay as they are.) */
      if (dim && tell) for (int i = 0; i < 2; i++) { text e = text_of(none); LOG("[dim] the lines are taken off: %d", tell(dim, &e, &e, &e, &e, &e) & 0xFF); if (!i) Sleep(700); }
      if (had && dim_sound && sound && sound_release) { LOG("[sound] the car's sound is given back: %d", sound_release(sound) & 0xFF); for (int i = 0; i < 20 && dim_sound; i++) Sleep(25); }
      dim_sound = 0; had = 0; dim_on = 0; good = -1;
      memset(&shown, 1, 1);
      tell_screen(&blank);
      continue;
    }
    if (!reached) {                                    /* only when there is something to show: until then nothing of the car's is touched */
      reached = 1;
      void *(*instance)(void) = dll_function(qvi, "?GetInstance@QVICIFBuiltInDIM@@SAPAV1@XZ");
      void (*begin)(void *) = dll_function(qvi, "?Initialize@QVICIFBuiltInDIM@@QAAXXZ");
      tell = dll_function(qvi, "?RequestSetNowPlayingInfo@QVICIFBuiltInDIM@@QBA_NUQVICIF_Common_String@@0000@Z");
      dim = instance && begin && tell ? instance() : 0;
      LOG("[dim] %s", dim ? L"the first time: the driver display is opened" : L"the driver display cannot be reached on this unit");
      if (dim) begin(dim);
    }
    if (!dim) { dim_note = L"This unit does not let the app reach the driver display."; asked = 0; continue; }
    if (!dim_on) {                                     /* just switched on */
      dim_on = 1; had = 0; once_more = 0; wait = 0;
      memset(&shown, 1, 1);
      if (dim_take) {
        sound_find();
        if (sound && !dim_sound) {
          int r = sound_ask(sound) & 0xFF;
          for (int i = 0; i < 20 && !dim_sound; i++) Sleep(25);
          LOG("[sound] asked the car for its sound: %d, it is %s", r, dim_sound ? L"ours" : L"another's");
        }
        had = dim_sound;
        if (!had) dim_note = L"The car did not give the app its sound, so it may not show the lines.";
      }
    }
    if (had && !dim_sound) {                           /* the radio or a phone was chosen: the place is theirs now, and nothing more is sent */
      LOG("[sound] another source has the car's sound now: the lines are no longer sent");
      dim_note = L"Another source plays now, and the driver display shows that one. Tap Show to take it back.";
      had = 0; dim_on = 0; asked = 0; good = -1;
      tell_screen(&blank);
      continue;
    }
    in(); memcpy(typed, dim_typed, sizeof typed); out();
    feed_over(typed);                                  /* what a phone or a laptop feeds stands in for the typed line */
    for (int i = 0; i < LINES; i++) expand(now.line[i], sizeof now.line[i], typed[i]);
    u32 since = GetTickCount() - at;
    if (since < wait) continue;
    if (same(&now, &shown)) {                          /* the car drops an update while it is busy with the last one, and says nothing: so the last one goes twice */
      if (!once_more || since < 3000) continue;
      once_more = 0;
    } else once_more = 1;
    text t[5];
    for (int i = 0; i < LINES; i++) t[i] = text_of(now.line[i]);
    t[4] = text_of(none);                              /* no picture */
    int ok = tell(dim, &t[0], &t[1], &t[2], &t[3], &t[4]) & 0xFF;
    at = GetTickCount(); wait = ok ? 700 : 5000;
    sent++;
    if (ok) { memcpy(&shown, &now, sizeof now); tell_screen(&now); }
    else if (!dim_note) dim_note = L"The car refused the lines. The app tries again.";
    if (ok != good || sent % 300 == 0) LOG("[dim] %u: four lines %s", sent, ok ? L"taken" : L"refused");
    good = ok;
  }
  return 0;
}

void dim_start(void)
{
  DWORD id;
  wsprintfW(file, L"%slines.bin", g_data);
  lines_read();
  HANDLE h = CreateThread(0, 0x40000, dim_thread, 0, 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */, &id);
  if (h) CloseHandle(h); else LOG("[dim] the thread cannot be started, error %u", GetLastError());
}
