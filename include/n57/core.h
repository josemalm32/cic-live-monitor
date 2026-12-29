#ifndef N57_CORE_H
#define N57_CORE_H
#include <stddef.h>
#include <stdint.h>
#define N57_VERSION "0.9.6"
#define N57_HISTORY 301
#define N57_PAGES 5
#define N57_LAYOUTS 4 /* Driving page: gauges, digital, bars, minimal */
#define N57_SETTINGS_ITEMS 12
#define N57_WIRE_MAX 192
enum N57Signal {
 N57_RPM, N57_COOLANT, N57_OIL, N57_MAP, N57_BARO, N57_TORQUE,
 N57_BOOST_TARGET, N57_RAIL, N57_RAIL_TARGET, N57_IAT, N57_MAF,
 N57_INJECTION, N57_EGT, N57_EGT_DPF, N57_DPF_DIFF, N57_SOOT,
 N57_ASH, N57_REGEN, N57_REGEN_DISTANCE, N57_PEDAL,
 N57_CORR1, N57_CORR2, N57_CORR3, N57_CORR4, N57_CORR5, N57_CORR6,
 N57_IGNITION, N57_LAMBDA1, N57_LAMBDA2, N57_THROTTLE, N57_WASTEGATE, N57_FUEL_LOW,
 N57_BOOST, N57_POWER,
 /* CSV export only: never on screen, read only while logging. */
 N57_DPF_DIFF_FLT, N57_DPF_DIFF_RAW,
 /* On screen like the first ones. Last, so that the numbers in logs, settings and profiles stay. */
 N57_BATTERY, N57_SIGNALS
};
typedef unsigned long long N57Mask; /* one bit per signal: more than 32 signals */
#define N57_BIT(id) ((N57Mask)1<<(id))
#define N57_RANGE(first,end) (N57_BIT(end)-N57_BIT(first))
#define N57_FILTER_MASK N57_RANGE(N57_EGT_DPF,N57_PEDAL)
#define N57_DRIVE_MASK (N57_RANGE(N57_RPM,N57_MAP)|N57_BIT(N57_TORQUE)|N57_BIT(N57_POWER)|N57_BIT(N57_BOOST))
#define N57_DRIVE_SLOTS 6
#define N57_PAGE_SLOTS 20 /* most values on one page */
#define N57_TABS 9        /* most pages of the graphic view: 8 of the user and Settings */
#define N57_USER_LIST 32u /* page number of the first list of the user; his graphic pages start at N57_PAGES */
#define N57_ENGINE_MASK (N57_BIT(N57_MAP)|N57_RANGE(N57_BOOST_TARGET,N57_EGT)|N57_RANGE(N57_PEDAL,N57_IGNITION))
#define N57_EXPORT_MASK N57_RANGE(N57_DPF_DIFF_FLT,N57_BATTERY)
/* Signals a profile may read: measured values and export-only channels, not derived ones. */
#define N57_READABLE(id) ((id)<N57_BOOST || ((id)>=N57_DPF_DIFF_FLT && (id)<N57_SIGNALS))
#define N57_PETROL_MASK N57_RANGE(N57_IGNITION,N57_BOOST) /* shown on the DPF page slot */
#define N57_LIVE(id) ((id)<N57_BOOST || (id)==N57_BATTERY) /* read from the ECU for the screen */
#define N57_READ_MASK ((N57_BIT(N57_BOOST)-1u)|N57_BIT(N57_BATTERY)) /* derived signals are never read */
/* Units on screen. Samples, limits, the CSV log and the screens file are always in those of n57_definition. */
enum N57Units { N57_UNITS_CAR, N57_UNITS_METRIC, N57_UNITS_US, N57_UNITS_MODES };
enum N57PowerUnit { N57_POWER_KW, N57_POWER_CV, N57_POWER_HP, N57_POWER_UNITS };
#define N57_CAR_F 1u     /* what the settings of the car ask for; none of them = C, bar, km */
#define N57_CAR_KPA 2u
#define N57_CAR_PSI 4u
#define N57_CAR_MILES 8u
enum N57Quality { N57_MISSING, N57_VALID, N57_REJECTED };
enum N57Source { N57_DIAG=1, N57_CIC=2, N57_DEMO=3 };
enum N57Page { N57_DRIVE, N57_ENGINE, N57_DPF, N57_CHARTS, N57_SETTINGS };
enum N57Command { N57_CMD_NONE, N57_CMD_EXIT, N57_CMD_LOG, N57_CMD_EXPORT,
                  N57_CMD_IMPORT, N57_CMD_STOCK }; /* screens file: take the one on the USB drive, back to the usual pages */
struct N57Screens;
typedef struct { const char *name, *unit; double min, max; uint32_t ttl; } N57Definition;
typedef struct { double value; uint32_t stamp; unsigned source, quality; } N57Sample;
/* Where the car is and how fast it goes, as the CIC says. Only for the CSV log. */
typedef struct { double lat, lon, speed; uint32_t stamp, speed_stamp; unsigned known, speed_known; } N57Place;
#define N57_PLACE_MS 5000u /* older ones are not written */
typedef struct { double value[3]; unsigned valid; uint32_t stamp; } N57Point;
typedef struct {
 N57Sample sample[N57_SIGNALS];
 N57Point history[N57_HISTORY];
 N57Mask available;
 unsigned secondary;
 unsigned moved; /* Settings is in front only because the ECU was lost: back to the values when it answers */
 unsigned history_head, history_count, page, selected, detail, demo;
 unsigned units, car_units; /* enum N57Units, N57_CAR_* */
 unsigned favorites[3], favorite_slot, power, logging, log_error, layout;
 double limits[3]; /* Personal upper limits: coolant C, oil C, relative boost bar. 0=off. */
 uint32_t history_stamp;
 double peaks[N57_SIGNALS];
 unsigned peak_valid[N57_SIGNALS];
 char identity[96], status[96];
 N57Place place;
 const struct N57Screens *screens;unsigned screens_serial; /* pages of the user (screens.h) or NULL; serial changes with them */
 char screens_note[64];                                   /* what came of the last import */
 unsigned spanish;
} N57Model;
extern const N57Definition n57_definition[N57_SIGNALS];
void n57_init(N57Model *m, int demo);
int n57_sample(N57Model *m, unsigned id, double value, uint32_t stamp, unsigned source);
int n57_valid(const N57Model *m, unsigned id, uint32_t now);
void n57_derive(N57Model *m, uint32_t now);
void n57_tick(N57Model *m, uint32_t now);
void n57_demo(N57Model *m, uint32_t now);
int n57_key(N57Model *m, unsigned key, unsigned steps, unsigned pressed);
void n57_available(N57Model *m,N57Mask mask);
unsigned n57_setting_visible(const N57Model *m,unsigned index);
unsigned n57_visible(const N57Model *m,unsigned page);
/* Pages of the graphic view from left to right, visible or not. Returns how many. */
unsigned n57_page_order(const N57Model *m,unsigned out[N57_TABS]);
/* The page the graphic view opens with. */
unsigned n57_first_page(const N57Model *m);
unsigned n57_interval(unsigned id, unsigned page);
/* Signals of the Driving page, most important first. An engine without some of the usual six
 * gets others it does have in their place. Returns how many, up to N57_DRIVE_SLOTS. */
unsigned n57_drive_signals(const N57Model *m,unsigned ids[N57_DRIVE_SLOTS]);
/* Signals of a page in reading order, also those the engine does not have. Returns how many. */
unsigned n57_page_signals(const N57Model *m,unsigned page,unsigned ids[N57_PAGE_SLOTS]);
/* Bit mask of the signals the current screen needs (page cards, chart favorites, personal
 * alert limits, plus the inputs of derived values). The collector reads nothing else. */
N57Mask n57_needed(const N57Model *m);
int n57_wire_sample(char *out, size_t cap, unsigned id, const N57Sample *s);
/* Packets that carry values: S one, P RPM and torque of the same reply, X value lost. */
int n57_wire_is_value(const char *wire);
int n57_wire_read(N57Model *m, const char *wire, size_t bytes);
/* A value in the units on screen, and back. */
double n57_convert(const N57Model *m, unsigned id, double value);
int n57_decimals(const N57Model *m, unsigned id);
/* Ends of a scale, given in the units of the definition: to those on screen, round when they are other ones. */
void n57_scale(const N57Model *m, unsigned id, float *min, float *max);
double n57_display_value(const N57Model *m, unsigned id);
const char *n57_display_unit(const N57Model *m, unsigned id);
unsigned n57_alert(const N57Model *m,uint32_t now);
#endif
