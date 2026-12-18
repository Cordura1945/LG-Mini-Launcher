/* The native webOS jail mounts /media/internal read-only.
 * Store private persistent app data in /media/developer, not /tmp.
 * The old configuration remains a read-only migration source.
 */
#include <errno.h>
#include <sys/stat.h>
#define PREFS_ALT EIGENE "/protokoll"
#define PREFS_NEU "/media/developer/tv.minilauncher.app-data"
static struct {int hintergrund,farbe,groesse,anim,uhr,stil,wechsel,foto;} prefs={1,1,1,0,1,0,2,0};
static void prefs_reset(void){prefs.hintergrund=1;prefs.farbe=1;prefs.groesse=1;prefs.anim=0;prefs.uhr=1;prefs.stil=0;prefs.wechsel=2;prefs.foto=0;}
static Farbe akzent(void) {
    static const Farbe farben[]={{1,.851f,.690f,1},{.67f,.85f,.97f,1},{.69f,.86f,.72f,1},{.85f,.75f,.96f,1},{.95f,.97f,1,1}};
    return farben[prefs.farbe];
}
static const char *prefs_ordner(void) {
    const char *p=getenv("MINILAUNCHER_DATEN");
    return p&&*p?p:PREFS_NEU;
}
static bool prefs_bereit(void) {
    const char *o=prefs_ordner();
    struct stat st;
    if(lstat(o,&st)!=0) {
        if(errno!=ENOENT||mkdir(o,0700)!=0)return false;
        if(lstat(o,&st)!=0)return false;
    }
    if(!S_ISDIR(st.st_mode)){errno=ENOTDIR;return false;}
    if(st.st_uid!=geteuid()){errno=EACCES;return false;}
    return true;
}
/* Test the same operation as a real save, before exposing a QR session. */
static bool prefs_probe(void) {
    if(!prefs_bereit())return false;
    char tmp[700];
    int n=snprintf(tmp,sizeof tmp,"%s/.probe-XXXXXX",prefs_ordner());
    if(n<0||(size_t)n>=sizeof tmp){errno=ENAMETOOLONG;return false;}
    int fd=mkstemp(tmp);
    if(fd<0)return false;
    bool ok=write(fd,"ok",2)==2;
    int err=ok?0:errno;
    if(close(fd)!=0&&ok){ok=false;err=errno;}
    if(unlink(tmp)!=0&&ok){ok=false;err=errno;}
    if(!ok)errno=err;
    return ok;
}
static void prefs_parse(const char *t) {
    const char *p=t;
    while(*p) {
        int v=-1;
        if(sscanf(p,"# hintergrund=%d",&v)==1&&v>=0&&v<9)prefs.hintergrund=v==8?0:v; /* 8 war kurz die "Mondlandschaft" */
        if(sscanf(p,"# farbe=%d",&v)==1&&v>=0&&v<5)prefs.farbe=v;
        if(sscanf(p,"# groesse=%d",&v)==1&&v>=0&&v<3)prefs.groesse=v;
        if(sscanf(p,"# anim=%d",&v)==1&&v>=0&&v<2)prefs.anim=v;
        if(sscanf(p,"# uhr=%d",&v)==1&&v>=0&&v<2)prefs.uhr=v;
        if(sscanf(p,"# stil=%d",&v)==1&&v>=0&&v<2)prefs.stil=v;
        if(sscanf(p,"# wechsel=%d",&v)==1&&v>=0&&v<4)prefs.wechsel=v;
        if(sscanf(p,"# foto=%d",&v)==1&&v>=0&&v<12)prefs.foto=v;
        p=strchr(p,'\n');if(!p)break;p++;
    }
}
static bool prefs_speichern(void) {
    if(!prefs_bereit())return false;
    char ziel[700],tmp[700]; const char *o=prefs_ordner();
    if(snprintf(ziel,sizeof ziel,"%s/launcher-design.txt",o)>=(int)sizeof ziel ||
       snprintf(tmp,sizeof tmp,"%s/.launcher-design-XXXXXX",o)>=(int)sizeof tmp) return false;
    int fd=mkstemp(tmp); if(fd<0) return false;
    FILE *f=fdopen(fd,"w"); if(!f){close(fd);unlink(tmp);return false;}
    fprintf(f,"# Mini-Launcher Gestaltung\n# hintergrund=%d\n# farbe=%d\n# groesse=%d\n# anim=%d\n# uhr=%d\n# stil=%d\n# wechsel=%d\n# foto=%d\n",
            prefs.hintergrund,prefs.farbe,prefs.groesse,prefs.anim,prefs.uhr,prefs.stil,prefs.wechsel,prefs.foto);
    for(int i=0;i<n_kacheln;i++) {
        const Kachel *k=&kachel[i];
        if(*k->kanal) {
            fprintf(f,"%s;sender:%s;%s",k->name,k->kanal,k->symbol);
            if(k->n_tasten) {
                fprintf(f,";tasten %u",(unsigned)(k->warte/1000));
                static const struct {short code;const char *name;} codes[]={
                    {398,"rot"},{399,"gruen"},{400,"gelb"},{401,"blau"},{28,"ok"},
                    {106,"rechts"},{105,"links"},{103,"hoch"},{108,"runter"},{412,"zurueck"}};
                for(int j=0;j<k->n_tasten;j++) for(size_t n=0;n<sizeof codes/sizeof *codes;n++)
                    if(k->tasten[j]==codes[n].code) fprintf(f," %s",codes[n].name);
            }
            fputc('\n',f);
        } else fprintf(f,"%s;%s;%s%s\n",k->name,k->id,k->symbol,k->bleibt?";bleibt":"");
    }
    for(int i=0;i<n_quellen;i++)fprintf(f,"> %s;%s\n",quelle[i].name,quelle[i].id);
    bool ok=!ferror(f)&&fflush(f)==0&&fsync(fd)==0;
    if(fclose(f)!=0)ok=false;
    if(ok&&rename(tmp,ziel)!=0)ok=false;
    if(!ok)unlink(tmp);
    return ok;
}
