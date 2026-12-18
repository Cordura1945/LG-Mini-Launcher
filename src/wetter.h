/* Weather: optional, one short HTTPS request every 30 minutes at most while
   visible; validated cache in private app data. No provider key, no daemon. */
typedef struct { double lat,lon,temp; int code; time_t stamp; char ort[80]; } Wetter;
static Wetter wetter, wetter_job, wetter_result;
static SDL_Thread *wetter_thread;
static int wetter_done,wetter_abort,wetter_ok;
static Uint32 wetter_next;
static Bild b_wetter, b_wetter_ort, b_wetter_quelle;
static bool wetter_aktiv,wetter_frisch;
static void *wetter_lib;
static int (*wetter_global)(long);
static void *(*wetter_init)(void);
static int (*wetter_set)(void*,int,...),(*wetter_perform)(void*),(*wetter_info)(void*,int,...);
static void (*wetter_cleanup)(void*);
static char wetter_ca[600];

static bool privat_schreiben(const char *name,const void *data,size_t n){
    if(!prefs_bereit())return false;
    char to[700],tmp[700];if(snprintf(to,sizeof to,"%s/%s",prefs_ordner(),name)>=(int)sizeof to||
      snprintf(tmp,sizeof tmp,"%s/.companion-XXXXXX",prefs_ordner())>=(int)sizeof tmp)return false;
    int fd=mkstemp(tmp);if(fd<0)return false;FILE *f=fdopen(fd,"wb");bool ok=false;
    if(f){ok=fwrite(data,1,n,f)==n&&fflush(f)==0&&fsync(fd)==0;if(fclose(f))ok=false;}else close(fd);
    if(ok&&rename(tmp,to)!=0)ok=false;if(!ok)unlink(tmp);return ok;
}
static bool wetter_valid(const Wetter *w){
    return isfinite(w->lat)&&isfinite(w->lon)&&w->lat>=-90&&w->lat<=90&&w->lon>=-180&&w->lon<=180&&*w->ort;
}
static bool wetter_save(const Wetter *w) {
    char t[240];int n=snprintf(t,sizeof t,"%.5f %.5f %.1f %d %lld\n%s\n",w->lat,w->lon,w->temp,w->code,(long long)w->stamp,w->ort);
    return n>0&&(size_t)n<sizeof t&&privat_schreiben("companion-wetter.txt",t,(size_t)n);
}
static const char *wetter_text(int c){
    if(c==0)return "Klar";if(c<=2)return "Leicht bewölkt";if(c==3)return "Bewölkt";
    if(c==45||c==48)return "Nebel";if(c>=51&&c<=57)return "Niesel";
    if(c>=61&&c<=67)return "Regen";if((c>=71&&c<=77)||c==85||c==86)return "Schnee";
    if(c>=80&&c<=82)return "Schauer";if(c>=95)return "Gewitter";return "Wetter";
}
static bool wetter_fresh(void){time_t now=time(NULL);return wetter.stamp>0&&now>=wetter.stamp&&now-wetter.stamp<7200;}
static void wetter_bilder(void){
    wetter_frisch=wetter_fresh();
    weg(&b_wetter);weg(&b_wetter_ort);weg(&b_wetter_quelle);
    if(wetter_aktiv){
        char t[120];
        if(wetter_frisch)
            snprintf(t,sizeof t,"%.0f°  ·  %s",wetter.temp,wetter_text(wetter.code));
        else snprintf(t,sizeof t,"Wetter derzeit nicht verfügbar");
        b_wetter=text(&s_fett,t,48,0);b_wetter_ort=text(&s_text,wetter.ort,32,0);b_wetter_quelle=text(&s_text,"Open-Meteo",22,0);
    }
    neu_zeichnen=true;
}
static void wetter_laden(void){
    int n=0;char *t=(char*)lies(prefs_ordner(),"companion-wetter.txt",&n);
    if(!t)return;
    Wetter w={0};long long stamp=0;
    if(n<240&&sscanf(t,"%lf %lf %lf %d %lld\n%79[^\n]",&w.lat,&w.lon,&w.temp,&w.code,&stamp,w.ort)==6&&wetter_valid(&w)&&isfinite(w.temp)&&w.temp>=-100&&w.temp<=70&&w.code>=0&&w.code<=99&&stamp>=0){
        w.stamp=(time_t)stamp;wetter=w;wetter_aktiv=true;
    }
    free(t);wetter_bilder();
}
typedef struct {char s[4096];size_t n;} WetterBuf;
static size_t wetter_write(char *p,size_t a,size_t b,void *ctx){
    WetterBuf *w=ctx;size_t n=a*b;if(n>sizeof w->s-1-w->n)return 0;
    memcpy(w->s+w->n,p,n);w->n+=n;w->s[w->n]=0;return n;
}
static int wetter_progress(void *x,double a,double b,double c,double d){
    (void)x;(void)a;(void)b;(void)c;(void)d;return __atomic_load_n(&wetter_abort,__ATOMIC_ACQUIRE);
}
static bool wetter_number(const char *p,const char *key,double *v){
    const char *end=strchr(p,'}'),*q=strstr(p,key);if(!end||!q||q>=end)return false;
    q=strchr(q,':');if(!q||q>=end)return false;
    char *e;*v=strtod(q+1,&e);return e>q+1&&e<=end&&isfinite(*v);
}
static bool wetter_decode(const char *s,Wetter *w){
    const char *p=strstr(s,"\"current\"");double c;
    if(!p||!(p=strchr(p,'{'))||!wetter_number(p,"\"temperature_2m\"",&w->temp)||!wetter_number(p,"\"weather_code\"",&c)||
       w->temp< -100||w->temp>70||c<0||c>99||c!=(int)c)return false;
    w->code=(int)c;w->stamp=time(NULL);return true;
}
static int wetter_fetch(void *unused){
    (void)unused;Wetter w=wetter_job;WetterBuf b={0};char url[350];long http=0;
    snprintf(url,sizeof url,"https://api.open-meteo.com/v1/forecast?latitude=%.5f&longitude=%.5f&current=temperature_2m,weather_code&forecast_days=1",w.lat,w.lon);
    void *h=wetter_init();
    if(h){
        /* curl numeric ABI, same dynamic library pattern as funk.h. TLS verification remains enabled. */
        wetter_set(h,10002,url);wetter_set(h,10065,wetter_ca);wetter_set(h,64,1L);wetter_set(h,81,2L);
        wetter_set(h,13,9L);wetter_set(h,78,4L);wetter_set(h,99,1L);
        wetter_set(h,20011,wetter_write);wetter_set(h,10001,&b);wetter_set(h,43,0L);
        wetter_set(h,20056,wetter_progress);wetter_set(h,10057,NULL);
        if(!wetter_perform(h)&&!wetter_info(h,0x200002,&http)&&http==200&&wetter_decode(b.s,&w)){wetter_result=w;wetter_ok=1;}
        wetter_cleanup(h);
    }
    __atomic_store_n(&wetter_done,1,__ATOMIC_RELEASE);return 0;
}
static bool wetter_curl(void){
    if(wetter_init)return true;
    static const char *names[]={"libcurl.so.5","libcurl.so.4","libcurl.so"};
    for(int i=0;i<3&&!wetter_lib;i++)wetter_lib=dlopen(names[i],RTLD_NOW);
    if(!wetter_lib)return false;
    *(void**)&wetter_global=dlsym(wetter_lib,"curl_global_init");*(void**)&wetter_init=dlsym(wetter_lib,"curl_easy_init");
    *(void**)&wetter_set=dlsym(wetter_lib,"curl_easy_setopt");*(void**)&wetter_perform=dlsym(wetter_lib,"curl_easy_perform");
    *(void**)&wetter_info=dlsym(wetter_lib,"curl_easy_getinfo");*(void**)&wetter_cleanup=dlsym(wetter_lib,"curl_easy_cleanup");
    if(!wetter_global||!wetter_init||!wetter_set||!wetter_perform||!wetter_info||!wetter_cleanup||wetter_global(3)){wetter_init=NULL;return false;}
    snprintf(wetter_ca,sizeof wetter_ca,"%s/mond-ca.pem",appordner);return true;
}
static bool wetter_config(double lat,double lon,const char *ort){
    Wetter w={.lat=lat,.lon=lon};
    if(!lib_name(w.ort,sizeof w.ort,ort)||!wetter_valid(&w)||!wetter_save(&w))return false;
    wetter=w;wetter_aktiv=true;wetter_next=0;wetter_bilder();return true;
}
static bool wetter_off(void){
    char path[700];snprintf(path,sizeof path,"%s/companion-wetter.txt",prefs_ordner());
    if(unlink(path)&&errno!=ENOENT)return false;
    wetter_aktiv=false;memset(&wetter,0,sizeof wetter);wetter_bilder();return true;
}
static void wetter_tick(Uint32 now,bool visible){
    if(wetter_aktiv&&wetter_frisch!=wetter_fresh())wetter_bilder();
    if(wetter_thread){
        if(!__atomic_load_n(&wetter_done,__ATOMIC_ACQUIRE))return;
        SDL_WaitThread(wetter_thread,NULL);wetter_thread=NULL;
        if(wetter_aktiv&&wetter_ok&&wetter_result.lat==wetter.lat&&wetter_result.lon==wetter.lon&&
           !strcmp(wetter_result.ort,wetter.ort)){wetter=wetter_result;wetter_save(&wetter);wetter_bilder();}
        return;
    }
    if(!visible||!wetter_aktiv||(wetter_next&&(Sint32)(now-wetter_next)<0))return;
    time_t t=time(NULL);if(wetter.stamp>0&&t>=wetter.stamp&&t-wetter.stamp<1800){
        wetter_next=now+1000u*(Uint32)(1800-(t-wetter.stamp));return;
    }
    wetter_next=now+1800000u;
    if(!wetter_curl())return;
    wetter_job=wetter;wetter_ok=0;__atomic_store_n(&wetter_done,0,__ATOMIC_RELEASE);__atomic_store_n(&wetter_abort,0,__ATOMIC_RELEASE);
    wetter_thread=SDL_CreateThread(wetter_fetch,"wetter",NULL);
}
static void wetter_ende(void){
    __atomic_store_n(&wetter_abort,1,__ATOMIC_RELEASE);
    if(wetter_thread&&__atomic_load_n(&wetter_done,__ATOMIC_ACQUIRE)){SDL_WaitThread(wetter_thread,NULL);wetter_thread=NULL;}
}
static void wetter_malen(void){
    if(!wetter_aktiv||mond_t>0)return;
    int x=1145, y=82; /* quiet top-right region, below the gear hit target */
    if(zeiger_da())y=170;
    if(bild_tag){schreibe(b_wetter,x+2,y+2,57,680,TINTE,.55f);schreibe(b_wetter_ort,x+2,y+62,42,680,TINTE,.55f);}
    schreibe(b_wetter,x,y,57,680,WEISS,1);
    schreibe(b_wetter_ort,x,y+60,42,680,WEISS,1);
    schreibe(b_wetter_quelle,x,y+105,28,680,WEISS,.8f);
}
