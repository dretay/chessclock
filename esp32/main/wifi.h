/* WiFi, through the board's ESP32-C6 (ESP-Hosted, over SDIO). wifi.c is the board's; host/host.c has a pretend one. The
 * network joined is kept in NVS, its password as typed (as ESP-IDF does itself): anyone with the board can read it. */
#pragma once
#include <stdbool.h>

enum { WIFI_STARTING, WIFI_BROKEN, WIFI_OFF, WIFI_JOINING, WIFI_ON, WIFI_REFUSED };   /* BROKEN: the C6 doesn't answer */
typedef struct { char ssid[33]; int bars; bool locked; } wifi_net_t;                  /* bars: 0 to 4 */

void wifi_begin(void);                                   /* in a task of its own: the app doesn't wait for it */
int wifi_rssi(void);                       /* the signal, dBm (0: not connected) */
int wifi_status(char ssid[33], char ip[16]);             /* (REFUSED: still trying, but told no: the password?) */
bool wifi_online(void);                                  /* an address, and the time from the network since the start */
void wifi_scan(void);                                    /* asks for a look round... */
int wifi_networks(wifi_net_t *out, int max);             /* ...and what it found, strongest first; -1: still looking */
void wifi_join(const char *ssid, const char *password);  /* "" for an open one */
void wifi_forget(void);

/* the pages (wifi_page.c): Device settings > WiFi */
#include "kit.h"
void wifi_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text);
void wifi_label(char *out, int size);                    /* "Home network", "Not connected"... */
