/* Local gallery and temporary IPv4 HTTP upload. Included after prefs.h and stb_image.
 * No daemon, no TLS bypass, no Internet contact. Session restricted to a random
 * 128-bit URL and a private IPv4 interface. Images are never sent to any AI.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include "qrcodegen.h"
#include "companion_icon.h"
enum { FOTO_MAX=12, FOTO_BYTES=3*1024*1024, FOTO_HEADER=8192,
       FOTO_PORT=8765, QR_VERSION=10 };
static const int wechsel_sekunden[]={0,20,40,60};
static int foto_slot=-1;
static Uint32 foto_bis;
static char foto_error[160];
static int photo_listen=-1, photo_client=-1, photo_neu, photo_total;
static Uint32 photo_end, photo_client_end;
static char photo_token[33], photo_url[112], photo_header[FOTO_HEADER+1];
static size_t photo_header_n, photo_body_n, photo_body_want, photo_tx_n,photo_tx_off;
static unsigned char *photo_body;
static char photo_tx[32768];
static bool companion_mode;
static char companion_path[80], companion_host[80];
static void companion_get(const char *route);
static void companion_post(const char *route,const unsigned char *body,size_t n);
static bool photo_request_ready;
static uint8_t photo_qr[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];

static void foto_name(char *name,size_t n,int i) {snprintf(name,n,"galerie-%02d.jpg",i+1);}
static bool foto_path(char *path,size_t n,int i) {
    char name[32];foto_name(name,sizeof name,i);
    int w=snprintf(path,n,"%s/%s",prefs_ordner(),name);
    return w>=0&&(size_t)w<n;
}
static bool foto_exists(int i) {
    char p[700]; struct stat st;
    return i>=0&&i<FOTO_MAX&&foto_path(p,sizeof p,i)&&!lstat(p,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&st.st_size<=FOTO_BYTES;
}
static int foto_count(void) {int n=0;for(int i=0;i<FOTO_MAX;i++) n+=foto_exists(i);return n;}
static int foto_next(int after) {
    for(int k=1;k<=FOTO_MAX;k++) {int i=(after+k+FOTO_MAX)%FOTO_MAX;if(foto_exists(i))return i;}
    return -1;
}
static bool foto_remove(int i) {
    char p[700];return foto_exists(i)&&foto_path(p,sizeof p,i)&&!unlink(p);
}
/* Save only a successfully decoded JPEG within fixed dimensions. No sender
 * filename is accepted; each upload fills an empty numbered slot. */
static bool foto_save(const unsigned char *d,size_t n) {
    int w,h,c;
    if(n<4||n>FOTO_BYTES||d[0]!=0xff||d[1]!=0xd8||
       !stbi_info_from_memory(d,(int)n,&w,&h,&c)||w<1||h<1||w>1920||h>1080) {
        snprintf(foto_error,sizeof foto_error,"Nur JPEG bis 1920 x 1080 und 3 MB.");return false;
    }
    unsigned char *px=stbi_load_from_memory(d,(int)n,&w,&h,&c,3);
    if(!px){snprintf(foto_error,sizeof foto_error,"Bild ist beschädigt.");return false;}
    stbi_image_free(px);
    int slot=-1;
    char to[700],tmp[700];
    for(int i=0;i<FOTO_MAX;i++) {
        struct stat st;
        if(!foto_path(to,sizeof to,i))break;
        if(lstat(to,&st)<0&&errno==ENOENT) {slot=i;break;}
    }
    if(slot<0) {snprintf(foto_error,sizeof foto_error,"Galerie voll (12 Bilder).");return false;}
    int l=snprintf(tmp,sizeof tmp,"%s/.foto-XXXXXX",prefs_ordner());
    if(l<0||(size_t)l>=sizeof tmp){snprintf(foto_error,sizeof foto_error,"Speicherpfad zu lang.");return false;}
    if(!prefs_bereit()){snprintf(foto_error,sizeof foto_error,"Bildordner: %s (%d)",strerror(errno),errno);return false;}
    int fd=mkstemp(tmp);
    if(fd<0) {snprintf(foto_error,sizeof foto_error,"Bildordner: %s (%d)",strerror(errno),errno);return false;}
    FILE *f=fdopen(fd,"wb");bool ok=false;
    if(f) {
        ok=fwrite(d,1,n,f)==n&&fflush(f)==0&&fsync(fd)==0;
        if(fclose(f)!=0)ok=false;
    } else close(fd);
    if(ok) {
        struct stat st;
        /* Fixed slot, never replace pre-existing files or symbolic links. */
        if(lstat(to,&st)==0||errno!=ENOENT||rename(tmp,to)!=0)ok=false;
    }
    if(!ok) {unlink(tmp);snprintf(foto_error,sizeof foto_error,"Speichern fehlgeschlagen.");return false;}
    foto_slot=slot;foto_error[0]=0;return true;
}
static bool photo_nonblock(int fd) {
    int flags=fcntl(fd,F_GETFL,0);
    return flags>=0&&fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0;
}
static void photo_close_client(void) {
    if(photo_client>=0)close(photo_client);
    photo_client=-1;free(photo_body);photo_body=NULL;
    photo_header_n=photo_body_n=photo_body_want=photo_tx_n=photo_tx_off=0;
    photo_request_ready=false;
}
static void photo_stop(void) {
    photo_close_client();if(photo_listen>=0)close(photo_listen);
    photo_listen=-1;photo_url[0]=photo_token[0]=0;photo_end=0;companion_mode=false;
}
static bool private_v4(uint32_t n) {
    n=ntohl(n);
    return (n>>24)==10||(n>>20)==0xac1||(n>>16)==0xc0a8;
}
static bool photo_addr(struct in_addr *a) {
    struct ifaddrs *list=NULL;if(getifaddrs(&list)!=0)return false;
    int score=0;
    for(struct ifaddrs *p=list;p;p=p->ifa_next) if(p->ifa_addr&&p->ifa_addr->sa_family==AF_INET
        &&(p->ifa_flags&IFF_UP)&&!(p->ifa_flags&IFF_LOOPBACK)){
        struct in_addr v=((struct sockaddr_in *)p->ifa_addr)->sin_addr;
        if(!private_v4(v.s_addr))continue;
        int s=1;
        if((ntohl(v.s_addr)>>16)==0xc0a8)s=2;
        if(s>score){*a=v;score=s;}
    }
    freeifaddrs(list);return score>0;
}
static bool photo_start(Uint32 now) {
    photo_stop();photo_total=foto_count();photo_neu=0;
    if(!prefs_probe()){
        snprintf(foto_error,sizeof foto_error,"Bildspeicher gesperrt: %s (%d)",strerror(errno),errno);
        return false;
    }
    struct sockaddr_in addr;memset(&addr,0,sizeof addr);addr.sin_family=AF_INET;
    if(!photo_addr(&addr.sin_addr)){snprintf(foto_error,sizeof foto_error,"Keine Heimnetz-IPv4 gefunden.");return false;}
    unsigned char r[16];FILE *f=fopen("/dev/urandom","rb");
    if(!f){snprintf(foto_error,sizeof foto_error,"Kein sicherer Sitzungsschlüssel.");return false;}
    size_t count=fread(r,1,sizeof r,f);fclose(f);if(count!=sizeof r){snprintf(foto_error,sizeof foto_error,"Sitzungsschlüssel nicht lesbar.");return false;}
    for(size_t i=0;i<sizeof r;i++)snprintf(photo_token+i*2,3,"%02x",(unsigned)r[i]);
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0){snprintf(foto_error,sizeof foto_error,"Netzwerkzugriff nicht verfügbar.");return false;}
    addr.sin_port=htons(FOTO_PORT);
    if(bind(fd,(struct sockaddr *)&addr,sizeof addr)!=0) {
        addr.sin_port=0; /* use an available port instead */
        if(bind(fd,(struct sockaddr *)&addr,sizeof addr)!=0) {close(fd);snprintf(foto_error,sizeof foto_error,"TV erlaubt den Upload-Port nicht.");return false;}
    }
    socklen_t len=sizeof addr;
    if(!photo_nonblock(fd)||listen(fd,3)!=0||getsockname(fd,(struct sockaddr *)&addr,&len)!=0) {
        close(fd);snprintf(foto_error,sizeof foto_error,"Upload-Dienst konnte nicht starten.");return false;
    }
    char ip[INET_ADDRSTRLEN];if(!inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof ip)){close(fd);return false;}
    snprintf(photo_url,sizeof photo_url,"http://%s:%u/%s",ip,(unsigned)ntohs(addr.sin_port),photo_token);
    uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
    if(!qrcodegen_encodeText(photo_url,temp,photo_qr,qrcodegen_Ecc_LOW,1,QR_VERSION,qrcodegen_Mask_AUTO,true)){
        close(fd);snprintf(foto_error,sizeof foto_error,"QR-Code konnte nicht erstellt werden.");return false;
    }
    photo_listen=fd;photo_end=now+300000u;foto_error[0]=0;return true;
}
static const char photo_html[]=
"<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
"<meta name=referrer content=no-referrer><title>LG Foto-Upload</title><style>"
"body{background:#0b1522;color:#fff;font:17px system-ui;margin:0;padding:28px;max-width:620px}"
"h1{font-size:30px;margin:12px 0}p{color:#b4c6d6;line-height:1.55}input,button{box-sizing:border-box;display:block;width:100%;margin:16px 0;padding:16px;border:0;border-radius:12px;font:inherit}"
"input{background:#1b2b40;color:#fff}button{background:#a9d8fa;color:#071521;font-weight:700}button:disabled{opacity:.5}#s{white-space:pre-wrap}"
"</style><h1>Hintergrundbilder</h1><p>Wähle bis zu 12 Bilder. Fotos werden auf dem iPhone verkleinert und direkt an den LG übertragen. Kein Cloud-Upload.</p>"
"<input id=f type=file accept='image/*' multiple><button id=b>Zum Fernseher senden</button><p id=s role=status></p>"
"<script>"
"const f=document.querySelector('#f'),b=document.querySelector('#b'),s=document.querySelector('#s');"
"async function bild(file){let u=URL.createObjectURL(file);try{const im=new Image();im.src=u;await im.decode();"
"const k=Math.min(1280/im.naturalWidth,720/im.naturalHeight,1),c=document.createElement('canvas');"
"c.width=Math.max(1,Math.round(im.naturalWidth*k));c.height=Math.max(1,Math.round(im.naturalHeight*k));"
"const x=c.getContext('2d');x.fillStyle='#101820';x.fillRect(0,0,c.width,c.height);x.drawImage(im,0,0,c.width,c.height);"
"return await new Promise((ok,no)=>c.toBlob(z=>z?ok(z):no(Error('Bildformat')),'image/jpeg',.84));"
"}finally{URL.revokeObjectURL(u)}}"
"b.onclick=async()=>{if(!f.files.length){s.textContent='Bitte Bilder auswählen.';return}b.disabled=true;s.textContent='';"
"try{for(const a of Array.from(f.files).slice(0,12)){s.textContent+='Sende '+a.name+' … ';try{const j=await bild(a);"
"const r=await fetch(location.pathname+'/image',{method:'POST',headers:{'Content-Type':'application/octet-stream'},body:j,cache:'no-store'});"
"const t=await r.text();s.textContent+=r.ok?'OK: '+t+'\\n':'Nicht gespeichert: '+t+'\\n';if(r.status===409)break;"
"}catch(e){s.textContent+='Fehler. Bitte JPEG/PNG versuchen.\\n'}}}finally{b.disabled=false}};"
"</script></html>";
static void photo_reply_bytes(int code,const char *type,const void *body,size_t len) {
    const char *reason=code==200?"OK":code==403?"Forbidden":code==404?"Not Found":code==409?"Conflict":code==413?"Payload Too Large":"Bad Request";
    int n=snprintf(photo_tx,sizeof photo_tx,"HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n\r\n",code,reason,type,len);
    photo_tx_n=photo_tx_off=0;
    if(n<=0||(size_t)n>=sizeof photo_tx||len>sizeof photo_tx-(size_t)n){photo_close_client();return;}
    memcpy(photo_tx+n,body,len);photo_tx_n=(size_t)n+len;
}
static void photo_reply(int code,const char *type,const char *body){photo_reply_bytes(code,type,body,strlen(body));}
static void photo_text(int code,const char *t){photo_reply(code,"text/plain; charset=utf-8",t);}
static void photo_finish_upload(void){
    if(companion_mode){companion_post(companion_path,photo_body,photo_body_want);return;}
    if(foto_save(photo_body,photo_body_want)){
        photo_neu++;photo_total=foto_count();
        char t[80];snprintf(t,sizeof t,"%d von %d Plätzen belegt",photo_total,FOTO_MAX);photo_text(200,t);
    }else photo_text(foto_count()>=FOTO_MAX?409:400,foto_error);
}
/* Parse complete header. No chunked transfer, no file names, no routing except
 * this session's two paths. Sender body is a single JPEG (one image/request). */
static void photo_request(char *end) {
    char method[8],path[128],vers[12],want[64];
    if(sscanf(photo_header,"%7s %127s %11s",method,path,vers)!=3||strncmp(vers,"HTTP/1.",7)){
        photo_text(400,"Ungültige Anfrage.");return;
    }
    snprintf(want,sizeof want,"/%s",photo_token);
    if(companion_mode) {
        size_t k=strlen(want);
        bool icon_request=!strcmp(method,"GET")&&!strcmp(path,"/remote-icon.png");
        if(!icon_request&&(strncmp(path,want,k)||(path[k]&&path[k]!='/'))){photo_text(404,"Sitzung nicht gefunden.");return;}
        const char *route=icon_request?"":path+k;
        /* Host and Origin binding protects against DNS rebinding / cross-site requests.
           The random QR URL is the bearer secret; it is never sent to weather APIs. */
        bool host=false,origin=false,origin_seen=false,invalid=false;
        char expected[100];snprintf(expected,sizeof expected,"http://%s",companion_host);
        char *line=strstr(photo_header,"\r\n");
        if(!line){photo_text(400,"Header fehlt.");return;}
        for(char *p=line+2;p<end;) {
            char *q=strstr(p,"\r\n");if(!q||q>end)break;
            if(!strncasecmp(p,"Host:",5)){
                char *v=p+5;while(v<q&&(*v==' '||*v=='\t'))v++;
                if(host||q-v!=(ptrdiff_t)strlen(companion_host)||memcmp(v,companion_host,strlen(companion_host)))invalid=true;
                host=true;
            }else if(!strncasecmp(p,"Origin:",7)){
                char *v=p+7;while(v<q&&(*v==' '||*v=='\t'))v++;
                if(origin_seen)invalid=true;origin_seen=true;
                origin=(q-v==(ptrdiff_t)strlen(expected)&&!memcmp(v,expected,strlen(expected)));
            }else if(!strncasecmp(p,"Sec-Fetch-Site:",15)){
                char *v=p+15;while(v<q&&(*v==' '||*v=='\t'))v++;
                if(!strcmp(method,"POST")&&q-v==10&&!memcmp(v,"cross-site",10))invalid=true;
            }
            p=q+2;
        }
        if(!host||invalid||(origin_seen&&!origin)||(!strcmp(method,"POST")&&!origin)){photo_text(403,"Nur dieselbe lokale Companion-Seite.");return;}
        if(icon_request){photo_reply_bytes(200,"image/png",companion_icon,sizeof companion_icon);return;}
        if(!strcmp(method,"GET")){companion_get(route);return;}
        if(strcmp(method,"POST")||strlen(route)>=sizeof companion_path||
           (strcmp(route,"/action")&&strncmp(route,"/icon/",6)&&strcmp(route,"/photo"))){
            photo_text(404,"Unbekannter Befehl.");return;
        }
        snprintf(companion_path,sizeof companion_path,"%s",route);
    }else{
        if(!strcmp(method,"GET")&&!strcmp(path,want)){photo_reply(200,"text/html; charset=utf-8",photo_html);return;}
        snprintf(want,sizeof want,"/%s/image",photo_token);
        if(strcmp(method,"POST")||strcmp(path,want)){photo_text(404,"Sitzung nicht gefunden.");return;}
        if(foto_count()>=FOTO_MAX){photo_text(409,"Galerie voll.");return;}
    }
    size_t body_len=0;bool got_len=false,bad=false;
    char *start=strstr(photo_header,"\r\n");
    if(!start){photo_text(400,"Ungültiger Header.");return;}
    for(char *p=start+2;p<end;){
        char *q=strstr(p,"\r\n");if(!q||q>end)break;
        if(!strncasecmp(p,"Content-Length:",15)){
            char *v=p+15;while(v<q&&(*v==' '||*v=='\t'))v++;
            if(v==q||got_len)bad=true;
            size_t k=0;
            for(;v<q&&*v>='0'&&*v<='9';v++){
                k=k*10+(unsigned)(*v-'0');if(k>(size_t)(companion_mode&& !strcmp(companion_path,"/action")?512:FOTO_BYTES)){photo_text(413,"Bild zu groß.");return;}
            }
            while(v<q&&(*v==' '||*v=='\t'))v++;
            if(v!=q)bad=true;
            body_len=k;got_len=true;
        }else if(!strncasecmp(p,"Transfer-Encoding:",18))bad=true;
        p=q+2;
    }
    if(bad||!got_len||body_len<(companion_mode?1:4)){photo_text(400,"Content-Length fehlt oder ungültig.");return;}
    if(companion_mode&&!strncmp(companion_path,"/icon/",6)&&body_len>1048576){photo_text(413,"Symbol zu groß.");return;}
    photo_body=malloc(body_len);if(!photo_body){photo_text(400,"Nicht genügend Speicher.");return;}
    photo_body_want=body_len;photo_request_ready=true;
    size_t offset=(size_t)(end+4-photo_header), rem=photo_header_n-offset;
    if(rem>photo_body_want){photo_text(400,"Ungültige Bildgröße.");return;}
    memcpy(photo_body,photo_header+offset,rem);photo_body_n=rem;
    if(photo_body_n==photo_body_want)photo_finish_upload();
}
/* Non-blocking, bounded work in the existing UI loop, only when upload page is open. */
static int photo_tick(Uint32 now){
    if(photo_listen<0)return 0;
    if((Sint32)(now-photo_end)>=0){photo_stop();snprintf(foto_error,sizeof foto_error,"Upload-Sitzung abgelaufen.");return -1;}
    int old=photo_neu;
    if(photo_client<0){
        struct sockaddr_in peer;socklen_t n=sizeof peer;
        int fd=accept(photo_listen,(struct sockaddr *)&peer,&n);
        if(fd<0)return 0;
        if(!private_v4(peer.sin_addr.s_addr)||!photo_nonblock(fd)){close(fd);return 0;}
        photo_client=fd;photo_client_end=now+30000u;
    }
    if((Sint32)(now-photo_client_end)>=0){photo_close_client();return 0;}
    if(photo_tx_n){
        ssize_t n=send(photo_client,photo_tx+photo_tx_off,photo_tx_n-photo_tx_off,MSG_NOSIGNAL);
        if(n>0){photo_tx_off+=(size_t)n;if(photo_tx_off==photo_tx_n)photo_close_client();}
        else if(n==0|| (errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))photo_close_client();
        return 0;
    }
    if(!photo_request_ready){
        size_t remain=FOTO_HEADER-photo_header_n;
        if(!remain){photo_text(400,"Header zu lang.");return 0;}
        ssize_t n=recv(photo_client,photo_header+photo_header_n,remain,0);
        if(n>0){
            photo_header_n+=(size_t)n;photo_header[photo_header_n]=0;
            char *end=strstr(photo_header,"\r\n\r\n");
            if(end)photo_request(end);
        }else if(n==0||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))photo_close_client();
    }else if(photo_body_n<photo_body_want){
        size_t left=photo_body_want-photo_body_n;if(left>65536)left=65536;
        ssize_t n=recv(photo_client,photo_body+photo_body_n,left,0);
        if(n>0){photo_body_n+=(size_t)n;if(photo_body_n==photo_body_want)photo_finish_upload();}
        else if(n==0||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))photo_close_client();
    }
    return photo_neu-old;
}
