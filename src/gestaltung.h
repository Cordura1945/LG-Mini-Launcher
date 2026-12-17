/*
 * Native Einstellungsoberfläche - wird aus main.c eingebunden.
 * Kein Hintergrunddienst, keine Änderung an Kernel, Swap oder LG-Prozessen.
 */
enum { MENUE_X=250, MENUE_W=1420, ZEILE_Y=216, ZEILE_H=82, MENUE_MAX=9 };
enum Seite { MENUE_AUS, MENUE_START, MENUE_KACHELN, MENUE_DETAIL, MENUE_ICON,
             MENUE_HINZU, MENUE_DARSTELLUNG, MENUE_TOOLS, MENUE_RESET, MENUE_UPLOAD, MENUE_FOTO_RESET };
static enum Seite seite;
static int menue_wahl, menue_scroll, menue_n, edit_kachel;
static Bild menue_titel, menue_hilfe, menue_status, b_gear, upload_url, upload_text;
static struct { char label[144]; Bild b; } menue[49];
static char status_text[160];
static int icon_anzahl;
static char icon_liste[48][40];

static const char *HINTERGRUENDE[] = {"Standard / eigenes Bild", "Einfarbig Nacht", "Einfarbig Petrol",
                                    "Einfarbig Anthrazit", "Eigenes Bild 1", "Eigenes Bild 2", "Eigenes Bild 3", "Foto-Galerie", "Mondlandschaft"};
static const char *FARBEN[] = {"Sand", "Eisblau", "Salbei", "Flieder", "Weiß"};
static const char *GROESSEN[] = {"Kompakt", "Normal", "Groß"};
static const struct {const char *name,*id,*symbol; bool bleibt;} katalog[] = {
    {"Mini-IPTV","tv.miniiptv.app","tv",false}, {"Netflix","netflix","film",false},
    {"YouTube","youtube.leanback.v4","play",false}, {"Prime Video","amazon","klappe",false},
    {"HDMI","quellen","hdmi",false}, {"LG-Einstellungen","com.palm.app.settings","regler",true},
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
        if(id_ok(k->symbol)) {
            char p[60]; snprintf(p,sizeof p,"%.39s.png",k->symbol);
            k->eigenes=lade_bild(EIGENE,p,SYM_MAX,SYM_MAX,false);
        }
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
    if(seite==MENUE_UPLOAD && s!=MENUE_UPLOAD)photo_stop();
    seite=s; menue_wahl=menue_scroll=0; status_text[0]=0;
    if(s==MENUE_AUS) {menue_frei();if(!schlaeft&&v.stand==RUHE)lade_hintergrund();neu_zeichnen=true;return;}
    menue_bauen();
}
static void menue_oeffnen(void) { panel_offen=false; weg(&hintergrund); menue_wechsel(MENUE_START); }
static void menue_back(void) {
    switch(seite) {
    case MENUE_START: menue_wechsel(MENUE_AUS);break;
    case MENUE_DETAIL: case MENUE_HINZU: menue_wechsel(MENUE_KACHELN);break;
    case MENUE_ICON: menue_wechsel(MENUE_DETAIL);break;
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
        case 5:menue_wechsel(MENUE_AUS);break;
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
            char p[60];snprintf(p,sizeof p,"%.39s.png",k->symbol);
            k->eigenes=lade_bild(EIGENE,p,SYM_MAX,SYM_MAX,false);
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
        k->klein=text(&s_fett,k->name,27,0);k->gross=text(&s_fett,k->name,42,0);
        menue_wechsel(MENUE_KACHELN); speichern();
    } else if(seite==MENUE_DARSTELLUNG) {
        switch(i) {
        case 0:
            prefs.hintergrund=umlauf(prefs.hintergrund,delta,9);weg(&hintergrund);break;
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
    if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) {
        menue_wahl=umlauf(menue_wahl,sc==SDL_SCANCODE_UP?-1:1,menue_n);
        menue_sichtbar();neu_zeichnen=true;
    } else if(sc==482 || sc==SDL_SCANCODE_AC_BACK || sc==SDL_SCANCODE_ESCAPE) menue_back();
    else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER || sc==SDL_SCANCODE_SELECT) menue_aktion(1);
    else if(seite==MENUE_DARSTELLUNG && menue_wahl<7 && (sc==SDL_SCANCODE_LEFT||sc==SDL_SCANCODE_RIGHT)) menue_aktion(sc==SDL_SCANCODE_LEFT?-1:1);
}
static bool gear_treffer(int x,int y) {return x>=1450 && x<1824 && y>=70 && y<158;}
static bool menue_zeiger(int x,int y,bool klick) {
    if(seite==MENUE_UPLOAD){if(klick&&y>=936){menue_back();return true;}return false;}
    if(x<MENUE_X || x>=MENUE_X+MENUE_W || y<ZEILE_Y || y>=ZEILE_Y+MENUE_MAX*ZEILE_H) return false;
    int i=menue_scroll+(y-ZEILE_Y)/ZEILE_H;
    if(i>=menue_n) return false;
    if(i!=menue_wahl) {menue_wahl=i;neu_zeichnen=true;}
    if(klick) menue_aktion(1);
    return true;
}
static void menue_zeichnen(void) {
    SDL_SetRenderDrawColor(rend,10,23,31,255);SDL_RenderClear(rend);
    schreibe(menue_titel,MENUE_X,90,90,MENUE_W,WEISS,1);
    if(seite==MENUE_UPLOAD){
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
