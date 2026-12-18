/* Local QR companion, deliberately confined to the launcher lifetime. */
#include "companion_page.h"
static int comp_pending_kind,comp_pending_value;
static Uint32 comp_last_key,comp_volume_seq,comp_volume_since;
static int comp_volume_code,comp_volume_prefer=Q_HOMEBREW,comp_volume_way,comp_volume_tried;
static bool comp_volume_pending;
static const char *comp_volume_status="";
static bool comp_volume_send(int way){
    char p[260];comp_volume_way=way;comp_volume_tried|=1<<way;
    if(way==Q_HOMEBREW){
        /* Only these three literal commands are reachable; no request text in root command. */
        const char *cmd=comp_volume_code==115?
            "{\"command\":\"luna-send -n 1 -w 2000 " NETZTASTE " '{\\\"keyCode\\\":115}'\"}":
            comp_volume_code==114?
            "{\"command\":\"luna-send -n 1 -w 2000 " NETZTASTE " '{\\\"keyCode\\\":114}'\"}":
            "{\"command\":\"luna-send -n 1 -w 2000 " NETZTASTE " '{\\\"keyCode\\\":113}'\"}";
        logge("Companion: TV-Taste %d via Homebrew",comp_volume_code);
        return sende(A_COMPANION,way,comp_volume_seq,HOMEBREW,cmd);
    }
    snprintf(p,sizeof p,"{\"keyCode\":%d}",comp_volume_code);
    logge("Companion: TV-Taste %d direkt",comp_volume_code);
    return sende(A_COMPANION,way,comp_volume_seq,NETZTASTE,p);
}
static void comp_volume_finish(bool ok,const char *msg){
    comp_volume_pending=false;comp_volume_status=msg;
    if(ok)comp_volume_prefer=comp_volume_way;
    logge("Companion TV-Taste: %s",msg);
}
static void companion_volume_answer(const Antwort *r){
    if(!comp_volume_pending||r->vorgang!=comp_volume_seq||r->weg!=comp_volume_way)return;
    logge("Companion TV-Antwort (%d): %s",r->weg,r->roh);
    if(r->weg==Q_DIREKT&&r->ok){comp_volume_finish(true,"TV-Taste bestätigt.");return;}
    if(r->weg==Q_HOMEBREW){
        /* The outer exec result by itself is not a successful TV input. Check stdout. */
        const char *out=strstr(r->roh,"\"stdoutString\":\"");
        if(r->ok&&out&&strstr(out,"{\"returnValue\":true")&&!strstr(out,"\"returnValue\":false")){comp_volume_finish(true,"TV-Taste über Homebrew bestätigt.");return;}
        if(strstr(r->roh,"\"returnValue\":false")&&!(comp_volume_tried&(1<<Q_DIREKT))&&comp_volume_send(Q_DIREKT))return;
        comp_volume_finish(false,"TV-Taste über Homebrew nicht bestätigt. TV-Protokoll prüfen.");return;
    }
    /* A clearly rejected direct call did not execute; only then use Homebrew. */
    if(strstr(r->roh,"\"returnValue\":false")){
        if(!(comp_volume_tried&(1<<Q_HOMEBREW))&&comp_volume_send(Q_HOMEBREW))return;
    }
    comp_volume_finish(false,"TV-Taste nicht bestätigt. TV-Protokoll prüfen.");
}
static void companion_volume_tick(Uint32 now){
    if(comp_volume_pending&&now-comp_volume_since>4500u)comp_volume_finish(false,"Keine TV-Antwort. Taste nicht automatisch wiederholt.");
}
static void companion_volume_start(int code){
    if(comp_volume_pending)return;
    comp_volume_code=code;comp_volume_seq++;if(!comp_volume_seq)comp_volume_seq++;
    comp_volume_since=SDL_GetTicks();comp_volume_tried=0;comp_volume_pending=true;comp_volume_status="TV-Taste wird gesendet.";
    if(!comp_volume_send(comp_volume_prefer)){
        if(comp_volume_send(comp_volume_prefer==Q_DIREKT?Q_HOMEBREW:Q_DIREKT))return;
        comp_volume_finish(false,"TV-Tastenservice nicht erreichbar.");
    }
}

static bool comp_icon_name(const char *s){
    return strlen(s)==21&&!strncmp(s,"comp-",5)&&strspn(s+5,"0123456789abcdef")==16;
}
static unsigned comp_hash(unsigned h,const void *data,size_t n){
    const unsigned char *p=data;while(n--){h^=*p++;h*=16777619u;}return h;
}
static unsigned comp_rev(void){
    unsigned h=2166136261u;h=comp_hash(h,&n_kacheln,sizeof n_kacheln);h=comp_hash(h,&prefs,sizeof prefs);
    for(int i=0;i<n_kacheln;i++){Kachel *k=&kachel[i];h=comp_hash(h,k->name,strlen(k->name)+1);h=comp_hash(h,k->id,strlen(k->id)+1);h=comp_hash(h,k->symbol,strlen(k->symbol)+1);h=comp_hash(h,k->kanal,strlen(k->kanal)+1);}
    return h;
}
static bool comp_backup(void){
    int n=0;unsigned char *d=lies(prefs_ordner(),"launcher-design.txt",&n);
    if(!d){char path[700];struct stat st;snprintf(path,sizeof path,"%s/launcher-design.txt",prefs_ordner());return lstat(path,&st)<0&&errno==ENOENT;}
    bool ok=n>0&&n<=32768&&privat_schreiben("launcher-design.companion-previous.txt",d,(size_t)n);free(d);return ok;
}
static bool companion_start(Uint32 now){
    if(companion_mode&&photo_listen>=0)return true;
    if(!photo_start(now))return false;
    const char *p=photo_url+7,*end=strchr(p,'/');
    if(!end||end-p>=(ptrdiff_t)sizeof companion_host){photo_stop();return false;}
    memcpy(companion_host,p,(size_t)(end-p));companion_host[end-p]=0;
    companion_mode=true;photo_end=now+1800000u;comp_pending_kind=0;comp_last_key=0;comp_volume_pending=false;comp_volume_status="";return true;
}
static void companion_get(const char *route){
    if(!*route){photo_reply(200,"text/html; charset=utf-8",companion_html);return;}
    if(strcmp(route,"/state")){photo_text(404,"Nicht gefunden.");return;}
    char s[4096],name[120],icon[120],ort[180],vol[240];size_t n=0;
    maskiere(vol,sizeof vol,comp_volume_status);
    maskiere(ort,sizeof ort,wetter_aktiv?wetter.ort:"");
    n=(size_t)snprintf(s,sizeof s,"{\"rev\":%u,\"volumePending\":%s,\"volumeStatus\":\"%s\",\"weather\":\"%s\",\"prefs\":{\"farbe\":%d,\"groesse\":%d,\"stil\":%d,\"uhr\":%d,\"anim\":%d,\"hintergrund\":%d,\"wechsel\":%d},\"tiles\":[",comp_rev(),(comp_volume_pending||(comp_pending_kind==1&&comp_pending_value<=-2))?"true":"false",vol,ort,prefs.farbe,prefs.groesse,prefs.stil,prefs.uhr,prefs.anim,prefs.hintergrund,prefs.wechsel);
    for(int i=0;i<n_kacheln;i++){
        maskiere(name,sizeof name,kachel[i].name);maskiere(icon,sizeof icon,kachel[i].symbol);
        int q=snprintf(s+n,sizeof s-n,"%s{\"name\":\"%s\",\"icon\":\"%s\"}",i?",":"",name,icon);
        if(q<0||(size_t)q>=sizeof s-n){photo_text(400,"Liste zu groß.");return;}n+=(size_t)q;
    }
    snprintf(s+n,sizeof s-n,"]}");photo_reply(200,"application/json; charset=utf-8",s);
}
static void comp_update(void){
    lade_schliessen();neu_zeichnen=true;
    if(seite==MENUE_KACHELN||seite==MENUE_DETAIL||seite==MENUE_ICON)menue_wechsel(MENUE_KACHELN);
    else if(seite==MENUE_DARSTELLUNG)menue_bauen();
    else if(seite==MENUE_BIBLIOTHEK){menue_wechsel(MENUE_AUS);}
}
static const char *comp_default(const Kachel *k){
    if(!strcmp(k->id,"bibliothek"))return "luna50-apps";
    if(!strcmp(k->id,"quellen"))return "luna49-hdmi";
    if(!strcmp(k->id,"com.palm.app.settings"))return "luna49-settings";
    return lib_home_symbol(k->id);
}
static bool comp_change_symbol(int i,const char *sym){
    char old[40];snprintf(old,sizeof old,"%s",kachel[i].symbol);
    if(!comp_backup())return false;
    snprintf(kachel[i].symbol,sizeof kachel[i].symbol,"%s",sym);
    if(!prefs_speichern()){snprintf(kachel[i].symbol,sizeof kachel[i].symbol,"%s",old);return false;}
    kachel[i].sym=6;for(int j=0;j<N_SYM;j++)if(!strcmp(sym,SYMBOLE[j]))kachel[i].sym=j;
    kachel_bild_laden(&kachel[i]);comp_update();return true;
}
static bool comp_icon_save(const unsigned char *d,size_t n,int i){
    static const unsigned char png[]={137,80,78,71,13,10,26,10};
    int w,h,c;
    if(n<8||n>1048576||memcmp(d,png,8)||!stbi_info_from_memory(d,(int)n,&w,&h,&c)||w<1||h<1||w>512||h>512){photo_text(400,"Nur PNG bis 512 × 512 und 1 MB.");return false;}
    unsigned char *pixels=stbi_load_from_memory(d,(int)n,&w,&h,&c,4);
    if(!pixels){photo_text(400,"PNG beschädigt.");return false;}stbi_image_free(pixels);
    int count=0;DIR *dir=opendir(prefs_ordner());struct dirent *e;
    if(dir){while((e=readdir(dir))){char x[24];if(strlen(e->d_name)==25&&!strcmp(e->d_name+21,".png")){memcpy(x,e->d_name,21);x[21]=0;if(comp_icon_name(x))count++;}}closedir(dir);}
    if(count>=32){photo_text(409,"Symbolspeicher voll (32 Dateien). Bestehende Symbole bleiben erhalten.");return false;}
    unsigned char randbytes[8];FILE *f=fopen("/dev/urandom","rb");if(!f){photo_text(400,"Kein Zufallsschlüssel.");return false;}
    size_t r=fread(randbytes,1,sizeof randbytes,f);fclose(f);if(r!=sizeof randbytes){photo_text(400,"Kein Zufallsschlüssel.");return false;}
    char sym[40]="comp-",file[50],path[700];
    for(int j=0;j<8;j++)snprintf(sym+5+2*j,3,"%02x",(unsigned)randbytes[j]);
    snprintf(file,sizeof file,"%s.png",sym);snprintf(path,sizeof path,"%s/%s",prefs_ordner(),file);
    struct stat st;if(lstat(path,&st)==0||errno!=ENOENT||!privat_schreiben(file,d,n)){photo_text(400,"Symbol konnte nicht gespeichert werden.");return false;}
    if(!comp_change_symbol(i,sym)){unlink(path);photo_text(400,"Layout nicht gespeichert.");return false;}
    photo_text(200,"Symbol gespeichert.");return true;
}
static int comp_key(const char *k){
    static const struct {const char *key;int code;} keys[]={{"left",SDL_SCANCODE_LEFT},{"right",SDL_SCANCODE_RIGHT},{"up",SDL_SCANCODE_UP},{"down",SDL_SCANCODE_DOWN},{"ok",SDL_SCANCODE_RETURN},{"back",482},{"home",-1},{"volup",-2},{"voldown",-3},{"mute",-4}};
    for(size_t i=0;i<sizeof keys/sizeof *keys;i++)if(!strcmp(k,keys[i].key))return keys[i].code;
    return 0;
}
static void companion_post(const char *route,const unsigned char *body,size_t n){
    if(schlaeft||selbsttest||v.stand!=RUHE){photo_text(409,"Launcher gerade nicht bedienbar.");return;}
    unsigned rev;int i,j,used=0;
    if(!strncmp(route,"/icon/",6)){
        if(sscanf(route+6,"%u/%d%n",&rev,&i,&used)!=2||route[6+used]||rev!=comp_rev()||i<0||i>=n_kacheln){photo_text(409,"Layout geändert. Bitte aktualisieren.");return;}
        comp_icon_save(body,n,i);return;
    }
    if(!strcmp(route,"/photo")){
        if(!comp_backup()){photo_text(400,"Sicherung fehlgeschlagen.");return;}
        __typeof__(prefs) old=prefs;int slot=foto_slot;
        if(!foto_save(body,n)){photo_text(foto_count()>=FOTO_MAX?409:400,foto_error);return;}
        prefs.hintergrund=7;prefs.foto=foto_slot;
        if(!prefs_speichern()){foto_remove(foto_slot);foto_slot=slot;prefs=old;photo_text(400,"Speichern fehlgeschlagen.");return;}
        foto_bis=0;weg(&hintergrund);if(seite==MENUE_AUS)lade_hintergrund();comp_update();photo_text(200,"Foto gespeichert.");return;
    }
    if(strcmp(route,"/action")||n>512||memchr(body,0,n)){photo_text(400,"Ungültiger Befehl.");return;}
    char t[513];memcpy(t,body,n);t[n]=0;
    if(!strcmp(t,"disconnect")){photo_end=SDL_GetTicks()+1200u;photo_text(200,"Sitzung beendet.");return;}
    if(!strncmp(t,"key ",4)){
        int k=comp_key(t+4);Uint32 now=SDL_GetTicks();
        if(!k){photo_text(400,"Taste unbekannt.");return;}
        if(comp_pending_kind||(comp_last_key&&now-comp_last_key<120)){photo_text(409,"Bitte kurz warten.");return;}
        if(k<=-2&&(!h_ruf||comp_volume_pending)){photo_text(409,comp_volume_pending?"TV-Taste wird noch verarbeitet.":"TV-Tastenservice nicht verfügbar.");return;}
        comp_last_key=now|1;comp_pending_kind=1;comp_pending_value=k;photo_text(200,k<=-2?"TV-Taste angefordert.":"Taste gesendet.");return;
    }
    if(!strncmp(t,"weather\n",8)){
        double lat,lon;char city[80];int k=0;
        if(sscanf(t+8,"%lf\n%lf\n%79[^\n]%n",&lat,&lon,city,&k)!=3||t[8+k]||!wetter_config(lat,lon,city)){photo_text(400,"Ort ungültig oder nicht speicherbar.");return;}
        photo_text(200,"Wetterort gespeichert. Wetter wird geladen.");return;
    }
    if(!strcmp(t,"weather-off")){bool ok=wetter_off();photo_text(ok?200:400,ok?"Wetter aus.":"Wetter konnte nicht deaktiviert werden.");return;}
    if(sscanf(t,"open %u %d%n",&rev,&i,&used)==2&&!t[used]){
        if(rev!=comp_rev()||i<0||i>=n_kacheln||comp_pending_kind){photo_text(409,"Layout geändert. Bitte aktualisieren.");return;}
        comp_pending_kind=2;comp_pending_value=i;photo_text(200,"App-Start angefordert.");return;
    }
    if(sscanf(t,"move %u %d %d%n",&rev,&i,&j,&used)==3&&!t[used]){
        if(rev!=comp_rev()||i<0||j<0||i>=n_kacheln||j>=n_kacheln){photo_text(409,"Layout geändert. Bitte aktualisieren.");return;}
        if(!comp_backup()){photo_text(400,"Sicherung fehlgeschlagen.");return;}
        Kachel old[MAX_KACHELN];memcpy(old,kachel,sizeof old);int w=wahl;
        Kachel k=kachel[i];if(i<j)memmove(kachel+i,kachel+i+1,(size_t)(j-i)*sizeof k);else if(i>j)memmove(kachel+j+1,kachel+j,(size_t)(i-j)*sizeof k);kachel[j]=k;wahl=j;
        if(!prefs_speichern()){memcpy(kachel,old,sizeof old);wahl=w;photo_text(400,"Speichern fehlgeschlagen.");return;}
        panel_offen=false;for(int a=0;a<n_kacheln;a++)kachel[a].f=a==wahl;comp_update();photo_text(200,"Kacheln gespeichert.");return;
    }
    if(sscanf(t,"reset %u %d%n",&rev,&i,&used)==2&&!t[used]){
        if(rev!=comp_rev()||i<0||i>=n_kacheln){photo_text(409,"Layout geändert. Bitte aktualisieren.");return;}
        bool ok=comp_change_symbol(i,comp_default(&kachel[i]));photo_text(ok?200:400,ok?"Standardsymbol gespeichert.":"Speichern fehlgeschlagen.");return;
    }
    char setting[24];
    if(sscanf(t,"style %u %23[a-z] %d%n",&rev,setting,&i,&used)==3&&!t[used]){
        if(rev!=comp_rev()||comp_pending_kind){photo_text(409,"Layout geändert. Bitte aktualisieren.");return;}
        int *p=NULL,max=0;
        if(!strcmp(setting,"farbe")){p=&prefs.farbe;max=5;}
        else if(!strcmp(setting,"groesse")){p=&prefs.groesse;max=3;}
        else if(!strcmp(setting,"stil")){p=&prefs.stil;max=2;}
        else if(!strcmp(setting,"uhr")){p=&prefs.uhr;max=2;}
        else if(!strcmp(setting,"anim")){p=&prefs.anim;max=2;}
        else if(!strcmp(setting,"hintergrund")){p=&prefs.hintergrund;max=8;}
        else if(!strcmp(setting,"wechsel")){p=&prefs.wechsel;max=4;}
        if(!p||i<0||i>=max){photo_text(400,"Einstellung ungültig.");return;}
        if(!strcmp(setting,"hintergrund")&&i==7&&foto_count()==0){photo_text(409,"Galerie ist leer.");return;}
        if(!comp_backup()){photo_text(400,"Sicherung fehlgeschlagen.");return;}
        int old=*p;*p=i;
        if(!prefs_speichern()){*p=old;photo_text(400,"Speichern fehlgeschlagen.");return;}
        if(p==&prefs.farbe)farbe_erneuern();if(p==&prefs.hintergrund){weg(&hintergrund);if(seite==MENUE_AUS)lade_hintergrund();}
        if(p==&prefs.wechsel)foto_bis=0;comp_update();photo_text(200,"Einstellung gespeichert.");return;
    }
    photo_text(400,"Unbekannter Befehl.");
}
static void companion_dispatch(void){
    if(!companion_mode){comp_pending_kind=0;return;}
    if(!comp_pending_kind||photo_client>=0||v.stand!=RUHE||schlaeft)return;
    int k=comp_pending_value,kind=comp_pending_kind;comp_pending_kind=0;
    if(kind==2){if(k>=0&&k<n_kacheln){menue_home();panel_offen=false;waehle(k);oeffne();}return;}
    if(k==-1){menue_home();panel_offen=false;return;}
    if(k<=-2){companion_volume_start(k==-2?115:k==-3?114:113);return;}
    if(seite==MENUE_COMPANION){menue_home();if(k==SDL_SCANCODE_RETURN||k==482)return;}
    logge("Companion: Navigation %d, Menue %d",k,seite);
    if(k==SDL_SCANCODE_UP&&seite==MENUE_AUS&&!panel_offen&&!selbsttest){
        if(mond_an){mond_unter();return;} /* Remote Up toggles the moon explicitly. */
        mond_auf();return;
    }
    taste(k);
}
