#ifndef N57_BMW_H
#define N57_BMW_H
#include "client.h"
/* The pages of the monitor as BMW lists. Only text and state: no BMW calls, I/O or threads. */
#define N57_BMW_ROWS 31u
#define N57_BMW_TEXT 64u
enum N57BmwAction {N57_BMW_NONE,N57_BMW_BACK,N57_BMW_NEXT,N57_BMW_PREVIOUS,N57_BMW_PEAKS,N57_BMW_READ,N57_BMW_FAULT,
 N57_BMW_UNIT,N57_BMW_LOG,N57_BMW_EXPORT,N57_BMW_RESET,N57_BMW_ALERT,N57_BMW_LIMIT,N57_BMW_BANK,
 N57_BMW_IMPORT,N57_BMW_STOCK};
/* kind and checked: CICFW_ROW_* of CFW, 0 button, 1 check, 2 radio. */
typedef struct {unsigned kind,checked,action,arg;char text[N57_BMW_TEXT];} N57BmwRow;
typedef struct {
 N57Model m;N57Client client;
 unsigned page; /* N57Page; not m.page, which the model moves by itself */
 unsigned offset,peaks,spanish,loaded; /* loaded: settings read, they can be changed */
} N57Bmw;
void n57_bmw_reset(N57Bmw *); /* new session; keeps page and language */
void n57_bmw_open(N57Bmw *,unsigned page);
/* Fills rows (cleared first) and returns how many. *form: some row has a mark. */
unsigned n57_bmw_rows(N57Bmw *,N57BmwRow rows[N57_BMW_ROWS],uint32_t now,int *form);
/* Returns 1 when the settings have to be saved. */
int n57_bmw_select(N57Bmw *,unsigned action,unsigned arg);
/* Translated text, with its accents in Spanish. */
void n57_bmw_text(const N57Bmw *,const char *text,char *out,size_t cap);
/* Title of a page or of a list of the user (N57_USER_LIST and up), ready to show. */
void n57_bmw_title(const N57Bmw *,unsigned page,char *out,size_t cap);
const char *n57_bmw_page_name(const N57Bmw *,unsigned page);
N57Mask n57_bmw_needed(N57Bmw *); /* signals the page on screen reads */
#endif
