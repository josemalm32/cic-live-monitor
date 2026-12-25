#ifndef N57_SCREENS_H
#define N57_SCREENS_H
/* The screens file (screens.txt) made with the web editor. Format: docs/screens.md.
 * Pure text to structure: no files, no LVGL. The app, its tests and the web editor share this code. */
#include "core.h"
#define N57_SCREENS_BYTES 16384u /* largest file */
#define N57_GRID_COLS 12u
#define N57_GRID_ROWS 6u
#define N57_USER_PAGES 8u
#define N57_USER_WIDGETS 12u
#define N57_USER_GAUGES 2u /* per page: the dials are the slowest thing to paint */
#define N57_USER_LISTS 6u
#define N57_USER_VALUES 20u
#define N57_TITLE 24u      /* page titles and texts: ASCII, the fonts of the graphic view have nothing else */
#define N57_LIST_TITLE 48u /* UTF-8, painted by BMW */
enum N57WidgetKind { N57_W_GAUGE, N57_W_NUMBER, N57_W_BAR, N57_W_SHIFT, N57_W_CHART, N57_W_TEXT, N57_W_KINDS };
enum N57ScreensError {
 N57_SCREENS_OK, N57_SCREENS_BIG, N57_SCREENS_HEADER, N57_SCREENS_WORD, N57_SCREENS_SIGNAL,
 N57_SCREENS_NUMBER, N57_SCREENS_PLACE, N57_SCREENS_OVERLAP, N57_SCREENS_RANGE, N57_SCREENS_MANY,
 N57_SCREENS_TITLE, N57_SCREENS_EMPTY, N57_SCREENS_ORDER, N57_SCREENS_ERRORS
};
typedef struct {
 unsigned char kind,x,y,w,h;           /* cells */
 unsigned char count,signal[3];        /* a chart has up to three */
 unsigned char ranged,zoned,colored;   /* 0 = the usual one for the signal */
 unsigned color;                       /* RRGGBB */
 float min,max,zone[2];                /* in the unit on screen; power always in kW */
 char text[N57_TITLE];
} N57Widget;
typedef struct {
 char title[N57_TITLE];
 unsigned char stock,page;             /* stock: the page (enum N57Page) of the app itself */
 unsigned char count;N57Widget widget[N57_USER_WIDGETS];
} N57UserPage;
typedef struct { char title[N57_LIST_TITLE];unsigned char count,signal[N57_USER_VALUES]; } N57UserList;
typedef struct N57Screens {
 unsigned pages,lists;                 /* 0 = keep the ones of the app */
 N57UserPage page[N57_USER_PAGES];
 N57UserList list[N57_USER_LISTS];
 unsigned alerts;double alert[3];      /* bit per alert given: coolant, oil, boost */
} N57Screens;
/* Name of a signal in the file; NULL for those that are never on screen. */
const char *n57_signal_key(unsigned id);
/* Index of a name, or -1. */
int n57_signal_find(const char *name);
/* 0 = accepted. Otherwise the reason, *line (from 1) where it is, and *out is left empty. */
int n57_screens_parse(const char *text,size_t size,N57Screens *out,unsigned *line);
/* Spanish source text of a reason, translated like every other text of the app. */
const char *n57_screens_error(int code);
#endif
