/* See fetch.h. Each part follows its Python, function by function; what differs is said where it does. */
#include "fetch.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "kit_port.h"

#define AGENT "licheepi-vacation-countdown"
static const kjson *app_json; static char park_set[64];

/* ---------------------------------------------------------------- text that grows; JSON, written */
typedef struct { char *p; size_t n, cap; bool bad; } sbuf;
static void put_n(sbuf *b, const char *s, size_t n)
{
    if (b->bad) return;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 1024; while (cap < b->n + n + 1) cap *= 2;
        char *p = realloc(b->p, cap);
        if (!p) { b->bad = true; return; }
        b->p = p; b->cap = cap;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void put(sbuf *b, const char *s) { put_n(b, s, strlen(s)); }
static void put_num(sbuf *b, double v)                       /* (the fewest digits that read back the same) */
{
    char s[40];
    if (v == floor(v) && fabs(v) < 1e15) snprintf(s, sizeof s, "%.0f", v);
    else for (int d = 6; d <= 17; d++) { snprintf(s, sizeof s, "%.*g", d, v); if (strtod(s, NULL) == v) break; }
    put(b, s);
}
static void put_str(sbuf *b, const char *s)
{
    put(b, "\"");
    for (const char *c = s; *c; c++) {
        char e[8];
        if (*c == '"' || *c == '\\') { e[0] = '\\'; e[1] = *c; e[2] = 0; put(b, e); }
        else if ((unsigned char)*c < 32) { snprintf(e, sizeof e, "\\u%04x", *c); put(b, e); }
        else put_n(b, c, 1);
    }
    put(b, "\"");
}
static void put_key(sbuf *b, const char *k) { put_str(b, k); put(b, ":"); }
static void put_json(sbuf *b, const kjson *v)                 /* (NULL: null, as Python's .get) */
{
    if (!v || v->type == KJ_NULL) put(b, "null");
    else if (v->type == KJ_NUM) put_num(b, v->num);
    else if (v->type == KJ_STR) put_str(b, v->str);
    else if (v->type == KJ_TRUE || v->type == KJ_FALSE) put(b, v->type == KJ_TRUE ? "true" : "false");
    else {
        const bool obj = v->type == KJ_OBJ;
        put(b, obj ? "{" : "[");
        for (const kjson *k = v->kid; k; k = k->next) { if (k != v->kid) put(b, ","); if (obj) put_key(b, k->key); put_json(b, k); }
        put(b, obj ? "}" : "]");
    }
}
static bool save(const char *name, sbuf *b)
{
    const bool ok = !b->bad && b->p && cdf_save(name, b->p, b->n);
    free(b->p); memset(b, 0, sizeof *b);
    if (!ok) printf("fetch: couldn't save %s\n", name);
    return ok;
}
static kjson *get_json(const char *url, char **text, char *err, int cap)
{
    *text = kp_http_get(url, AGENT, NULL, err, cap);
    if (!*text) return NULL;
    kjson *j = k_json_parse(*text);
    if (!j) { snprintf(err, (size_t)cap, "not JSON"); free(*text); *text = NULL; }
    return j;
}

/* ---------------------------------------------------------------- the ride waits (parks/waits.py) */
#define PARKS "https://api.themeparks.wiki/v1/entity/"
#define MAGIC_KINGDOM "75ea578a-adc8-4116-a54d-dccb60765ef9"
#define LIVE_EVERY 300
#define SCHEDULE_EVERY 3600
#define CLOSED_EVERY 3600
#define MARGIN 900

static bool iso_time(const char *s, double *t)                /* "2026-11-23T03:52:00.123Z", "...-05:00" */
{
    int Y, M, D, h, m, n = 0; double sec = 0;
    if (!s || sscanf(s, "%d-%d-%dT%d:%d%n", &Y, &M, &D, &h, &m, &n) != 5) return false;
    const char *p = s + n;
    if (*p == ':') { char *e; sec = strtod(p + 1, &e); p = e; }
    *t = (double)k_days_from_civil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec;
    if (*p == 'Z') return true;
    if (*p == '+' || *p == '-') {
        int oh, om = 0;
        if (sscanf(p + 1, "%d:%d", &oh, &om) < 1) return false;
        *t -= (*p == '-' ? -1 : 1) * (oh * 3600 + om * 60);
    } else *t -= kp_utc_offset(*t);                           /* (no zone: local) */
    return true;
}
static char hours[2][40]; static double hours_at;
static void today_hours(const kjson *schedule)
{
    ktm now; k_local(kp_utc(), &now);
    char today[16]; snprintf(today, sizeof today, "%04d-%02d-%02d", now.year, now.mon, now.mday);
    hours[0][0] = hours[1][0] = 0;
    const kjson *days = k_json_get(schedule, "schedule");
    for (const kjson *s = days ? days->kid : NULL; s; s = s->next)
        if (!strcmp(k_json_str(k_json_get(s, "type"), ""), "OPERATING") && !strcmp(k_json_str(k_json_get(s, "date"), ""), today)) {
            snprintf(hours[0], sizeof hours[0], "%s", k_json_str(k_json_get(s, "openingTime"), ""));
            snprintf(hours[1], sizeof hours[1], "%s", k_json_str(k_json_get(s, "closingTime"), ""));
            return;
        }
}
static double next_waits(void)
{
    double a, b; const double now = kp_utc();
    if (iso_time(hours[0], &a) && iso_time(hours[1], &b)) {
        if (a - MARGIN <= now && now <= b + MARGIN) return LIVE_EVERY;
        if (now < a - MARGIN) return fmax(LIVE_EVERY, fmin(CLOSED_EVERY, a - MARGIN - now));
    }
    return CLOSED_EVERY;
}
static int by_name(const void *a, const void *b)
{
    const kjson *x = *(const kjson *const *)a, *y = *(const kjson *const *)b;
    const int c = strcmp(k_json_str(k_json_get(x, "name"), ""), k_json_str(k_json_get(y, "name"), ""));
    return c ? c : (x > y) - (x < y);
}
static int waits(double *next, char *err, int cap)
{
    const char *park = park_set[0] ? park_set : k_json_str(k_json_get(k_json_get(app_json, "park"), "id"), MAGIC_KINGDOM);
    char url[200], *text; kjson *j;
    if (kp_utc() - hours_at >= SCHEDULE_EVERY || !hours[0][0]) {
        snprintf(url, sizeof url, PARKS "%s/schedule", park);
        if (!(j = get_json(url, &text, err, cap))) return 1;
        today_hours(j); hours_at = kp_utc();
        k_json_free(j); free(text);
    }
    snprintf(url, sizeof url, PARKS "%s/live", park);
    if (!(j = get_json(url, &text, err, cap))) return 1;
    const kjson *all = k_json_get(j, "liveData");
    const char *name = k_json_str(k_json_get(j, "name"), ""); if (!*name) name = park;
    const kjson **rides = calloc((size_t)k_json_len(all) + 1, sizeof *rides); int n = 0, open = 0;
    for (const kjson *x = all && rides ? all->kid : NULL; x; x = x->next)
        if (!strcmp(k_json_str(k_json_get(x, "entityType"), ""), "ATTRACTION")) rides[n++] = x;
    if (rides) qsort(rides, (size_t)n, sizeof *rides, by_name);
    sbuf b = { 0 };
    put(&b, "{\"park\":"); put_str(&b, name); put(&b, ",\"updated\":"); put_num(&b, kp_utc()); put(&b, ",\"example\":false,\"hours\":");
    if (hours[0][0] || hours[1][0]) { put(&b, "["); put_str(&b, hours[0]); put(&b, ","); put_str(&b, hours[1]); put(&b, "]"); } else put(&b, "null");
    put(&b, ",\"rides\":[");
    for (int i = 0; i < n; i++) {
        const char *status = k_json_str(k_json_get(rides[i], "status"), ""); double t;
        if (!strcmp(status, "OPERATING")) open++;
        put(&b, i ? ",\n{\"name\":" : "\n{\"name\":"); put_str(&b, k_json_str(k_json_get(rides[i], "name"), ""));
        put(&b, ",\"status\":"); put_str(&b, status);
        put(&b, ",\"wait\":"); put_json(&b, k_json_get(k_json_get(k_json_get(rides[i], "queue"), "STANDBY"), "waitTime"));
        put(&b, ",\"updated\":"); if (iso_time(k_json_str(k_json_get(rides[i], "lastUpdated"), NULL), &t)) put_num(&b, t); else put(&b, "null");
        put(&b, "}");
    }
    put(&b, "],\"shows\":[");
    bool first = true;
    for (const kjson *x = all ? all->kid : NULL; x; x = x->next) {
        const kjson *times = k_json_get(x, "showtimes");
        if (strcmp(k_json_str(k_json_get(x, "entityType"), ""), "SHOW") || !k_json_len(times)) continue;
        put(&b, first ? "\n{\"name\":" : ",\n{\"name\":"); first = false;
        put_str(&b, k_json_str(k_json_get(x, "name"), "")); put(&b, ",\"times\":[");
        bool one = true;
        for (const kjson *t = times->kid; t; t = t->next) {
            const char *at = k_json_str(k_json_get(t, "startTime"), "");
            if (*at) { if (!one) put(&b, ","); one = false; put_str(&b, at); }
        }
        put(&b, "]}");
    }
    put(&b, "]}");
    printf("waits: %s: %d rides open of %d\n", name, open, n);
    free(rides); k_json_free(j); free(text);
    if (!save("waits.json", &b)) { snprintf(err, (size_t)cap, "no room"); return 1; }
    *next = next_waits();
    return 0;
}

/* ---------------------------------------------------------------- the weather (weather/fetch.py) */
static int weather(double *next, char *err, int cap)
{
    const kjson *where = NULL, *screens = k_json_get(app_json, "screens");
    for (const kjson *s = screens ? screens->kid : NULL; s && !where; s = s->next)
        if (!strcmp(k_json_str(k_json_get(s, "type"), ""), "weather") && k_json_get(s, "lat") && k_json_get(s, "lon")) where = s;
    if (!where) { snprintf(err, (size_t)cap, "no place in app.json's weather screen"); return 1; }
    const bool f = toupper((unsigned char)k_json_str(k_json_get(where, "units"), "F")[0]) != 'C';
    sbuf u = { 0 };
    put(&u, "https://api.open-meteo.com/v1/forecast?latitude="); put_num(&u, k_json_num(k_json_get(where, "lat"), 0));
    put(&u, "&longitude="); put_num(&u, k_json_num(k_json_get(where, "lon"), 0));
    put(&u, "&timezone=auto&forecast_days="); put_num(&u, floor(k_json_num(k_json_get(where, "days"), 10)));
    put(&u, "&current=temperature_2m%2Cweather_code%2Cwind_speed_10m&daily=weather_code%2Ctemperature_2m_max%2Ctemperature_2m_min%2C"
            "precipitation_probability_max%2Cprecipitation_sum%2Csnowfall_sum%2Csunrise%2Csunset");
    put(&u, f ? "&temperature_unit=fahrenheit&wind_speed_unit=mph&precipitation_unit=inch" : "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm");
    char *text = NULL; kjson *j = u.bad ? NULL : get_json(u.p, &text, err, cap);
    free(u.p);
    if (!j) return 1;
    const kjson *cur = k_json_get(j, "current"), *day = k_json_get(j, "daily"), *dates = k_json_get(day, "time");
    static const char *const FROM[] = { "weather_code", "temperature_2m_max", "temperature_2m_min", "precipitation_probability_max", "precipitation_sum", "snowfall_sum", "sunrise", "sunset" };
    static const char *const TO[] = { "code", "hi", "lo", "rain", "precip", "snow", "sunrise", "sunset" };
    sbuf b = { 0 };
    put(&b, "{\"place\":"); put_str(&b, k_json_str(k_json_get(where, "place"), "")); put(&b, f ? ",\"units\":\"F\",\"updated\":" : ",\"units\":\"C\",\"updated\":");
    put_num(&b, kp_utc());
    put(&b, ",\"example\":false,\"now\":{\"temp\":"); put_json(&b, k_json_get(cur, "temperature_2m"));
    put(&b, ",\"code\":"); put_json(&b, k_json_get(cur, "weather_code")); put(&b, ",\"wind\":"); put_json(&b, k_json_get(cur, "wind_speed_10m"));
    put(&b, "},\"days\":[");
    for (int i = 0; i < k_json_len(dates); i++) {
        put(&b, i ? ",{\"date\":" : "{\"date\":"); put_json(&b, k_json_at(dates, i));
        for (int k = 0; k < 8; k++) {
            const kjson *v = k_json_at(k_json_get(day, FROM[k]), i);
            put(&b, ","); put_key(&b, TO[k]);
            if (k == 5 && f && v && v->type == KJ_NUM) {      /* (snow: cm, always; as inches when the units are F) */
                char s[32]; snprintf(s, sizeof s, "%.1f", v->num / 2.54); put_num(&b, strtod(s, NULL));
            } else put_json(&b, v);
        }
        put(&b, "}");
    }
    put(&b, "]}");
    printf("weather: %s: %g now\n", k_json_str(k_json_get(where, "place"), ""), k_json_num(k_json_get(cur, "temperature_2m"), 0));
    k_json_free(j); free(text);
    if (!save("weather.json", &b)) { snprintf(err, (size_t)cap, "no room"); return 1; }
    *next = 3600;
    return 0;
}

/* ---------------------------------------------------------------- the ships (ships/fetch.py) */
#define SITE "https://www.cruisemapper.com"
#define SHIP_AGENT "Mozilla/5.0 (compatible; countdown-clock/1.0)"
#define EVERY (12 * 3600)
#define AFTER_END 3600
#define RETRY 1800
#define PAUSE 4
static const char *const SHIPS[][2] = {
    { "Disney Magic", "Disney-Magic-684" }, { "Disney Wonder", "Disney-Wonder-692" }, { "Disney Dream", "Disney-Dream-548" },
    { "Disney Fantasy", "Disney-Fantasy-649" }, { "Disney Wish", "Disney-Wish-2127" }, { "Disney Treasure", "Disney-Treasure-2128" },
    { "Disney Destiny", "Disney-Destiny-2129" }, { "Disney Adventure", "Disney-Adventure-2103" } };
#define NSHIPS 8
static const char MONTHS[] = "janfebmaraprmayjunjulaugsepoctnovdec";
static const char *const MONTH[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static int month_of(const char *s) { for (int i = 0; i < 12; i++) if (!strncasecmp(s, MONTHS + 3 * i, 3)) return i + 1; return 0; }
static bool word_ch(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }

static int weekday(int y, int m, int d) { const int64_t n = k_days_from_civil(y, m, d); return (int)(((n % 7) + 10) % 7); }   /* Monday 0 */
static int nth_sunday(int y, int m, int n) { return 1 + (6 - weekday(y, m, 1)) % 7 + 7 * (n - 1); }
static int last_sunday(int y, int m)
{
    const int64_t first = k_days_from_civil(y, m, 1), next = k_days_from_civil(y + (m == 12), m % 12 + 1, 1);
    const int days = (int)(next - first);
    return days - (weekday(y, m, days) + 1) % 7;
}
enum { NO_SUMMER, US, EU, AU, NZ };
static bool in(const char *cc, const char *list) { const char *p = *cc ? strstr(list, cc) : NULL; return p && strlen(cc) == 2 && (p - list) % 3 == 0; }
static double zone(const char *cc, double lat, double lon, int *rule)      /* a port's standard offset, hours; its summer time */
{
#define Z(off, r) do { *rule = r; return off; } while (0)
    if (in(cc, "us")) {
        if (lon > -68) Z(-4, NO_SUMMER);
        static const double edge[] = { -87.6, -104, -114.8, -130, -150 };
        for (int i = 0; i < 5; i++) if (lon >= edge[i]) Z(-5 - i, US);
        Z(-10, NO_SUMMER);
    }
    if (in(cc, "ca")) {
        static const double edge[] = { -68, -90, -102, -120 };
        for (int i = 0; i < 4; i++) if (lon >= edge[i]) Z(-4 - i, US);
        Z(-8, US);
    }
    if (in(cc, "mx")) {
        static const double edge[] = { -88.2, -105.5, -114 };
        for (int i = 0; i < 3; i++) if (lon > edge[i]) Z(-5 - i, NO_SUMMER);
        Z(-8, US);
    }
    if (in(cc, "bs tc ht cu")) Z(-5, US);
    if (in(cc, "ky jm pa co ec pe")) Z(-5, NO_SUMMER);
    if (in(cc, "bm")) Z(-4, US);
    if (in(cc, "hn bz gt sv ni cr")) Z(-6, NO_SUMMER);
    if (in(cc, "pr vi vg ag kn lc bb dm gd vc aw cw sx bq mf bl ai ms gp mq do tt ve")) Z(-4, NO_SUMMER);
    if (in(cc, "gb ie pt fo")) Z(0, EU);
    if (in(cc, "es")) Z(lon < -10 ? 0 : 1, EU);
    if (in(cc, "is")) Z(0, NO_SUMMER);
    if (in(cc, "fr it de nl be no dk se mt hr me mc gi at ch pl si al")) Z(1, EU);
    if (in(cc, "gr fi ee lv lt cy")) Z(2, EU);
    if (in(cc, "tr")) Z(3, NO_SUMMER);
    if (in(cc, "sg my ph cn hk tw bn")) Z(8, NO_SUMMER);
    if (in(cc, "jp kr")) Z(9, NO_SUMMER);
    if (in(cc, "au")) { if (lon < 129) Z(8, NO_SUMMER); if (lon < 141) Z(9.5, AU); Z(10, lat < -28.5 ? AU : NO_SUMMER); }
    if (in(cc, "nz")) Z(12, NZ);
    Z(nearbyint(lon / 15), NO_SUMMER);
#undef Z
}
static double to_utc(int y, int mo, int d, int hh, int mm, const char *cc, double lat, double lon)
{
    int rule; const double off = zone(cc, lat, lon, &rule); bool summer = false;
#define AT(m, day) ((m) * 100 + (day))
    const int md = AT(mo, d);
    if (rule == US) summer = md * 100 + hh >= AT(3, nth_sunday(y, 3, 2)) * 100 + 2 && md * 100 + hh < AT(11, nth_sunday(y, 11, 1)) * 100 + 2;
    else if (rule == EU) summer = md >= AT(3, last_sunday(y, 3)) && md < AT(10, last_sunday(y, 10));
    else if (rule == AU) summer = md >= AT(10, nth_sunday(y, 10, 1)) || md < AT(4, nth_sunday(y, 4, 1));
    else if (rule == NZ) summer = md >= AT(9, last_sunday(y, 9)) || md < AT(4, nth_sunday(y, 4, 1));
    return (double)k_days_from_civil(y, mo, d) * 86400 + hh * 3600 + mm * 60 - (off + summer) * 3600;
}

/* ---- the page, read without regular expressions */
static const char *find(const char *p, const char *end, const char *what)
{
    const size_t n = strlen(what);
    for (; p && p + n <= end; p++) { p = memchr(p, what[0], (size_t)(end - p) - n + 1); if (!p) return NULL; if (!memcmp(p, what, n)) return p; }
    return NULL;
}
static void text_of(const char *p, const char *end, char *out, size_t cap)     /* HTML as its text: tags out, spaces one */
{
    size_t o = 0; bool space = false;
    while (p < end && o + 2 < cap) {
        const char *gt;
        if (*p == '<' && p + 1 < end && p[1] != '>' && (gt = memchr(p + 1, '>', (size_t)(end - p - 1)))) { space = true; p = gt + 1; continue; }
        if (end - p >= 6 && !memcmp(p, "&nbsp;", 6)) { space = true; p += 6; continue; }
        if (end - p >= 2 && !memcmp(p, "\xC2\xA0", 2)) { space = true; p += 2; continue; }
        if (isspace((unsigned char)*p)) { space = true; p++; continue; }
        if (space && o) out[o++] = ' ';
        space = false;
        if (end - p >= 5 && !memcmp(p, "&amp;", 5)) { out[o++] = '&'; p += 5; } else out[o++] = *p++;
    }
    out[o] = 0;
}
/* the next two cells side by side: FIRST a</td> SECOND b</td>; where to go on from, or NULL */
static const char *cells(const char *p, const char *end, const char *first, const char *second, const char *a[2], const char *b[2])
{
    if (!(p = find(p, end, first))) return NULL;
    a[0] = p + strlen(first);
    for (const char *e = a[0]; (e = find(e, end, "</td>")); e += 5) {
        const char *q = e + 5; while (q < end && isspace((unsigned char)*q)) q++;
        const size_t n = strlen(second);
        if ((size_t)(end - q) < n || memcmp(q, second, n)) continue;
        a[1] = e; b[0] = q + n; b[1] = find(b[0], end, "</td>");
        return b[1] ? b[1] + 5 : NULL;
    }
    return NULL;
}
typedef struct { char id[64], full[96], cc[12], day_s[16], arrive_at[8], depart_at[8]; int day, month, a[2], d[2]; bool has_a, has_d; double lat, lon, arrive, depart; } stop;
#define MAXSTOPS 48
typedef struct { char title[200]; int year, start_month, nstops, nlater; stop stops[MAXSTOPS]; char later[64][2][160]; } sailing_t;

static bool two(const char **p, int out[2])                   /* "15:00" */
{
    int n = 0;
    if (!isdigit((unsigned char)**p) || sscanf(*p, "%d:%d%n", &out[0], &out[1], &n) != 2) return false;
    *p += n; return true;
}
static bool parse_page(const char *page, sailing_t *s)        /* false: no sailing now (s->later: the next ones) */
{
    const char *end = page + strlen(page), *a[2], *b[2], *p = page;
    memset(s, 0, sizeof *s);
    while (s->nlater < 64 && (p = cells(p, end, "<td class=\"cruiseDatetime\">", "<td class=\"cruiseTitle\">", a, b))) {
        text_of(a[0], a[1], s->later[s->nlater][0], sizeof s->later[0][0]); text_of(b[0], b[1], s->later[s->nlater][1], sizeof s->later[0][1]); s->nlater++;
    }
    const char *at = find(page, end, "cruiseItinerariesCurrent");
    if (!at) return false;
    const char *from = at;
    for (int n = 0; n < 3000 && from > page; n++) { from--; while (from > page && ((unsigned char)*from & 0xC0) == 0x80) from--; }
    char *head = malloc((size_t)(at - from) + 3);
    if (!head) return false;
    text_of(from, at, head, (size_t)(at - from) + 3);
    const char *he = head + strlen(head);
    for (int k = 0; k < 2 && !s->title[0]; k++)
        for (const char *c = head; (c = find(c, he, "current cruise is ")); c++) {
            const char *t = strchr(c + 18, ' ');
            const char *e = t && t > c + 18 ? find(t + 2, he, k ? ". The itinerary" : ". Prices") : NULL;
            if (e) { snprintf(s->title, sizeof s->title, "%.*s", (int)(e - t - 1), t + 1); for (char *z = s->title + strlen(s->title); z > s->title && z[-1] == ' ';) *--z = 0; break; }
        }
    int bd; char bm[16]; bool begins = false;
    for (const char *c = head; !begins && (c = find(c, he, "begins on ")); c++) begins = sscanf(c + 10, "%15[A-Za-z] %d, %4d", bm, &bd, &s->year) == 3;
    free(head);
    const char *te = find(at, end, "</table>"); if (!te) te = end;
    for (p = at; s->nstops < MAXSTOPS && (p = cells(p, te, "<td class=\"date\">", "<td class=\"text\">", a, b));) {
        stop *x = &s->stops[s->nstops]; memset(x, 0, sizeof *x);
        char date[80]; text_of(a[0], a[1], date, sizeof date);
        const char *q = date; while (isdigit((unsigned char)*q)) q++;
        if (q == date || *q != ' ' || !word_ch(q[1]) || !word_ch(q[2]) || !word_ch(q[3])) continue;
        x->day = atoi(date); x->month = month_of(q + 1);
        for (q++; word_ch(*q); q++) {}
        int t0[2], t1[2]; bool h0 = false, h1 = false; const char *r;
        if (*q == ' ' && (r = q + 1, two(&r, t0))) { h0 = true; q = r; }
        if (!strncmp(q, " - ", 3) && (r = q + 3, two(&r, t1))) h1 = true;
        bool port = false;                                    /* /ports/ID" ...>NAME</a> */
        for (const char *c = b[0]; !port && (c = find(c, b[1], "/ports/")); c++) {
            const char *i0 = c + 7, *i1 = i0; while (i1 < b[1] && !strchr("\"?#", *i1)) i1++;
            if (i1 == i0 || i1 >= b[1] || *i1 != '"') continue;
            const char *n0 = memchr(i1, '>', (size_t)(b[1] - i1)), *n1 = n0 ? memchr(n0, '<', (size_t)(b[1] - n0)) : NULL;
            if (!n1 || n1 == n0 + 1 || b[1] - n1 < 4 || memcmp(n1, "</a>", 4)) continue;
            snprintf(x->id, sizeof x->id, "%.*s", (int)(i1 - i0), i0); text_of(n0 + 1, n1, x->full, sizeof x->full); port = true;
        }
        if (!port) continue;                                  /* (a day at sea, or something new) */
        const char *flag = find(b[0], b[1], "flag-icon-");
        if (flag) { size_t n = 0; for (flag += 10; flag < b[1] && word_ch(*flag) && n + 1 < sizeof x->cc; flag++) x->cc[n++] = *flag; }
        const bool departing = find(b[0], b[1], "Departing") != NULL;
        if (!departing && h0) { x->has_a = true; memcpy(x->a, t0, sizeof t0); }
        if (h1) { x->has_d = true; memcpy(x->d, t1, sizeof t1); } else if (departing && h0) { x->has_d = true; memcpy(x->d, t0, sizeof t0); }
        s->nstops++;
    }
    if (!s->nstops || !begins) { s->nstops = 0; return false; }
    s->start_month = month_of(bm); if (!s->start_month) s->start_month = s->stops[0].month;
    return true;
}

/* ---- what's been found out already: the ports' places, the routes */
typedef struct { char id[64], name[96]; double lat, lon; } port_t;
typedef struct { char key[136]; int n; double (*pts)[2]; } route_t;
static port_t *ports; static int nports;
static route_t *routes; static int nroutes;
static bool ports_new, routes_new;

static port_t *add_port(void) { port_t *p = realloc(ports, (size_t)(nports + 1) * sizeof *p); if (!p) return NULL; ports = p; memset(&p[nports], 0, sizeof *p); return &p[nports++]; }
static route_t *add_route(void) { route_t *p = realloc(routes, (size_t)(nroutes + 1) * sizeof *p); if (!p) return NULL; routes = p; memset(&p[nroutes], 0, sizeof *p); return &p[nroutes++]; }
static void load_known(void)
{
    char *t = cdf_load("ports.json"); kjson *j = t ? k_json_parse(t) : NULL;
    for (const kjson *k = j && j->type == KJ_OBJ ? j->kid : NULL; k; k = k->next) {
        port_t *p = add_port(); if (!p) break;
        snprintf(p->id, sizeof p->id, "%s", k->key); snprintf(p->name, sizeof p->name, "%s", k_json_str(k_json_at(k, 0), ""));
        p->lat = k_json_num(k_json_at(k, 1), 0); p->lon = k_json_num(k_json_at(k, 2), 0);
    }
    k_json_free(j); free(t);
    t = cdf_load("routes.json"); j = t ? k_json_parse(t) : NULL;
    for (const kjson *k = j && j->type == KJ_OBJ ? j->kid : NULL; k; k = k->next) {
        const int n = k_json_len(k); double (*pts)[2] = n ? malloc((size_t)n * sizeof *pts) : NULL;
        route_t *r = pts ? add_route() : NULL; if (!r) { free(pts); continue; }
        snprintf(r->key, sizeof r->key, "%s", k->key); r->n = n; r->pts = pts;
        for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) pts[i][c] = k_json_num(k_json_at(k_json_at(k, i), c), 0);
    }
    k_json_free(j); free(t);
    ports_new = routes_new = false;
}
static void put_points(sbuf *b, const route_t *r)
{
    put(b, "[");
    for (int i = 0; i < r->n; i++) { put(b, i ? ",[" : "["); put_num(b, r->pts[i][0]); put(b, ","); put_num(b, r->pts[i][1]); put(b, "]"); }
    put(b, "]");
}
static void save_known(void)
{
    sbuf b = { 0 };
    if (ports_new) {
        put(&b, "{");
        for (int i = 0; i < nports; i++) {
            if (i) put(&b, ",");
            put_key(&b, ports[i].id); put(&b, "["); put_str(&b, ports[i].name); put(&b, ","); put_num(&b, ports[i].lat); put(&b, ","); put_num(&b, ports[i].lon); put(&b, "]");
        }
        put(&b, "}"); save("ports.json", &b);
    }
    if (routes_new) {
        put(&b, "{");
        for (int i = 0; i < nroutes; i++) { if (i) put(&b, ","); put_key(&b, routes[i].key); put_points(&b, &routes[i]); }
        put(&b, "}"); save("routes.json", &b);
    }
    for (int i = 0; i < nroutes; i++) free(routes[i].pts);
    free(ports); free(routes); ports = NULL; routes = NULL; nports = nroutes = 0;
}
static bool json_place(const char *page, double *lat, double *lon)            /* "latitude": N, "longitude": N */
{
    const char *end = page + strlen(page);
    for (const char *p = page; (p = find(p, end, "\"latitude\":")); p++) {
        char *e; const char *q = p + 11;
        *lat = strtod(q, &e); if (e == q || !memchr(q, '.', (size_t)(e - q)) || *e != ',') continue;
        for (q = e + 1; isspace((unsigned char)*q); q++) {}
        if (strncmp(q, "\"longitude\":", 12)) continue;
        q += 12; *lon = strtod(q, &e); if (e == q || !memchr(q, '.', (size_t)(e - q))) continue;
        return true;
    }
    return false;
}
static const port_t *port_place(const char *id, char *err, int cap)
{
    for (int i = 0; i < nports; i++) if (!strcmp(ports[i].id, id)) return &ports[i];
    char url[160]; snprintf(url, sizeof url, SITE "/ports/%s", id);
    cdf_pause(PAUSE);
    char *page = kp_http_get(url, SHIP_AGENT, NULL, err, cap);
    if (!page) return NULL;
    double lat, lon; port_t *p = NULL;
    if (!json_place(page, &lat, &lon)) snprintf(err, (size_t)cap, "no place on the page of port %s", id);
    else if ((p = add_port())) {
        p->lat = lat; p->lon = lon; snprintf(p->id, sizeof p->id, "%s", id); snprintf(p->name, sizeof p->name, "%s", id);
        const char *n = strstr(page, "\"ss\":");
        if (n) { for (n += 5; isspace((unsigned char)*n); n++) {} if (*n == '"') { const char *e = strchr(n + 1, '"'); if (e) snprintf(p->name, sizeof p->name, "%.*s", (int)(e - n - 1), n + 1); } }
        ports_new = true;
    } else snprintf(err, (size_t)cap, "no memory");
    free(page);
    return p;
}

/* ---- the way by sea: map/sea.bin's grid, A* (as ships/fetch.py's Sea) */
static struct { double lon0, lat0, step; int cols, rows, rb; const uint8_t *bits; } sea;
typedef struct { int x, y; } cell_t;
static bool sea_open(void)
{
    size_t n; const char *f = cdf_sea(&n), *nl = f ? memchr(f, '\n', n < 200 ? n : 200) : NULL;
    char line[204], word[16];
    sea.bits = NULL;
    if (!nl) return false;
    snprintf(line, sizeof line, "%.*s", (int)(nl - f), f);
    if (sscanf(line, "%15s %lf %lf %lf %d %d", word, &sea.lon0, &sea.lat0, &sea.step, &sea.cols, &sea.rows) != 6 || sea.cols < 1 || sea.rows < 1 || sea.step <= 0) return false;
    sea.rb = (sea.cols + 7) / 8;
    if ((size_t)(f + n - nl - 1) < (size_t)sea.rb * (size_t)sea.rows) return false;
    sea.bits = (const uint8_t *)nl + 1;
    return true;
}
static bool inside(cell_t c) { return c.x >= 0 && c.x < sea.cols && c.y >= 0 && c.y < sea.rows; }
static bool wet(int x, int y) { return inside((cell_t){ x, y }) && (sea.bits[y * sea.rb + (x >> 3)] >> (7 - (x & 7)) & 1); }
static cell_t cell_of(double lat, double lon) { return (cell_t){ (int)((lon - sea.lon0) / sea.step), (int)((lat - sea.lat0) / sea.step) }; }
static bool nearest_sea(cell_t c, cell_t toward, cell_t *out)
{
    for (int r = 0; r <= 24; r++) {
        bool any = false;
        for (int d = -r; d <= r && !any; d++) any = wet(c.x + d, c.y - r) || wet(c.x + d, c.y + r) || wet(c.x - r, c.y + d) || wet(c.x + r, c.y + d);
        if (!any) continue;
        double best = 1e30;
        for (int dx = -r - 2; dx <= r + 2; dx++) for (int dy = -r - 2; dy <= r + 2; dy++) {
            const int x = c.x + dx, y = c.y + dy;
            if (!wet(x, y) || dx * dx + dy * dy > (r + 1.5) * (r + 1.5)) continue;
            const double k = hypot(dx, dy) + 0.15 * hypot(x - toward.x, y - toward.y);
            if (k < best) { best = k; *out = (cell_t){ x, y }; }
        }
        return true;
    }
    return false;
}
static bool clear_way(cell_t a, cell_t b)
{
    const int dx = b.x - a.x, dy = b.y - a.y, m = abs(dx) > abs(dy) ? abs(dx) : abs(dy), n = m * 2 + 1;
    for (int i = 0; i <= n; i++) if (!wet((int)(a.x + (double)(dx * i) / n + 0.5), (int)(a.y + (double)(dy * i) / n + 0.5))) return false;
    return true;
}
typedef struct { double f; int k; } node;
static bool before(node a, node b) { return a.f < b.f || (a.f == b.f && a.k < b.k); }
typedef struct { node *v; int n, cap; } heap_t;
static bool push(heap_t *h, node x)
{
    if (h->n == h->cap) { const int cap = h->cap ? h->cap * 2 : 1024; node *v = realloc(h->v, (size_t)cap * sizeof *v); if (!v) return false; h->v = v; h->cap = cap; }
    int i = h->n++;
    for (; i && before(x, h->v[(i - 1) / 2]); i = (i - 1) / 2) h->v[i] = h->v[(i - 1) / 2];
    h->v[i] = x; return true;
}
static node pop(heap_t *h)
{
    const node top = h->v[0], x = h->v[--h->n]; int i = 0;
    for (int c; (c = 2 * i + 1) < h->n; i = c) { if (c + 1 < h->n && before(h->v[c + 1], h->v[c])) c++; if (!before(h->v[c], x)) break; h->v[i] = h->v[c]; }
    h->v[i] = x; return top;
}
static double thousandth(double v) { char s[32]; snprintf(s, sizeof s, "%.3f", v); return strtod(s, NULL); }
/* from a to b into r, with any corners between; straight when either end is outside the grid, or no way is found */
static bool route_of(const double a[2], const double b[2], route_t *r)
{
    static const int STEP[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    const cell_t ca = cell_of(a[0], a[1]), cb = cell_of(b[0], b[1]);
    cell_t sa, sb, *way = NULL; int nway = 0;
    if (sea.bits && inside(ca) && inside(cb) && nearest_sea(ca, cb, &sa) && nearest_sea(cb, ca, &sb)) {
        const int C = sea.cols, N = C * sea.rows, start = sa.y * C + sa.x, goal = sb.y * C + sb.x;
        float *g = malloc((size_t)N * sizeof *g); int *came = malloc((size_t)N * sizeof *came); uint8_t *done = calloc((size_t)N, 1);
        double *coslat = malloc((size_t)sea.rows * sizeof *coslat); heap_t h = { 0 };
        if (g && came && done && coslat) {
            for (int i = 0; i < N; i++) { g[i] = 1e30f; came[i] = -1; }
            for (int y = 0; y < sea.rows; y++) coslat[y] = cos((sea.lat0 + (y + 0.5) * sea.step) * (M_PI / 180));
#define AHEAD(cx, cy) hypot(((cx) - sb.x) * coslat[cy], (cy) - sb.y)
            g[start] = 0; bool ok = push(&h, (node){ AHEAD(sa.x, sa.y), start });
            while (ok && h.n) {
                const int k = pop(&h).k;
                if (done[k]) continue;
                if (k == goal) break;
                done[k] = 1;
                const int x = k % C, y = k / C; const double gk = g[k];
                for (int i = 0; i < 8 && ok; i++) {
                    const int nx = x + STEP[i][0], ny = y + STEP[i][1], nk = ny * C + nx;
                    if (!wet(nx, ny) || done[nk]) continue;
                    const double ng = gk + hypot(STEP[i][0] * coslat[y], STEP[i][1]);
                    if (ng < g[nk]) { g[nk] = (float)ng; came[nk] = k; ok = push(&h, (node){ ng + AHEAD(nx, ny), nk }); }
                }
            }
#undef AHEAD
            if (ok && (came[goal] >= 0 || goal == start)) {
                for (int k = goal; k != start; k = came[k]) nway++;
                nway++;
                way = malloc((size_t)nway * sizeof *way);
                if (way) for (int k = goal, i = nway - 1; i >= 0; k = came[k], i--) way[i] = (cell_t){ k % C, k / C };
            }
        }
        free(g); free(came); free(done); free(coslat); free(h.v);
    }
    r->pts = malloc((size_t)(way ? nway + 2 : 2) * sizeof *r->pts);
    if (!r->pts) { free(way); return false; }
    memcpy(r->pts[0], a, sizeof r->pts[0]); r->n = 1;
    for (int i = 0; way && i < nway - 1;) {                   /* the corners only: straight wherever it's clear */
        int j = nway - 1;
        while (j > i + 1 && !clear_way(way[i], way[j])) j--;
        if (j < nway - 1) {
            r->pts[r->n][0] = thousandth(sea.lat0 + (way[j].y + 0.5) * sea.step); r->pts[r->n][1] = thousandth(sea.lon0 + (way[j].x + 0.5) * sea.step); r->n++;
        }
        i = j;
    }
    memcpy(r->pts[r->n++], b, sizeof r->pts[0]);
    free(way);
    return true;
}
static const route_t *route(const stop *a, const stop *b)
{
    char key[136]; snprintf(key, sizeof key, "%s>%s", a->id, b->id);
    for (int i = 0; i < nroutes; i++) if (!strcmp(routes[i].key, key)) return &routes[i];
    route_t *r = add_route(); if (!r) return NULL;
    snprintf(r->key, sizeof r->key, "%s", key);
    const double pa[2] = { a->lat, a->lon }, pb[2] = { b->lat, b->lon };
    if (!route_of(pa, pb, r)) { nroutes--; return NULL; }
    routes_new = true;
    return r;
}

/* ---- one ship: its entry in schedule.json */
static bool parse_day(const char *s, double *t)               /* "2026 Nov 27": noon UTC then */
{
    int y, d; char m[4];
    if (sscanf(s, "%4d %3[A-Za-z] %d", &y, m, &d) != 3 || !month_of(m)) return false;
    *t = (double)k_days_from_civil(y, month_of(m), d) * 86400 + 43200; return true;
}
static void put_hhmm(sbuf *b, const char *key, bool has, const int t[2]) { char s[16] = ""; if (has) snprintf(s, sizeof s, "%02d:%02d", t[0], t[1]); put(b, ","); put_key(b, key); put_str(b, s); }
static bool sailing(int which, sbuf *b, char *err, int cap)
{
    char url[160]; snprintf(url, sizeof url, SITE "/ships/%s?tab=itinerary", SHIPS[which][1]);
    char *page = kp_http_get(url, SHIP_AGENT, NULL, err, cap);
    sailing_t *s = page ? malloc(sizeof *s) : NULL;           /* (45 KB) */
    if (!s) { if (page) snprintf(err, (size_t)cap, "no memory"); free(page); return false; }
    const bool now = parse_page(page, s);
    free(page);
    bool ok = true; double end = 0;
    if (!now) {
        if (!s->nlater) { snprintf(err, (size_t)cap, "couldn't read the page"); free(s); return false; }
        put(b, "{\"stops\":[],\"legs\":[]");
    } else {
        put(b, "{\"title\":"); put_str(b, s->title); put(b, ",\"stops\":[");
        for (int i = 0; i < s->nstops && ok; i++) {
            stop *x = &s->stops[i]; const port_t *p = port_place(x->id, err, cap);
            if (!p || !x->month) { if (p) snprintf(err, (size_t)cap, "couldn't read a date"); ok = false; break; }
            const int y = s->year + (x->month < s->start_month);
            char name[96]; snprintf(name, sizeof name, "%.*s", (int)strcspn(x->full, ","), x->full);
            for (char *e = name + strlen(name); e > name && e[-1] == ' ';) *--e = 0;
            x->lat = p->lat; x->lon = p->lon;
            put(b, i ? ",{\"id\":" : "{\"id\":"); put_str(b, x->id); put(b, ",\"name\":"); put_str(b, name); put(b, ",\"full\":"); put_str(b, x->full);
            put(b, ",\"lat\":"); put_num(b, x->lat); put(b, ",\"lon\":"); put_num(b, x->lon);
            char day[24]; snprintf(day, sizeof day, "%d %s", x->day, MONTH[x->month - 1]); put(b, ",\"day\":"); put_str(b, day);
            put(b, ",\"arrive\":");
            if (x->has_a) put_num(b, x->arrive = to_utc(y, x->month, x->day, x->a[0], x->a[1], x->cc, x->lat, x->lon)); else put(b, "null");
            put(b, ",\"depart\":");
            if (x->has_d) put_num(b, x->depart = to_utc(y, x->month, x->day, x->d[0], x->d[1], x->cc, x->lat, x->lon)); else put(b, "null");
            put_hhmm(b, "arrive_at", x->has_a, x->a); put_hhmm(b, "depart_at", x->has_d, x->d); put(b, "}");
            end = x->has_a ? x->arrive : x->has_d ? x->depart : 0;
        }
        put(b, "],\"legs\":[");
        for (int i = 0; i + 1 < s->nstops && ok; i++) {
            const route_t *r = route(&s->stops[i], &s->stops[i + 1]);
            if (!r) { snprintf(err, (size_t)cap, "no memory"); ok = false; break; }
            if (i) put(b, ",");
            put_points(b, r);
        }
        put(b, "]");
    }
    put(b, ",\"upcoming\":[");
    for (int i = 0, n = 0; i < s->nlater && n < 3; i++) {
        double t;
        if (now && !(parse_day(s->later[i][0], &t) && t >= end - 86400)) continue;
        put(b, n++ ? ",[" : "["); put_str(b, s->later[i][0]); put(b, ","); put_str(b, s->later[i][1]); put(b, "]");
    }
    put(b, "],\"fetched\":"); put_num(b, kp_utc()); put(b, "}");
    if (ok) {
        if (now) printf("schedule: %s: %s, %d stops\n", SHIPS[which][0], s->title[0] ? s->title : "a sailing", s->nstops);
        else printf("schedule: %s: no sailing now\n", SHIPS[which][0]);
    }
    free(s);
    if (b->bad) { snprintf(err, (size_t)cap, "no memory"); ok = false; }
    return ok;
}
static double due_at(const char *entry)                       /* when a ship's schedule is next due (0: now) */
{
    if (!entry) return 0;
    char *t = strdup(entry); kjson *j = t ? k_json_parse(t) : NULL;
    const double fetched = k_json_num(k_json_get(j, "fetched"), 0); double at = fetched + EVERY;
    const kjson *stops = k_json_get(j, "stops"), *last = k_json_at(stops, k_json_len(stops) - 1);
    double end = last ? k_json_num(k_json_get(last, "arrive"), 0) : 0;
    if (last && !end) end = k_json_num(k_json_get(last, "depart"), 0);
    if (end) at = fmin(at, fmax(end + 1, fetched + AFTER_END));
    k_json_free(j); free(t);
    return at;
}
static int ships(double *next, char *err, int cap)
{
    char *entry[NSHIPS] = { 0 }; double retry[NSHIPS] = { 0 };
    char *text = cdf_load("schedule.json"); kjson *j = text ? k_json_parse(text) : NULL;
    for (int i = 0; i < NSHIPS; i++) {
        const kjson *e = k_json_get(k_json_get(j, "ships"), SHIPS[i][0]);
        if (e) { sbuf b = { 0 }; put_json(&b, e); if (b.bad) free(b.p); else entry[i] = b.p; }
    }
    k_json_free(j); free(text);
    int tried = 0, failed = 0;
    for (int i = 0; i < NSHIPS; i++) {
        if (kp_utc() < due_at(entry[i])) continue;
        if (!tried++) { load_known(); sea_open(); } else cdf_pause(PAUSE);
        sbuf b = { 0 };
        if (sailing(i, &b, err, cap)) { free(entry[i]); entry[i] = b.p; }
        else { free(b.p); failed++; retry[i] = kp_utc() + RETRY; printf("schedule: %s: couldn't read its schedule: %s\n", SHIPS[i][0], err); continue; }
        sbuf out = { 0 }; bool first = true;                  /* (after each: the map has it at once) */
        put(&out, "{\"ships\":{");
        for (int k = 0; k < NSHIPS; k++) if (entry[k]) { if (!first) put(&out, ","); first = false; put_key(&out, SHIPS[k][0]); put(&out, entry[k]); }
        put(&out, "},\"updated\":"); put_num(&out, kp_utc()); put(&out, "}");
        save("schedule.json", &out);
    }
    if (tried) save_known();
    double soonest = 1e18;
    for (int i = 0; i < NSHIPS; i++) { const double at = retry[i] ? retry[i] : due_at(entry[i]); if (at < soonest) soonest = at; free(entry[i]); }
    if (failed && failed == tried) return 1;
    *next = soonest - kp_utc();
    return 0;
}

/* ---------------------------------------------------------------- what's due (screens.sh) */
int cdf_fetch(const char *type, double *next)
{
    char err[160] = "";
    const int r = !strcmp(type, "waits") ? waits(next, err, sizeof err) : !strcmp(type, "weather") ? weather(next, err, sizeof err)
                : !strcmp(type, "ships") ? ships(next, err, sizeof err) : 1;
    if (r) printf("%s: couldn't fetch: %s\n", type, err); else cdf_keep();
    return r;
}
static struct { char type[16]; double due, retry; } plan[4]; static volatile int nplan;
void cdf_plan(const char *lines, const kjson *app, const char *park)
{
    nplan = 0;                                                /* (a fetch going on isn't disturbed: these are read between them) */
    app_json = app; snprintf(park_set, sizeof park_set, "%s", park ? park : "");
    int n = 0;
    for (const char *p = lines; p && *p && n < 4; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        char type[16];
        if (sscanf(p, "%15s", type) != 1) continue;
        bool same = !strcmp(plan[n].type, type);              /* (the same again, after Settings: not at once) */
        if (!same) { snprintf(plan[n].type, sizeof plan[n].type, "%s", type); plan[n].due = 0; plan[n].retry = 60; }
        n++;
    }
    nplan = n;
}
double cdf_run(void)
{
    double wait = 30;
    for (int i = 0; i < nplan; i++) {
        if (kp_mono() >= plan[i].due) {
            double next = 3600; char type[16]; snprintf(type, sizeof type, "%s", plan[i].type);
            if (cdf_fetch(type, &next) == 0) { plan[i].due = kp_mono() + fmax(60, next); plan[i].retry = 60; }
            else { plan[i].due = kp_mono() + plan[i].retry; plan[i].retry = fmin(900, plan[i].retry * 2); }
        }
        wait = fmin(wait, fmax(1, plan[i].due - kp_mono()));
    }
    return wait;
}
