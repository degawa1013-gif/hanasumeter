#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
extern int64_t sim_us, sim_epoch0;          /* virtual clock; wall clock at sim_us=0 (s) */
extern int verbose;
int64_t sim_ms(void);
void sim_run(int64_t until_ms);
void sim_spawn(void (*f)(void *), const char *name, void *arg, int prio);
extern char adapter_id[8];                  /* which adapter is in the socket: only the first letter counts, and only with the real link (radio/) */
/* car */
extern bool car_on, link_up, talking, malloc_fail; extern size_t malloc_from;
extern double rec_t;                        /* position in the recording (s) */
extern bool rec_run;
extern char gear_force; extern double speed_force;
extern int lat_ms, chunk_ms, chunk_n;
extern double car_volts;                    /* the 12 V line */
extern int muse_way;                        /* 0: closed, 1: open, 2: open, but nothing is answered. Only with the real hana_sync.c (muse/) */
extern int car_kbit; extern long n_wrong_speed, n_wrong_speed_moving;       /* the speed of its bus, and how often it was asked at the other one */
void car_load(const char *path);
void car_swap(const char *path);
bool car_awake(void), car_usb(void);        /* its computers answer / there is power for the gadget: what the scene says, and what the recording says */
void car_clock(void);                       /* rec_t is right up to this moment */
void car_ill(const char *tx, char how, const char *only);         /* 's' silent, 'b' busy, 'p' "not finished", 0 well again; only: the request that makes it ill, NULL: at once */
void car_lose(const char *tx, int n);         /* its next n answers never arrive, nor does the adapter's '>' */
void car_shy(const char *tx, int n);          /* the adapter answers the next n settings of this address with "?" */
void car_jam(const char *tx, int ms);         /* once this address is set, the next write has to wait so long for the radio */
void car_slow(const char *tx, const char *req, int ms);           /* to this request it says "wait" first and answers so many ms later. 0: no more */
void car_go(const char *tx);                  /* the driver shifts to D 0.4 s after the next question to it (or the next such "?") and drives off */
void car_set(const char *tx, const char *req, const char *hex);   /* override one answer; hex NULL: back */
int car_get(const char *tx, const char *req, uint8_t *out, int cap);          /* what it answers now */
typedef struct { int64_t ms; char tx[9], req[12]; char gear; double kmh; } asked_t;
extern asked_t *asked; extern int nasked;
extern long n_obd, n_at;
void raw_hook_set(void (*f)(void *, int, const uint8_t *, int, const char *));
char car_gear(void); double car_speed(void);
extern double shake_force;                  /* what the motion sensor feels, g. Negative: by itself, more while the car moves */
extern int restarts;
/* a satellite receiver. pin -1: none; sky: it knows where it is */
extern int gps_pin, gps_baud; extern bool gps_sky; extern double gps_lat, gps_lon, gps_km; double gps_height(void);
/* for journeys that go on after the gadget has switched itself off (scene "plan") */
extern bool rec_loop, bump, clock_ok, usb_power; extern void (*off_hook)(void), (*restart_hook)(void); void nv_save(void); void nv_load(void); extern size_t flash_total;
