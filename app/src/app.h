/* app.h - what the files share */
#pragma once
#include <ihu/ihu.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned int u32;
typedef unsigned char u8;

/* a line in the log, with the seconds since the unit started in front */
#define LOG(f, ...) ihu_log(L"%u.%u " f, GetTickCount() / 1000u, GetTickCount() / 100u % 10u, ##__VA_ARGS__)

/* main.cpp */
extern wchar_t g_data[300];                          /* "\HDD3\Qt\0x000000A7\data\" */
extern wchar_t g_base[260];                          /* the package folder, "\HDD3\Qt\0x000000A7\" */
HANDLE dll_load(const wchar_t *name);
void *dll_function(HANDLE dll, const char *name);    /* with a line in the log if it is not there */
int keep(const wchar_t *path, const void *what, DWORD n);       /* 1: all of it is on the disk */

/* dim.c: the four lines on the driver display */
enum { LINES = 4, LINE_MOST = 48 };                  /* characters in a line as it is typed */
extern wchar_t dim_typed[LINES][LINE_MOST + 1];      /* as typed, with {time} and the like in it; read at the start from the disk */
extern wchar_t dim_sent[LINES][LINE_MOST * 2];       /* as the car was given them last */
extern volatile int dim_sent_count;                  /* goes up whenever dim_sent is new */
void dim_start(void);                                /* reads the saved lines, starts the thread */
void dim_line(int which, const wchar_t *text);       /* a line was typed */
void dim_ask(int what);                              /* 1: show; 0: take it off; 2, 3: the car's sound is to be asked for, or not */
extern volatile int dim_on, dim_sound, dim_take, dim_drives;    /* shown; the car's sound is ours; it is asked for; the car drives */
extern const wchar_t *volatile dim_note;             /* what the screen is to say */
int dim_use(int current, int *unit);                 /* the trip computer's number as the unit has it; -1: none */

/* feed.c: lines from a phone or a laptop on the same Wi-Fi */
struct net_calls {
  int ok;
  int (*startup)(int, void *), (*connect)(u32, const void *, int), (*recv)(u32, char *, int, int), (*select)(int, void *, void *, void *, const void *);
  int (*close)(u32), (*bind)(u32, const void *, int), (*listen)(u32, int), (*error)(void);
  u32 (*socket)(int, int, int);
  int (*mode)(u32, long, u32 *);                     /* ioctlsocket */
  int (*option)(u32, int, int, void *, int *);       /* getsockopt */
  DWORD (*adapters)(void *, DWORD *);
};
extern struct net_calls net;
int net_start(void);                                 /* 1: the unit's network calls are there */
int net_gateway(char text[16], u32 *ip);             /* 1: the car is on a network with a private gateway */
void feed_start(void);                               /* reads the saved choice, starts the thread */
void feed_ask(int on);
int feed_places(u32 ip[62]);                         /* where a sender may be: how many */
u32 feed_call(const u32 *ip, int k, u8 *how, int *why, int keep_it, int *which);
void feed_ip_text(char to[16], u32 ip);
void feed_over(wchar_t lines[LINES][LINE_MOST + 1]); /* puts the lines that were fed over the typed ones */
void feed_note_get(wchar_t *to);                     /* 120 characters: what the feed does */
extern volatile int feed_on, feed_count, feed_permit_state;       /* feed_permit_state: 0 not asked for, 1 in force, else Windows' refusal */
extern volatile u32 feed_permit_code;             /* feed_count goes up whenever the note is new */

/* diag.c: a report of what an app sees on this unit */
void diag_run(void);
void diag_signals(int on);                           /* listens to what the car tells Qt apps, and writes it down */
int diag_recording(void);                           /* 1: it does so now */
extern wchar_t diag_signals_text[];                  /* what the Car page says of it */
extern volatile int diag_signals_count;              /* goes up when that text or the raw values are new */
int diag_signals_get(wchar_t now[112], wchar_t first[112]);    /* the raw values as hex, now and at the start of the recording; 1: there are some */
void diag_registry(void);                            /* the whole registry into a file on the USB stick */
extern wchar_t diag_report[];
extern volatile int diag_count, diag_busy;           /* diag_count goes up when a report is done */
int diag_sticks(wchar_t to[4][8]);                   /* the USB sticks that are in, as "\UH10": how many */

/* get.c: the values the unit's library hands an app for the asking, read once into getters.txt */
void get_run(void);
int get_running(void);                               /* 1: the file is being written now */

/* log.c: reports to the owner's own log server */
struct log_show {                                    /* what the Logging page shows */
  wchar_t car[32], host[128], checked[24], last[160], found[128], steps[3000];
  int saved, send, needs, token, busy;               /* found: the address a Check has just found good, to be saved */
};
struct log_request { int id, post; wchar_t url[220], token[80]; const wchar_t *body; };
void log_start(void *engine);                        /* reads what was kept; the network is not touched */
void log_ask(int what, const wchar_t *text);         /* a button of the Logging page */
void log_done(int id, int status, const wchar_t *answer);       /* the screen's request is over */
void log_tick(void);                                 /* five times a second, on the screen's thread */
void log_made(int what);                             /* a Diagnose report (0), a Signals recording (1) or a Getters report (2) was just made */
void log_show_get(struct log_show *to);
int log_request_get(struct log_request *to);         /* 1: the screen is to make this request now */
void log_diag_line(wchar_t *to);                     /* 400 characters: for the Diagnose report */
extern volatile int log_count, log_req;              /* go up when the page has something new to show, a request to make */
#ifdef __cplusplus
}
#endif
