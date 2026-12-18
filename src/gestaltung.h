/*
 * Native Einstellungsoberfläche - wird aus main.c eingebunden.
 * Kein Hintergrunddienst, keine Änderung an Kernel, Swap oder LG-Prozessen.
 */
enum { MENUE_X=250, MENUE_W=1420, ZEILE_Y=216, ZEILE_H=82, MENUE_MAX=9 };
enum Seite { MENUE_AUS, MENUE_START, MENUE_KACHELN, MENUE_DETAIL, MENUE_ICON,
             MENUE_HINZU, MENUE_DARSTELLUNG, MENUE_TOOLS, MENUE_RESET, MENUE_UPLOAD, MENUE_FOTO_RESET, MENUE_BIBLIOTHEK, MENUE_COMPANION };
static enum Seite seite;
static bool companion_start(Uint32 now);
static int menue_wahl, menue_scroll, menue_n, edit_kachel;
static Bild menue_titel, menue_hilfe, menue_status, b_gear, upload_url, upload_text;
static struct { char label[144]; Bild b; } menue[49];
static char status_text[160];
static int icon_anzahl;
static char icon_liste[48][40];

static const char *HINTERGRUENDE[] = {"Tag & Nacht / eigenes Bild", "Einfarbig Nacht", "Einfarbig Petrol",
                                    "Einfarbig Anthrazit", "Eigenes Bild 1", "Eigenes Bild 2", "Eigenes Bild 3", "Foto-Galerie"};
static const char *FARBEN[] = {"Sand", "Eisblau", "Salbei", "Flieder", "Weiß"};
static const char *GROESSEN[] = {"Kompakt", "Normal", "Groß"};
static const struct {const char *name,*id,*symbol; bool bleibt;} katalog[] = {
    {"Luna IPTV","tv.miniiptv.app","luna49-luna",false}, {"Netflix","netflix","luna49-netflix",false},
    {"YouTube","youtube.leanback.v4","luna49-youtube",false}, {"Prime Video","amazon","luna49-prime",false},
    {"HDMI","quellen","luna49-hdmi",false}, {"Apps","bibliothek","luna50-apps",false}, {"LG-Einstellungen","com.palm.app.settings","luna49-settings",true},
    {"Live-TV","com.webos.app.livetv","tv",false},
    {"LG Store","com.webos.app.discovery","app",false}, {"Homebrew","org.webosbrew.hbchannel","welt",false}
};

/* Nur beim Öffnen: lokale PNG-Namen sammeln; keine App-/Dienst-Abfragen. */
static void icons_laden(void) {
    icon_anzahl=0;
    for(int i=0;i<N_SYM;i++) snprintf(icon_liste[icon_anzahl++],40,"%s",SYMBOLE[i]);
    DIR *d=opendir(EIGENE);
    if(!d) return;
    struct dirent *e;
    while(icon_anzahl<48 && (e=readdir(d))) {
        size_t n=strlen(e->d_name);
        if(n<5 || n-4>=40 || strcmp(e->d_name+n-4,".png")) continue;
        char s[40]; memcpy(s,e->d_name,n-4); s[n-4]=0;
        if(!id_ok(s) || !strncmp(s,"hintergrund",11)) continue;
        bool doub=false;
        for(int i=0;i<icon_anzahl;i++) if(!strcmp(s,icon_liste[i])) doub=true;
        if(!doub) snprintf(icon_liste[icon_anzahl++],40,"%s",s);
    }
    closedir(d);
}

static void kachel_bilder_frei(void) {
    for(int i=0;i<n_kacheln;i++) {
        weg(&kachel[i].klein); weg(&kachel[i].gross); weg(&kachel[i].eigenes);
    }
    for(int i=0;i<n_quellen;i++) { weg(&quelle[i].hell); weg(&quelle[i].dunkel); }
}

static void kachel_bilder(void) {
    for(int i=0;i<n_kacheln;i++) {
        Kachel *k=&kachel[i];
        k->klein=text(&s_fett,k->name,27,0);
        k->gross=text(&s_fett,k->name,42,0);
        k->sym=6;
        for(int j=0;j<N_SYM;j++) if(!strcmp(k->symbol,SYMBOLE[j])) k->sym=j;
        kachel_bild_laden(k);
        k->f=i==wahl;
    }
    for(int i=0;i<n_quellen;i++) quelle[i].hell=text(&s_fett,quelle[i].name,32,0);
}

static void farbe_erneuern(void) {
    weg(&t_hell); weg(&t_rahmen); weg(&t_qhell);
    Farbe w={1,1,1,1},nix={1,1,1,0};
    Farbe a=akzent();
    t_hell=form(260,300,ECKE,LUFT,a,a,w,0,22,34,.5f);
    t_rahmen=form(260,300,ECKE,0,nix,nix,a,0,0,1,0);
    t_qhell=form(120,Q_H,QECKE,0,a,a,w,0,0,1,0);
}

static void menue_frei(void) {
    for(int i=0;i<menue_n;i++) weg(&menue[i].b);
    weg(&menue_titel); weg(&menue_hilfe); weg(&menue_status);weg(&upload_url);weg(&upload_text);
    menue_n=0;
}
static void menue_zeile(const char *fmt,...) {
    if(menue_n >= (int)(sizeof menue/sizeof *menue)) return;
    va_list a; va_start(a,fmt);
    vsnprintf(menue[menue_n].label,sizeof menue[menue_n].label,fmt,a);
    va_end(a);
    menue[menue_n].b=text(&s_text,menue[menue_n].label,33,0);
    menue_n++;
}
static void menue_sichtbar(void) {
    if(menue_n==0) { menue_wahl=menue_scroll=0; return; }
    if(menue_wahl<0) menue_wahl=0;
    if(menue_wahl>=menue_n) menue_wahl=menue_n-1;
    if(menue_wahl<menue_scroll) menue_scroll=menue_wahl;
    if(menue_wahl>=menue_scroll+MENUE_MAX) menue_scroll=menue_wahl-MENUE_MAX+1;
    if(menue_scroll>menue_n-MENUE_MAX) menue_scroll=menue_n-MENUE_MAX;
    if(menue_scroll<0) menue_scroll=0;
}
static long proc_wert(const char *path,const char *key) {
    FILE *f=fopen(path,"r");
    if(!f) return -1;
    char z[180]; long v=-1;
    while(fgets(z,sizeof z,f)) {
        if(!strncmp(z,key,strlen(key)) && sscanf(z+strlen(key),"%ld",&v)==1) break;
    }
    fclose(f); return v;
}
static void stat_zeile(const char *name,long kib) {
    if(kib>=0) menue_zeile("%s: %.1f MiB",name,kib/1024.0);
    else menue_zeile("%s: nicht verfügbar",name);
}
/* V50 App-Bibliothek: nur beim Öffnen, keine Dienste, keine Netzwerkabfragen.
 * App-Metadaten aus installierten App-Verzeichnissen; nur sichtbare startbare Apps. */
enum { LIB_MAX=120, LIB_COLS=4, LIB_ROWS=3, LIB_PAGE=12, LIB_X=96, LIB_Y=180, LIB_W=411, LIB_H=224, LIB_GAP=28 };
enum { LIB_NORMAL, LIB_SETTINGS, LIB_EDIT };
typedef struct { char id[96], name[40]; int kind; } LibApp;
static LibApp lib_apps[LIB_MAX];
static int lib_n, lib_sel, lib_page=-1;
static bool lib_edit;
static Kachel lib_visual[LIB_PAGE];
static Bild lib_title, lib_help, lib_status, lib_page_text, lib_pin;
static void menue_wechsel(enum Seite s);
static void menue_oeffnen(void);

static void lib_clear_page(void) {
    for(int i=0;i<LIB_PAGE;i++) {
        weg(&lib_visual[i].klein); weg(&lib_visual[i].eigenes); memset(&lib_visual[i],0,sizeof lib_visual[i]);
    }
    lib_page=-1;
}
static void lib_free(void) {
    lib_clear_page(); weg(&lib_title);weg(&lib_help);weg(&lib_status);weg(&lib_page_text);weg(&lib_pin);
    lib_n=lib_sel=0;lib_edit=false;
}
static void lib_feedback(const char *s) {
    weg(&lib_status); lib_status=text(&s_text,s,27,0); neu_zeichnen=true;
}
static bool lib_known(const char *id) {
    for(int i=0;i<lib_n;i++)if(!strcmp(lib_apps[i].id,id))return true;
    return false;
}
static bool lib_name(char *dst,size_t cap,const char *src) {
    size_t i=0;
    for(const unsigned char *p=(const unsigned char *)src;*p && i+1<cap;) {
        unsigned char c=*p; int n=c<128?1:(c>=0xc2&&c<=0xdf?2:(c>=0xe0&&c<=0xef?3:(c>=0xf0&&c<=0xf4?4:0)));
        if(!n) {p++;continue;}
        bool valid=true;for(int j=1;j<n;j++){if(!p[j]||(p[j]&0xc0)!=0x80){valid=false;break;}}
        if(!valid){p++;continue;} if(i+(size_t)n>=cap)break;
        if(n==1&&(c<32||c==127||c==';'||c=='#'||c=='>')){dst[i++]=' ';p++;continue;}
        memcpy(dst+i,p,(size_t)n);i+=(size_t)n;p+=n;
    }
    dst[i]=0;char *q=trimme(dst);if(q!=dst)memmove(dst,q,strlen(q)+1);return *dst!=0;
}
static void lib_add(const char *id,const char *name,int kind) {
    if(lib_n>=LIB_MAX||!id_ok(id)||strlen(id)>=sizeof lib_apps[0].id||lib_known(id))return;
    LibApp a={0}; if(!lib_name(a.name,sizeof a.name,name))return;
    snprintf(a.id,sizeof a.id,"%s",id);a.kind=kind;lib_apps[lib_n++]=a;
}
/* Extract a string/boolean from appinfo.json. Explicitly ignore hidden apps and
 * malformed manifests. No execution of appinfo contents. */
static const char *lib_field(const char *raw,const char *key) {
    char field[80];snprintf(field,sizeof field,"\"%s\"",key);
    const char *p=strstr(raw,field);
    if(!p)return NULL;
    p+=strlen(field);while(*p&&isspace((unsigned char)*p))p++;
    if(*p++!=':')return NULL;while(*p&&isspace((unsigned char)*p))p++;
    return p;
}
static bool lib_str(const char *raw,const char *key,char *out,size_t cap) {
    const char *p=lib_field(raw,key);if(!p||*p++!='"')return false;
    size_t i=0;
    while(*p&&*p!='"') {
        unsigned char c=(unsigned char)*p++;
        if(c=='\\') {
            c=(unsigned char)*p++; if(!c)return false;
            if(c=='u'){for(int j=0;j<4;j++)if(!isxdigit((unsigned char)p[j]))return false;p+=4;c='?';}
            else if(c!='/'&&c!='"'&&c!='\\')c=' ';
        }
        if(i+1<cap)out[i++]=(char)c;
    }
    out[i]=0;return *p=='"'&&i>0;
}
static bool lib_system_ok(const char *id) {
    static const char *ids[]={"com.webos.app.browser","com.webos.app.photovideo","com.webos.app.music",
        "com.webos.app.gallery","com.webos.app.discovery","com.webos.app.screenshare","com.webos.app.livetv"};
    for(size_t i=0;i<sizeof ids/sizeof *ids;i++)if(!strcmp(id,ids[i]))return true;
    return false;
}
static void lib_scan(const char *root,bool system_only) {
    DIR *d=opendir(root);if(!d)return;
    struct dirent *e;
    while(lib_n<LIB_MAX&&(e=readdir(d))) {
        const char *id=e->d_name;
        size_t len=strlen(id);
        if(!id_ok(id)||len>=96||lib_known(id)||!strcmp(id,APP_ID)||!strcmp(id,".")||!strcmp(id,"..")||
           (len>8&&!strcmp(id+len-8,".service"))||(system_only&&!lib_system_ok(id)))continue;
        char path[512],mid[96],type[40],title[240],mainfile[240];
        int n=snprintf(path,sizeof path,"%s/%s",root,id);if(n<0||n>=(int)sizeof path)continue;
        unsigned char *raw=lies(path,"appinfo.json",&n);
        if(!raw)continue;
        if(n>0&&n<=131072) {
            const char *s=(const char *)raw;
            const char *vis=lib_field(s,"visible"),*launch=lib_field(s,"noLaunch");
            if(lib_str(s,"id",mid,sizeof mid)&&!strcmp(mid,id)&&
               lib_str(s,"type",type,sizeof type)&&(!strcmp(type,"web")||!strcmp(type,"native"))&&
               lib_str(s,"main",mainfile,sizeof mainfile)&&lib_str(s,"title",title,sizeof title)&&
               !(vis&&!strncmp(vis,"false",5))&&!(launch&&!strncmp(launch,"true",4)))lib_add(id,title,LIB_NORMAL);
        }
        free(raw);
    }
    closedir(d);
}
static int lib_cmp(const void *p,const void *q) {
    const LibApp *a=p,*b=q;return strcasecmp(a->name,b->name);
}
static int lib_pinned(const char *id) {
    for(int i=0;i<n_kacheln;i++)if(!*kachel[i].kanal&&!strcmp(kachel[i].id,id))return i;
    return -1;
}
static void lib_header(void) {
    weg(&lib_title);weg(&lib_help);weg(&lib_pin);
    lib_title=text(&s_fett,lib_edit?"Startseite bearbeiten":"App-Bibliothek",58,0);
    lib_help=text(&s_text,lib_edit?"OK: Anheften / Entfernen   ·   Zurück: Bearbeiten verlassen":
                  "Pfeile: Auswählen   ·   OK: Öffnen   ·   Zurück: Startseite",30,0);
    lib_pin=text(&s_text,"Auf Startseite",22,0);
}
static void lib_load_page(void) {
    int page=lib_sel/LIB_PAGE;
    if(page==lib_page)return;
    lib_clear_page();lib_page=page;weg(&lib_page_text);
    char label[80];snprintf(label,sizeof label,"Seite %d / %d",page+1,(lib_n+LIB_PAGE-1)/LIB_PAGE);
    lib_page_text=text(&s_text,label,29,0);
    for(int i=0;i<LIB_PAGE&&page*LIB_PAGE+i<lib_n;i++) {
        LibApp *a=&lib_apps[page*LIB_PAGE+i];Kachel *k=&lib_visual[i];
        snprintf(k->name,sizeof k->name,"%s",a->name);snprintf(k->id,sizeof k->id,"%s",a->id);
        k->klein=text(&s_fett,k->name,31,0);k->sym=a->kind==LIB_SETTINGS||a->kind==LIB_EDIT?5:6;
        if(a->kind==LIB_NORMAL) {
            k->eigenes=app_symbol(a->id);k->inhalt=bild_inhalt;k->weiss=bild_weiss;
        } else if(a->kind==LIB_SETTINGS) {
            k->eigenes=lade_bild(EIGENE,"luna49-settings.png",SYM_MAX,SYM_MAX,false);k->inhalt=bild_inhalt;k->weiss=bild_weiss;
        }
    }
}
static void lib_open(void) {
    lib_free();
    lib_add("com.webos.app.discovery","LG Content Store",LIB_NORMAL);
    lib_add("org.webosbrew.hbchannel","Homebrew Store",LIB_NORMAL);
    lib_add("com.palm.app.settings","Einstellungen",LIB_SETTINGS);
    lib_add("bibliothek-edit","Startseite bearbeiten",LIB_EDIT);
    lib_scan("/media/developer/apps/usr/palm/applications",false);
    lib_scan("/media/cryptofs/apps/usr/palm/applications",false);
    lib_scan("/usr/palm/applications",true);
    lib_scan("/media/system/apps/usr/palm/applications",true);
    /* Keep already pinned apps available even if a manifest directory is unreadable. */
    for(int i=0;i<n_kacheln;i++)if(!*kachel[i].kanal&&strcmp(kachel[i].id,"quellen")&&strcmp(kachel[i].id,"bibliothek")&&strcmp(kachel[i].id,APP_ID))
        lib_add(kachel[i].id,kachel[i].name,LIB_NORMAL);
    if(lib_n>4)qsort(lib_apps+4,(size_t)(lib_n-4),sizeof *lib_apps,lib_cmp);
    lib_header();lib_load_page();neu_zeichnen=true;
}
static SDL_Rect lib_rect(int i) {
    return (SDL_Rect){LIB_X+(i%LIB_COLS)*(LIB_W+LIB_GAP),LIB_Y+(i/LIB_COLS)*(LIB_H+LIB_GAP),LIB_W,LIB_H};
}
static void lib_draw(void) {
    SDL_SetRenderDrawColor(rend,10,23,31,255);SDL_RenderClear(rend);
    if(hintergrund.t) {
        SDL_Rect q={0,0,hintergrund.w,hintergrund.h};
        if(q.w*H>q.h*W){q.w=q.h*W/H;q.x=(hintergrund.w-q.w)/2;}
        else{q.h=q.w*H/W;q.y=(hintergrund.h-q.h)/2;}
        SDL_RenderCopy(rend,hintergrund.t,&q,NULL);
        SDL_SetRenderDrawBlendMode(rend,SDL_BLENDMODE_BLEND);SDL_SetRenderDrawColor(rend,7,23,36,178);SDL_RenderFillRect(rend,NULL);SDL_SetRenderDrawBlendMode(rend,SDL_BLENDMODE_NONE);
    }
    schreibe(lib_title,LIB_X,62,74,1300,WEISS,1);
    schreibe(lib_page_text,W-RAND-lib_page_text.w,80,54,300,WEISS,1);
    int base=lib_page*LIB_PAGE;
    for(int i=0;i<LIB_PAGE&&base+i<lib_n;i++){
        int n=base+i;bool an=n==lib_sel;
        SDL_Rect r=lib_rect(i);Kachel *k=&lib_visual[i];
        male9(an?t_hell:t_glas,LUFT,ECKE,r.x,r.y,r.w,r.h,1);
        SDL_Color color=an?TINTE:WEISS;
        if(k->eigenes.t)male_logo(k,r.x+34,r.y+25,r.w-68,100,k->weiss?color:WEISS,1);
        else male_symbol(k,r.x+(r.w-88)/2,r.y+32,88,color,1);
        schreibe_passend(k->klein,r.x+24,r.y+133,r.w-48,48,color,1);
        if(lib_edit&&lib_apps[n].kind==LIB_NORMAL&&lib_pinned(lib_apps[n].id)>=0)
            schreibe_passend(lib_pin,r.x+24,r.y+181,r.w-48,32,color,.85f);
    }
    schreibe_passend(lib_status,LIB_X,928,W-2*RAND,46,WEISS,1);
    schreibe_passend(lib_help,LIB_X,998,W-2*RAND,42,WEISS,1);
    SDL_RenderPresent(rend);
}
static const char *lib_home_symbol(const char *id) {
    static const struct {const char *id,*sym;} names[]={
      {"tv.miniiptv.app","luna49-luna"},{"youtube.leanback.v4","luna49-youtube"},{"netflix","luna49-netflix"},{"amazon","luna49-prime"}};
    for(size_t i=0;i<sizeof names/sizeof *names;i++)if(!strcmp(names[i].id,id))return names[i].sym;
    return "auto-app";
}
static bool lib_backup(void) {
    const char *o=prefs_ordner();int n=0;unsigned char *old=lies(o,"launcher-design.txt",&n);
    if(!old) return true; /* original base layout remains intact */
    if(n<=0||n>32768){free(old);return false;}
    char dest[700],tmp[700];
    if(snprintf(dest,sizeof dest,"%s/launcher-design.library-previous.txt",o)>=(int)sizeof dest||
       snprintf(tmp,sizeof tmp,"%s/.library-backup-XXXXXX",o)>=(int)sizeof tmp){free(old);return false;}
    int fd=mkstemp(tmp);if(fd<0){free(old);return false;}
    FILE *f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp);free(old);return false;}
    bool ok=fwrite(old,1,(size_t)n,f)==(size_t)n&&fflush(f)==0&&fsync(fd)==0;
    if(fclose(f)!=0)ok=false;free(old);
    if(ok&&rename(tmp,dest)!=0)ok=false;if(!ok)unlink(tmp);return ok;
}
static void lib_toggle_pin(const LibApp *a) {
    int p=lib_pinned(a->id),old_n=n_kacheln,old_w=wahl;
    if(a->kind!=LIB_NORMAL){lib_feedback("Diese Kachel bleibt in der Bibliothek.");return;}
    if(p<0&&n_kacheln>=6){lib_feedback("Sechs Kacheln belegt – zuerst eine App von der Startseite lösen.");return;}
    if(!lib_backup()){lib_feedback("Sicherung fehlgeschlagen – nichts geändert.");return;}
    Kachel alt[MAX_KACHELN];memcpy(alt,kachel,sizeof alt);
    if(p>=0) {
        memmove(&kachel[p],&kachel[p+1],(size_t)(n_kacheln-p-1)*sizeof *kachel);memset(&kachel[--n_kacheln],0,sizeof *kachel);
        if(wahl>=n_kacheln)wahl=n_kacheln-1;
    } else {
        /* Insert before the library so Apps remains at the end. */
        int pos=lib_pinned("bibliothek");if(pos<0)pos=n_kacheln;
        memmove(&kachel[pos+1],&kachel[pos],(size_t)(n_kacheln-pos)*sizeof *kachel);
        n_kacheln++;Kachel *k=&kachel[pos];memset(k,0,sizeof *k);
        snprintf(k->name,sizeof k->name,"%s",a->name);snprintf(k->id,sizeof k->id,"%s",a->id);
        snprintf(k->symbol,sizeof k->symbol,"%s",lib_home_symbol(a->id));k->sym=6;
        if(wahl>=pos)wahl++;
    }
    if(!prefs_speichern()){
        memcpy(kachel,alt,sizeof alt);n_kacheln=old_n;wahl=old_w;lib_feedback("Speichern fehlgeschlagen – nichts geändert.");return;
    }
    if(p>=0){weg(&alt[p].klein);weg(&alt[p].gross);weg(&alt[p].eigenes);}
    else {
        int i=lib_pinned(a->id);Kachel *k=&kachel[i];
        k->klein=text(&s_fett,k->name,27,0);k->gross=text(&s_fett,k->name,42,0);kachel_bild_laden(k);
    }
    for(int i=0;i<n_kacheln;i++)kachel[i].f=i==wahl;
    lade_schliessen();lib_feedback(p>=0?"Von Startseite entfernt. App bleibt installiert.":"Auf Startseite angeheftet.");
}
static void lib_choose(void) {
    if(lib_sel<0||lib_sel>=lib_n)return;
    LibApp a=lib_apps[lib_sel]; /* copy before menu frees library */
    if(a.kind==LIB_EDIT){lib_edit=!lib_edit;lib_header();lib_feedback(lib_edit?"App auswählen, um sie anzuheften oder zu lösen.":"");return;}
    if(lib_edit){lib_toggle_pin(&a);return;}
    if(a.kind==LIB_SETTINGS){menue_oeffnen();return;}
    menue_wechsel(MENUE_AUS);starte(a.id,a.name,false,NULL);
}
static void lib_back(void) {
    if(lib_edit){lib_edit=false;lib_header();lib_feedback("");return;}
    menue_wechsel(MENUE_AUS);
}
static void lib_taste(int sc) {
    if(sc==482||sc==SDL_SCANCODE_AC_BACK||sc==SDL_SCANCODE_ESCAPE){lib_back();return;}
    if(sc==SDL_SCANCODE_RETURN||sc==SDL_SCANCODE_KP_ENTER||sc==SDL_SCANCODE_SELECT){lib_choose();return;}
    int step=sc==SDL_SCANCODE_LEFT?-1:sc==SDL_SCANCODE_RIGHT?1:sc==SDL_SCANCODE_UP?-LIB_COLS:sc==SDL_SCANCODE_DOWN?LIB_COLS:sc==SDL_SCANCODE_PAGEUP?-LIB_PAGE:sc==SDL_SCANCODE_PAGEDOWN?LIB_PAGE:0;
    if(step&&lib_n){int n=lib_sel+step;if(n<0)n=0;if(n>=lib_n)n=lib_n-1;if(n!=lib_sel){lib_sel=n;lib_load_page();neu_zeichnen=true;}}
}
static bool lib_pointer(int x,int y,bool click) {
    for(int i=0;i<LIB_PAGE&&lib_page*LIB_PAGE+i<lib_n;i++){
        SDL_Rect r=lib_rect(i);
        if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h){
            int n=lib_page*LIB_PAGE+i;if(n!=lib_sel){lib_sel=n;neu_zeichnen=true;}
            if(click)lib_choose();return true;
        }
    }return false;
}

static void menue_bauen(void) {
    menue_frei();
    const char *titel="",*hilfe="Hoch/Runter: Auswählen   ·   OK: Öffnen   ·   Zurück";
    switch(seite) {
    case MENUE_START:
        titel="Launcher-Einstellungen";
        menue_zeile("Kacheln & App-Symbole");
        menue_zeile("Darstellung & Hintergrund");
        menue_zeile("Tools & Systemdiagnose");
        menue_zeile("LG-Systemeinstellungen");
        menue_zeile("Gestaltung zurücksetzen");
        menue_zeile("Luna Companion · iPhone koppeln%s",companion_mode?" (aktiv)":"");
        menue_zeile("Zur Startseite");
        break;
    case MENUE_KACHELN:
        titel="Kacheln bearbeiten";
        for(int i=0;i<n_kacheln;i++) menue_zeile("%d. %s",i+1,kachel[i].name);
        if(n_kacheln<MAX_KACHELN) menue_zeile("+ Kachel hinzufügen");
        menue_zeile("Zurück"); break;
    case MENUE_DETAIL:
        if(edit_kachel<0 || edit_kachel>=n_kacheln) {seite=MENUE_KACHELN;menue_bauen();return;}
        titel=kachel[edit_kachel].name;
        menue_zeile("Nach links verschieben");
        menue_zeile("Nach rechts verschieben");
        menue_zeile("Symbol ändern: %s",kachel[edit_kachel].symbol);
        menue_zeile("Kachel entfernen");
        menue_zeile("Zurück"); break;
    case MENUE_ICON:
        titel="App-Symbol auswählen";
        for(int i=0;i<icon_anzahl;i++) menue_zeile("%s%s",icon_liste[i],!strcmp(icon_liste[i],kachel[edit_kachel].symbol)?"   (aktiv)":"");
        menue_zeile("Zurück"); break;
    case MENUE_HINZU:
        titel="Kachel hinzufügen";
        hilfe="Nur bereits installierte Apps starten · Zurück";
        for(int i=0;i<(int)(sizeof katalog/sizeof *katalog);i++) menue_zeile("%s",katalog[i].name);
        menue_zeile("Zurück"); break;
    case MENUE_DARSTELLUNG:
        titel="Darstellung"; hilfe="Hoch/Runter: Auswählen   ·   OK oder Links/Rechts: Ändern";
        menue_zeile("Hintergrund: %s",HINTERGRUENDE[prefs.hintergrund]);
        menue_zeile("Akzentfarbe: %s",FARBEN[prefs.farbe]);
        menue_zeile("Kachelgröße: %s",GROESSEN[prefs.groesse]);
        menue_zeile("Kachelanimation: %s",prefs.anim?"An":"Aus");
        menue_zeile("Uhr & Datum: %s",prefs.uhr?"An":"Aus");
        menue_zeile("Kachelstil: %s",prefs.stil?"Deckend":"Glas");
        if(prefs.wechsel)menue_zeile("Foto-Wechsel: alle %d Sekunden",wechsel_sekunden[prefs.wechsel]);
        else menue_zeile("Foto-Wechsel: Aus");
        menue_zeile("Hintergrundbilder per QR senden (%d/%d)",foto_count(),FOTO_MAX);
        menue_zeile("Nächstes Galeriebild auswählen");
        menue_zeile("Foto-Galerie leeren");
        menue_zeile("Zurück");
        break;
    case MENUE_COMPANION:
        titel="Luna Companion";hilfe="OK: Sitzung beenden   ·   Zurück: Fernbedienung weiter nutzen";
        menue_zeile("Sitzung beenden");
        upload_url=text(&s_text,photo_listen>=0?photo_url:"Sitzung beendet",24,0);
        upload_text=text(&s_text,photo_listen>=0?"QR-Code scannen · 30 Minuten gültig · nur Heimnetz":"Erneut in den Einstellungen öffnen",34,0);
        break;
    case MENUE_UPLOAD:
        titel="Hintergrundbilder senden";hilfe="OK oder Zurück: Upload beenden";
        menue_zeile("Upload beenden");
        upload_url=text(&s_text,photo_listen>=0?photo_url:"Sitzung beendet",24,0);
        upload_text=text(&s_text,photo_listen>=0?"QR-Code mit dem iPhone scannen · 5 Minuten gültig":"Upload erneut im Darstellungsmenü starten",34,0);
        break;
    case MENUE_FOTO_RESET:
        titel="Foto-Galerie leeren?";hilfe="Nur die per QR importierten Bilder werden gelöscht.";
        menue_zeile("Abbrechen");menue_zeile("Ja, alle Galeriebilder löschen");break;
    case MENUE_TOOLS: {
        titel="Tools & Diagnose";
        hilfe="Nur lesende Momentaufnahme · Keine Systemänderungen";
        long t=proc_wert("/proc/meminfo","MemTotal:"),a=proc_wert("/proc/meminfo","MemAvailable:");
        long st=proc_wert("/proc/meminfo","SwapTotal:"),sf=proc_wert("/proc/meminfo","SwapFree:");
        stat_zeile("Linux-RAM gesamt",t); stat_zeile("RAM verfügbar",a);
        stat_zeile("Swap belegt",st>=0&&sf>=0?st-sf:-1);
        stat_zeile("Launcher RSS",proc_wert("/proc/self/status","VmRSS:"));
        menue_zeile("Messwerte aktualisieren");
        menue_zeile("LG-Systemeinstellungen");
        menue_zeile("Zurück"); break;
    }
    case MENUE_RESET:
        titel="Gestaltung zurücksetzen?";
        menue_zeile("Abbrechen");
        menue_zeile("Ja, ursprüngliche Kacheln und Gestaltung laden");
        hilfe="Die ursprüngliche kacheln.txt bleibt unverändert."; break;
    default: return;
    }
    menue_titel=text(&s_fett,titel,53,0);
    menue_hilfe=text(&s_text,hilfe,28,0);
    menue_status=text(&s_text,status_text,26,0);
    menue_sichtbar(); neu_zeichnen=true;
}
static void menue_wechsel(enum Seite s) {
    if(seite==MENUE_BIBLIOTHEK)lib_free();
    if(seite==MENUE_UPLOAD && s!=MENUE_UPLOAD)photo_stop();
    seite=s; menue_wahl=menue_scroll=0; status_text[0]=0;
    if(s==MENUE_BIBLIOTHEK){menue_frei();lib_open();return;}
    if(s==MENUE_AUS) {menue_frei();if(!schlaeft&&v.stand==RUHE)lade_hintergrund();neu_zeichnen=true;return;}
    menue_bauen();
}
static void menue_oeffnen(void) { panel_offen=false; weg(&hintergrund); menue_wechsel(MENUE_START); }
static void menue_back(void) {
    if(seite==MENUE_BIBLIOTHEK){lib_back();return;}
    switch(seite) {
    case MENUE_START: menue_wechsel(MENUE_AUS);break;
    case MENUE_DETAIL: case MENUE_HINZU: menue_wechsel(MENUE_KACHELN);break;
    case MENUE_ICON: menue_wechsel(MENUE_DETAIL);break;
    case MENUE_COMPANION: menue_wechsel(MENUE_AUS);break;
    case MENUE_UPLOAD: case MENUE_FOTO_RESET: menue_wechsel(MENUE_DARSTELLUNG);break;
    default: menue_wechsel(MENUE_START);break;
    }
}
static void feedback(const char *s) {
    snprintf(status_text,sizeof status_text,"%s",s); menue_bauen();
}
static void speichern(void) {
    lade_schliessen();
    feedback(prefs_speichern()?"Gespeichert":"Speichern fehlgeschlagen – nur für diese Sitzung aktiv");
}
static void lg_einstellungen(void) {
    menue_wechsel(MENUE_AUS); starte("com.palm.app.settings","LG-Einstellungen",true,NULL);
}
static int umlauf(int n,int delta,int max) {return (n+delta+max)%max;}
static void menue_aktion(int delta) {
    int i=menue_wahl;
    int j=edit_kachel;
    if(seite==MENUE_START) {
        switch(i) {
        case 0:menue_wechsel(MENUE_KACHELN);break;
        case 1:menue_wechsel(MENUE_DARSTELLUNG);break;
        case 2:menue_wechsel(MENUE_TOOLS);break;
        case 3:lg_einstellungen();break;
        case 4:menue_wechsel(MENUE_RESET);break;
        case 5:if(companion_start(SDL_GetTicks()))menue_wechsel(MENUE_COMPANION);else feedback(foto_error);break;
        case 6:menue_wechsel(MENUE_AUS);break;
        }
    } else if(seite==MENUE_KACHELN) {
        if(i<n_kacheln) {edit_kachel=i;menue_wechsel(MENUE_DETAIL);}
        else if(i==n_kacheln && n_kacheln<MAX_KACHELN) menue_wechsel(MENUE_HINZU);
        else menue_back();
    } else if(seite==MENUE_DETAIL && j>=0 && j<n_kacheln) {
        if(i<2) {
            int k=j+(i==0?-1:1);
            if(k<0 || k>=n_kacheln) {feedback("Kachel befindet sich bereits am Rand");return;}
            Kachel tmp=kachel[k];kachel[k]=kachel[j];kachel[j]=tmp;edit_kachel=k;wahl=k;
            for(int n=0;n<n_kacheln;n++) kachel[n].f=n==wahl;
            speichern();
        } else if(i==2) {icons_laden();menue_wechsel(MENUE_ICON);}
        else if(i==3) {
            if(!strcmp(kachel[j].id,"bibliothek")) {feedback("Apps bleibt auf der Startseite");return;}
            if(n_kacheln==1) {feedback("Mindestens eine Kachel muss bleiben");return;}
            weg(&kachel[j].klein);weg(&kachel[j].gross);weg(&kachel[j].eigenes);
            memmove(&kachel[j],&kachel[j+1],(n_kacheln-j-1)*sizeof *kachel);
            memset(&kachel[--n_kacheln],0,sizeof *kachel);
            if(wahl>=n_kacheln) wahl=n_kacheln-1;
            menue_wechsel(MENUE_KACHELN); speichern();
        } else menue_back();
    } else if(seite==MENUE_ICON) {
        if(i<icon_anzahl) {
            if(j<0||j>=n_kacheln) {menue_back();return;}
            Kachel *k=&kachel[j];
            weg(&k->eigenes);snprintf(k->symbol,sizeof k->symbol,"%s",icon_liste[i]);
            k->sym=6;for(int n=0;n<N_SYM;n++) if(!strcmp(k->symbol,SYMBOLE[n])) k->sym=n;
            kachel_bild_laden(k);
            speichern();
        } else menue_back();
    } else if(seite==MENUE_HINZU) {
        if(i>=(int)(sizeof katalog/sizeof *katalog)) {menue_back();return;}
        for(int n=0;n<n_kacheln;n++) if(!*kachel[n].kanal && !strcmp(kachel[n].id,katalog[i].id)) {feedback("Kachel ist bereits vorhanden");return;}
        if(n_kacheln>=MAX_KACHELN) {feedback("Maximal acht Kacheln");return;}
        Kachel *k=&kachel[n_kacheln++];memset(k,0,sizeof *k);
        snprintf(k->name,sizeof k->name,"%s",katalog[i].name);
        snprintf(k->id,sizeof k->id,"%s",katalog[i].id);
        snprintf(k->symbol,sizeof k->symbol,"%s",katalog[i].symbol);
        k->bleibt=katalog[i].bleibt;
        k->sym=6;for(int n=0;n<N_SYM;n++) if(!strcmp(k->symbol,SYMBOLE[n])) k->sym=n;
        k->klein=text(&s_fett,k->name,27,0);k->gross=text(&s_fett,k->name,42,0);kachel_bild_laden(k);
        menue_wechsel(MENUE_KACHELN); speichern();
    } else if(seite==MENUE_DARSTELLUNG) {
        switch(i) {
        case 0:
            prefs.hintergrund=umlauf(prefs.hintergrund,delta,8);weg(&hintergrund);break;
        case 1:prefs.farbe=umlauf(prefs.farbe,delta,5);farbe_erneuern();break;
        case 2:prefs.groesse=umlauf(prefs.groesse,delta,3);break;
        case 3:prefs.anim=!prefs.anim;break;
        case 4:prefs.uhr=!prefs.uhr;break;
        case 5:prefs.stil=!prefs.stil;break;
        case 6:prefs.wechsel=umlauf(prefs.wechsel,delta,4);foto_bis=0;break;
        case 7:
            if(photo_start(SDL_GetTicks())){menue_wechsel(MENUE_UPLOAD);feedback("Bilder werden nur im Heimnetz übertragen.");}
            else feedback(foto_error);
            return;
        case 8:{
            int next=foto_next(foto_slot);
            if(next<0){feedback("Noch keine Galeriebilder. Bitte per QR senden.");return;}
            foto_slot=next;prefs.foto=next;prefs.hintergrund=7;weg(&hintergrund);break;
        }
        case 9:menue_wechsel(MENUE_FOTO_RESET);return;
        default:menue_back();return;
        }
        speichern();
    } else if(seite==MENUE_COMPANION) {
        photo_stop();menue_back();
    } else if(seite==MENUE_UPLOAD) {
        menue_back();
    } else if(seite==MENUE_FOTO_RESET) {
        if(i==1){
            for(int n=0;n<FOTO_MAX;n++)foto_remove(n);
            foto_slot=-1;prefs.foto=0;if(prefs.hintergrund==7)prefs.hintergrund=1;weg(&hintergrund);
            menue_wechsel(MENUE_DARSTELLUNG);speichern();
        }else menue_back();
    } else if(seite==MENUE_TOOLS) {
        if(i==4) feedback("Messwerte aktualisiert");
        else if(i==5) lg_einstellungen();
        else if(i==6) menue_back();
    } else if(seite==MENUE_RESET) {
        if(i==1) {
            kachel_bilder_frei();prefs_reset();foto_slot=-1;lade_basis_kacheln();
            wahl=quelle_wahl=0;kachel_bilder();weg(&hintergrund);farbe_erneuern();
            menue_wechsel(MENUE_START);speichern();
        } else menue_back();
    }
}

static void menue_taste(int sc) {
    if(seite==MENUE_BIBLIOTHEK){lib_taste(sc);return;}
    if(menue_n<=0)return;
    if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) {
        menue_wahl=umlauf(menue_wahl,sc==SDL_SCANCODE_UP?-1:1,menue_n);
        menue_sichtbar();neu_zeichnen=true;
    } else if(sc==482 || sc==SDL_SCANCODE_AC_BACK || sc==SDL_SCANCODE_ESCAPE) menue_back();
    else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER || sc==SDL_SCANCODE_SELECT) menue_aktion(1);
    else if(seite==MENUE_DARSTELLUNG && menue_wahl<7 && (sc==SDL_SCANCODE_LEFT||sc==SDL_SCANCODE_RIGHT)) menue_aktion(sc==SDL_SCANCODE_LEFT?-1:1);
}
static bool gear_treffer(int x,int y) {return x>=1450 && x<1824 && y>=70 && y<158;}
static bool menue_zeiger(int x,int y,bool klick) {
    if(seite==MENUE_BIBLIOTHEK)return lib_pointer(x,y,klick);
    if(seite==MENUE_UPLOAD||seite==MENUE_COMPANION){if(klick&&y>=936){if(seite==MENUE_COMPANION)photo_stop();menue_back();return true;}return false;}
    if(x<MENUE_X || x>=MENUE_X+MENUE_W || y<ZEILE_Y || y>=ZEILE_Y+MENUE_MAX*ZEILE_H) return false;
    int i=menue_scroll+(y-ZEILE_Y)/ZEILE_H;
    if(i>=menue_n) return false;
    if(i!=menue_wahl) {menue_wahl=i;neu_zeichnen=true;}
    if(klick) menue_aktion(1);
    return true;
}
static void menue_zeichnen(void) {
    if(seite==MENUE_BIBLIOTHEK){lib_draw();return;}
    SDL_SetRenderDrawColor(rend,10,23,31,255);SDL_RenderClear(rend);
    schreibe(menue_titel,MENUE_X,90,90,MENUE_W,WEISS,1);
    if(seite==MENUE_UPLOAD||seite==MENUE_COMPANION){
        if(photo_listen>=0){
            int n=qrcodegen_getSize(photo_qr),sz=530/(n+8),w=(n+8)*sz,x=(W-w)/2,y=195;
            SDL_SetRenderDrawColor(rend,255,255,255,255);SDL_Rect quiet={x,y,w,w};SDL_RenderFillRect(rend,&quiet);
            SDL_SetRenderDrawColor(rend,0,0,0,255);
            for(int yy=0;yy<n;yy++)for(int xx=0;xx<n;xx++)if(qrcodegen_getModule(photo_qr,xx,yy)){
                SDL_Rect m={x+(xx+4)*sz,y+(yy+4)*sz,sz,sz};SDL_RenderFillRect(rend,&m);
            }
            schreibe_passend(upload_text,MENUE_X,760,MENUE_W,60,WEISS,1);
            schreibe_passend(upload_url,MENUE_X,830,MENUE_W,45,WEISS,1);
        }else schreibe_passend(upload_text,MENUE_X,360,MENUE_W,90,WEISS,1);
        schreibe(menue_status,MENUE_X,925,42,MENUE_W,WEISS,1);
        schreibe(menue_hilfe,MENUE_X,1008,42,MENUE_W,WEISS,1);
        SDL_RenderPresent(rend);return;
    }
    for(int i=0;i<MENUE_MAX && menue_scroll+i<menue_n;i++) {
        int n=menue_scroll+i,y=ZEILE_Y+i*ZEILE_H;bool an=n==menue_wahl;
        Farbe a=akzent();
        if(an) SDL_SetRenderDrawColor(rend,(Uint8)(a.r*255),(Uint8)(a.g*255),(Uint8)(a.b*255),255);
        else SDL_SetRenderDrawColor(rend,26,44,55,255);
        SDL_Rect r={MENUE_X,y,MENUE_W,ZEILE_H-8};
        SDL_RenderFillRect(rend,&r);
        int offset=28;
        if(seite==MENUE_ICON && n<N_SYM) {
            Kachel mini={0};mini.sym=n;
            male_symbol(&mini,MENUE_X+19,y+10,52,an?TINTE:WEISS,1);
            offset=92;
        }
        schreibe(menue[n].b,MENUE_X+offset,y,ZEILE_H-8,MENUE_W-offset-28,an?TINTE:WEISS,1);
    }
    schreibe(menue_status,MENUE_X,966,42,MENUE_W,WEISS,1);
    schreibe(menue_hilfe,MENUE_X,1008,42,MENUE_W,WEISS,1);
    SDL_RenderPresent(rend);
}
