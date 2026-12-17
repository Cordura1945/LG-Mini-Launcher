/*
 * Mini-Launcher 1.3 fuer LG webOS 4 (nativ, C + SDL2)
 *
 * Grundidee: Der Launcher zeichnet ein Bild und wartet. Er beendet sich erst,
 * wenn die bewusst gewaehlte App nachweislich vorne ist, und gibt dann seinen
 * ganzen Speicher frei. Die Home-Taste startet ihn neu.
 *
 * Regeln fuer den App-Start (Vorgang):
 *   - Jeder Start hat eine eigene Nummer. Antworten alter Vorgaenge zaehlen nicht.
 *   - Es laeuft immer nur ein Vorgang, nichts wird automatisch wiederholt.
 *   - Nach 10 s erscheint ein Hinweis, nach 45 s ist die Bedienung wieder frei.
 *   - Zurueck beendet das Warten jederzeit (nicht den Start, den kennt nur der TV).
 *   - Fokusverlust allein beendet den Launcher nie.
 *   - Vor dem Start einer App werden andere Apps beendet, die noch im Hintergrund
 *     laufen. webOS 4 laesst sie sonst stehen, bis RAM und Auslagerung voll sind
 *     (gemessen: nach 4 Apps 90 s lang CPU 99 %, 38 GiB ein- und ausgelagert).
 *     Die gewaehlte App selbst und Systemteile werden nie beendet.
 *
 * Eigene Dateien (alle freiwillig) liegen auf dem TV in
 *   /media/internal/minilauncher/
 *     kacheln.txt       Kacheln und Quellen (Vorlage liegt im App-Ordner)
 *     schliessen.txt    weitere Apps, die beim Wechsel beendet werden ("aus" = keine)
 *     hintergrund.jpg   eigenes Bild, ideal 1280x720, hoechstens 1920x1080 (auch .png)
 *     <symbol>.png      eigenes Symbol, hoechstens 256x256, z. B. netflix.png
 */
#include <SDL.h>
#include <dlfcn.h>
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb_image.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define APP_ID "tv.minilauncher.app"
#define EIGENE "/media/internal/minilauncher"

enum { W = 1920, H = 1080, RAND = 96, UNTEN = 72, LUECKE = 28 };
enum { MAX_KACHELN = 8, MAX_QUELLEN = 6, SYM = 136, BILD_W = 1280, BILD_H = 720, SYM_MAX = 256 };
#define VERSION "1.4.3"
#define ANIM_MS 130.0f
#define HINWEIS_MS 10000u
#define FRIST_MS 45000u
#define RAEUM_MS 6000u /* so lange darf das Beenden alter Apps dauern */
/* Sender mit Tastenfolge, z. B. RTL+ ueber die rote Taste (HbbTV) */
#define LIVE_TV "com.webos.app.livetv"
#define HBBTV "com.webos.app.livehbbtv"
#define BEREIT_MS 4000u      /* so lange braucht die Mini-App des Senders nach ihrem Start */
#define SENDER_MS 9000u      /* frueher nie die erste Taste (in kacheln.txt: "tasten 9 rot ...") */
#define SENDER_MEHR_MS 6000u /* hoechstens so viel laenger, dann auch ohne gemeldete Mini-App */
#define FOLGE_MS 45000u      /* danach gibt der Launcher auf und beendet sich */
#define NACHLAUF_MS 120000u /* so lange gilt eine verspaetete App noch als gewollt */
#define OK_SPERRE_MS 350u

typedef struct { float r, g, b, a; } Farbe;
typedef struct { SDL_Texture *t; int w, h; } Bild;
typedef struct {
    char name[40], id[96], symbol[40];
    bool bleibt; /* Launcher bleibt offen, z. B. bei den Einstellungen */
    char kanal[64];  /* Senderkennung statt App, aus "sender:<Kennung>" */
    short tasten[8]; /* Tasten, die der Launcher danach selbst drueckt */
    int n_tasten;
    Uint32 warte;    /* ms bis zur ersten Taste */
    Bild klein, gross, eigenes;
    int sym;
    float f; /* 0 = normal, 1 = ausgewaehlt */
} Kachel;
typedef struct { char name[40], id[96]; Bild hell, dunkel; } Quelle;
typedef struct { unsigned char *daten; stbtt_fontinfo info; } Schrift;

static SDL_Window *fenster;
static SDL_Renderer *rend;
static char appordner[512];
static Kachel kachel[MAX_KACHELN];
static Quelle quelle[MAX_QUELLEN];
static int n_kacheln, n_quellen, wahl, quelle_wahl;
static bool panel_offen, neu_zeichnen = true, laeuft = true;
static Schrift s_uhr, s_text, s_fett;
static Bild hintergrund, symbole, t_glas, t_hell, t_rahmen, t_panel, t_qglas, t_qhell;
static Bild b_uhr, b_datum, b_ok, b_quellen, b_zurueck, b_titel, b_laden, b_hinweis, b_banner, b_test, b_hoch;
static int uhr_minute = -1;
static bool schlaeft, selbsttest;
#include "prefs.h"
#include "fotogalerie.h"
static const SDL_Color TINTE = {8, 35, 45, 255}, WEISS = {255, 255, 255, 255};

static const char *SYMBOLE[] = {"tv", "film", "play", "klappe", "hdmi", "regler", "app", "welt", "musik"};
enum { N_SYM = sizeof SYMBOLE / sizeof *SYMBOLE };

/* Protokolle liegen in /tmp (nur RAM). Ersatzordner, falls die App dort nicht schreiben darf. */
static FILE *protokoll(const char *name, const char *modus) {
    char p[200];
    snprintf(p, sizeof p, "/tmp/%s", name);
    FILE *f = fopen(p, modus);
    if (!f) {
        snprintf(p, sizeof p, EIGENE "/protokoll/%s", name);
        f = fopen(p, modus);
    }
    return f;
}

static void logge(const char *f, ...) {
    static FILE *datei;
    static int versucht;
    char t[1700];
    va_list a;
    va_start(a, f);
    vsnprintf(t, sizeof t, f, a);
    va_end(a);
    if (!versucht++) datei = protokoll("minilauncher.log", "w");
    if (datei) { fprintf(datei, "%6u  %s\n", SDL_GetTicks(), t); fflush(datei); }
    fprintf(stderr, "%s\n", t);
}

/* ------------------------------------------------------------ Dateien */

static unsigned char *lies(const char *ordner, const char *name, int *n) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", ordner, name);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long g = ftell(f);
    rewind(f);
    unsigned char *d = g >= 0 && g < 32 << 20 ? malloc((size_t)g + 1) : NULL;
    if (d && fread(d, 1, (size_t)g, f) != (size_t)g) { free(d); d = NULL; }
    fclose(f);
    if (d) { d[g] = 0; *n = (int)g; }
    return d;
}

static void finde_appordner(const char *argv0) {
    ssize_t n = readlink("/proc/self/exe", appordner, sizeof appordner - 1);
    if (n <= 0) { snprintf(appordner, sizeof appordner, "%s", argv0); n = (ssize_t)strlen(appordner); }
    appordner[n] = 0;
    char *s = strrchr(appordner, '/');
    if (s) *s = 0; else strcpy(appordner, ".");
    if (getenv("MINILAUNCHER_ORDNER")) snprintf(appordner, sizeof appordner, "%s", getenv("MINILAUNCHER_ORDNER"));
}

/* ------------------------------------------------------------ Grafik */

static Bild textur(const Uint32 *px, int w, int h) {
    Bild b = {SDL_CreateTexture(rend, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h), w, h};
    if (!b.t) { logge("Textur %dx%d: %s", w, h, SDL_GetError()); return b; }
    SDL_UpdateTexture(b.t, NULL, px, w * 4);
    SDL_SetTextureBlendMode(b.t, SDL_BLENDMODE_BLEND);
    return b;
}

static void weg(Bild *b) {
    if (b->t) SDL_DestroyTexture(b->t);
    memset(b, 0, sizeof *b);
}

static Bild lade_bild(const char *ordner, const char *name, int maxw, int maxh, bool verkleinern) {
    Bild b = {0};
    int n = 0, w, h, k;
    unsigned char *d = lies(ordner, name, &n);
    if (!d) return b;
    if (!stbi_info_from_memory(d, n, &w, &h, &k) || w > maxw || h > maxh) {
        logge("%s/%s: nicht lesbar oder groesser als %dx%d", ordner, name, maxw, maxh);
        free(d);
        return b;
    }
    unsigned char *p = stbi_load_from_memory(d, n, &w, &h, &k, 4);
    free(d);
    if (!p) return b;
    if (verkleinern && (w > BILD_W || h > BILD_H)) { /* Flaechenmittel, damit Details nicht flimmern */
        int nw = BILD_W, nh = h * BILD_W / w;
        if (nh < BILD_H) { nh = BILD_H; nw = w * BILD_H / h; }
        unsigned char *q = nw < w ? malloc((size_t)nw * nh * 4) : NULL;
        if (q) {
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++) {
                    int x0 = x * w / nw, x1 = (x + 1) * w / nw, y0 = y * h / nh, y1 = (y + 1) * h / nh, su[4] = {0}, z = 0;
                    if (x1 <= x0) x1 = x0 + 1;
                    if (y1 <= y0) y1 = y0 + 1;
                    for (int j = y0; j < y1; j++)
                        for (int i = x0; i < x1; i++, z++)
                            for (int c = 0; c < 4; c++) su[c] += p[(j * w + i) * 4 + c];
                    for (int c = 0; c < 4; c++) q[(y * nw + x) * 4 + c] = (unsigned char)((su[c] + z / 2) / z);
                }
            stbi_image_free(p);
            p = q;
            w = nw;
            h = nh;
        }
    }
    for (int i = 0; i < w * h; i++) { /* RGBA-Bytes -> ARGB-Wort */
        unsigned char *q = p + i * 4;
        Uint32 v = (Uint32)q[3] << 24 | (Uint32)q[0] << 16 | (Uint32)q[1] << 8 | q[2];
        memcpy(q, &v, 4);
    }
    b = textur((Uint32 *)(void *)p, w, h);
    stbi_image_free(p);
    return b;
}

/* Symbolblatt: nur Deckkraft gespeichert, Farbe kommt beim Zeichnen dazu. */
static Bild lade_symbole(void) {
    Bild b = {0};
    int n = 0, w, h, k;
    unsigned char *d = lies(appordner, "symbole.png", &n);
    unsigned char *p = d ? stbi_load_from_memory(d, n, &w, &h, &k, 1) : NULL;
    free(d);
    if (!p) return b;
    Uint32 *px = malloc((size_t)w * h * 4);
    if (px) {
        for (int i = 0; i < w * h; i++) px[i] = (Uint32)p[i] << 24 | 0xffffff;
        b = textur(px, w, h);
        free(px);
    }
    stbi_image_free(p);
    return b;
}

static float klemm(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static float abstand(float x, float y, float l, float o, float r, float u, float rad) {
    float cx = (l + r) / 2, cy = (o + u) / 2;
    float dx = fabsf(x - cx) - (r - l) / 2 + rad, dy = fabsf(y - cy) - (u - o) / 2 + rad;
    float ax = dx > 0 ? dx : 0, ay = dy > 0 ? dy : 0, in = dx > dy ? dx : dy;
    return sqrtf(ax * ax + ay * ay) + (in < 0 ? in : 0) - rad;
}

static void drauf(Farbe *z, Farbe f, float deck) { /* vormultipliziert uebereinander */
    float a = f.a * deck;
    z->r = f.r * a + z->r * (1 - a);
    z->g = f.g * a + z->g * (1 - a);
    z->b = f.b * a + z->b * (1 - a);
    z->a = a + z->a * (1 - a);
}

/* Abgerundete Flaeche mit Verlauf, Rand, Lichtkante und Schatten. Wird einmal
 * berechnet; der Glaseffekt braucht dadurch keine Live-Unschaerfe. */
static Bild form(int w, int h, float rad, int luft, Farbe oben, Farbe unten, Farbe rand, float licht,
                 float sch_y, float sch_weich, float sch_deck) {
    int bw = w + 2 * luft, bh = h + 2 * luft;
    Uint32 *px = malloc((size_t)bw * bh * 4);
    Bild leer = {0};
    if (!px) return leer;
    float l = (float)luft, r = l + w, u = l + h;
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++) {
            float fx = x + .5f, fy = y + .5f;
            float d = abstand(fx, fy, l, l, r, u, rad);
            float form_deck = klemm(.5f - d), innen = klemm(.5f - (d + 2));
            Farbe z = {0, 0, 0, 0};
            if (sch_deck > 0 && form_deck < 1) {
                float ds = abstand(fx, fy - sch_y, l, l, r, u, rad);
                float t = klemm((ds + sch_weich) / (2 * sch_weich));
                Farbe s = {.016f, .078f, .11f, sch_deck * (1 - t * t * (3 - 2 * t))};
                drauf(&z, s, 1 - form_deck);
            }
            if (form_deck > 0) {
                /* 160 Grad wie im Entwurf: leicht schraeg von oben links */
                float p = klemm(.5f + ((fx - l - w / 2.f) * .342f + (fy - l - h / 2.f) * .94f) /
                                          (w * .342f + h * .94f));
                Farbe f = {oben.r + (unten.r - oben.r) * p, oben.g + (unten.g - oben.g) * p,
                           oben.b + (unten.b - oben.b) * p, oben.a + (unten.a - oben.a) * p};
                drauf(&z, f, form_deck);
                if (licht > 0) {
                    float d2 = abstand(fx, fy - 2, l + 2, l + 2, r - 2, u - 2, rad - 2);
                    Farbe weiss = {1, 1, 1, licht};
                    drauf(&z, weiss, innen * (1 - klemm(.5f - d2)));
                }
                drauf(&z, rand, form_deck * (1 - innen));
            }
            float a = z.a > 0 ? z.a : 1;
            px[y * bw + x] = (Uint32)(z.a * 255 + .5f) << 24 | (Uint32)(klemm(z.r / a) * 255 + .5f) << 16 |
                             (Uint32)(klemm(z.g / a) * 255 + .5f) << 8 | (Uint32)(klemm(z.b / a) * 255 + .5f);
        }
    Bild b = textur(px, bw, bh);
    free(px);
    return b;
}

static void male(Bild b, int x, int y, int w, int h, SDL_Color c, float deck) {
    if (!b.t || deck <= 0) return;
    SDL_Rect z = {x, y, w, h};
    SDL_SetTextureColorMod(b.t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(b.t, (Uint8)(klemm(deck) * 255 + .5f));
    SDL_RenderCopy(rend, b.t, NULL, &z);
}

/* Neun-Felder-Zeichnung: Ecken bleiben rund, egal wie breit die Kachel ist. */
static void male9(Bild b, int luft, int ecke, int x, int y, int w, int h, float deck) {
    if (!b.t || deck <= 0) return;
    int e = luft + ecke;
    int qx[4] = {0, e, b.w - e, b.w}, qy[4] = {0, e, b.h - e, b.h};
    int zx[4] = {x - luft, x + ecke, x + w - ecke, x + w + luft};
    int zy[4] = {y - luft, y + ecke, y + h - ecke, y + h + luft};
    SDL_SetTextureAlphaMod(b.t, (Uint8)(klemm(deck) * 255 + .5f));
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            SDL_Rect q = {qx[i], qy[j], qx[i + 1] - qx[i], qy[j + 1] - qy[j]};
            SDL_Rect z = {zx[i], zy[j], zx[i + 1] - zx[i], zy[j + 1] - zy[j]};
            if (q.w > 0 && q.h > 0 && z.w > 0 && z.h > 0) SDL_RenderCopy(rend, b.t, &q, &z);
        }
}

/* ------------------------------------------------------------ Schrift */

static bool lade_schrift(Schrift *s, const char *name) {
    int n = 0;
    s->daten = lies(appordner, name, &n);
    if (!s->daten || !stbtt_InitFont(&s->info, s->daten, 0)) { logge("Schrift %s fehlt", name); return false; }
    return true;
}

static int zeichen(const char **p) { /* UTF-8 */
    const unsigned char *s = (const unsigned char *)*p;
    int n = *s < 0x80 ? 1 : (*s & 0xe0) == 0xc0 ? 2 : (*s & 0xf0) == 0xe0 ? 3 : (*s & 0xf8) == 0xf0 ? 4 : 0;
    if (!n) { (*p)++; return '?'; }
    int c = n == 1 ? *s : *s & (0x7f >> n);
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xc0) != 0x80) { *p += i; return '?'; }
        c = c << 6 | (s[i] & 0x3f);
    }
    *p += n;
    return c;
}

/* Weisser Text als Bild; px entspricht der Schriftgroesse im Entwurf. */
static Bild text(Schrift *s, const char *str, float px, float sperrung) {
    Bild leer = {0};
    float m = stbtt_ScaleForMappingEmToPixels(&s->info, px), x = 0;
    int as, ds, lg;
    stbtt_GetFontVMetrics(&s->info, &as, &ds, &lg);
    for (const char *p = str; *p;) {
        int c = zeichen(&p), adv, lsb;
        stbtt_GetCodepointHMetrics(&s->info, c, &adv, &lsb);
        x += adv * m + sperrung;
        if (*p) { const char *q = p; x += stbtt_GetCodepointKernAdvance(&s->info, c, zeichen(&q)) * m; }
    }
    int w = (int)ceilf(x) + 4, h = (int)ceilf((as - ds) * m) + 2;
    if (w < 5 || w > 3000 || h < 1) return leer;
    unsigned char *a = calloc((size_t)w * h, 1);
    Uint32 *bild = malloc((size_t)w * h * 4);
    if (!a || !bild) { free(a); free(bild); return leer; }
    float basis = roundf(as * m);
    x = 2;
    for (const char *p = str; *p;) {
        int c = zeichen(&p), adv, lsb, x0, y0, x1, y1;
        float fx = floorf(x), teil = x - fx;
        stbtt_GetCodepointHMetrics(&s->info, c, &adv, &lsb);
        stbtt_GetCodepointBitmapBoxSubpixel(&s->info, c, m, m, teil, 0, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0) {
            unsigned char *g = malloc((size_t)gw * gh);
            if (g) {
                stbtt_MakeCodepointBitmapSubpixel(&s->info, g, gw, gh, gw, m, m, teil, 0, c);
                for (int j = 0; j < gh; j++)
                    for (int i = 0; i < gw; i++) {
                        int zx = (int)fx + x0 + i, zy = (int)basis + y0 + j;
                        if (zx < 0 || zy < 0 || zx >= w || zy >= h) continue;
                        int v = a[zy * w + zx] + g[j * gw + i];
                        a[zy * w + zx] = (unsigned char)(v > 255 ? 255 : v);
                    }
                free(g);
            }
        }
        x += adv * m + sperrung;
        if (*p) { const char *q = p; x += stbtt_GetCodepointKernAdvance(&s->info, c, zeichen(&q)) * m; }
    }
    for (int i = 0; i < w * h; i++) bild[i] = (Uint32)a[i] << 24 | 0xffffff;
    Bild b = textur(bild, w, h);
    free(a);
    free(bild);
    return b;
}

/* Text in eine Zeile setzen: x links, oben/hoehe der Zeile; zu lange Namen werden schmaler. */
static void schreibe(Bild b, int x, int oben, int hoehe, int maxw, SDL_Color c, float deck) {
    if (!b.t) return;
    int w = b.w, h = b.h;
    if (maxw > 0 && w - 4 > maxw) { /* bis 75 % verkleinern, den Rest abschneiden */
        float f = maxw / (float)(w - 4);
        if (f < .75f) f = .75f;
        SDL_Rect q = {0, 0, (int)((maxw + 4) / f), b.h};
        h = (int)(h * f);
        SDL_Rect z = {x - 2, oben + (hoehe - h) / 2, maxw + 4, h};
        if (q.w > b.w) q.w = b.w;
        SDL_SetTextureColorMod(b.t, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(b.t, (Uint8)(klemm(deck) * 255 + .5f));
        if (deck > 0) SDL_RenderCopy(rend, b.t, &q, &z);
        return;
    }
    male(b, x - 2, oben + (hoehe - h) / 2, w, h, c, deck);
}

/* Tile labels and hints: preserve the entire text when a narrow/compact tile is selected. */
static void schreibe_passend(Bild b, int x, int oben, int maxw, int maxh, SDL_Color c, float deck) {
    if(!b.t||maxw<=0||maxh<=0||b.w<=0||b.h<=0||deck<=0)return;
    float f=fminf((float)maxw/b.w,(float)maxh/b.h);
    if(f>1.18f)f=1.18f;
    int w=(int)fmaxf(1, floorf(b.w*f)),h=(int)fmaxf(1,floorf(b.h*f));
    male(b,x,oben+(maxh-h)/2,w,h,c,deck);
}

/* ------------------------------------------------------------ Einstellungen */

static char *trimme(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && strchr(" \t\r\n", s[n - 1])) s[--n] = 0;
    return s;
}

static bool id_ok(const char *id) {
    return *id && strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == strlen(id);
}

/* "tasten rot rechts ok" -> Linux-Tastencodes fuer LGs Netzwerk-Fernbedienung */
static void lies_tasten(Kachel *k, char *t) {
    static const struct { const char *name; short code; } T[] = {
        {"rot", 398}, {"gruen", 399}, {"gelb", 400}, {"blau", 401}, {"ok", 28}, {"rechts", 106},
        {"links", 105}, {"hoch", 103}, {"runter", 108}, {"zurueck", 412}};
    char *mehr = NULL;
    k->n_tasten = 0;
    k->warte = SENDER_MS;
    for (char *w = strtok_r(t, " ", &mehr); w; w = strtok_r(NULL, " ", &mehr)) {
        int sek = atoi(w);
        if (sek > 0 && sek <= 30) k->warte = (Uint32)sek * 1000;
        for (size_t i = 0; i < sizeof T / sizeof *T; i++)
            if (!strcmp(w, T[i].name) && k->n_tasten < 8) k->tasten[k->n_tasten++] = T[i].code;
    }
}

/* Zeilen:  Name ; App-ID ; Symbol [; bleibt]      Kachel
 *          Name ; sender:Kennung ; Symbol [; tasten rot rechts ok]
 *          > Name ; App-ID                        Quelle im HDMI-Fenster
 * App-ID "quellen" oeffnet das Fenster "Quelle waehlen". */
static void lies_kacheln(char *t) {
    n_kacheln = n_quellen = 0;
    for (char *z = strtok(t, "\n"); z; z = strtok(NULL, "\n")) {
        z = trimme(z);
        if (!strncmp(z, "\xef\xbb\xbf", 3)) z += 3;
        if (!*z || *z == '#') continue;
        bool q = *z == '>';
        if (q) z++;
        char *feld[4] = {z, "", "", ""};
        for (int i = 1; i < 4; i++) {
            char *s = strchr(feld[i - 1], ';');
            if (!s) break;
            *s = 0;
            feld[i] = s + 1;
        }
        char leer[4][1] = {{0}, {0}, {0}, {0}};
        for (int i = 0; i < 4; i++) feld[i] = *feld[i] ? trimme(feld[i]) : leer[i];
        bool sender = !q && !strncmp(feld[1], "sender:", 7);
        if (sender) feld[1] += 7;
        if (!*feld[0] || !id_ok(feld[1])) { logge("kacheln.txt: Zeile \"%s\" uebersprungen", feld[0]); continue; }
        if (q && n_quellen < MAX_QUELLEN) {
            Quelle *x = &quelle[n_quellen++];
            snprintf(x->name, sizeof x->name, "%s", feld[0]);
            snprintf(x->id, sizeof x->id, "%s", feld[1]);
        } else if (!q && n_kacheln < MAX_KACHELN) {
            Kachel *k = &kachel[n_kacheln++];
            memset(k, 0, sizeof *k);
            snprintf(k->name, sizeof k->name, "%s", feld[0]);
            snprintf(k->id, sizeof k->id, "%s", feld[1]);
            snprintf(k->symbol, sizeof k->symbol, "%s", feld[2]);
            k->bleibt = !strcmp(feld[3], "bleibt");
            if (sender) {
                snprintf(k->kanal, sizeof k->kanal, "%s", feld[1]);
                snprintf(k->id, sizeof k->id, "%s", LIVE_TV);
                k->bleibt = false;
                if (!strncmp(feld[3], "tasten ", 7)) lies_tasten(k, feld[3] + 7);
            }
            k->sym = 6;
            for (int i = 0; i < N_SYM; i++)
                if (!strcmp(feld[2], SYMBOLE[i])) k->sym = i;
        }
    }
}

static void lade_basis_kacheln(void) {
    int n;
    const char *ordner[] = {EIGENE, appordner};
    for (int i = 0; i < 2; i++) {
        char *t = (char *)lies(ordner[i], "kacheln.txt", &n);
        if (!t) continue;
        lies_kacheln(t);
        free(t);
        if (n_kacheln) return;
    }
    char not_[] = "Einstellungen;com.palm.app.settings;regler;bleibt\n";
    lies_kacheln(not_);
}

static void lade_kacheln(void) {
    int n=0;
    bool migriert=false;
    char *t=(char *)lies(prefs_ordner(),"launcher-design.txt",&n);
    if(!t && !getenv("MINILAUNCHER_DATEN")) {
        t=(char *)lies(PREFS_ALT,"launcher-design.txt",&n);
        migriert=t!=NULL;
    }
    if(t) {
        if(n>0 && n<=32768) {
            prefs_parse(t); lies_kacheln(t); free(t);
            if(n_kacheln) {
                if(migriert && !prefs_speichern())
                    logge("Altes Layout geladen; Migration nicht gespeichert: %s (%d)",strerror(errno),errno);
                return;
            }
            prefs_reset();
        } else free(t);
    }
    lade_basis_kacheln();
}

/* Apps, die beim Wechsel beendet werden duerfen: alle eigenen Kacheln und was in
 * schliessen.txt steht. Systemteile sind ausgenommen, egal was in den Dateien steht. */
enum { MAX_SCHLIESS = 64 };
static char schliess[MAX_SCHLIESS][96];
static int n_schliess;

static void darf_schliessen(const char *id) {
    static const char *NIE[] = {"com.webos.", "com.palm.", "com.lge.", "org.webosbrew.", "airplay", "quellen", APP_ID};
    if (!id_ok(id) || strlen(id) >= sizeof schliess[0] || n_schliess >= MAX_SCHLIESS) return;
    for (size_t i = 0; i < sizeof NIE / sizeof *NIE; i++) if (!strncmp(id, NIE[i], strlen(NIE[i]))) return;
    for (int i = 0; i < n_schliess; i++) if (!strcmp(schliess[i], id)) return;
    snprintf(schliess[n_schliess++], sizeof schliess[0], "%s", id);
}

static void lade_schliessen(void) {
    int n;
    n_schliess = 0;
    for (int i = 0; i < n_kacheln; i++) darf_schliessen(kachel[i].id);
    char *t = (char *)lies(EIGENE, "schliessen.txt", &n);
    if (!t) return;
    bool aus = false;
    for (char *z = strtok(t, "\n"); z; z = strtok(NULL, "\n")) {
        z = trimme(z);
        if (!strcmp(z, "aus")) aus = true;
        else if (*z && *z != '#') darf_schliessen(z);
    }
    free(t);
    if (aus) n_schliess = 0;
}

/* ------------------------------------------------------------ Messung */

static long aus_datei(const char *datei, const char *feld) { /* Wert in KiB, -1 = unbekannt */
    char z[200];
    long w = -1;
    size_t n = strlen(feld);
    FILE *f = fopen(datei, "r");
    if (!f) return -1;
    while (fgets(z, sizeof z, f))
        if (!strncmp(z, feld, n)) { w = (w < 0 ? 0 : w) + atol(z + n); if (strcmp(feld, "Pss:")) break; }
    fclose(f);
    return w;
}

static int seit_prozessstart(void) { /* ms seit dem Start durch den TV, -1 = unbekannt */
    char t[600];
    double auf = 0;
    unsigned long long beginn = 0;
    FILE *f = fopen("/proc/uptime", "r");
    if (!f) return -1;
    if (fscanf(f, "%lf", &auf) != 1) auf = 0;
    fclose(f);
    f = fopen("/proc/self/stat", "r");
    size_t n = f ? fread(t, 1, sizeof t - 1, f) : 0;
    if (f) fclose(f);
    t[n] = 0;
    char *p = strrchr(t, ')');
    for (int i = 2; p && i < 22; i++) { p = strchr(p + 1, ' '); }
    if (p) beginn = strtoull(p, NULL, 10);
    if (!beginn || auf <= 0) return -1;
    double ms = auf * 1000 - beginn * 1000.0 / (double)sysconf(_SC_CLK_TCK);
    return ms < 0 || ms > 600000 ? -1 : (int)ms;
}

/* Eine Zeile je Ereignis; die Datei bleibt unter 64 KB. */
static void miss(const char *ereignis, Uint32 nr, const char *app, int dauer) {
    char uhr[16];
    time_t t = time(NULL);
    struct tm z;
    localtime_r(&t, &z);
    strftime(uhr, sizeof uhr, "%H:%M:%S", &z);
    long rss = aus_datei("/proc/self/status", "VmRSS:"), hoch = aus_datei("/proc/self/status", "VmHWM:");
    long swap = aus_datei("/proc/self/status", "VmSwap:"), pss = aus_datei("/proc/self/smaps", "Pss:");
    long frei = aus_datei("/proc/meminfo", "MemAvailable:"), sfrei = aus_datei("/proc/meminfo", "SwapFree:");
    int cpu = (int)(clock() * 1000.0 / CLOCKS_PER_SEC);
    logge("%s: %d ms, PSS %ld, RSS %ld (hoechstens %ld), Swap %ld, TV frei %ld KiB, CPU %d ms", ereignis, dauer, pss, rss, hoch, swap, frei, cpu);
    FILE *f = protokoll("minilauncher-verlauf.csv", "a");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    if (ftell(f) > 64000) { fclose(f); f = protokoll("minilauncher-verlauf.csv", "w"); if (!f) return; }
    if (ftell(f) == 0) fprintf(f, "zeit;ereignis;vorgang;app;dauer_ms;pss_kib;rss_kib;rss_max_kib;swap_kib;tv_frei_kib;tv_swap_frei_kib;cpu_ms\n");
    fprintf(f, "%s;%s;%u;%s;%d;%ld;%ld;%ld;%ld;%ld;%ld;%d\n", uhr, ereignis, nr, app, dauer, pss, rss, hoch, swap, frei, sfrei, cpu);
    fclose(f);
}

/* ------------------------------------------------------------ Luna: Auftraege und Antworten */

typedef bool (*Rueckruf)(void *, void *, void *);
typedef struct { /* HContext aus LGs libhelpers; der Rueckruf bekommt genau diesen Zeiger zurueck */
    Rueckruf rueckruf;
    void *daten;
    void *unbekannt;
    int mehrfach, oeffentlich;
    unsigned long token;
} HContext;

enum { A_LEBEN, A_START, A_VORNE, A_PROBE, A_LAUFEND, A_SCHLIESSEN, A_HBBTV, A_VORN, A_KANAL, A_TASTE, A_HINWEIS };
enum { Q_DIREKT, Q_HOMEBREW, Q_HOMECHOOSER };
/* Jede Anfrage belegt einen eigenen Platz, bis ihre Antwort da ist. So kann eine
 * verspaetete Antwort nie einem anderen Vorgang zugeordnet werden. */
typedef struct { HContext c; int art, weg; Uint32 vorgang, seit, fertig; int offen; } Auftrag;
typedef struct { int art, weg; Uint32 vorgang, dauer; bool ok, hbbtv; Uint64 laufen; int juengste; char app[96], kanal[64], roh[400]; } Antwort;
enum { N_AUFTRAG = 64, N_ANTWORT = 32 };

static Auftrag auftrag[N_AUFTRAG];
static Antwort antwort[N_ANTWORT];
static int a_lesen, a_schreiben; /* Ringspeicher, geschuetzt durch a_sperre */
static SDL_mutex *a_sperre;
static int (*h_ruf)(const char *, const char *, HContext *);
static const char *(*h_text)(void *);

/* Ohne Leerzeichen und Rueckstriche, damit auch verschachtelte Antworten passen. */
static void glaette(const char *s, char *z, size_t n) {
    size_t i = 0;
    for (; s && *s && i + 1 < n; s++)
        if (*s != '\\' && *s != ' ' && *s != '\n' && *s != '\t') z[i++] = *s;
    z[i] = 0;
}

/* Laeuft in einem Thread der LG-Bibliothek: nur auswerten und ablegen. */
static bool rueckruf(void *h, void *m, void *ctx) {
    (void)h;
    char *a0 = (char *)auftrag, *p = ctx;
    if (!m || p < a0 || p >= a0 + sizeof auftrag || (size_t)(p - a0) % sizeof(Auftrag)) return true;
    Auftrag *a = ctx;
    char t[6000];
    Antwort r;
    memset(&r, 0, sizeof r);
    glaette(h_text(m), t, sizeof t);
    r.art = a->art;
    r.weg = a->weg;
    r.vorgang = a->vorgang;
    r.dauer = SDL_GetTicks() - a->seit;
    r.ok = strstr(t, "\"returnValue\":true") && !strstr(t, "\"returnValue\":false");
    char *id = strstr(t, "\"appId\":\"");
    if (id) {
        size_t n = strcspn(id + 9, "\"");
        if (n < sizeof r.app) memcpy(r.app, id + 9, n);
    }
    r.hbbtv = strstr(t, "\"id\":\"" HBBTV "\"") != NULL;
    char *ka = strstr(t, "\"channelId\":\"");
    if (ka) {
        size_t n = strcspn(ka + 13, "\"");
        if (n < sizeof r.kanal) memcpy(r.kanal, ka + 13, n);
    }
    if (a->art == A_LAUFEND) { /* Die Liste steht in Startreihenfolge, die juengste App zuletzt */
        char *spaet = NULL, such[110];
        r.juengste = -1;
        r.ok = r.ok && strstr(t, "\"running\":[");
        for (int i = 0; i < n_schliess; i++) {
            snprintf(such, sizeof such, "\"id\":\"%s\"", schliess[i]);
            char *s = strstr(t, such);
            if (!s) continue;
            r.laufen |= (Uint64)1 << i;
            if (s > spaet) { spaet = s; r.juengste = i; }
        }
    }
    snprintf(r.roh, sizeof r.roh, "%s", t);
    SDL_LockMutex(a_sperre);
    int naechste = (a_schreiben + 1) % N_ANTWORT;
    if (naechste != a_lesen) { antwort[a_schreiben] = r; a_schreiben = naechste; }
    SDL_UnlockMutex(a_sperre);
    if (a->art != A_LEBEN) {
        a->fertig = SDL_GetTicks() | 1;
        __atomic_store_n(&a->offen, 0, __ATOMIC_RELEASE);
    }
    return true;
}

static bool hole_antwort(Antwort *r) {
    if (!a_sperre) return false;
    SDL_LockMutex(a_sperre);
    bool da = a_lesen != a_schreiben;
    if (da) { *r = antwort[a_lesen]; a_lesen = (a_lesen + 1) % N_ANTWORT; }
    SDL_UnlockMutex(a_sperre);
    return da;
}

static bool sende(int art, int ueber, Uint32 nr, const char *uri, const char *payload) {
    if (!h_ruf || !h_text) return false;
    static int naechster;
    for (int i = 0; i < N_AUFTRAG; i++) {
        Auftrag *a = &auftrag[(naechster + i) % N_AUFTRAG];
        if (__atomic_load_n(&a->offen, __ATOMIC_ACQUIRE)) continue;
        /* 3 s Ruhe: LGs Bibliothek raeumt den Platz nach der Antwort noch auf. */
        if (a->fertig && SDL_GetTicks() - a->fertig < 3000) continue;
        naechster = (naechster + i + 1) % N_AUFTRAG;
        memset(&a->c, 0, sizeof a->c);
        a->c.rueckruf = rueckruf;
        a->c.mehrfach = art == A_LEBEN;
        a->c.oeffentlich = 1;
        a->art = art;
        a->weg = ueber;
        a->vorgang = nr;
        a->seit = SDL_GetTicks();
        a->fertig = 0;
        __atomic_store_n(&a->offen, 1, __ATOMIC_RELEASE);
        int r = h_ruf(uri, payload, &a->c);
        if (r) { logge("%s: nicht gesendet (%d)", uri, r); __atomic_store_n(&a->offen, 0, __ATOMIC_RELEASE); return false; }
        return true;
    }
    logge("Zu viele unbeantwortete Anfragen, %s wird nicht gesendet", uri);
    return false;
}

#define SAM "luna://com.webos.applicationManager/"
#define HOMEBREW "luna://org.webosbrew.hbchannel.service/exec"
#define SENDER "luna://com.webos.service.apiadapter/tv/"
#define NETZTASTE "luna://com.webos.service.networkinput/test/sendKeyCode"

static void luna_start(void) {
    a_sperre = SDL_CreateMutex();
    void *l = a_sperre ? dlopen("libhelpers.so.2", RTLD_NOW | RTLD_GLOBAL) : NULL;
    if (!l) { logge("libhelpers: %s", dlerror()); return; }
    *(void **)&h_ruf = dlsym(l, "HLunaServiceCall");
    *(void **)&h_text = dlsym(l, "HLunaServiceMessage");
    logge("libhelpers: %s", h_ruf && h_text ? "geladen" : "Funktionen fehlen");
    sende(A_LEBEN, Q_DIREKT, 0, SAM "registerNativeApp", "{\"id\":\"" APP_ID "\"}");
}

/* ------------------------------------------------------------ App-Start als Vorgang */

static struct {
    /* RAEUMT = alte Apps enden noch, ANFRAGE = TV hat noch nicht zugesagt, FOLGE = Sender ist da, Tasten folgen */
    enum { RUHE, RAEUMT, ANFRAGE, WARTET, FOLGE } stand;
    Uint32 nr, seit, frage_seit;
    Uint64 gebeten; /* Apps, die schon gebeten wurden, sich zu beenden */
    int ueber;
    char id[96], name[40];
    bool bleibt, hinweis, frage_offen, anderes_gesehen;
    char kanal[64];
    short tasten[8];
    int n_tasten, taste;          /* naechste Taste */
    Uint32 folge_seit, hbbtv_seit, taste_seit, warte;
    int geprueft;                 /* vor jeder Taste: 1 = Fernsehen ist vorne, 2 = auch der richtige Sender */
} v;
static int taste_weg;
static char gewollt[96]; /* zuletzt gewaehlte App, falls sie erst nach Fristende erscheint */
static Uint32 gewollt_seit;
static int vorne_weg; /* Q_DIREKT, nach Ablehnung Q_HOMEBREW, danach -1 */
static int raeum_weg; /* wie vorne_weg, fuer das Beenden alter Apps */
static Uint32 endet_seit[MAX_SCHLIESS]; /* wann eine App zuletzt gebeten wurde, sich zu beenden */
static Uint32 banner_bis;

static void lade_hintergrund(void);
static void menue_home(void);

static void banner(Uint32 ms, const char *f, ...) {
    char t[200];
    va_list a;
    va_start(a, f);
    vsnprintf(t, sizeof t, f, a);
    va_end(a);
    logge("Hinweis: %s", t);
    weg(&b_banner);
    b_banner = text(&s_text, t, 32, 0);
    banner_bis = (SDL_GetTicks() + ms) | 1;
    neu_zeichnen = true;
}

static void banner_weg(void) {
    if (!b_banner.t) return;
    weg(&b_banner);
    neu_zeichnen = true;
}

static bool ladebild(void) { return v.stand != RUHE && !v.bleibt; }

static void vorgang_ende(void) {
    v.stand = RUHE;
    v.frage_offen = false;
    weg(&b_laden);
    weg(&b_hinweis);
    lade_hintergrund();
    neu_zeichnen = true;
}

static void merke_gewollt(void) {
    if (v.bleibt) return;
    snprintf(gewollt, sizeof gewollt, "%s", v.id);
    gewollt_seit = SDL_GetTicks();
}

static void frage_laufende(Uint32 nr) {
    bool hb = raeum_weg == Q_HOMEBREW;
    v.frage_seit = SDL_GetTicks();
    v.frage_offen = sende(A_LAUFEND, raeum_weg, nr, hb ? HOMEBREW : SAM "running",
                          hb ? "{\"command\":\"luna-send -n 1 " SAM "running '{}'\"}" : "{}");
}

static void beende_app(int i, int ueber, Uint32 nr) {
    char p[320];
    bool hb = ueber == Q_HOMEBREW;
    if (hb) snprintf(p, sizeof p, "{\"command\":\"luna-send -n 1 " SAM "closeByAppId '{\\\"id\\\":\\\"%s\\\"}'\"}", schliess[i]);
    else snprintf(p, sizeof p, "{\"id\":\"%s\"}", schliess[i]);
    endet_seit[i] = SDL_GetTicks() | 1;
    logge("Beende %s%s", schliess[i], hb ? " ueber Homebrew Channel" : "");
    sende(A_SCHLIESSEN, ueber, nr, hb ? HOMEBREW : SAM "closeByAppId", p);
}

static void starte_jetzt(void) {
    char p[160];
    v.stand = ANFRAGE;
    v.frage_offen = false;
    v.frage_seit = SDL_GetTicks();
    if (*v.kanal) snprintf(p, sizeof p, "{\"channelId\":\"%s\"}", v.kanal); /* stellt um und holt das Fernsehbild nach vorne */
    else snprintf(p, sizeof p, "{\"id\":\"%s\"}", v.id);
    if (!sende(A_START, Q_DIREKT, v.nr, *v.kanal ? SENDER "openChannel" : SAM "launch", p)) {
        vorgang_ende();
        banner(7000, "%s lässt sich gerade nicht öffnen.", v.name);
    }
}

/* Nur die eigene Liste, nie die gewaehlte App. Scheitert etwas, startet die App trotzdem. */
static void raeume(const Antwort *r) {
    if (r->vorgang == 0) { /* Beim Oeffnen des Launchers: hoechstens die juengste App behalten */
        if (!r->ok) { if (raeum_weg == r->weg) raeum_weg = raeum_weg == Q_DIREKT ? Q_HOMEBREW : -1; return; }
        if (v.stand != RUHE) return; /* Es laeuft schon ein Start, der raeumt selbst auf */
        for (int i = 0; i < n_schliess; i++)
            if ((r->laufen >> i & 1) && i != r->juengste) beende_app(i, r->weg, 0);
        return;
    }
    if (r->vorgang != v.nr || v.stand != RAEUMT) return;
    v.frage_offen = false;
    if (!r->ok) {
        if (raeum_weg == r->weg) raeum_weg = raeum_weg == Q_DIREKT ? Q_HOMEBREW : -1;
        logge("Laufende Apps nicht abfragbar, weiter mit %s: %s", raeum_weg < 0 ? "nichts" : "Homebrew Channel", r->roh);
        if (raeum_weg < 0) starte_jetzt(); else frage_laufende(v.nr);
        return;
    }
    Uint64 rest = r->laufen;
    for (int i = 0; i < n_schliess; i++)
        if (!strcmp(schliess[i], v.id)) {
            /* Die gewaehlte App bleibt. Endet sie gerade vom Aufraeumen, erst das Ende abwarten. */
            if (!endet_seit[i] || SDL_GetTicks() - endet_seit[i] > RAEUM_MS) rest &= ~((Uint64)1 << i);
            else v.gebeten |= (Uint64)1 << i;
        }
    if (!rest) {
        if (v.gebeten) miss("geraeumt", v.nr, v.id, (int)(SDL_GetTicks() - v.seit));
        starte_jetzt();
        return;
    }
    for (int i = 0; i < n_schliess; i++)
        if ((rest >> i & 1) && !(v.gebeten >> i & 1)) { v.gebeten |= (Uint64)1 << i; beende_app(i, r->weg, v.nr); }
}

static void starte(const char *id, const char *name, bool bleibt, const Kachel *k) {
    char t[80];
    if (v.stand != RUHE) { if (v.bleibt) banner(4000, "%s wird noch geöffnet, bitte kurz warten.", v.name); return; }
    Uint32 nr = v.nr + 1;
    memset(&v, 0, sizeof v);
    v.nr = nr;
    snprintf(v.id, sizeof v.id, "%s", id);
    snprintf(v.name, sizeof v.name, "%s", name);
    v.bleibt = bleibt;
    if (k && *k->kanal) {
        snprintf(v.kanal, sizeof v.kanal, "%s", k->kanal);
        memcpy(v.tasten, k->tasten, sizeof v.tasten);
        v.n_tasten = k->n_tasten;
        v.warte = k->warte;
    }
    v.seit = v.frage_seit = SDL_GetTicks();
    v.stand = RAEUMT;
    v.ueber = Q_DIREKT;
    gewollt[0] = 0;
    banner_weg();
    logge("Vorgang %u: %s (%s)", nr, v.name, v.id);
    snprintf(t, sizeof t, "%s wird geöffnet", name);
    if (!bleibt) b_laden = text(&s_text, t, 60, 0);
    neu_zeichnen = true;
    if (!bleibt && n_schliess && raeum_weg >= 0) frage_laufende(nr);
    if (!v.frage_offen) starte_jetzt();
}

/* Zurueck oder Home waehrend des Wartens. Den Start selbst kann niemand sicher
 * zurueckholen, deshalb sagt der Hinweis das ehrlich dazu. */
static void abbrechen(bool mit_hinweis) {
    if (v.stand == RUHE) return;
    if (v.stand == FOLGE) { logge("Vorgang %u: Tastenfolge abgebrochen", v.nr); vorgang_ende(); return; }
    bool gestartet = v.stand != RAEUMT; /* vorher wurde noch nichts gestartet */
    logge("Vorgang %u: Warten abgebrochen nach %u ms", v.nr, SDL_GetTicks() - v.seit);
    if (gestartet) merke_gewollt();
    vorgang_ende();
    if (mit_hinweis) banner(6000, gestartet ? "Warten beendet. %s kann trotzdem noch aufgehen." : "%s wird nicht geöffnet.", v.name);
}

static void drueck(int code, int ueber) {
    char p[240];
    bool hb = ueber == Q_HOMEBREW;
    snprintf(p, sizeof p, hb ? "{\"command\":\"luna-send -n 1 " NETZTASTE " '{\\\"keyCode\\\":%d}'\"}" : "{\"keyCode\":%d}", code);
    logge("Taste %d wird gedrueckt%s", code, hb ? " (Homebrew Channel)" : "");
    sende(A_TASTE, ueber, v.nr, hb ? HOMEBREW : NETZTASTE, p);
}

static void app_ist_vorne(const char *app, Uint32 seit) {
    logge("Vorgang %u: %s ist vorne", v.nr, app);
    miss("app_vorne", v.nr, app, (int)(SDL_GetTicks() - seit));
    if (v.stand == WARTET && v.n_tasten) { /* Sender mit Tastenfolge: unsichtbar dableiben, bis sie fertig ist */
        char p[200];
        v.stand = FOLGE;
        v.folge_seit = v.taste_seit = v.frage_seit = SDL_GetTicks();
        v.frage_offen = false;
        snprintf(p, sizeof p, "{\"sourceId\":\"" APP_ID "\",\"message\":\"%s wird geöffnet\"}", v.name);
        sende(A_HINWEIS, Q_DIREKT, v.nr, "luna://com.webos.notification/createToast", p);
        return;
    }
    laeuft = false;
}

/* Wird laufend aufgerufen, solange die Tastenfolge laeuft. */
static void pruefe_folge(void) {
    Uint32 jetzt = SDL_GetTicks(), dauer = jetzt - v.folge_seit;
    if (dauer > FOLGE_MS) { logge("Vorgang %u: Tastenfolge dauert zu lange, Schluss", v.nr); laeuft = false; return; }
    if (v.frage_offen && jetzt - v.frage_seit > 5000) { v.frage_offen = false; if (v.geprueft == 1) v.geprueft = 2; }
    if (v.frage_offen) return;
    if (v.taste >= v.n_tasten) {
        if (jetzt - v.taste_seit > 1500) { miss("folge_fertig", v.nr, v.id, (int)(jetzt - v.seit)); laeuft = false; }
        return;
    }
    if (v.taste == 0) { /* erst wenn die Mini-App des Senders da ist */
        if (!v.hbbtv_seit && dauer < v.warte + SENDER_MEHR_MS) {
            if (jetzt - v.frage_seit > 700) {
                v.frage_seit = jetzt;
                v.frage_offen = sende(A_HBBTV, raeum_weg == Q_HOMEBREW ? Q_HOMEBREW : Q_DIREKT, v.nr, raeum_weg == Q_HOMEBREW ? HOMEBREW : SAM "running",
                                      raeum_weg == Q_HOMEBREW ? "{\"command\":\"luna-send -n 1 " SAM "running '{}'\"}" : "{}");
            }
            return;
        }
        if (dauer < v.warte || (v.hbbtv_seit && jetzt - v.hbbtv_seit < BEREIT_MS)) return;
    } else if (jetzt - v.taste_seit < (v.taste == 1 ? 4000u : 1000u)) return; /* nach der ersten Taste klappt erst das Menue auf */
    if (v.geprueft == 1 && v.taste == 0) { /* Umgeschaltet? Nur vor der ersten Taste noetig. */
        v.frage_seit = jetzt;
        v.frage_offen = sende(A_KANAL, Q_DIREKT, v.nr, SENDER "getCurrentChannel", "{}");
        if (v.frage_offen) return;
    }
    if (!v.geprueft) { /* Ist das Fernsehbild noch vorne? Sonst nichts druecken. */
        if (jetzt - v.frage_seit < 150) return;
        v.frage_seit = jetzt;
        v.frage_offen = sende(A_VORN, vorne_weg == Q_HOMEBREW ? Q_HOMEBREW : Q_DIREKT, v.nr, vorne_weg == Q_HOMEBREW ? HOMEBREW : SAM "getForegroundAppInfo",
                              vorne_weg == Q_HOMEBREW ? "{\"command\":\"luna-send -n 1 " SAM "getForegroundAppInfo '{}'\"}" : "{}");
        return;
    }
    v.geprueft = 0;
    v.taste_seit = jetzt;
    drueck(v.tasten[v.taste++], taste_weg);
}

static void frage_vorne(void) {
    const char *uri = SAM "getForegroundAppInfo", *p = "{}";
    if (vorne_weg < 0) return;
    if (vorne_weg == Q_HOMEBREW) {
        uri = HOMEBREW;
        p = "{\"command\":\"luna-send -n 1 " SAM "getForegroundAppInfo '{}'\"}";
    }
    v.frage_seit = SDL_GetTicks();
    v.frage_offen = sende(A_VORNE, vorne_weg, v.nr, uri, p);
}

static void verarbeite(const Antwort *r) {
    switch (r->art) {
    case A_LEBEN:
        logge("System: %s", r->roh);
        if (strstr(r->roh, "\"relaunch\"")) { /* Home-Taste, waehrend der Launcher schon laeuft */
            abbrechen(false);
            menue_home();
            schlaeft = panel_offen = false;
            wahl = 0;
            lade_hintergrund();
            SDL_RaiseWindow(fenster);
            neu_zeichnen = true;
        } else if (strstr(r->roh, "\"close\""))
            laeuft = false;
        return;
    case A_PROBE:
        logge("Probe %s: %s nach %u ms: %s", r->vorgang == 1 ? "Laufende Apps" : r->weg == Q_DIREKT ? "Vordergrund direkt" : r->weg == Q_HOMEBREW ? "Vordergrund Homebrew" : "Home Chooser",
              r->ok ? "JA" : "NEIN", r->dauer, r->roh);
        return;
    case A_START:
        if (r->vorgang != v.nr || v.stand != ANFRAGE || r->weg != v.ueber) {
            logge("Alte Antwort zu Vorgang %u (nach %u ms) zaehlt nicht", r->vorgang, r->dauer);
            return;
        }
        logge("Vorgang %u: %s nach %u ms", v.nr, r->ok ? "zugesagt" : "abgelehnt", r->dauer);
        if (r->ok) {
            if (v.bleibt) { miss("zugesagt", v.nr, v.id, (int)r->dauer); vorgang_ende(); return; }
            v.stand = WARTET;
            v.frage_seit = SDL_GetTicks() - 700; /* erste Nachfrage nach 300 ms */
            weg(&hintergrund);                   /* Platz fuer die App */
            return;
        }
        logge("Antwort: %s", r->roh);
        if (v.ueber == Q_DIREKT) { /* Nur bei klarer Ablehnung, nie bei Zeitablauf */
            char p[320];
            v.ueber = Q_HOMEBREW;
            if (*v.kanal) snprintf(p, sizeof p, "{\"command\":\"luna-send -n 1 " SENDER "openChannel '{\\\"channelId\\\":\\\"%s\\\"}'\"}", v.kanal);
            else snprintf(p, sizeof p, "{\"command\":\"luna-send -n 1 " SAM "launch '{\\\"id\\\":\\\"%s\\\"}'\"}", v.id);
            if (sende(A_START, Q_HOMEBREW, v.nr, HOMEBREW, p)) return;
        }
        vorgang_ende();
        banner(7000, "%s lässt sich nicht öffnen (%s).", v.name, v.id);
        return;
    case A_HINWEIS:
        if (!r->ok) logge("Hinweis am TV abgelehnt: %s", r->roh);
        return;
    case A_HBBTV:
        if (r->vorgang != v.nr || v.stand != FOLGE) return;
        v.frage_offen = false;
        if (r->ok && r->hbbtv && !v.hbbtv_seit) { v.hbbtv_seit = SDL_GetTicks() | 1; logge("Mini-App des Senders laeuft nach %u ms", v.hbbtv_seit - v.folge_seit); }
        return;
    case A_KANAL: /* Antwortet der TV darauf nicht, geht es ohne diese Pruefung weiter */
        if (r->vorgang != v.nr || v.stand != FOLGE) return;
        v.frage_offen = false;
        if (r->ok && *r->kanal && strcmp(r->kanal, v.kanal)) { logge("Anderer Sender (%s), druecke nichts mehr", r->kanal); laeuft = false; return; }
        v.geprueft = 2;
        return;
    case A_VORN:
        if (r->vorgang != v.nr || v.stand != FOLGE) return;
        v.frage_offen = false;
        if (!r->ok) { logge("Vordergrund nicht abfragbar, druecke nichts mehr"); laeuft = false; return; }
        if (strcmp(r->app, v.id)) { logge("%s ist nicht mehr vorne (%s), druecke nichts mehr", v.id, r->app); laeuft = false; return; }
        v.geprueft = 1;
        return;
    case A_TASTE:
        if (r->vorgang != v.nr || v.stand != FOLGE || r->ok) return;
        if (r->weg == Q_DIREKT && taste_weg == Q_DIREKT && v.taste > 0) { /* dieselbe Taste noch einmal auf dem Ersatzweg */
            taste_weg = Q_HOMEBREW;
            logge("Tasten direkt abgelehnt: %s", r->roh);
            v.taste_seit = SDL_GetTicks();
            drueck(v.tasten[v.taste - 1], taste_weg);
        } else { logge("Tasten nicht moeglich: %s", r->roh); laeuft = false; }
        return;
    case A_LAUFEND: raeume(r); return;
    case A_SCHLIESSEN:
        if (!r->ok) logge("Beenden abgelehnt (Weg %d): %s", r->weg, r->roh);
        if (!r->ok && r->weg == Q_DIREKT && raeum_weg == Q_DIREKT) { raeum_weg = Q_HOMEBREW; v.gebeten = 0; } /* noch einmal auf dem Ersatzweg */
        return;
    case A_VORNE:
        if (r->vorgang == v.nr && v.stand != RAEUMT && v.stand != FOLGE) v.frage_offen = false;
        if (!r->ok) {
            if (r->weg == vorne_weg) {
                vorne_weg = vorne_weg == Q_DIREKT ? Q_HOMEBREW : -1;
                logge("Vordergrund-Abfrage abgelehnt, weiter mit %s: %s", vorne_weg < 0 ? "nichts" : "Homebrew Channel", r->roh);
            }
            return;
        }
        if (r->vorgang != v.nr || !r->app[0]) return;
        if (v.stand == RAEUMT || v.stand == FOLGE) return;
        if (v.stand != RUHE && !v.bleibt) {
            if (strcmp(r->app, v.id)) v.anderes_gesehen = true;
            else if (v.stand == WARTET || v.anderes_gesehen) app_ist_vorne(r->app, v.seit);
        } else if (gewollt[0] && !strcmp(r->app, gewollt))
            app_ist_vorne(r->app, v.seit);
        return;
    }
}

static void pruefe_vorgang(void) {
    Uint32 jetzt = SDL_GetTicks(), dauer = jetzt - v.seit;
    if (gewollt[0] && jetzt - gewollt_seit > NACHLAUF_MS) gewollt[0] = 0;
    if (v.stand == FOLGE) { pruefe_folge(); return; }
    if (v.stand == RAEUMT) { /* kurz warten, bis die alten Apps weg sind, dann auf jeden Fall starten */
        if (dauer > RAEUM_MS) { logge("Vorgang %u: alte Apps nach %u ms nicht alle beendet, starte trotzdem", v.nr, dauer); starte_jetzt(); }
        else if (v.frage_offen && jetzt - v.frage_seit > 2000) { /* stumm: Ersatzweg, sonst ohne Aufraeumen */
            raeum_weg = raeum_weg == Q_DIREKT ? Q_HOMEBREW : -1;
            logge("Laufende Apps: keine Antwort, weiter mit %s", raeum_weg < 0 ? "nichts" : "Homebrew Channel");
            if (raeum_weg < 0) starte_jetzt(); else frage_laufende(v.nr);
        } else if (!v.frage_offen && jetzt - v.frage_seit > 300) frage_laufende(v.nr);
        return;
    }
    /* Nachfragen nur waehrend eines Vorgangs und immer nur eine gleichzeitig. */
    if (ladebild() || (v.stand == RUHE && gewollt[0])) {
        Uint32 takt = vorne_weg == Q_HOMEBREW || v.stand == RUHE ? 3000 : dauer < 15000 ? 1000 : 2000;
        if (v.frage_offen && jetzt - v.frage_seit > 15000) { /* keine Antwort ist auch eine Antwort */
            v.frage_offen = false;
            if (vorne_weg == Q_DIREKT) { vorne_weg = Q_HOMEBREW; logge("Vordergrund-Abfrage bleibt stumm, weiter mit Homebrew Channel"); }
        }
        if (!v.frage_offen && jetzt - v.frage_seit > takt) frage_vorne();
    }
    if (v.stand == RUHE) return;
    if (!v.hinweis && dauer > HINWEIS_MS) {
        v.hinweis = true;
        logge("Vorgang %u: dauert laenger als 10 s", v.nr);
        if (v.bleibt) banner(FRIST_MS - HINWEIS_MS, "%s braucht länger als sonst.", v.name);
        else b_hinweis = text(&s_text, "Das dauert länger als sonst. Zurück beendet das Warten.", 34, 0);
        neu_zeichnen = true;
    }
    if (dauer > FRIST_MS) {
        logge("Vorgang %u: keine Bestaetigung in 45 s", v.nr);
        miss("frist_abgelaufen", v.nr, v.id, (int)dauer);
        merke_gewollt();
        vorgang_ende();
        banner(12000, "%s hat sich nicht gemeldet. Du kannst es noch einmal versuchen.", v.name);
    }
}

/* ------------------------------------------------------------ Aufbau */

static void lade_hintergrund(void) {
    if (hintergrund.t || (prefs.hintergrund>=1 && prefs.hintergrund<=3)) return;
    if(prefs.hintergrund==7) {
        if(foto_slot<0)foto_slot=foto_exists(prefs.foto)?prefs.foto:foto_next(-1);
        for(int i=0;i<FOTO_MAX && foto_slot>=0;i++) {
            char name[32];foto_name(name,sizeof name,foto_slot);
            hintergrund=lade_bild(prefs_ordner(),name,1920,1080,true);
            if(hintergrund.t)break;
            int next=foto_next(foto_slot); if(next==foto_slot)break;foto_slot=next;
        }
        foto_bis=SDL_GetTicks()+1000u*(Uint32)wechsel_sekunden[prefs.wechsel];
    } else if(prefs.hintergrund==8) {
        hintergrund=lade_bild(appordner,"mond-hintergrund.jpg",1920,1080,true);
    } else if(prefs.hintergrund>=4) {
        char p[64];snprintf(p,sizeof p,"hintergrund-%d.jpg",prefs.hintergrund-3);
        hintergrund=lade_bild(EIGENE,p,1920,1080,true);
        if(!hintergrund.t){snprintf(p,sizeof p,"hintergrund-%d.png",prefs.hintergrund-3);hintergrund=lade_bild(EIGENE,p,1920,1080,true);}
    }
    if (!hintergrund.t) hintergrund = lade_bild(EIGENE, "hintergrund.jpg", 1920, 1080, true);
    if (!hintergrund.t) hintergrund = lade_bild(EIGENE, "hintergrund.png", 1920, 1080, true);
    if (!hintergrund.t) hintergrund = lade_bild(appordner, "hintergrund.jpg", 1920, 1080, true);
    if (hintergrund.t) SDL_SetTextureBlendMode(hintergrund.t, SDL_BLENDMODE_NONE);
}
static void foto_wechsel_tick(Uint32 now) {
    if(prefs.hintergrund!=7||prefs.wechsel==0)return;
    if((Sint32)(now-foto_bis)<0)return;
    foto_bis=now+1000u*(Uint32)wechsel_sekunden[prefs.wechsel];
    int next=foto_next(foto_slot);
    if(next<0||next==foto_slot)return;
    foto_slot=next;weg(&hintergrund);lade_hintergrund();neu_zeichnen=true;
}

static void uhrzeit(void) {
    static const char *TAG[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
    static const char *MONAT[] = {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli",
                                  "August", "September", "Oktober", "November", "Dezember"};
    static int tag = -1;
    time_t t = time(NULL);
    struct tm z;
    localtime_r(&t, &z);
    int m = z.tm_hour * 60 + z.tm_min;
    if (m == uhr_minute) return;
    char s[64];
    uhr_minute = m;
    snprintf(s, sizeof s, "%02d:%02d", z.tm_hour, z.tm_min);
    weg(&b_uhr);
    b_uhr = text(&s_uhr, s, 148, -4);
    if (z.tm_yday != tag) {
        tag = z.tm_yday;
        snprintf(s, sizeof s, "%s, %d. %s", TAG[z.tm_wday], z.tm_mday, MONAT[z.tm_mon]);
        weg(&b_datum);
        b_datum = text(&s_text, s, 34, 0);
    }
    neu_zeichnen = true;
}

enum { LUFT = 56, ECKE = 40, QECKE = 26, PANEL_W = 660, PANEL_PAD = 34, Q_H = 104, Q_LUECKE = 18 };

static int panel_h(void) { int z = (n_quellen + 1) / 2; return 2 * PANEL_PAD + 43 + 22 + z * Q_H + (z - 1) * Q_LUECKE; }

static void baue(void) {
    Farbe g1 = {1, 1, 1, .30f}, g2 = {1, 1, 1, .10f}, gr = {1, 1, 1, .42f}, w = {1, 1, 1, 1}, nix = {1, 1, 1, 0};
    Farbe p = {.031f, .141f, .184f, .93f}, pr = {1, 1, 1, .38f}, q = {1, 1, 1, .12f}, qr = {1, 1, 1, .30f};
    t_glas = form(260, 300, ECKE, LUFT, g1, g2, gr, .35f, 14, 26, .32f);
    t_hell = form(260, 300, ECKE, LUFT, akzent(), akzent(), w, 0, 22, 34, .5f);
    t_rahmen = form(260, 300, ECKE, 0, nix, nix, akzent(), 0, 0, 1, 0);
    t_panel = form(PANEL_W, 200, ECKE, 0, p, p, pr, 0, 0, 1, 0);
    t_qglas = form(120, Q_H, QECKE, 0, q, q, qr, 0, 0, 1, 0);
    t_qhell = form(120, Q_H, QECKE, 0, akzent(), akzent(), w, 0, 0, 1, 0);
    symbole = lade_symbole();
    b_ok = text(&s_text, "OK zum Öffnen", 26, 0);
    b_quellen = text(&s_text, "OK zeigt die Quellen", 26, 0);
    b_zurueck = text(&s_text, "Zurück schließt", 26, 0);
    b_titel = text(&s_fett, "Quelle wählen", 36, 0);
    b_hoch = text(&s_text, "Hoch: Mond  ·  Runter: Einstellungen", 27, 0);
    for (int i = 0; i < n_kacheln; i++) {
        Kachel *k = &kachel[i];
        k->klein = text(&s_fett, k->name, 27, 0);
        k->gross = text(&s_fett, k->name, 42, 0);
        if (*k->symbol && !strchr(k->symbol, '/')) {
            char n[60];
            snprintf(n, sizeof n, "%s.png", k->symbol);
            k->eigenes = lade_bild(EIGENE, n, SYM_MAX, SYM_MAX, false);
        }
        k->f = i == wahl;
    }
    for (int i = 0; i < n_quellen; i++) quelle[i].hell = text(&s_fett, quelle[i].name, 32, 0);
}

/* ------------------------------------------------------------ Mond */

/* Der Assistent: Auf "Hoch" geht der Mond auf, auf "Runter" oder "Zurueck" wieder unter.
 * Reihenfolge der Ebenen: Himmel und Berg (hintergrund.jpg), Mond, noch einmal der Berg (berg.png, nur
 * der Ausschnitt vor dem Mond), Text, Kacheln. Alle Bilder dafuer gibt es nur, solange der Mond da ist. */
enum { MOND_R = 100, SCHEIN_R = 330, BERG_X = 480, BERG_Y = 420, BERG_W = 960, BERG_H = 255, SEE_Y = 675, AUFGANG_MS = 2800, UNTERGANG_MS = 1300, MOND_PAUSE_MS = 60000 };
static Bild m_scheibe, m_schein, m_ring[3], m_berg, m_schatten, b_gruss, b_bald;
static bool mond_an, mond_animiert=true;
static float mond_t; /* 0 = untergegangen, 1 = oben */
static Uint32 mond_eingabe, mond_bild;
static int mond_bilder, mond_summe, mond_laengstes;

static Bild rund(int g, float ring) { /* ring < 0: weicher Schein, 0: Scheibe, sonst Ring dieser Breite */
    Uint32 *px = malloc((size_t)g * g * 4);
    Bild leer = {0};
    if (!px) return leer;
    float r = g / 2.f, innen = (r - ring - 3) * (r - ring - 3);
    for (int y = 0; y < g; y++)
        for (int x = 0; x < g; x++) {
            float fx = x + .5f - r, fy = y + .5f - r, q = fx * fx + fy * fy, a;
            if (q > r * r || (ring > 0 && q < innen)) { px[y * g + x] = 0xFFFFFF; continue; } /* weit weg vom Rand: nichts zu rechnen */
            if (!ring && q < (r - 3) * (r - 3)) { px[y * g + x] = 0xFFFFFFFF; continue; }
            float d = sqrtf(q);
            if (ring < 0) { d *= SCHEIN_R / r; a = d < 177 ? .62f - .42f * d / 177 : d < 317 ? .2f * (317 - d) / 140 : 0; }
            else { a = klemm(r - 1 - d + .5f); if (ring > 0) a *= 1 - klemm(r - 1 - ring - d + .5f); }
            px[y * g + x] = (Uint32)(klemm(a) * 255 + .5f) << 24 | 0xFFFFFF;
        }
    Bild b = textur(px, g, g);
    free(px);
    return b;
}
static void mond_frei(void) {
    weg(&m_scheibe); weg(&m_schein); weg(&m_berg); weg(&m_schatten); weg(&b_gruss); weg(&b_bald);
    for (int i = 0; i < 3; i++) weg(&m_ring[i]);
    mond_an = false;
    mond_t = 0;
}
static void mond_auf(void) {
    static const int R[] = {142, 188, 238}, B[] = {5, 4, 3};
    Uint32 t0 = SDL_GetTicks();
    if (!m_scheibe.t) {
        m_scheibe = rund(2 * MOND_R + 16, 0);
        m_schein = rund(160, -1);
        for (int i = 0; i < 3; i++) m_ring[i] = rund(2 * R[i], (float)B[i]);
        if (prefs.hintergrund==8 && hintergrund.t) m_berg = lade_bild(appordner, "mond-berg.png", 1280, 720, false);
        Uint32 px[64];
        for (int i = 0; i < 64; i++) { float p = i / 63.f, a = p < .45f ? p / .45f : (1 - p) / .55f; px[i] = (Uint32)(a * .62f * 255) << 24 | 0x061D26; }
        m_schatten = textur(px, 1, 64);
        time_t t = time(NULL);
        struct tm z;
        localtime_r(&t, &z);
        b_gruss = text(&s_fett, z.tm_hour < 5 || z.tm_hour > 22 ? "Gute Nacht" : z.tm_hour < 11 ? "Guten Morgen" : z.tm_hour < 18 ? "Guten Tag" : "Guten Abend", 54, 0);
        b_bald = text(&s_text, "Sprachassistent noch nicht verfügbar", 30, 0);
        logge("Mond geht auf, Bilder in %u ms erzeugt%s", SDL_GetTicks() - t0, m_berg.t ? ", Mondlandschaft" : ", aktueller Hintergrund");
    }
    mond_an = mond_animiert = true; /* auch nach einem Ruckler am Start noch einmal versuchen */
    mond_eingabe = SDL_GetTicks();
    mond_bilder = mond_summe = mond_laengstes = 0;
    neu_zeichnen = true;
}
static void mond_unter(void) {
    if (!mond_an) return;
    mond_an = false;
    neu_zeichnen = true;
    if (mond_bilder) logge("Mond: %d Bilder, im Mittel %d ms, laengstes %d ms", mond_bilder, mond_summe / mond_bilder, mond_laengstes);
    if(mond_t<=0)mond_frei();
}
static float mond_hoehe(void) { float r = 1 - klemm(mond_t); return 1 - r * r * r; } /* erst zuegig, oben langsam */
static void strich(int x, int y, int b, int h, float deck) { /* Mondlicht auf dem See */
    SDL_Rect z = {x - b / 2, y, b, h};
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(rend, 255, 230, 196, (Uint8)(klemm(deck) * 255));
    SDL_RenderFillRect(rend, &z);
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_NONE);
}
static void male_mond(void) {
    static const float TAKT[] = {.62f, .81f, 1.05f}, DECK[] = {.75f, .5f, .32f};
    float e = mond_hoehe(), zeit = SDL_GetTicks() % 1000000 / 1000.f, g = 1.08f - .08f * e;
    float oben = klemm((mond_t - .62f) / .3f); /* Ringe, Text und Mondlicht erst, wenn er oben ist */
    int x = (int)(960 - 90 * (1 - e) + .5f), y = (int)(628 - 328 * e + .5f), r = (int)(MOND_R * g * (MOND_R + 8) / MOND_R + .5f);
    float da = m_berg.t ? 1 : klemm(e * 2 - .5f); /* ohne Berg davor blendet er ein */
    float warm = klemm((e - .5f) / .46f); /* am Horizont orange, oben hell */
    warm = warm * warm * (3 - 2 * warm);
    SDL_Color mond = {255, (Uint8)(182 + 58 * warm), (Uint8)(128 + 86 * warm), 255}, schein = {255, 227, 189, 255}, ring = {255, 240, 214, 255};
    SDL_Rect nur = {0, 0, W, SEE_Y};
    SDL_RenderSetClipRect(rend, &nur);
    int s = (int)(SCHEIN_R * g * (mond_animiert ? 1 + .03f * sinf(zeit * 1.4f) : 1));
    male(m_schein, x - s, y - s, 2 * s, 2 * s, schein, (.55f + .45f * e) * da);
    for (int i = 0; i < 3; i++) {
        int q = (int)(m_ring[i].w / 2.f * (mond_animiert ? 1 + .09f * sinf(zeit * 3.1416f / TAKT[i] + i) : 1));
        male(m_ring[i], x - q, y - q, 2 * q, 2 * q, ring, DECK[i] * oben);
    }
    male(m_scheibe, x - r, y - r, 2 * r, 2 * r, mond, da);
    SDL_RenderSetClipRect(rend, NULL);
    male(m_berg, BERG_X, BERG_Y, BERG_W, BERG_H, WEISS, 1);
    if(m_berg.t) strich(960, 688, 230 + (int)(14 * sinf(zeit * 1.3f)), 4, .9f * oben);
    if(m_berg.t) strich(960, 699, 270 + (int)(18 * sinf(zeit * 1.0f + 1)), 4, .68f * oben);
    male(m_schatten, 0, 440, W, 290, WEISS, oben);
    schreibe(b_gruss, (W - b_gruss.w) / 2 + 2, 548, 64, 0, WEISS, oben);
    schreibe(b_bald, (W - b_bald.w) / 2 + 2, 616, 40, 0, WEISS, oben * .9f);
}

/* ------------------------------------------------------------ Zeichnen */

static SDL_Rect kachel_feld(int i) {
    float summe = 0, x = RAND, platz = W - 2 * RAND - LUECKE * (n_kacheln - 1);
    for (int j = 0; j < n_kacheln; j++) summe += 1;
    float eins = platz / summe;
    if (eins > 300) eins = 300;
    x += i * (eins + LUECKE);
    int h = (int)((prefs.groesse==0?236:prefs.groesse==2?330:292) + .5f), x0 = (int)(x + .5f), x1 = (int)(x + eins + .5f);
    SDL_Rect r = {x0, H - UNTEN - h, x1 - x0, h};
    return r;
}

static SDL_Rect quelle_feld(int i) {
    int b = (PANEL_W - 2 * PANEL_PAD - Q_LUECKE) / 2, oben = H - 436 - panel_h() + PANEL_PAD + 43 + 22;
    SDL_Rect r = {W - RAND - PANEL_W + PANEL_PAD + (i % 2) * (b + Q_LUECKE), oben + (i / 2) * (Q_H + Q_LUECKE), b, Q_H};
    return r;
}

static void male_symbol(const Kachel *k, int x, int y, int g, SDL_Color c, float deck) {
    if (k->eigenes.t) { male(k->eigenes, x, y, g, g, WEISS, deck); return; }
    if (!symbole.t) return;
    SDL_Rect q = {k->sym * SYM, 0, SYM, SYM}, z = {x, y, g, g};
    SDL_SetTextureColorMod(symbole.t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(symbole.t, (Uint8)(klemm(deck) * 255 + .5f));
    SDL_RenderCopy(rend, symbole.t, &q, &z);
}

#include "gestaltung.h"
static void menue_home(void) {mond_frei();menue_wechsel(MENUE_AUS);}

static void zeichne(void) {
    if(seite!=MENUE_AUS && v.stand==RUHE) {menue_zeichnen();return;}
    static const SDL_Color bg[]={{8,35,45,255},{10,14,24,255},{8,47,51,255},{30,32,36,255}};
    SDL_Color b=bg[prefs.hintergrund<=3?prefs.hintergrund:0];
    SDL_SetRenderDrawColor(rend,b.r,b.g,b.b,255);
    SDL_RenderClear(rend);
    if (ladebild()) {
        SDL_Color a = {255, 217, 176, 255};
        male_symbol(&kachel[wahl], (W - SYM) / 2, 408, SYM, a, 1);
        male(b_laden, (W - b_laden.w) / 2, 592, b_laden.w, b_laden.h, WEISS, 1);
        male(b_hinweis, (W - b_hinweis.w) / 2, 700, b_hinweis.w, b_hinweis.h, WEISS, 1);
        male(b_test, W - RAND - b_test.w, 72, b_test.w, b_test.h, WEISS, 1);
        SDL_RenderPresent(rend);
        return;
    }
    if (hintergrund.t) { /* Bild fuellt den Schirm, ueberstehende Raender werden beschnitten */
        SDL_Rect q = {0, 0, hintergrund.w, hintergrund.h};
        if (q.w * H > q.h * W) { q.w = q.h * W / H; q.x = (hintergrund.w - q.w) / 2; }
        else { q.h = q.w * H / W; q.y = (hintergrund.h - q.h) / 2; }
        SDL_RenderCopy(rend, hintergrund.t, &q, NULL);
    }
    if(mond_t>0)male_mond();
    else if(!b_banner.t&&!panel_offen&&!selbsttest)
        schreibe(b_hoch,(W-b_hoch.w)/2,604,40,0,WEISS,.85f);
    if(prefs.uhr) {
        schreibe(b_uhr, 96, 72, 148, 0, WEISS, 1);
        schreibe(b_datum, 96, 230, 44, 0, WEISS, 1);
    }
    if(!selbsttest) schreibe(b_gear,1465,70,88,355,WEISS,1);
    float hier=1-.45f*mond_hoehe();
    for (int i = 0; i < n_kacheln; i++) {
        Kachel *k = &kachel[i];
        SDL_Rect r = kachel_feld(i);
        bool offen = panel_offen && i == wahl;
        float f = k->f, hell = offen ? 0 : f;
        int pad=r.w/8;if(pad>26)pad=26;
        int sym=(int)((88.f+32.f*f)*r.h/292.f);
        if(sym>r.w-2*pad)sym=r.w-2*pad;
        if(sym>r.h*42/100)sym=r.h*42/100;
        int sx=r.x+pad,sy=r.y+pad,unten=r.y+r.h-pad;
        int title_h=r.h*17/100,hint_h=r.h*12/100,space=r.h/45;
        int txt_w=r.w-2*pad;
        if(prefs.stil){SDL_SetRenderDrawBlendMode(rend,SDL_BLENDMODE_BLEND);SDL_SetRenderDrawColor(rend,24,48,62,(Uint8)(255*hier));SDL_RenderFillRect(rend,&r);SDL_SetRenderDrawBlendMode(rend,SDL_BLENDMODE_NONE);}
        else male9(t_glas, LUFT, ECKE, r.x, r.y, r.w, r.h, hier*(1 - hell));
        male9(t_hell, LUFT, ECKE, r.x, r.y, r.w, r.h, hier*hell);
        if (offen) male9(t_rahmen, 0, ECKE, r.x, r.y, r.w, r.h, hier);
        SDL_Color vorn = offen ? WEISS : TINTE;
        male_symbol(k, sx, sy, sym, WEISS, hier*(1 - hell));
        if (!k->eigenes.t) male_symbol(k, sx, sy, sym, TINTE, hier*hell);
        else if (hell > 0) male_symbol(k, sx, sy, sym, WEISS, hier*hell);
        schreibe_passend(k->klein,r.x+pad,unten-title_h,txt_w,title_h,WEISS,hier*(1-f));
        schreibe_passend(k->gross,r.x+pad,unten-hint_h-space-title_h,txt_w,title_h,vorn,hier*f);
        bool q = !strcmp(k->id, "quellen");
        schreibe_passend(q?offen?b_zurueck:b_quellen:b_ok,r.x+pad,unten-hint_h,txt_w,hint_h,vorn,hier*f);
    }
    if (panel_offen) {
        int x = W - RAND - PANEL_W, y = H - 436 - panel_h();
        male9(t_panel, 0, ECKE, x, y, PANEL_W, panel_h(), 1);
        schreibe(b_titel, x + PANEL_PAD, y + PANEL_PAD, 43, 0, WEISS, 1);
        for (int i = 0; i < n_quellen; i++) {
            SDL_Rect r = quelle_feld(i);
            bool an = i == quelle_wahl;
            male9(an ? t_qhell : t_qglas, 0, QECKE, r.x, r.y, r.w, r.h, 1);
            schreibe(quelle[i].hell, r.x + 30, r.y, r.h, r.w - 60, an ? TINTE : WEISS, 1);
        }
    }
    if (b_banner.t) {
        int bw = b_banner.w + 72;
        if (bw > W - 2 * RAND) bw = W - 2 * RAND;
        male9(t_panel, 0, ECKE, RAND, 552, bw, 88, 1);
        schreibe(b_banner, RAND + 36, 552, 88, bw - 72, WEISS, 1);
    }
    male(b_test, W - RAND - b_test.w, 72, b_test.w, b_test.h, WEISS, 1);
    SDL_RenderPresent(rend);
}

/* ------------------------------------------------------------ Bedienung */

static void waehle(int i) {
    if (i < 0 || i >= n_kacheln || (i == wahl && !panel_offen)) return;
    wahl = i;
    panel_offen = false;
    neu_zeichnen = true;
}

static void oeffne(void) {
    if (panel_offen) { starte(quelle[quelle_wahl].id, quelle[quelle_wahl].name, false, NULL); return; }
    Kachel *k = &kachel[wahl];
    if (!strcmp(k->id, "quellen")) {
        if (n_quellen) { panel_offen = true; neu_zeichnen = true; }
    } else if(!strcmp(k->id,"com.palm.app.settings") && v.stand==RUHE) menue_oeffnen();
    else starte(k->id, k->name, k->bleibt, k);
}

static void schliesse_panel(void) { if (panel_offen) { panel_offen = false; neu_zeichnen = true; } }

static int letzte_taste, letztes_bild_ms;

/*
 * LGs SDL weicht vom Original ab: In Tastenmeldungen steht hinter windowID ein
 * zusaetzliches Feld (inputSource, siehe SDL_WEBOS_BROKEN_ABI in webosbrew/SDL-webOS).
 *   Original:  type, timestamp, windowID, state|repeat, scancode, sym
 *   LG:        type, timestamp, windowID, inputSource, state|repeat, scancode, sym
 * Der Aufbau wird an der Meldung selbst erkannt. Er ist eindeutig: Im Original
 * muesste dafuer scancode 1 oder 257 sein, beides sendet keine Fernbedienung.
 */
static int tastennummer(const SDL_Event *e) {
    static int gemeldet;
    Uint32 w[7];
    memcpy(w, e, sizeof w);
    bool lg = (w[4] & 0xFF) == SDL_PRESSED && (w[4] >> 8 & 0xFF) <= 1 && w[5] < SDL_NUM_SCANCODES;
    if (selbsttest && gemeldet++ < 12)
        logge("Meldung %s: %x %x %x %x", lg ? "LG" : "Original", w[3], w[4], w[5], w[6]);
    return (int)(lg ? w[5] : w[4]);
}

static void testzeile(void) {
    static int t = -1, b = -1;
    if (!selbsttest || (t == letzte_taste && b == letztes_bild_ms)) return;
    char s[80];
    t = letzte_taste;
    b = letztes_bild_ms;
    snprintf(s, sizeof s, "Test %s   Taste %d   Bild %d ms", VERSION, t, b);
    weg(&b_test);
    b_test = text(&s_text, s, 28, 0);
}

static void taste(int sc) {
    static Uint32 letztes_ok;
    if (sc == 484 || sc == 485) return; /* Zeiger ein- oder ausgeblendet, keine echte Taste */
    bool ok = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SELECT;
    bool zurueck = sc == 482 /* webOS Zurueck */ || sc == SDL_SCANCODE_AC_BACK || sc == SDL_SCANCODE_ESCAPE;
    if (selbsttest) { letzte_taste = sc; logge("Taste %d", sc); neu_zeichnen = true; }
    if (ok) { /* Gehaltene oder doppelt gesendete OK-Taste zaehlt nur einmal */
        Uint32 jetzt = SDL_GetTicks();
        bool zu_schnell = letztes_ok && jetzt - letztes_ok < OK_SPERRE_MS;
        letztes_ok = jetzt | 1;
        if (zu_schnell) return;
    }
    if (ladebild()) { if (zurueck) abbrechen(true); return; }
    banner_weg();
    if(seite!=MENUE_AUS){if(v.stand==RUHE)menue_taste(sc);return;}
    int dx = sc == SDL_SCANCODE_RIGHT ? 1 : sc == SDL_SCANCODE_LEFT ? -1 : 0;
    int dy = sc == SDL_SCANCODE_DOWN ? 1 : sc == SDL_SCANCODE_UP ? -1 : 0;
    if(mond_an||mond_t>0) {
        if(mond_an){mond_eingabe=SDL_GetTicks();if(zurueck||dy>0||dx)mond_unter();}
        return;
    }
    if (ok) oeffne();
    else if (zurueck) schliesse_panel();
    else if (panel_offen && (dx || dy)) {
        int n = quelle_wahl + dx + 2 * dy;
        if (dx && (n < 0 || n / 2 != quelle_wahl / 2)) return;
        if (dy > 0 && n >= n_quellen) schliesse_panel();
        else if (n >= 0 && n < n_quellen) { quelle_wahl = n; neu_zeichnen = true; }
    } else if (dx)
        waehle((wahl + dx + n_kacheln) % n_kacheln);
    else if(dy<0 && v.stand==RUHE && !selbsttest)mond_auf();
    else if(dy>0 && v.stand==RUHE)menue_oeffnen();
}

static bool drin(SDL_Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

static bool zeiger(int x, int y) { /* Zeiger der Magic Remote; true = auf etwas Anklickbarem */
    if(seite!=MENUE_AUS)return menue_zeiger(x,y,false);
    if(gear_treffer(x,y)&&!selbsttest&&v.stand==RUHE)return true;
    if (panel_offen)
        for (int i = 0; i < n_quellen; i++)
            if (drin(quelle_feld(i), x, y)) {
                if (quelle_wahl != i) { quelle_wahl = i; neu_zeichnen = true; }
                return true;
            }
    for (int i = 0; i < n_kacheln; i++)
        if (drin(kachel_feld(i), x, y)) {
            if (!(panel_offen && i == wahl)) waehle(i);
            return !panel_offen;
        }
    return false;
}

/* Verdeckt: grosses Bild freigeben und nicht zeichnen, aber weiterlaufen. */
static void schlafe(void) {
    if (schlaeft) return;
    schlaeft = true;
    menue_home();
    weg(&hintergrund);
    logge("Im Hintergrund: Bild freigegeben, Launcher bleibt");
}

static void wache(void) {
    if (schlaeft) {
        schlaeft = false;
        if (!ladebild()) lade_hintergrund();
        logge("Wieder sichtbar");
    }
    neu_zeichnen = true;
}

static void proben(void) { /* nur im Testbetrieb: Welche Abfragen erlaubt der TV? */
    sende(A_PROBE, Q_DIREKT, 0, SAM "getForegroundAppInfo", "{}");
    sende(A_PROBE, Q_HOMECHOOSER, 0, "luna://org.webosbrew.homechooser.service/getInfo", "{}");
    sende(A_PROBE, Q_DIREKT, 1, SAM "running", "{}");
    sende(A_PROBE, Q_HOMEBREW, 0, HOMEBREW, "{\"command\":\"luna-send -n 1 " SAM "getForegroundAppInfo '{}'\"}");
}

int main(int argc, char **argv) {
    setenv("EGL_PLATFORM", "wayland", 0);
    setenv("XDG_RUNTIME_DIR", "/tmp/xdg", 0);
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 0); /* Deutschland, Sommerzeit automatisch */
    finde_appordner(argv[0]);
    selbsttest = argc > 1 && strstr(argv[1], "selbsttest");

    SDL_version sv;
    SDL_GetVersion(&sv);
    logge("Mini-Launcher %s%s, SDL %d.%d.%d", VERSION, selbsttest ? " (Testbetrieb)" : "", sv.major, sv.minor, sv.patch);
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_BACK", "true"); /* Zurueck-Taste selbst behandeln */
    SDL_SetHint("SDL_HINT_WEBOS_REGISTER_APP", "false");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    if (SDL_Init(SDL_INIT_VIDEO)) { logge("SDL: %s", SDL_GetError()); return 1; }
    fenster = SDL_CreateWindow(APP_ID, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, SDL_WINDOW_FULLSCREEN);
    if (!fenster) { logge("Fenster: %s", SDL_GetError()); return 1; }
    rend = SDL_CreateRenderer(fenster, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!rend) { logge("Grafikchip: %s, weiche auf Software aus", SDL_GetError()); rend = SDL_CreateRenderer(fenster, -1, SDL_RENDERER_SOFTWARE); }
    if (!rend) { logge("Grafik: %s", SDL_GetError()); return 1; }
    SDL_RendererInfo ri;
    int bw, bh;
    SDL_GetRendererOutputSize(rend, &bw, &bh);
    if (!SDL_GetRendererInfo(rend, &ri))
        logge("Grafik: %s ueber %s, %dx%d, %s", ri.name, SDL_GetCurrentVideoDriver(), bw, bh, ri.flags & SDL_RENDERER_ACCELERATED ? "beschleunigt" : "SOFTWARE");
    if (bw != W || bh != H) SDL_RenderSetLogicalSize(rend, W, H);

    if (!lade_schrift(&s_uhr, "uhr.ttf") || !lade_schrift(&s_text, "text.ttf") || !lade_schrift(&s_fett, "fett.ttf")) return 1;
    if(!prefs_probe())logge("App-Daten nicht beschreibbar: %s (%d)",strerror(errno),errno);
    lade_kacheln();
    lade_schliessen();
    uhrzeit();
    baue();
    b_gear=text(&s_fett,"Einstellungen",35,0);
    lade_hintergrund();
    logge("%d Kacheln, %d Quellen, Hintergrund %dx%d, Symbole %s", n_kacheln, n_quellen, hintergrund.w, hintergrund.h, symbole.t ? "da" : "FEHLEN");
    testzeile();
    zeichne();
    neu_zeichnen = false;
    int erstes_bild = seit_prozessstart();
    logge("Erstes Bild nach %d ms", erstes_bild);
    luna_start(); /* erst nach dem ersten Bild, damit es nicht darauf warten muss */

    Uint32 beginn = SDL_GetTicks(), letzte = beginn, eingabe = beginn, weg_seit = 0, verdeckt_seit = 0;
    int langsam = 0;
    bool gemessen = false, animiert = true;
    while (laeuft) {
        SDL_Event e;
        bool ereignisse = false;
        while (SDL_PollEvent(&e)) {
            ereignisse = true;
            bool bedient = e.type == SDL_KEYDOWN || e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL;
            if (bedient) { /* Wer Tasten bekommt, ist sichtbar, egal was vorher gemeldet wurde */
                eingabe = SDL_GetTicks();
                weg_seit = verdeckt_seit = 0;
                if (schlaeft) wache();
            }
            switch (e.type) {
            case SDL_QUIT: laeuft = false; break;
            case SDL_KEYDOWN: taste(tastennummer(&e)); break;
            case SDL_MOUSEMOTION: if (!ladebild()&&!mond_an&&mond_t<=0) zeiger(e.motion.x, e.motion.y); break;
            case SDL_MOUSEBUTTONDOWN:
                if (selbsttest) logge("Klick %d,%d", e.button.x, e.button.y);
                if (!ladebild() && e.button.button == SDL_BUTTON_LEFT) {
                    banner_weg();
                    if(mond_an||mond_t>0)mond_unter();
                    else if(seite!=MENUE_AUS) {if(v.stand==RUHE)menue_zeiger(e.button.x,e.button.y,true);}
                    else if(gear_treffer(e.button.x,e.button.y)&&!selbsttest&&v.stand==RUHE)menue_oeffnen();
                    else if (zeiger(e.button.x, e.button.y)) oeffne(); else schliesse_panel();
                }
                break;
            case SDL_MOUSEWHEEL: if(!ladebild() && !mond_an && mond_t<=0 && e.wheel.y) {
                if(seite!=MENUE_AUS) {if(v.stand==RUHE)menue_taste(e.wheel.y<0?SDL_SCANCODE_DOWN:SDL_SCANCODE_UP);}
                else waehle((wahl + (e.wheel.y < 0 ? 1 : -1) + n_kacheln) % n_kacheln);
                } break;
            case SDL_WINDOWEVENT: /* Fokusverlust beendet nie, er spart nur Arbeit */
                switch (e.window.event) {
                case SDL_WINDOWEVENT_FOCUS_LOST: if (!weg_seit) weg_seit = SDL_GetTicks() | 1; break;
                case SDL_WINDOWEVENT_HIDDEN:
                case SDL_WINDOWEVENT_MINIMIZED: if (!verdeckt_seit) verdeckt_seit = SDL_GetTicks() | 1; break;
                case SDL_WINDOWEVENT_FOCUS_GAINED:
                case SDL_WINDOWEVENT_SHOWN:
                case SDL_WINDOWEVENT_RESTORED: weg_seit = verdeckt_seit = 0; wache(); break;
                case SDL_WINDOWEVENT_EXPOSED: wache(); break;
                }
                if (selbsttest) logge("Fensterereignis %d", e.window.event);
                break;
            }
        }
        Antwort r;
        while (hole_antwort(&r)) verarbeite(&r);
        pruefe_vorgang();

        Uint32 jetzt = SDL_GetTicks();
        if (v.stand == RUHE && ((verdeckt_seit && jetzt - verdeckt_seit > 3000) || (weg_seit && jetzt - weg_seit > 10000))) schlafe();
        if(seite==MENUE_UPLOAD && !schlaeft && v.stand==RUHE) {
            int got=photo_tick(jetzt);
            if(got>0) {
                prefs.hintergrund=7; if(foto_slot>=0)prefs.foto=foto_slot;
                bool ok=prefs_speichern();
                snprintf(status_text,sizeof status_text,"%d Bild(er) übertragen · %d/%d in der Galerie%s",
                  photo_neu,photo_total,FOTO_MAX,ok?"":" · Einstellung nur für diese Sitzung");
                menue_bauen();
            }else if(got<0)feedback(foto_error);
        }
        if(seite==MENUE_AUS && !schlaeft && v.stand==RUHE && !mond_an && mond_t<=0)foto_wechsel_tick(jetzt);
        if (banner_bis && (Sint32)(jetzt - banner_bis) > 0) { banner_bis = 0; banner_weg(); }
        if (!gemessen && jetzt - beginn > 1500) {
            gemessen = true;
            miss("gestartet", 0, "-", erstes_bild);
            if (selbsttest) proben();
            if (n_schliess > 1) sende(A_LAUFEND, Q_DIREKT, 0, SAM "running", "{}");
        }

        bool bewegt = false;
        if (!schlaeft) {
            uhrzeit();
            testzeile();
            float schritt = animiert && prefs.anim && seite==MENUE_AUS ? (jetzt - letzte) / ANIM_MS : 1;
            if (animiert && prefs.anim && seite==MENUE_AUS && schritt > .25f) schritt = .25f;
            for (int i = 0; i < n_kacheln; i++) {
                float ziel = i == wahl;
                if (kachel[i].f != ziel) {
                    float d = ziel - kachel[i].f;
                    kachel[i].f = fabsf(d) <= schritt ? ziel : kachel[i].f + (d > 0 ? schritt : -schritt);
                    bewegt = true;
                }
            }
        }
        if(!schlaeft && seite==MENUE_AUS && v.stand==RUHE && (mond_an||mond_t>0)) {
            float ziel=mond_an?1.f:0.f;
            float d=mond_animiert?(jetzt-letzte)/(float)(mond_an?AUFGANG_MS:UNTERGANG_MS):1.f;
            if(mond_animiert && d>.04f)d=.04f;
            if(mond_t!=ziel){mond_t=mond_an?klemm(mond_t+d):klemm(mond_t-d);bewegt=true;}
            else if(mond_animiert && jetzt-mond_bild>=40)bewegt=true;
            if(mond_an && jetzt-mond_eingabe>MOND_PAUSE_MS)mond_unter();
            if(!mond_an && mond_t<=0){mond_frei();neu_zeichnen=true;}
        }
        letzte = jetzt;
        if (laeuft && !schlaeft && (bewegt || neu_zeichnen)) {
            neu_zeichnen = false;
            zeichne();
            letztes_bild_ms = (int)(SDL_GetTicks() - jetzt);
            /* Schafft der Grafikchip keine fluessige Bewegung, springt die Auswahl sofort. */
            if(mond_an){mond_bild=jetzt;mond_bilder++;mond_summe+=letztes_bild_ms;if(letztes_bild_ms>mond_laengstes)mond_laengstes=letztes_bild_ms;}
            langsam = bewegt && letztes_bild_ms > 45 ? langsam + 1 : 0;
            if(mond_animiert && (mond_an||mond_t>0) && langsam>=3){mond_animiert=false;neu_zeichnen=true;logge("Mond: Animation reduziert");}
            if (animiert && langsam >= 3) { animiert = false; logge("Bilder dauern %d ms, Animation aus", letztes_bild_ms); }
        } else if (!ereignisse)
            SDL_Delay(schlaeft ? 100 : ladebild() || jetzt - eingabe > 3000 ? 40 : 12);
    }
    photo_stop();
    mond_frei();
    menue_frei();
    miss("beendet", v.nr, "-", (int)(SDL_GetTicks() - beginn));
    SDL_DestroyRenderer(rend);
    SDL_DestroyWindow(fenster);
    SDL_Quit();
    return 0;
}
