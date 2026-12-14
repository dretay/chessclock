/* Small files (a kids' app's settings, its saved farm) in internal flash: sectors 6 and 7 (256 KB each, from
 * 0x08080000), used in turn as a log. A save adds a record (a header, then the bytes) after the last one; a load
 * finds the newest whole record of that name. When a sector is full, the other is erased and the newest record
 * of each file is copied across first: an erase (a second or two, the CPU waiting on the flash: the panel keeps
 * showing) only every few dozen saves, so the flash (10,000 erases) lasts. A save cut short by a power cut fails
 * its checksum and is passed over: the one before it is loaded instead. A file saved empty is deleted.
 * (A countdown app's firmware keeps its files here too; its flash pack is in sector 5, below.) */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "kids_mem.h"
#include "store.h"

#define MAGIC 0x3154534Bu                      /* "KST1" */
#define BLANK 0xFFFFFFFFu
typedef struct { uint32_t magic, seq, len, crc; char name[16]; } rec_t;   /* 32 bytes; the bytes follow, to 32 */
#define ROUND(n) (((n) + 31u) & ~31u)

static const uint32_t base[2] = { KIDS_STORE, KIDS_STORE + KIDS_STORE_SECTOR_SIZE };
static const uint32_t sector[2] = { KIDS_STORE_SECTOR, KIDS_STORE_SECTOR + 1 };
static bool ready;
static int active;                             /* the sector saves go to */
static uint32_t end[2], top_seq;               /* where each sector's records end; the newest record's number */

static uint32_t crc32(const void *p, uint32_t n)
{
    const uint8_t *b = p; uint32_t c = ~0u;
    while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); }
    return ~c;
}

static const rec_t *at(int s, uint32_t off) { return (const rec_t *)(base[s] + off); }
static bool fits(uint32_t off, uint32_t len) { return off + sizeof(rec_t) + ROUND(len) <= KIDS_STORE_SECTOR_SIZE; }
static bool whole(const rec_t *r) { return r->crc == crc32(r + 1, r->len); }

/* each sector read through: where its records end, its newest one's number */
static void scan(void)
{
    uint32_t newest[2] = { 0, 0 };
    for (int s = 0; s < 2; s++) {
        uint32_t off = 0;
        for (;;) {
            const rec_t *r = at(s, off);
            if (!fits(off, 0) || r->magic != MAGIC || r->len > KIDS_STORE_SECTOR_SIZE || !fits(off, r->len)) break;
            if (r->seq > newest[s]) newest[s] = r->seq;
            off += sizeof(rec_t) + ROUND(r->len);
        }
        end[s] = off;
    }
    active = newest[1] > newest[0];
    top_seq = newest[active];
    ready = true;
}

/* the newest whole record of that name, in either sector */
static const rec_t *find(const char *name)
{
    const rec_t *best = NULL;
    for (int s = 0; s < 2; s++)
        for (uint32_t off = 0; off < end[s];) {
            const rec_t *r = at(s, off);
            if (!strncmp(r->name, name, sizeof r->name) && (!best || r->seq > best->seq) && whole(r)) best = r;
            off += sizeof(rec_t) + ROUND(r->len);
        }
    return best;
}

static bool blank(int s, uint32_t off, uint32_t n)
{
    const uint32_t *w = (const uint32_t *)(base[s] + off);
    for (uint32_t i = 0; i < n / 4; i++) if (w[i] != BLANK) return false;
    return true;
}

static bool program(uint32_t addr, const void *src, uint32_t n)       /* (n: a multiple of 4) */
{
    const uint8_t *b = src;
    for (uint32_t i = 0; i < n; i += 4) {
        uint32_t w; memcpy(&w, b + i, 4);
        if (w != BLANK && HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, w) != HAL_OK) return false;
    }
    return true;
}

/* a record at the end of sector s: the header (its checksum covering the bytes), then the bytes */
static bool append(int s, const char *name, const void *buf, uint32_t len)
{
    rec_t h = { MAGIC, ++top_seq, len, crc32(buf, len), {0} };
    memcpy(h.name, name, strnlen(name, sizeof h.name));
    const uint32_t a = base[s] + end[s];
    bool ok = program(a, &h, sizeof h) && program(a + sizeof h, buf, len & ~3u);
    if (ok && (len & 3)) { uint8_t t[4] = { 0xFF, 0xFF, 0xFF, 0xFF }; memcpy(t, (const uint8_t *)buf + (len & ~3u), len & 3); ok = program(a + sizeof h + (len & ~3u), t, 4); }
    SCB_InvalidateDCache_by_Addr((uint32_t *)a, (int32_t)(sizeof h + ROUND(len)));
    end[s] += sizeof h + ROUND(len);              /* (even when it failed: what's there is no longer blank) */
    return ok;
}

/* the other sector erased, the newest of each other file copied into it: saves go there now */
static bool turn_over(const char *skip)
{
    const int o = !active;
    FLASH_EraseInitTypeDef er = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = sector[o], .NbSectors = 1,
                                  .VoltageRange = FLASH_VOLTAGE_RANGE_3 };
    uint32_t bad, c0 = DWT->CYCCNT;            /* (by cycles: the tick stops while the flash erases) */
    if (HAL_FLASHEx_Erase(&er, &bad) != HAL_OK) { printf("store: erasing sector %u failed\n", (unsigned)sector[o]); return false; }
    SCB_InvalidateDCache_by_Addr((uint32_t *)base[o], KIDS_STORE_SECTOR_SIZE);
    end[o] = 0;
    char names[8][16]; int n = 0;                 /* (the files in the full sector, once each) */
    for (uint32_t off = 0; off < end[active] && n < 8;) {
        const rec_t *r = at(active, off);
        bool seen = !strncmp(r->name, skip, 16);
        for (int i = 0; i < n && !seen; i++) seen = !strncmp(names[i], r->name, 16);
        if (!seen) memcpy(names[n++], r->name, 16);
        off += sizeof(rec_t) + ROUND(r->len);
    }
    for (int i = 0; i < n; i++) {
        char nm[17]; memcpy(nm, names[i], 16); nm[16] = 0;
        const rec_t *r = find(nm);
        if (r && r->len && fits(end[o], r->len) && !append(o, nm, r + 1, r->len)) return false;   /* (empty: deleted) */
    }
    active = o;
    printf("store: sector %u erased (%u ms), %d file(s) kept\n", (unsigned)sector[o], (unsigned)((DWT->CYCCNT - c0) / (SystemCoreClock / 1000)), n);
    return true;
}

int store_load(const char *name, void *buf, int max)
{
    if (!ready) scan();
    const rec_t *r = find(name);
    if (!r || !r->len || max < 0) return -1;                     /* (saved empty: deleted) */
    const int n = (int)r->len < max ? (int)r->len : max;          /* (a longer file: its first max bytes, as kit_port.h) */
    memcpy(buf, r + 1, (size_t)n);
    printf("store: %s, %d bytes loaded (save %u)\n", name, n, (unsigned)r->seq);
    return n;
}

bool store_save(const char *name, const void *buf, int len)
{
    if (!ready) scan();
    if (len < 0 || !fits(0, (uint32_t)len) || strlen(name) > 16) return false;
    const rec_t *old = find(name);
    if (old && old->len == (uint32_t)len && !memcmp(old + 1, buf, (size_t)len)) return true;   /* (no change: no write) */
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_ERSERR);
    bool ok = true;
    const uint32_t need = sizeof(rec_t) + ROUND((uint32_t)len);
    if (!fits(end[active], (uint32_t)len) || !blank(active, end[active], need)) ok = turn_over(name);
    if (ok) ok = append(active, name, buf, (uint32_t)len);
    HAL_FLASH_Lock();
    printf("store: %s, %d bytes: %s\n", name, len, ok ? "saved" : "COULDN'T SAVE");
    return ok;
}
