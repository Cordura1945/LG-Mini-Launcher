/* Sprachbefehle abholen. Dieselbe Datei steckt im Mini-Launcher und in Mini-IPTV.
 *
 * Nur solange die App offen und vorne ist, haelt ein einzelner Thread eine Verbindung zur eigenen Bruecke bei
 * Cloudflare und wartet dort auf den naechsten Befehl. Es laeuft nichts im Hintergrund, und am TV ist kein Port offen.
 * Ohne /media/internal/minilauncher/mond.txt passiert gar nichts. Adresse und Schluessel stehen nie im Protokoll.
 *
 * Voraussetzungen: SDL, logge(), und VERSION vor dem Einbinden. */
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned nr; char art[16], wert[900], frage[400]; } Befehl;
enum { FUNK_AUS, FUNK_SUCHT, FUNK_DA, FUNK_FEHLER };

static struct {
    char url[300], kopf[80], ca[600], info[700], wer[12], antwort[1200];
    SDL_Thread *faden;
    SDL_mutex *mu;
    SDL_cond *wecker;
    volatile int ende, an, fertig; /* mit __atomic gelesen und geschrieben */
    int stand;                     /* unter mu */
    Befehl b[4];                   /* unter mu: Ring der geholten Befehle */
    int lesen, schreiben;
    unsigned offen;                /* Befehl, auf dessen Antwort der Faden wartet */
    bool da;                       /* antwort gueltig */
    void *curl, *liste;
    void *(*neu)(void), *(*anhang)(void *, const char *);
    int (*setze)(void *, int, ...), (*los)(void *), (*frag)(void *, int, ...);
} funk;

typedef struct { char t[2400]; size_t n; } Funkpuffer;
static size_t funk_schreib(char *d, size_t a, size_t b, void *u) {
    Funkpuffer *p = u;
    size_t n = a * b, k = sizeof p->t - 1 - p->n < n ? sizeof p->t - 1 - p->n : n;
    memcpy(p->t + p->n, d, k);
    p->n += k;
    p->t[p->n] = 0;
    return n;
}
static int funk_weiter(void *u, double a, double b, double c, double d) {
    (void)a; (void)b; (void)c; (void)d;
    return __atomic_load_n(&funk.ende, __ATOMIC_ACQUIRE) || (u && !__atomic_load_n(&funk.an, __ATOMIC_ACQUIRE));
}
/* Liefert den Status (200, 204 ...) oder -Fehlernummer von curl */
static long funk_post(const char *weg, const char *inhalt, Funkpuffer *aus, long frist, bool abbrechbar) {
    char url[420];
    long status = 0;
    snprintf(url, sizeof url, "%s%s", funk.url, weg);
    aus->n = 0;
    aus->t[0] = 0;
    void *c = funk.curl; /* bleibt offen, damit die Verbindung nicht jedes Mal neu ausgehandelt wird */
    funk.setze(c, 10002, url);
    funk.setze(c, 10015, inhalt);
    funk.setze(c, 60, (long)strlen(inhalt));
    funk.setze(c, 20011, funk_schreib);
    funk.setze(c, 10001, aus);
    funk.setze(c, 20056, funk_weiter);
    funk.setze(c, 10057, abbrechbar ? (void *)&funk : NULL);
    funk.setze(c, 13, frist);
    int r = funk.los(c);
    if (r) return -r;
    funk.frag(c, 0x200002, &status);
    return status;
}
static void funk_stand(int s) { SDL_LockMutex(funk.mu); funk.stand = s; SDL_UnlockMutex(funk.mu); }
static void funk_schlaf(Uint32 ms) { /* endet frueher, wenn sich etwas aendert */
    SDL_LockMutex(funk.mu);
    if (!__atomic_load_n(&funk.ende, __ATOMIC_ACQUIRE)) SDL_CondWaitTimeout(funk.wecker, funk.mu, ms);
    SDL_UnlockMutex(funk.mu);
}
static void funk_nimm(char *t) { /* "nr art\nwert\nfrage\n" */
    Befehl b = {0};
    char *wert = strchr(t, '\n'), *frage = wert ? strchr(wert + 1, '\n') : NULL, *e;
    if (!frage || sscanf(t, "%u %15[a-z]", &b.nr, b.art) != 2 || !b.nr) { logge("Mond: unlesbarer Befehl"); return; }
    *frage++ = 0;
    if ((e = strchr(frage, '\n'))) *e = 0;
    snprintf(b.wert, sizeof b.wert, "%s", wert + 1);
    snprintf(b.frage, sizeof b.frage, "%s", frage);
    bool mit = strcmp(b.art, "hallo") && strcmp(b.art, "denkt") && strcmp(b.art, "zeige");
    logge("Mond: Befehl %s", b.art);
    Funkpuffer *p = malloc(sizeof *p);
    SDL_LockMutex(funk.mu);
    int n = (funk.schreiben + 1) % 4;
    if (n != funk.lesen) { funk.b[funk.schreiben] = b; funk.schreiben = n; }
    funk.offen = mit ? b.nr : 0;
    funk.da = false;
    Uint32 bis = SDL_GetTicks() + 4500;
    char a[1200] = "";
    while (mit && !funk.da && !__atomic_load_n(&funk.ende, __ATOMIC_ACQUIRE)) {
        Sint32 rest = (Sint32)(bis - SDL_GetTicks());
        if (rest <= 0) break;
        SDL_CondWaitTimeout(funk.wecker, funk.mu, (Uint32)rest);
    }
    if (funk.da) snprintf(a, sizeof a, "%s", funk.antwort);
    funk.offen = 0;
    SDL_UnlockMutex(funk.mu);
    if (*a && p) { char weg[60]; snprintf(weg, sizeof weg, "/antwort?nr=%u", b.nr); funk_post(weg, a, p, 8, false); }
    free(p);
}
static int funk_lauf(void *u) {
    (void)u;
    Funkpuffer *p = malloc(sizeof *p);
    Uint32 pause = 0;
    while (p && !__atomic_load_n(&funk.ende, __ATOMIC_ACQUIRE)) {
        if (!__atomic_load_n(&funk.an, __ATOMIC_ACQUIRE)) { funk_schlaf(1000); continue; }
        char inhalt[800];
        snprintf(inhalt, sizeof inhalt, "wer=%s\n%s", funk.wer, funk.info);
        Uint32 t = SDL_GetTicks();
        long s = funk_post("/tv", inhalt, p, 40, true);
        if (s == 200 || s == 204) {
            if (pause || funk.stand != FUNK_DA) logge("Mond: verbunden");
            pause = 0;
            funk_stand(FUNK_DA);
            if (s == 200) funk_nimm(p->t);
            else if (SDL_GetTicks() - t < 2000) funk_schlaf(2000); /* sollte lange warten; nie im Kreis rennen */
            continue;
        }
        if (s == -42) continue; /* selbst abgebrochen */
        pause = s == 401 || s == 403 ? 300000 : pause ? (pause * 2 > 60000 ? 60000 : pause * 2) : 3000;
        if (funk.stand != FUNK_FEHLER) logge("Mond: keine Verbindung (%s %ld)", s < 0 ? "curl" : "Status", s < 0 ? -s : s);
        funk_stand(FUNK_FEHLER);
        funk_schlaf(pause);
    }
    free(p);
    __atomic_store_n(&funk.fertig, 1, __ATOMIC_RELEASE);
    return 0;
}

/* Im Haupt-Thread. info: weitere Zeilen fuer die Bruecke, zum Beispiel "app=Netflix\n" */
static bool funk_start(const char *wer, const char *ca, const char *info) {
    const char *datei = getenv("MOND_DATEI");
    FILE *f = fopen(datei ? datei : "/media/internal/minilauncher/mond.txt", "r");
    char z[400], key[40] = "";
    if (!f) return false;
    while (fgets(z, sizeof z, f)) {
        z[strcspn(z, "\r\n")] = 0;
        if (!strncmp(z, "adresse=", 8)) snprintf(funk.url, sizeof funk.url, "%.290s", z + 8);
        if (!strncmp(z, "schluessel=", 11)) snprintf(key, sizeof key, "%.32s", z + 11);
    }
    fclose(f);
    if ((strncmp(funk.url, "https://", 8) && !datei) || strlen(key) != 32 || strspn(key, "0123456789abcdef") != 32) { logge("Mond: mond.txt ist unvollstaendig"); return false; }
    static const char *NAMEN[] = {"libcurl.so.5", "libcurl.so.4", "libcurl.so"};
    void *l = NULL;
    for (int i = 0; i < 3 && !l; i++) l = dlopen(NAMEN[i], RTLD_NOW);
    if (!l) { logge("Mond: curl fehlt"); return false; }
    int (*global)(long);
    *(void **)&global = dlsym(l, "curl_global_init");
    *(void **)&funk.neu = dlsym(l, "curl_easy_init");
    *(void **)&funk.setze = dlsym(l, "curl_easy_setopt");
    *(void **)&funk.los = dlsym(l, "curl_easy_perform");
    *(void **)&funk.frag = dlsym(l, "curl_easy_getinfo");
    *(void **)&funk.anhang = dlsym(l, "curl_slist_append");
    if (!global || !funk.neu || !funk.setze || !funk.los || !funk.frag || !funk.anhang || global(3) || !(funk.curl = funk.neu())) { logge("Mond: curl unbrauchbar"); return false; }
    snprintf(funk.kopf, sizeof funk.kopf, "Authorization: Bearer %s", key);
    snprintf(funk.ca, sizeof funk.ca, "%s", ca);
    snprintf(funk.info, sizeof funk.info, "%s", info);
    snprintf(funk.wer, sizeof funk.wer, "%s", wer);
    funk.liste = funk.anhang(funk.anhang(funk.anhang(NULL, funk.kopf), "Content-Type: text/plain"), "Expect:");
    funk.setze(funk.curl, 10023, funk.liste);
    funk.setze(funk.curl, 10065, funk.ca);      /* eigene Zertifikate, der Vorrat des TVs ist alt */
    funk.setze(funk.curl, 10018, "Mond/" VERSION);
    funk.setze(funk.curl, 43, 0L);
    funk.setze(funk.curl, 78, 10L);
    funk.setze(funk.curl, 99, 1L);
    funk.setze(funk.curl, 52, 0L);              /* keinen Umleitungen folgen */
    if (!datei) funk.setze(funk.curl, 181, 2L); /* nur https */
    funk.mu = SDL_CreateMutex();
    funk.wecker = SDL_CreateCond();
    if (!funk.mu || !funk.wecker) return false;
    funk.stand = FUNK_SUCHT;
    funk.an = 1;
    funk.faden = SDL_CreateThread(funk_lauf, "mond", NULL);
    return funk.faden != NULL;
}
static void funk_an(bool an) {
    if (!funk.faden || __atomic_load_n(&funk.an, __ATOMIC_ACQUIRE) == an) return;
    __atomic_store_n(&funk.an, an, __ATOMIC_RELEASE);
    SDL_LockMutex(funk.mu);
    SDL_CondBroadcast(funk.wecker);
    SDL_UnlockMutex(funk.mu);
}
static bool funk_befehl(Befehl *b) {
    if (!funk.faden) return false;
    SDL_LockMutex(funk.mu);
    bool da = funk.lesen != funk.schreiben;
    if (da) { *b = funk.b[funk.lesen]; funk.lesen = (funk.lesen + 1) % 4; }
    SDL_UnlockMutex(funk.mu);
    return da;
}
/* Alexa liest das vor. nr 0 (Befehl kam beim Start mit) wird still verschluckt. */
static void funk_antworte(unsigned nr, const char *t) {
    if (!funk.faden || !nr) return;
    SDL_LockMutex(funk.mu);
    if (funk.offen == nr) { snprintf(funk.antwort, sizeof funk.antwort, "%s", t); funk.da = true; SDL_CondBroadcast(funk.wecker); }
    SDL_UnlockMutex(funk.mu);
}
__attribute__((unused)) static int funk_lage(void) {
    if (!funk.faden) return FUNK_AUS;
    SDL_LockMutex(funk.mu);
    int s = funk.stand;
    SDL_UnlockMutex(funk.mu);
    return s;
}
/* true = Faden ist zu Ende. Haengt er in einer Namensaufloesung, wartet niemand darauf. */
static bool funk_ende(void) {
    if (!funk.faden) return true;
    __atomic_store_n(&funk.ende, 1, __ATOMIC_RELEASE);
    SDL_LockMutex(funk.mu);
    SDL_CondBroadcast(funk.wecker);
    SDL_UnlockMutex(funk.mu);
    for (int i = 0; i < 100 && !__atomic_load_n(&funk.fertig, __ATOMIC_ACQUIRE); i++) SDL_Delay(15);
    if (!funk.fertig) return false;
    SDL_WaitThread(funk.faden, NULL);
    funk.faden = NULL;
    return true;
}
