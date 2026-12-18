/* Compile against a regular SDL2; no TV/Cloud connection. */
#define main launcher_main
#include "../src/main.c"
#undef main
#include <assert.h>
static void req(const char *method,const char *path,const char *host,const char *origin,const void *body,size_t n,int expected){
    int f[2];assert(!socketpair(AF_UNIX,SOCK_STREAM,0,f));photo_close_client();
    photo_client=f[0];photo_listen=dup(f[1]);assert(photo_nonblock(f[0])&&photo_nonblock(f[1]));photo_client_end=60000;photo_end=60000;
    char h[600];int z=snprintf(h,sizeof h,"%s %s HTTP/1.1\r\nHost: %s\r\n%s%s%sContent-Length: %zu\r\n\r\n",method,path,host,origin?"Origin: ":"",origin?origin:"",origin?"\r\n":"",n);
    assert(send(f[1],h,z,0)==z);photo_tick(100);
    size_t off=0;
    while(off<n&&photo_client>=0&&!photo_tx_n){size_t k=n-off;if(k>8000)k=8000;ssize_t a=send(f[1],(const char*)body+off,k,MSG_NOSIGNAL);if(a>0)off+=(size_t)a;else assert(errno==EAGAIN||errno==EWOULDBLOCK);photo_tick(100);}
    char reply[35000]={0};size_t readn=0;
    for(int i=0;i<50;i++){if(photo_client>=0)photo_tick(100);ssize_t a=recv(f[1],reply+readn,sizeof reply-1-readn,0);if(a>0)readn+=(size_t)a;if(photo_client<0&&a<0)break;}
    int status=0;sscanf(reply,"HTTP/1.1 %d",&status);if(status!=expected)fprintf(stderr,"got %d expected %d: %.300s\n",status,expected,reply);assert(status==expected);
    close(f[1]);close(photo_listen);photo_listen=-1;photo_close_client();
}
static const char* host="192.168.1.25:8765",*origin="http://192.168.1.25:8765";
static void action(const char *t,int code){req("POST","/secret/action",host,origin,t,strlen(t),code);}
static char mock_uri[256],mock_payload[280];
static int mock_calls;
static int mock_call(const char *uri,const char *payload,HContext *c){(void)c;snprintf(mock_uri,sizeof mock_uri,"%s",uri);snprintf(mock_payload,sizeof mock_payload,"%s",payload);mock_calls++;return 0;}
static const char *mock_text(void *m){return (const char *)m;}
int main(int argc,char **argv){
    assert(argc==4);
    setenv("MINILAUNCHER_DATEN",argv[1],1);snprintf(appordner,sizeof appordner,"%s",argv[2]);
    assert(!SDL_Init(SDL_INIT_VIDEO));fenster=SDL_CreateWindow("test",0,0,W,H,0);assert(fenster);rend=SDL_CreateRenderer(fenster,-1,SDL_RENDERER_SOFTWARE);assert(rend);
    assert(lade_schrift(&s_uhr,"uhr.ttf")&&lade_schrift(&s_text,"text.ttf")&&lade_schrift(&s_fett,"fett.ttf"));
    assert(prefs_probe());char t[]="YouTube;youtube.leanback.v4;play\nNetflix;netflix;film\nApps;bibliothek;app\n> HDMI 1;com.webos.app.hdmi1\n";lies_kacheln(t);baue();
    assert(prefs_speichern());companion_mode=true;strcpy(photo_token,"secret");strcpy(companion_host,host);
    req("GET","/secret",host,NULL,NULL,0,200);req("GET","/remote-icon.png",host,NULL,NULL,0,200);req("POST","/remote-icon.png",host,origin,"x",1,404);req("GET","/secret/state",host,NULL,NULL,0,200);
    req("GET","/wrong",host,NULL,NULL,0,404);req("GET","/secret/state","evil.test",NULL,NULL,0,403);
    req("POST","/secret/action",host,"http://evil.test","key home",8,403);req("POST","/secret/action",host,NULL,"key home",8,403);
    unsigned old=comp_rev();char cmd[200];snprintf(cmd,sizeof cmd,"move %u 0 1",old);action(cmd,200);assert(!strcmp(kachel[1].id,"youtube.leanback.v4"));action(cmd,409);
    snprintf(cmd,sizeof cmd,"style %u farbe 2",comp_rev());action(cmd,200);assert(prefs.farbe==2);
    snprintf(cmd,sizeof cmd,"style %u farbe 99",comp_rev());action(cmd,400);assert(prefs.farbe==2);
    char path[80];snprintf(path,sizeof path,"/secret/icon/%u/1",comp_rev());
    req("POST",path,host,origin,"fake",4,400);
    FILE *f=fopen(argv[3],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);unsigned char *image=malloc(n);assert(image&&fread(image,1,n,f)==(size_t)n);fclose(f);
    req("POST",path,host,origin,image,(size_t)n,200);assert(comp_icon_name(kachel[1].symbol)&&kachel[1].eigenes.t);free(image);
    snprintf(cmd,sizeof cmd,"reset %u 1",comp_rev());action(cmd,200);assert(!comp_icon_name(kachel[1].symbol));
    action("weather\n51.2\n10.4\nTestort",200);assert(wetter_aktiv&&!strcmp(wetter.ort,"Testort"));
    action("weather\n910\n10.4\nUnbekannt",400);
    Wetter w={0};assert(wetter_decode("{\"current\":{\"temperature_2m\":4.5,\"weather_code\":3}}",&w)&&w.temp==4.5&&w.code==3);
    assert(!wetter_decode("{\"current\":{\"temperature_2m\":-300,\"weather_code\":3}}",&w));
    action("weather-off",200);assert(!wetter_aktiv);
    action("key right",200);assert(comp_pending_kind==1);companion_dispatch();assert(wahl==2);
    action("key power",400);
    comp_last_key=0;menue_wechsel(MENUE_COMPANION);action("key up",200);companion_dispatch();assert(mond_an&&seite==MENUE_AUS);
    comp_last_key=0;action("key up",200);companion_dispatch();assert(!mond_an);mond_frei();
    a_sperre=SDL_CreateMutex();h_ruf=mock_call;h_text=mock_text;
    const char *keys[]={"key volup","key voldown","key mute"};const char *codes[]={"115","114","113"};
    for(int i=0;i<3;i++){comp_last_key=0;action(keys[i],200);companion_dispatch();assert(comp_volume_pending&&strcmp(mock_uri,HOMEBREW)==0&&strstr(mock_payload,codes[i])&&strstr(mock_payload,"luna-send -n 1 -w 2000"));
        Antwort a={.art=A_COMPANION,.weg=Q_HOMEBREW,.vorgang=comp_volume_seq,.ok=true};
        strcpy(a.roh,"{\"returnValue\":true,\"stdoutString\":\"{\"returnValue\":true}\"}");companion_volume_answer(&a);assert(!comp_volume_pending&&strstr(comp_volume_status,"bestätigt"));}
    comp_last_key=0;action("key volup",200);companion_dispatch();int count=mock_calls;
    Antwort a={.art=A_COMPANION,.weg=Q_HOMEBREW,.vorgang=comp_volume_seq};strcpy(a.roh,"{\"returnValue\":false}");companion_volume_answer(&a);
    assert(comp_volume_pending&&mock_calls==count+1&&!strcmp(mock_uri,NETZTASTE));
    a.weg=Q_DIREKT;companion_volume_answer(&a);assert(!comp_volume_pending&&mock_calls==count+1);
    comp_last_key=0;action("key mute",200);companion_dispatch();count=mock_calls;companion_volume_tick(comp_volume_since+5000);assert(!comp_volume_pending&&mock_calls==count);
    puts("V52: QR icon GET only, Up opens/closes Moon, 3 fixed Homebrew commands, explicit rejection fallback and no timeout repeat: OK");
    puts("Companion URL, session token, Host/Origin checks, stale revision, move, style, image upload/reset, weather and remote navigation: OK");
    photo_stop();SDL_DestroyRenderer(rend);SDL_DestroyWindow(fenster);SDL_Quit();return 0;
}
