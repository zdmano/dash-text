/* get.c - Getters: every value the unit's QtVictoriaIF.dll hands a Qt app for the asking, read once and written down.
 *
 * One tap on the Diagnose page. A thread of its own calls each getter of the table below once and writes a line for each to
 * getters.txt of the app's folder (and to dash-text-getters.txt on a USB stick, if one is in): class and name, the size, the
 * bytes as hex, or the number. What the bytes mean is to be worked out at home.
 *
 * Only reads. A getter is in the table when the library's code for it was read and shows that it sends no message, writes no
 * setting and no file, and how many bytes it writes where. The ones that are not called, and why, are in "never" below.
 * What a getter does with the room it is given is checked as far as that can be done from outside: the room is filled with a
 * mark first, and a getter that writes past its size is said so in its line.
 *
 * The file holds the car's identification number, the names of the driver profiles and, if there are any, stored routes. They
 * go into that file and nowhere else: not into the log, not onto the screen, not into the Diagnose report.
 *
 * A getter may end the app on a unit this was not tried on. So a small file (getter.try) names the getter before it is called
 * and is taken away after it; one that is still there at the next run names a getter that ended the app, and that one is left
 * out from then on (getters.skip). */
#include "app.h"

typedef struct { const char *p; u32 n; } text;         /* QVICIF_Common_String: handed over by address; the count with the 0 at the end */

enum { SIGNAL, CONFIG, PERSONAL, HU, LOCALE, STAT, CLASSES };
static const struct { const char *name, *get, *begin; } classes[CLASSES] = {
  { "CarSignal", "?GetInstance@QVICIFCarSignal@@SAPAV1@XZ", "?Initialize@QVICIFCarSignal@@QAAXXZ" },
  { "CarConfiguration", "?GetInstance@QVICIFCarConfiguration@@SAPAV1@XZ", "?Initialize@QVICIFCarConfiguration@@QAAXXZ" },
  { "PersonalSettings", "?GetInstance@QVICIFPersonalSettings@@SAPAV1@XZ", "?Initialize@QVICIFPersonalSettings@@QAAXXZ" },
  { "HUInfo", "?GetInstance@QVICIFHUInfo@@SAPAV1@XZ", "?Initialize@QVICIFHUInfo@@QAAXXZ" },
  { "Locale", "?GetInstance@QVICIFLocale@@SAPAV1@XZ", "?Initialize@QVICIFLocale@@QAAXXZ" },
  { "CarStat", "?GetInstance@QVICIFCarStat@@SAPAV1@XZ", "?Initialize@QVICIFCarStat@@QAAXXZ" },
};

/* how a getter is called, and what comes back:
 *   BLOCK    f(this, room): "size" bytes are written to the room (so it is for every one of them, the small ones too)
 *   NUMBER   f(this): a number
 *   WORDS    f(this, room, a) or f(this, room, a, b): a QVICIF_Common_String in the room, pointing at a text of the library's own;
 *            a from 0 to "a", b from 0 to "b" (any number is taken: one that is not known gives an empty text)
 *   TEXT     f(this, room, room's size): a text with a 0 at its end. The library copies up to 256 bytes for the longest of them
 *   NAMES    f(this, profile, room, room's size): the name of a driver profile as UTF-8; profiles 1 to 13 (above 14 is refused)
 *   SPEECH   f(this, a language): the speech language for it, looked up in a table; asked for the system's language
 *   TIMER    f(this, which): 0 the shortest, 1 the longest press of a hard key, in ms; a 16-bit number
 *   AIRS     f(this): how many hours of air quality values the unit has kept
 *   AIR      f(this, room, hour): a C++ bool, and in the room a count and a pointer to as many pairs of numbers, made by the
 *            library for the caller; hours 0 to the count above, 24 at most
 *   ROUTES   f(this, name): how many points the stored route of that name has; a 16-bit number. The routes are files of the
 *            app's own folder, NativeRouteInfo_<name>.dat, so the folder is looked through for them
 *   ROUTE    f(this, room, name, first, last): the points; 804 bytes are written (a count and 100 points of 8 bytes) */
enum { BLOCK, NUMBER, WORDS, TEXT, NAMES, SPEECH, TIMER, AIRS, AIR, ROUTES, ROUTE };
struct getter { u8 of, how; unsigned short size; signed char a, b; const char *name, *full; };
#define CONF(n, size) { CONFIG, BLOCK, size, 0, 0, "Get" #n, "?Get" #n "@QVICIFCarConfiguration@@QBA?AUQVICIF_CarConfiguration_" #n "@@XZ" }
#define PERS(n, size, type) { PERSONAL, BLOCK, size, 0, 0, "Get" #n, "?Get" #n "@QVICIFPersonalSettings@@QBA?AUQVICIF_PersonalSettings_" #type "@@XZ" }
#define UNIT(n, type, most, more) \
  { LOCALE, NUMBER, 0, 0, 0, "RequestGet" #n, "?RequestGet" #n "@QVICIFLocale@@QBA?AW4QVICIF_" #type "@QVICIFCommon@@XZ" }, \
  { LOCALE, WORDS, 8, most, more, "RequestGet" #n "String", "?RequestGet" #n "String@QVICIFLocale@@QBA?AUQVICIF_Common_String@@W4QVICIF_" #type "@QVICIFCommon@@@Z" }
static const struct getter getters[] = {
  { SIGNAL, BLOCK, 40, 0, 0, "GetInfo", "?GetInfo@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info@@XZ" },
  { SIGNAL, BLOCK, 14, 0, 0, "GetInfoExtension", "?GetInfoExtension@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info_Extension@@XZ" },
  { SIGNAL, AIRS, 0, 0, 0, "getAirQualityMeasureValueBackupCount", "?getAirQualityMeasureValueBackupCount@QVICIFCarSignal@@QBAIXZ" },
  { SIGNAL, AIR, 8, 0, 0, "GetAirQualityMeasureValue", "?GetAirQualityMeasureValue@QVICIFCarSignal@@QBA_NPAUQVICIF_AirQualityMeasureData@@I@Z" },
  { SIGNAL, TEXT, 0, 0, 0, "GetVersionEcuSwString", "?GetVersionEcuSwString@QVICIFCarSignal@@QBAXPADI@Z" },
  CONF(CarType, 88), CONF(Tire, 8), CONF(Audio, 12), CONF(DriveMode, 12), CONF(Entertainment, 20), CONF(ExternalDevice, 16), CONF(FrontModule, 16),
  CONF(RearModule, 8), CONF(Light, 16), CONF(Lock, 28), CONF(Seat, 56), CONF(Sensor, 16), CONF(Telematic, 24), CONF(TrafficInfo, 8),
  CONF(DrivingAssist, 68), CONF(OperateRestricted, 4), CONF(Navigation, 4), CONF(Hardware, 4), CONF(DriverDistraction, 12),
  { CONFIG, TEXT, 0, 0, 0, "GetVersionHMI", "?GetVersionHMI@QVICIFCarConfiguration@@QBAXPADI@Z" },
  { CONFIG, TEXT, 1, 0, 0, "GetVinString", "?GetVinString@QVICIFCarConfiguration@@QBAXPADI@Z" },      /* size 1: the owner's own, counted for the screen */
  { PERSONAL, NUMBER, 0, 0, 0, "GetProfileKeyID", "?GetProfileKeyID@QVICIFPersonalSettings@@QBA?AW4QVICIF_PROF_KEY_ID@1@XZ" },
  PERS(RestrictProfileStatus, 4, RestrictProfileStatus), PERS(AdaptiveCruiseControl, 12, ACC), PERS(Climate, 76, Climate), PERS(DoorLock, 24, DoorLock),
  PERS(Light, 60, Light), PERS(DriveMode, 8, DriveMode), PERS(Mirror, 16, Mirror), PERS(Suspension, 8, Suspension), PERS(DriverSupport, 60, DriverSupport),
  PERS(Restriction, 12, Restriction), PERS(SpeedAlert, 20, SpeedAlert), PERS(ElectricParkingBrake, 8, ElectricParkingBrake), PERS(Wiper, 8, Wiper),
  PERS(NightMode, 4, NightMode), PERS(TrafficSignInformation, 16, TrafficSignInformation), PERS(Speech, 12, Speech),
  PERS(Camera, 16, Camera),                            /* four kept choices for the camera's picture; the camera itself is not touched */
  { PERSONAL, NAMES, 0, 0, 0, "GetProfileNameString", "?GetProfileNameString@QVICIFPersonalSettings@@QBAXW4QVICIF_PROF_KEY_ID@1@PADI@Z" },
  { HU, BLOCK, 16, 0, 0, "GetSystemDateTime", "?GetSystemDateTime@QVICIFHUInfo@@QBA?AU_SYSTEMTIME@@XZ" },
  { HU, NUMBER, 0, 0, 0, "RequestGetStartupLanguage", "?RequestGetStartupLanguage@QVICIFHUInfo@@QBA?AW4QVICIF_SYSTEM_LANGUAGE@QVICIFCommon@@XZ" },
  { HU, NUMBER, 1, 0, 0, "RequestGetSystemLanguage", "?RequestGetSystemLanguage@QVICIFHUInfo@@QBA?AW4QVICIF_SYSTEM_LANGUAGE@QVICIFCommon@@XZ" },      /* size 1: kept for the next */
  { HU, SPEECH, 0, 0, 0, "RequestGetSpeechLanguage", "?RequestGetSpeechLanguage@QVICIFHUInfo@@QBA?AW4QVICIF_SPEECH_LANGUAGE@QVICIFCommon@@W4QVICIF_SYSTEM_LANGUAGE@3@@Z" },
  { HU, TIMER, 0, 1, 0, "RequestGetHardKeyTimerThreshold", "?RequestGetHardKeyTimerThreshold@QVICIFHUInfo@@QBAGW4QVICIF_TIMER_THRESHOLD@1@@Z" },
  UNIT(ClockFormat, CLK_FMT, 1, -1),
  { LOCALE, NUMBER, 0, 0, 0, "RequestGetDateFormat", "?RequestGetDateFormat@QVICIFLocale@@QBA?AW4QVICIF_DATE_FMT@QVICIFCommon@@XZ" },
  { LOCALE, WORDS, 8, 2, 2, "RequestGetDateFormatString", "?RequestGetDateFormatString@QVICIFLocale@@QBA?AUQVICIF_Common_String@@W4QVICIF_DATE_FMT@QVICIFCommon@@W4QVICIF_SHOWING_DATE_FMT@4@@Z" },
  { LOCALE, WORDS, 8, 1, -1, "RequestGetDayOfWeekFormatString", "?RequestGetDayOfWeekFormatString@QVICIFLocale@@QBA?AUQVICIF_Common_String@@W4QVICIF_DAY_OF_WEEK_FMT@QVICIFCommon@@@Z" },
  UNIT(TemperatureUnit, TEMP_UNIT, 1, -1), UNIT(DistanceLongUnit, DISTANCE_LONG_UNIT, 1, -1), UNIT(DistanceShortUnit, DISTANCE_SHORT_UNIT, 2, -1),
  UNIT(FuelConsumptionUnit, FUELCON_UNIT, 3, -1), UNIT(SpeedUnit, SPD_UNIT, 1, -1), UNIT(VolumeUnit, VOLUME_UNIT, 2, -1), UNIT(PressureUnit, PRESS_UNIT, 3, -1),
  { STAT, ROUTES, 0, 0, 0, "RequestGetRouteInformationNum", "?RequestGetRouteInformationNum@QVICIFCarStat@@QBAGUQVICIF_Common_String@@@Z" },
  { STAT, ROUTE, 804, 0, 0, "RequestGetRouteInformation", "?RequestGetRouteInformation@QVICIFCarStat@@QBA?AUQVICIF_CarStat_Route_Info@@UQVICIF_Common_String@@GG@Z" },
};
enum { GETTERS = sizeof getters / sizeof getters[0] };

/* not called here, not even looked up. The first 15 send a message to the unit's QtArbiter or on to the car */
static const char *const never[] = {
  "CarStat::RequestPrepareRouteInformation", "CarStat::RequestStopRouteInformation", "CarStat::RequestADASInformation", "CarStat::RequestDestinationInfomation",
  "CarStat::RequestItineraryInfomation", "CarStat::RequestNotificationSetCarStat", "HUInfo::RequestCloudEntryPointInformation", "HUInfo::RequestInternetNaviAppInformation",
  "HUInfo::RequestNaviAppInformation", "HUInfo::RequestRestartQtApplication", "Locale::RequestNotificationSetDataUnit", "Sensor::RequestGNSSData",
  "Location::RequestLocDiagInfo", "CarSignal::RequestPowerModeStatus", "CarSignal::RequestPrepareEcuSwString",
  "CarStat::RequestDeleteRouteInformation", "CarConfiguration::RequestPrepareCarConfigData" };
enum { SENDERS = 15, NEVER = sizeof never / sizeof never[0] };

enum { ROOM = 0x1000, SPARE = 0x100, MARK = 0xA5, TEXT_ROOM = 0x200, LINE = 4200, ALL = 60000 };
_Static_assert(804 + SPARE <= ROOM && TEXT_ROOM + SPARE <= ROOM && TEXT_ROOM >= 256, "the room is too small for a getter");
static u8 room[ROOM];
static char ln[LINE + 100], all[ALL + LINE + 200], skip[2000];
static int ll, al, wide_at;
static volatile int running;
static HANDLE gf = INVALID_HANDLE_VALUE;

int get_running(void) { return running; }

/* ---- a line of the file: plain letters, put together here ---- */
static void ps(const char *s) { while (*s && ll < LINE) ln[ll++] = *s++; }
static void pu(u32 v) { char t[12]; int n = 0; do t[n++] = (char)('0' + v % 10); while (v /= 10); while (n && ll < LINE) ln[ll++] = t[--n]; }
static void pd(int v) { if (v < 0) { ps("-"); pu(0u - (u32)v); } else pu((u32)v); }
static void ph(const u8 *p, int n) { for (int i = 0; i < n && ll < LINE; i++) { ln[ll++] = "0123456789abcdef"[p[i] >> 4]; ln[ll++] = "0123456789abcdef"[p[i] & 15]; } }
static void end(void)
{
  DWORD put = 0;
  ln[ll++] = '\r'; ln[ll++] = '\n';
  if (gf != INVALID_HANDLE_VALUE) { WriteFile(gf, ln, (DWORD)ll, &put, 0); FlushFileBuffers(gf); }
  if (al < ALL) { memcpy(all + al, ln, (size_t)ll); al += ll; }
  ll = 0;
}
static void named(const struct getter *g) { ps(classes[g->of].name); ps("::"); ps(g->name); }

/* ---- the screen's text: no value of the car's is ever put here ---- */
static void say(const char *s) { while (*s && wide_at < 13000) diag_report[wide_at++] = (wchar_t)(u8)*s++; diag_report[wide_at] = 0; }
static void sayn(u32 v) { char t[12], c[2] = { 0, 0 }; int n = 0; do t[n++] = (char)('0' + v % 10); while (v /= 10); while (n) { c[0] = t[--n]; say(c); } }

/* ---- the two small files ---- */
static int same(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static int length(const char *s) { int n = 0; while (s[n]) n++; return n; }

static int skipped(const char *id)                     /* a line of getters.skip */
{
  int n = length(id);
  for (const char *p = skip; *p; ) {
    const char *e = p;
    while (*e && *e != '\r' && *e != '\n') e++;
    if (e - p == n && same(p, id, n)) return 1;
    for (p = e; *p == '\r' || *p == '\n'; p++) ;
  }
  return 0;
}

static void mark(const char *id)                       /* 0: the call is over */
{
  wchar_t path[320];
  wsprintfW(path, L"%sgetter.try", g_data);
  if (id) keep(path, id, (DWORD)length(id)); else DeleteFileW(path);
}

static const char *left_behind(void)                   /* the getter that ended the app the last time: into the list, for good */
{
  static char id[100];
  wchar_t path[320];
  DWORD n = 0;
  int k = 0;
  wsprintfW(path, L"%sgetters.skip", g_data);
  char *b = (char *)ihu_read_file(path, &n);
  for (DWORD i = 0; b && i < n && k < (int)sizeof skip - 120; i++) if (b[i] == '\r' || b[i] == '\n' || (b[i] > 32 && b[i] < 127)) skip[k++] = b[i];
  skip[k] = 0;
  if (b) ihu_free(b);
  wsprintfW(path, L"%sgetter.try", g_data);
  n = 0;
  b = (char *)ihu_read_file(path, &n);
  id[0] = 0;
  for (DWORD i = 0; b && i < n && i < sizeof id - 1 && b[i] > 32 && b[i] < 127; i++) { id[i] = b[i]; id[i + 1] = 0; }
  if (b) ihu_free(b);
  if (!id[0]) { if (ihu_file_exists(path)) DeleteFileW(path); return 0; }
  if (!skipped(id)) {
    for (int s = 0; id[s]; s++) skip[k++] = id[s];
    skip[k++] = '\r'; skip[k++] = '\n'; skip[k] = 0;
    wsprintfW(path, L"%sgetters.skip", g_data);
    if (!keep(path, skip, (DWORD)k)) return id;        /* the list is not on the disk: the note stays, so that it is read again */
  }
  mark(0);
  return id;
}

/* ---- the room: filled with a mark before every call, so that what a getter wrote can be told from what it did not ---- */
static void fresh(int zeros) { memset(room, MARK, sizeof room); if (zeros) memset(room, 0, (size_t)zeros); }

static int past(int size)                              /* how far beyond its size the room was written to; 0: not at all */
{
  int to = 0;
  for (int i = size; i < size + SPARE; i++) if (room[i] != MARK) to = i + 1;
  return to;
}

static int block_out(int size)                         /* 1: it was written to */
{
  int any = 0, more = past(size);
  for (int i = 0; i < size; i++) if (room[i] != MARK) any = 1;
  ps(" "); pu((u32)size); ps(" ");
  if (any) ph(room, size); else ps("nothing was written");
  if (more) { ps(" AND WRITTEN PAST ITS SIZE, up to byte "); pu((u32)more); ps(": "); ph(room + size, more - size); }
  return any;
}

static int text_out(const u8 *p, int most)             /* its length, the bytes, and the plain letters of it once more */
{
  int n = 0;
  while (n < most && p[n]) n++;
  ps(" text "); pu((u32)n); ps(" "); ph(p, n); ps(" \"");
  for (int i = 0; i < n && ll < LINE; i++) ln[ll++] = p[i] >= 32 && p[i] < 127 && p[i] != '"' && p[i] != '\\' ? (char)p[i] : '.';
  ps("\"");
  return n;
}

static int room_text_out(void)
{
  int n = text_out(room, TEXT_ROOM), more = past(TEXT_ROOM);
  if (more) { ps(" AND WRITTEN PAST ITS ROOM, up to byte "); pu((u32)more); }
  return n;
}

/* ---- the routes: files of the app's own folder, if the unit ever made one for this app ---- */
enum { ROUTES_MOST = 4 };
static char route[ROUTES_MOST][48];
static u32 route_points[ROUTES_MOST];
static int routes_found;

static void routes_look(HANDLE core)
{
  static struct { DWORD attributes; DWORD times[6]; DWORD high, low, id; wchar_t name[260]; } f;
  HANDLE (*first)(const wchar_t *, void *) = dll_function(core, "FindFirstFileW");
  int (*next)(HANDLE, void *) = dll_function(core, "FindNextFileW"), (*done)(HANDLE) = dll_function(core, "FindClose");
  wchar_t path[340];
  routes_found = 0;
  if (!first || !next || !done) return;
  wsprintfW(path, L"%sNativeRouteInfo_*.dat", g_data);
  HANDLE h = first(path, &f);
  if (h == INVALID_HANDLE_VALUE) return;
  for (int n = 0; n < 40 && routes_found < ROUTES_MOST; n++) {
    int k = 0, ok = !(f.attributes & 0x10);
    f.name[259] = 0;
    while (f.name[k]) k++;
    if (k < 21 || k > 16 + 40 + 4) ok = 0;             /* NativeRouteInfo_ and .dat around a name of 1 to 40 letters */
    for (int i = 16; ok && i < k - 4; i++) { wchar_t c = f.name[i]; if (c <= 32 || c >= 127 || c == L'\\' || c == L'/' || c == L'%') ok = 0; else route[routes_found][i - 16] = (char)c; }
    if (ok) { route[routes_found][k - 20] = 0; routes_found++; }
    if (!next(h, &f)) break;
  }
  done(h);
}

/* ---- what the run found, for the screen: counts only ---- */
static int calls, own_number, own_names, own_route_bytes;
static u32 air_hours, language;

static void one(void *self, const struct getter *g, void *f)
{
  if (g->how == BLOCK) {
    void (*call)(void *, void *) = f;
    fresh(0); call(self, room); calls++;
    named(g);
    if (block_out(g->size) && g->of == CONFIG) {
      int zeros = 1;
      for (int i = 0; i < g->size; i++) if (room[i]) zeros = 0;
      if (zeros) ps(" (all zeros: the unit's store of the car's configuration was not made ready)");
    }
    end();
  } else if (g->how == NUMBER || g->how == AIRS) {
    int (*call)(void *) = f;
    int v = call(self); calls++;
    if (g->how == AIRS) air_hours = (u32)v;
    else if (g->size) language = (u32)v;
    named(g); ps(" int "); pd(v); end();
  } else if (g->how == WORDS) {
    void (*call)(void *, void *, int, int) = f;
    for (int a = 0; a <= g->a; a++) for (int b = 0; b <= (g->b < 0 ? 0 : g->b); b++) {
      text t;
      int any = 0;
      fresh(0); call(self, room, a, b); calls++;
      named(g); ps("("); pd(a); if (g->b >= 0) { ps(","); pd(b); } ps(")");
      for (int i = 0; i < 8; i++) if (room[i] != MARK) any = 1;
      memcpy(&t, room, sizeof t);
      if (!any) ps(" nothing was written");
      else if (!t.p || !t.n || t.n > 4096) { ps(" text 0  \"\" (pointer and count: "); ph(room, 8); ps(")"); }
      else text_out((const u8 *)t.p, t.n > 64 ? 64 : (int)t.n);
      if (past(8)) { ps(" AND WRITTEN PAST ITS SIZE, up to byte "); pu((u32)past(8)); }
      end();
    }
  } else if (g->how == TEXT) {
    void (*call)(void *, void *, u32) = f;
    fresh(TEXT_ROOM); call(self, room, TEXT_ROOM); calls++;
    named(g);
    int n = room_text_out();
    if (g->size) own_number = n;
    if (!n) ps(g->of == CONFIG ? " (empty: the unit's store of the car's configuration was not made ready)" : " (empty: the unit fills it only when asked by a message, and this app sends none)");
    end();
  } else if (g->how == NAMES) {
    void (*call)(void *, int, void *, u32) = f;
    for (int id = 1; id <= 13; id++) {
      fresh(TEXT_ROOM); call(self, id, room, TEXT_ROOM); calls++;
      named(g); ps("("); pd(id); ps(")");
      if (room_text_out()) own_names++;
      end();
    }
  } else if (g->how == SPEECH) {
    int (*call)(void *, u32) = f;
    int v = call(self, language); calls++;
    named(g); ps("("); pu(language); ps(") int "); pd(v); end();
  } else if (g->how == TIMER) {
    int (*call)(void *, int) = f;
    for (int a = 0; a <= g->a; a++) { int v = call(self, a) & 0xFFFF; calls++; named(g); ps("("); pd(a); ps(") int "); pd(v); end(); }
  } else if (g->how == AIR) {
    int (*call)(void *, void *, u32) = f;
    u32 most = air_hours > 24 ? 24 : air_hours;
    for (u32 hour = 0; hour <= most; hour++) {
      struct { int count; const u8 *pairs; } d;
      fresh(16);
      int ok = call(self, room, hour) & 0xFF;          /* a C++ bool: only the low byte counts */
      calls++;
      memcpy(&d, room, sizeof d);
      named(g); ps("("); pu(hour); ps(") "); ps(ok ? "true" : "false"); ps(" count "); pd(d.count);
      /* the pairs are the library's, made for this call; they are read and left alone (a few bytes, not given back) */
      if (ok && d.pairs && d.count > 0 && d.count < 100000) { ps(" "); ph(d.pairs, (d.count > 24 ? 24 : d.count) * 8); if (d.count > 24) ps(" ..."); }
      if (past(16)) { ps(" AND WRITTEN PAST ITS SIZE, up to byte "); pu((u32)past(16)); }
      end();
    }
  } else if (g->how == ROUTES) {
    int (*call)(void *, const text *) = f;
    if (!routes_found) { named(g); ps(" not called: no stored route (no NativeRouteInfo_*.dat in the app's folder; the unit makes one only when asked by a message, and this app sends none)"); end(); }
    for (int i = 0; i < routes_found; i++) {
      text t = { route[i], (u32)length(route[i]) + 1 };
      route_points[i] = (u32)call(self, &t) & 0xFFFF; calls++;
      named(g); ps("("); ps(route[i]); ps(") int "); pu(route_points[i]); end();
    }
  } else if (g->how == ROUTE) {
    void (*call)(void *, void *, const text *, u32, u32) = f;
    if (!routes_found) { named(g); ps(" not called: no stored route"); end(); }
    for (int i = 0; i < routes_found; i++) {
      text t = { route[i], (u32)length(route[i]) + 1 };
      u32 last = (route_points[i] > 100 ? 100 : route_points[i]) - 1;
      named(g); ps("("); ps(route[i]);
      if (!route_points[i] || route_points[i] == 0xFFFF) { ps(") not called: the route has no points"); end(); continue; }
      fresh(0); call(self, room, &t, 0, last); calls++;
      ps(",0,"); pu(last); ps(")");
      if (block_out(g->size)) own_route_bytes += g->size;
      end();
    }
  }
}

static DWORD get_thread(void *unused)
{
  struct { unsigned short year, month, weekday, day, hour, minute, second, ms; } c;
  HANDLE core = dll_load(L"coredll.dll"), q = dll_load(L"QtVictoriaIF.dll");
  static wchar_t sticks[4][8];
  static const char *out[GETTERS + CLASSES], *why[GETTERS + CLASSES];
  wchar_t path[320];
  char id[100];
  void *self[CLASSES];
  int read = 0, left = 0, idle = 0, on_stick = 0;
  (void)unused;
  ll = al = wide_at = calls = own_names = own_route_bytes = 0; own_number = -1; air_hours = language = 0;
  const char *ended = left_behind();
  wsprintfW(path, L"%sgetters.txt", g_data);
  gf = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  GetLocalTime(&c);
  for (const wchar_t *w = APP_VERSION; *w && ll < 23; w++) id[ll++] = (char)*w;
  id[ll] = 0; ll = 0;
  ps("Dash Text "); ps(id); ps(" getters, "); pu(c.day); ps("."); pu(c.month); ps("."); pu(c.year); ps(" "); pu(c.hour); ps(c.minute < 10 ? ":0" : ":"); pu(c.minute);
  ps(". Each line: class and name, the size in bytes and the bytes as hex, or \"int\" and the number, or \"text\", its length, its bytes and its plain letters."); end();
  ps("This file holds the car's identification number, the names of the driver profiles and stored routes, if the unit gave them."); end();
  if (ended) { ps(ended); ps(" was being called when the app ended the last time: it is left out from now on"); end(); LOG("[get] a getter ended the app the last time: it is left out from now on"); }
  routes_look(core);
  for (int k = 0; k < CLASSES; k++) {                  /* each class is opened as the library wants it: that sends nothing */
    void *(*get)(void) = 0;
    void (*begin)(void *) = 0;
    const char *no = 0;
    int mine = 0;
    self[k] = 0;
    for (int i = 0; i < GETTERS; i++) if (getters[i].of == k) mine++;
    ps(classes[k].name); ps("::Initialize"); memcpy(id, ln, (size_t)ll); id[ll] = 0; ll = 0;
    if (skipped(id)) no = "opening it ended the app in an earlier run";
    else if (!q || !(get = dll_function(q, classes[k].get)) || !(begin = dll_function(q, classes[k].begin))) no = "not in this unit's library";
    else {
      mark(id);
      self[k] = get();
      if (self[k]) begin(self[k]);
      mark(0);
      if (!self[k]) no = "the library gave no object for it";
    }
    if (no) { out[left] = classes[k].name; why[left++] = no; ps(classes[k].name); ps(" left out with its "); pu((u32)mine); ps(" getters: "); ps(no); end(); continue; }
    if (k == CONFIG) { ps("CarConfiguration: zeros and empty texts mean that the unit's store of the car's configuration was not made ready for apps. Making it ready writes to the unit's shared memory, so this app does not do it."); end(); }
    for (int i = 0; i < GETTERS; i++) if (getters[i].of == k) {
      const struct getter *g = &getters[i];
      void *f;
      named(g); memcpy(id, ln, (size_t)ll); id[ll] = 0; ll = 0;
      if (skipped(id)) no = "ended the app in an earlier run";
      else if (!(f = dll_function(q, g->full))) no = "not in this unit's library";
      else no = 0;
      if (no) { out[left] = g->name; why[left++] = no; ps(id); ps(" left out: "); ps(no); end(); continue; }
      int before = calls;
      mark(id);
      one(self[k], g, f);
      mark(0);
      if (calls > before) read++; else idle++;
    }
  }
  for (int i = 0; i < NEVER; i++) {
    ps(never[i]); ps(i < SENDERS ? " not called by Getters: it sends a message" : i == SENDERS ? " not called by Getters: it deletes a stored route" : " not called by Getters: it writes to the unit's shared memory");
    end();
  }
  int ok = gf != INVALID_HANDLE_VALUE, n = diag_sticks(sticks);
  if (ok) { FlushFileBuffers(gf); CloseHandle(gf); }
  gf = INVALID_HANDLE_VALUE;
  for (int i = 0; i < n && !on_stick; i++) {
    wsprintfW(path, L"%s\\dash-text-getters.txt", sticks[i]);
    on_stick = keep(path, all, (DWORD)al);
  }
  LOG("[get] the getters: %d read in %d calls, %d left out, in the app's folder %d, on a stick %d", read, calls, left, ok, on_stick);
  say("Getters: what the unit's library hands a Qt app for the asking. Read only: nothing is sent, nothing is set.\n\n");
  sayn((u32)read); say(" getters read, in "); sayn((u32)calls); say(" calls. "); sayn((u32)left); say(" left out in this run.\n");
  if (idle) { say("Not called, as there is no stored route: "); sayn((u32)idle); say(".\n"); }
  for (int i = 0; i < left; i++) { say("  "); say(out[i]); say(": "); say(why[i]); say("\n"); }
  say("Not called by Getters: "); sayn(SENDERS); say(" that send a message, 1 that deletes a stored route, 1 that writes to the unit's shared memory.\n\n");
  say("The car's identification number: ");
  if (own_number < 0) say("not read"); else if (!own_number) say("read, empty"); else { say("read, "); sayn((u32)own_number); say(" bytes"); }
  say(".\nNames of driver profiles: "); sayn((u32)own_names); say(" read.\nStored routes: ");
  if (own_route_bytes) { say("read, "); sayn((u32)own_route_bytes); say(" bytes"); } else say("none");
  say(".\n\n");
  say(ok ? "Saved as getters.txt in the app's folder" : "The file could not be made in the app's folder");
  say(on_stick ? ", and as dash-text-getters.txt on the USB stick.\n" : ". No USB stick was in.\n");
  say("That file holds the identification number, the profile names and the routes: send it to your own server only.\n");
  running = 0;
  if (ok) log_made(2);                                 /* to the owner's log server, if that is switched on (log.c) */
  diag_count++;
  diag_busy = 0;
  return 0;
}

void get_run(void)
{
  DWORD id;
  if (diag_busy) return;
  diag_busy = 1; running = 1;
  HANDLE h = CreateThread(0, 0x40000, get_thread, 0, 0x10000, &id);
  if (h) CloseHandle(h); else { diag_busy = 0; running = 0; LOG("[diag] the thread cannot be started, error %u", GetLastError()); }
}
