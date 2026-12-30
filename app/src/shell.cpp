/* shell.cpp - the app's dealings with the unit's HMI: where on the screen it may draw, and when.
 *
 * Every app with a tile has to answer the HMI's widget-state messages through IVIExtension.dll. The sequence follows
 * sls13n's sensus-sdk, by way of the OpenIHU SDK's display sample, where it is known to run on a car (IHU 3.2).
 *
 * Built with ihu/toolchain.py and no Qt headers, so the object that receives Qt signals has its meta-object written
 * out by hand (what moc would generate for this class). tests/emulate.py calls every slot through it, as Qt does. */
#include "view.h"

/* ---- meta-object of Shell ---------------------------------------------------- */

enum { SHELL_NAMES = 10, SHELL_SLOTS = 8 };

static const struct {
  QByteArrayData data[SHELL_NAMES];
  char chars[64];
} shell_strings = {
  { /* the last number: where the text starts, counted from its own entry */
    { -1, 5, 0, (SHELL_NAMES - 0) * 16 + 0 },      /* 0 "Shell" */
    { -1, 6, 0, (SHELL_NAMES - 1) * 16 + 6 },      /* 1 "onWill" */
    { -1, 0, 0, (SHELL_NAMES - 2) * 16 + 13 },     /* 2 "" */
    { -1, 5, 0, (SHELL_NAMES - 3) * 16 + 14 },     /* 3 "onDid" */
    { -1, 7, 0, (SHELL_NAMES - 4) * 16 + 20 },     /* 4 "onFrame" */
    { -1, 6, 0, (SHELL_NAMES - 5) * 16 + 28 },     /* 5 "onFull" */
    { -1, 5, 0, (SHELL_NAMES - 6) * 16 + 35 },     /* 6 "onAsk" */
    { -1, 6, 0, (SHELL_NAMES - 7) * 16 + 41 },     /* 7 "onLine" */
    { -1, 5, 0, (SHELL_NAMES - 8) * 16 + 48 },     /* 8 "onNet" */
    { -1, 9, 0, (SHELL_NAMES - 9) * 16 + 54 },     /* 9 "onNetDone" */
  },
  "Shell\0onWill\0\0onDid\0onFrame\0onFull\0onAsk\0onLine\0onNet\0onNetDone"
};

static const unsigned shell_data[] = {
  7,        /* revision */
  0,        /* class name */
  0, 0,     /* class info */
  SHELL_SLOTS, 14,    /* methods: count, offset */
  0, 0,     /* properties */
  0, 0,     /* enums */
  0, 0,     /* constructors */
  0,        /* flags */
  0,        /* signal count */
  /* slots: name, argc, parameters, tag, flags (public slot) */
  1, 0, 54, 2, 0x0a,  /* onWill */
  3, 0, 55, 2, 0x0a,  /* onDid */
  4, 0, 56, 2, 0x0a,  /* onFrame */
  5, 0, 57, 2, 0x0a,  /* onFull */
  6, 1, 58, 2, 0x0a,  /* onAsk */
  7, 2, 61, 2, 0x0a,  /* onLine */
  8, 2, 66, 2, 0x0a,  /* onNet */
  9, 3, 71, 2, 0x0a,  /* onNetDone */
  /* parameters: return type (43 = void), types (2 = int, 10 = QString), names (none) */
  43,
  43,
  43,
  43,
  43, 2, 2,
  43, 2, 10, 2, 2,
  43, 2, 10, 2, 2,
  43, 2, 2, 10, 2, 2, 2,
  0
};

static void shell_static_metacall(QObject *o, QMetaObject::Call c, int id, void **a);
static QMetaObject shell_meta = { { 0 /* QObject's, set at start */, &shell_strings, shell_data, shell_static_metacall, 0, 0 } };

/* ---- the collapsed tile ----------------------------------------------------------- */

/* The name and picture on the home screen while the tile is collapsed are what the app registers here, not what the
 * manifest says (those icons are for the menu). The unit draws them over the open app too, so there they have to be
 * empty. The three strings are passed as addresses, and the function called destroys them. At most 63 bytes each. */
typedef void (*register_fn)(void *ui, void *name, void *spoken, void *picture, int slider, unsigned, unsigned, unsigned, int);
static register_fn register_app;
static wchar_t tile_picture[320];

static void put_text(void *at, const wchar_t *s) { new (at) QString(QString::fromWCharArray((const ushort_t *)s, (int)ihu_wcslen(s))); }

static void describe(QIVIBuiltInSystemUI *ui, bool collapsed)
{
  void *text[3];
  if (!register_app) return;
  put_text(&text[0], collapsed ? APP_NAME : L"");
  put_text(&text[1], L"");
  put_text(&text[2], collapsed ? tile_picture : L"");
  register_app(ui, &text[0], &text[1], &text[2], 0, 0, 0, 0, 0);
  ihu_log(L"[view] tile: %s", collapsed ? L"name and picture given" : L"cleared, the app is open");
}

/* ---- the handshake --------------------------------------------------------------- */

class Shell : public QObject {
public:
  QQuickView *const view;

  Shell(QQuickView *v, QIVIBuiltInSystemUI *ui)
    : QObject(0), view(v), sysui(ui), timer(0), ticks(0), changing(false), allowed(false), loaded(false), frames(0), blank(0), described(0), last(), pulse(0), told_note(0), told_shown(-1), told_drives(-1), told_sound(-1), told_take(-1), told_sent(-1), told_feed(-1), told_fed(0), told_report(0), told_signals(0), told_log(0), told_req(0), told_typed(false) {}

  const QMetaObject *metaObject() const override { return &shell_meta; }
  void *qt_metacast(const char *name) override
  {
    const char *mine = "Shell";
    int i = 0;
    while (name && name[i] && name[i] == mine[i]) i++;
    if (name && name[i] == 0 && mine[i] == 0) return this;
    return QObject::qt_metacast(name);
  }
  int qt_metacall(QMetaObject::Call c, int id, void **a) override
  {
    id = QObject::qt_metacall(c, id, a);
    if (id < 0) return id;
    if (c == QMetaObject::InvokeMetaMethod) {
      if (id < SHELL_SLOTS) shell_static_metacall(this, c, id, a);
      id -= SHELL_SLOTS;
    }
    return id;
  }

  /* The HMI is about to change this app's place, or the user has begun to swipe to another pane: say "go ahead" and
   * STAY VISIBLE. Hidden here, the pane would be black until the finger is lifted. */
  void onWill()
  {
    ihu_log(L"[view] notifyWillSetWidgetState");
    changing = true;
    described = 0;                                     /* given anew after every change, as the unit may have shown another app */
    watch();
    sysui->reportWillSetWidgetStateCompleted(QIVIBuiltInSystemUI::PausingResultNoCapture);
  }

  /* the change is done: take the new place and report at once */
  void onDid()
  {
    ihu_log(L"[view] notifyDidSetWidgetState");
    changing = false;
    applyLayout();
    sysui->reportDidSetWidgetStateCompleted(QIVIBuiltInSystemUI::DrawingResultFirstDrawCompleted);
    watch();
  }

  void onFrame() { if (!frames++) ihu_log(L"[view] first frame drawn"); }      /* also for a black picture: proves little */

  void onFull()                                        /* only when the user presses the button: never by itself, never repeatedly */
  {
    ihu_log(L"[view] full screen asked for");
    if (sysui) sysui->requestFullScreenView();
  }

  /* a button: 1 show, 0 take it off, 2 and 3 whether the car's sound is asked for (dim.c); 4 and 5 the feed on and off (feed.c); 6 a report, 7 the registry,
   * 8 and 9 the car's signals (diag.c); 10 the getters (get.c) */
  void onAsk(int what)
  {
    ihu_log(L"[view] asked for %d", what);
    if (what >= 0 && what <= 3) dim_ask(what);
    else if (what == 4 || what == 5) feed_ask(what == 4);
    else if (what == 6) diag_run();
    else if (what == 7) diag_registry();
    else if (what == 8 || what == 9) diag_signals(what == 8);
    else if (what == 10) get_run();
    else if (what >= 20 && what <= 22) { look[0] = what - 20; look_keep(); }       /* the look: night, day, as the car has it */
    else if (what >= 30 && what <= 34) { look[1] = what - 30; look_keep(); }       /* and the accent colour */
    beat();
  }

  /* a line was typed: which of the four, and all of it */
  void onLine(int which, const QString &text)
  {
    const wchar_t *t = (const wchar_t *)text.utf16();
    if (t && !dim_drives) dim_line(which, t);
  }

  /* the Logging page (log.c): a button with what was typed; and the answer to the request the screen made for it */
  void onNet(int what, const QString &text)
  {
    const wchar_t *t = (const wchar_t *)text.utf16();
    ihu_log(L"[view] logging: asked for %d", what);
    log_ask(what, t ? t : L"");
    beat();
  }

  void onNetDone(int id, int status, const QString &answer)
  {
    const wchar_t *t = (const wchar_t *)answer.utf16();
    log_done(id, status, t ? t : L"");
    beat();
  }

  /* the QML is there: show the window if the unit already gave the app its place */
  void start()
  {
    loaded = true;
    look[0] = look[1] = 0;
    look_read();
    pulse = startTimer(200, Qt::CoarseTimer);
    if (!sysui) {                                      /* no way to ask the unit: just show it */
      last.width = 768; last.height = 1024; last.layoutState = 4;
      place(last);
      render(true);
      return;
    }
    applyLayout();
    watch();
  }

  /* The window covers the whole screen and never moves; the app moves inside it (qml/main.qml). */
  void applyLayout()
  {
    if (!sysui) return;
    SystemUI_LayoutInfo l = sysui->getWidgetAttribute();
    int now = l.layoutState == 2 ? 1 : 2;
    if (described != now) { described = now; describe(sysui, now == 1); }
    if (changing && l.layoutState != 3 && l.layoutState != 4) return;      /* on its way out: as it is until onDid */
    if (l.x != last.x || l.y != last.y || l.width != last.width || l.height != last.height || l.secondaryY != last.secondaryY || l.layoutState != last.layoutState) {
      last = l;
      ihu_log(L"[view] layout x=%d y=%d w=%d h=%d touch=%d,%d state=%u", l.x, l.y, l.width, l.height, l.secondaryX, l.secondaryY, l.layoutState);
      place(l);
    }
    render(l.layoutState == 3 || l.layoutState == 4);    /* on the home screen, full screen */
  }

  void place(const SystemUI_LayoutInfo &l)
  {
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (!root) return;
    int top = l.layoutState == 3 && l.secondaryY > l.y && l.secondaryY < l.y + l.height - 100 ? l.secondaryY : l.y;   /* below the unit's banner */
    const struct { const char *name; int value; } set[] = {
      { "safeX", l.x }, { "safeY", l.y }, { "safeWidth", l.width }, { "safeHeight", l.height }, { "freeY", top }, { "layoutState", (int)l.layoutState } };
    for (unsigned i = 0; i < sizeof set / sizeof *set; i++) root->setProperty(set[i].name, QVariant(set[i].value));
  }

protected:
  /* right after a change the unit may not have settled the place yet: ask again for six seconds */
  void timerEvent(QTimerEvent *e) override
  {
    if (pulse && e->timerId() == pulse) { beat(); return; }
    applyLayout();
    /* shown for two seconds and nothing drawn: the window is hidden and shown again */
    if (allowed && !frames && ++blank % 8 == 0) {
      ihu_log(L"[view] no frame drawn yet: the window is shown again");
      view->window()->hide();
      view->window()->show();
      view->window()->requestActivate();
      if (blank < 40) ticks = 24;
    }
    if (--ticks <= 0 && timer) { killTimer(timer); timer = 0; ihu_log(L"[view] settled: state %u, %u frames drawn", last.layoutState, frames); }
  }

private:
  /* the look the owner chose is kept in the app's folder */
  void look_keep()
  {
    wchar_t path[320];
    wsprintfW(path, L"%slook.bin", g_data);
    keep(path, look, sizeof look);
    told_typed = false;
  }
  void look_read()
  {
    wchar_t path[320];
    DWORD n = 0;
    wsprintfW(path, L"%slook.bin", g_data);
    int *b = (int *)ihu_read_file(path, &n);
    if (b && n == sizeof look && b[0] >= 0 && b[0] <= 2 && b[1] >= 0 && b[1] <= 4) { look[0] = b[0]; look[1] = b[1]; }
    if (b) ihu_free(b);
  }

  void say(QObject *root, const char *name, const wchar_t *t)
  {
    void *q;
    put_text(&q, t ? t : L"");
    root->setProperty(name, QVariant(*reinterpret_cast<QString *>(&q)));
    reinterpret_cast<QString *>(&q)->~QString();
  }

  /* five times a second: what the screen has to know */
  void beat()
  {
    static const char *const typed[LINES] = { "typed0", "typed1", "typed2", "typed3" }, *const sent[LINES] = { "sent0", "sent1", "sent2", "sent3" };
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (!root) return;
    if (!told_typed) {                                 /* once: the lines of the last time, the look, the version */
      told_typed = true;
      for (int i = 0; i < LINES; i++) say(root, typed[i], dim_typed[i]);
      root->setProperty("look", QVariant(look[0]));
      root->setProperty("accent", QVariant(look[1]));
      say(root, "version", APP_VERSION);
    }
    int on = dim_on,  drives = dim_drives, sound = dim_sound, take = dim_take, count = dim_sent_count;
    const wchar_t *note = dim_note;
    if (on != told_shown) { told_shown = on; root->setProperty("shown", QVariant(on)); }
    if (drives != told_drives) { told_drives = drives; root->setProperty("drives", QVariant(drives)); }
    if (sound != told_sound) { told_sound = sound; root->setProperty("sound", QVariant(sound)); }
    if (take != told_take) { told_take = take; root->setProperty("take", QVariant(take)); }
    if (count != told_sent) { told_sent = count; for (int i = 0; i < LINES; i++) say(root, sent[i], dim_sent[i]); }
    if (note != told_note) { told_note = note; say(root, "note", note); }
    int feed = feed_on, fed = feed_count, report = diag_count;
    if (feed != told_feed) { told_feed = feed; root->setProperty("feed", QVariant(feed)); }
    if (fed != told_fed) { wchar_t t[120]; told_fed = fed; feed_note_get(t); say(root, "feedNote", t); }
    if (report != told_report) { told_report = report; say(root, "report", diag_report); }
    root->setProperty("busy", QVariant((int)diag_busy));
    int signals = diag_signals_count;
    if (signals != told_signals) {
      static wchar_t now[112], first[112];
      told_signals = signals;
      int have = diag_signals_get(now, first);
      say(root, "signalsText", diag_signals_text);
      say(root, "rawNow", have ? now : L"");
      say(root, "rawFirst", have ? first : L"");
    }
    log_tick();                                        /* the Logging page: what is Qt's to do is done on this thread */
    int news = log_count, req = log_req;
    if (news != told_log) {
      static struct log_show v;
      told_log = news;
      log_show_get(&v);
      say(root, "carId", v.car); say(root, "logHost", v.saved ? v.host : L""); say(root, "logChecked", v.checked); say(root, "logLast", v.last);
      say(root, "logFound", v.found); say(root, "logSteps", v.steps);
      root->setProperty("logSend", QVariant(v.send)); root->setProperty("logNeeds", QVariant(v.needs));
      root->setProperty("logToken", QVariant(v.token)); root->setProperty("logBusy", QVariant(v.busy));
    }
    if (req != told_req) {
      static struct log_request r;
      told_req = req;
      if (log_request_get(&r)) {                         /* the number last: it is what sets the screen off */
        say(root, "reqUrl", r.url); say(root, "reqToken", r.token); say(root, "reqBody", r.body);
        root->setProperty("reqPost", QVariant(r.post));
        root->setProperty("reqId", QVariant(r.id));
      }
    }
  }

  void watch()
  {
    ticks = 24;
    if (!timer) timer = startTimer(250, Qt::CoarseTimer);
  }

  void render(bool on)
  {
    if (on == allowed || (on && !loaded)) return;
    allowed = on;
    ihu_log(on ? L"[view] window shown" : L"[view] window hidden");
    if (!on) { view->window()->hide(); return; }
    view->window()->show();
    view->window()->requestActivate();
  }

  QIVIBuiltInSystemUI *sysui;
  int timer, ticks;
  bool changing, allowed, loaded;
  unsigned frames, blank;
  int described;                                       /* the tile: 0 to be given, 1 name and picture, 2 empty */
  SystemUI_LayoutInfo last;

  int pulse;                                           /* the timer of beat */
  const wchar_t *told_note;                            /* what the QML has been told */
  int told_shown, told_drives, told_sound, told_take, told_sent, told_feed, told_fed, told_report, told_signals, told_log, told_req;
  bool told_typed;
  int look[2];                                         /* 0 night, 1 day, 2 as the car has it; the accent colour, 0 to 4 */
};

static void shell_static_metacall(QObject *o, QMetaObject::Call c, int id, void **a)
{
  Shell *s = static_cast<Shell *>(o);
  if (c != QMetaObject::InvokeMetaMethod) return;
  if (id == 0) s->onWill();
  else if (id == 1) s->onDid();
  else if (id == 2) s->onFrame();
  else if (id == 3) s->onFull();
  else if (id == 4) s->onAsk(*static_cast<int *>(a[1]));
  else if (id == 5) s->onLine(*static_cast<int *>(a[1]), *static_cast<const QString *>(a[2]));
  else if (id == 6) s->onNet(*static_cast<int *>(a[1]), *static_cast<const QString *>(a[2]));
  else if (id == 7) s->onNetDone(*static_cast<int *>(a[1]), *static_cast<int *>(a[2]), *static_cast<const QString *>(a[3]));
}

static void link_signal(QObject *sender, const char *signal, QObject *receiver, const char *slot, const wchar_t *what,
                        Qt::ConnectionType type = Qt::AutoConnection)
{
  /* "2" and "1" are what Qt's SIGNAL() and SLOT() macros put in front. A wrong name shows only in this log line. */
  QMetaObject::Connection c = QObject::connect(sender, signal, receiver, slot, type);
  ihu_log(L"[view] connect %s: %s", what, c.d_ptr ? L"ok" : L"FAILED");
}

/* ---- IVIExtension.dll, loaded while running: in the import table it would keep the program from starting ------------ */

struct LateImport { void **slot; const char *name; };
extern "C" LateImport late_IVIExtension[];                /* made by ihu/toolchain.py from qt.imports */

static bool load_ivi()
{
  HANDLE m = LoadLibraryW(L"IVIExtension.dll");
  if (!m) { ihu_log(L"[view] IVIExtension.dll cannot be loaded, error %u", GetLastError()); return false; }
  for (LateImport *f = late_IVIExtension; f->slot; f++) {
    static wchar_t w[200];
    int i = 0;
    for (; f->name[i] && i < 199; i++) w[i] = (wchar_t)f->name[i];
    w[i] = 0;
    *f->slot = GetProcAddressW(m, w);                     /* wide names on CE */
    if (!*f->slot) { ihu_log(L"[view] IVIExtension.dll has no %s", w); return false; }
  }
  register_app = (register_fn)GetProcAddressW(m, L"?registerAppDescriptions@QIVIBuiltInSystemUI@@QAAXVQString@@00W4SliderType@1@III_N@Z");
  if (!register_app) ihu_log(L"[view] IVIExtension.dll cannot register a name for the tile");
  wsprintfW(tile_picture, L"%sapp\\tile_icon.png", g_base);
  ihu_log(L"[view] IVIExtension.dll loaded");
  return true;
}

/* ---- setting it up ------------------------------------------------------------------- */

Shell *shell_start(QQuickView *view)
{
  QIVIBuiltInSystemUI *sysui = load_ivi() ? new (ihu_alloc(1024)) QIVIBuiltInSystemUI() : 0;
  shell_meta.d.superdata = qobject_meta_import;
  Shell *shell = new (ihu_alloc(sizeof(Shell) + 64)) Shell(view, sysui);
  link_signal(view->object(), "2frameSwapped()", shell, "1onFrame()", L"frameSwapped");
  if (sysui) {
    link_signal(sysui->object(), "2notifyWillSetWidgetState()", shell, "1onWill()", L"notifyWillSetWidgetState");
    link_signal(sysui->object(), "2notifyDidSetWidgetState()", shell, "1onDid()", L"notifyDidSetWidgetState");
    SystemUI_StartUpInfo st = sysui->requestGetStartUpInformation();
    ihu_log(L"[view] start-up info: resume=%u category=%u audio=%u", st.isResume, st.appCategory, st.audioPriority);
    sysui->requestSwitchImageOperationOnTile(true);
  }
  return shell;
}

void shell_qml_loaded(Shell *shell)
{
  QObject *root = reinterpret_cast<QObject *>(shell->view->rootObject());
  if (root) {
    link_signal(root, "2fullScreenAsked()", shell, "1onFull()", L"fullScreenAsked");
    link_signal(root, "2asked(int)", shell, "1onAsk(int)", L"asked");
    link_signal(root, "2typed(int,QString)", shell, "1onLine(int,QString)", L"typed");
    link_signal(root, "2net(int,QString)", shell, "1onNet(int,QString)", L"net");
    link_signal(root, "2netDone(int,int,QString)", shell, "1onNetDone(int,int,QString)", L"netDone");
  } else ihu_log(L"[view] the QML did not load");
  shell->start();
}
