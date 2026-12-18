#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef uint32_t Uint32;
typedef int32_t Sint32;
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "../src/stb_image.h"
typedef struct {float r,g,b,a;} Farbe;
typedef struct {char name[40],id[96],symbol[40],kanal[64];bool bleibt;int n_tasten;unsigned warte;short tasten[8];} Kachel;
typedef struct {char name[40],id[96];} Quelle;
static Kachel kachel[8];
static Quelle quelle[6];
static int n_kacheln=1,n_quellen=0;
#define EIGENE "/unused"
#include "../src/prefs.h"
#include "../src/fotogalerie.h"
static void companion_get(const char *route){(void)route;photo_text(404,"test");}
static void companion_post(const char *route,const unsigned char *body,size_t n){(void)route;(void)body;(void)n;photo_text(404,"test");}
static void request(const char *header,const unsigned char *body,size_t n,int expected){
    int f[2];assert(socketpair(AF_UNIX,SOCK_STREAM,0,f)==0);
    photo_close_client();photo_client=f[0];assert(photo_nonblock(f[0])&&photo_nonblock(f[1]));
    photo_client_end=30000;photo_listen=dup(f[1]);photo_end=60000;
    assert(send(f[1],header,strlen(header),0)==(ssize_t)strlen(header));
    photo_tick(100);
    size_t off=0;
    while(off<n){
        size_t k=n-off;if(k>8000)k=8000;
        ssize_t sent=send(f[1],body+off,k,MSG_NOSIGNAL);
        if(sent>0)off+=(size_t)sent;
        else assert(errno==EAGAIN||errno==EWOULDBLOCK);
        photo_tick(100);
    }
    for(int i=0;i<20&&photo_client>=0;i++)photo_tick(100);
    char reply[8192]={0};ssize_t r=recv(f[1],reply,sizeof reply-1,0);assert(r>0);
    int status=0;sscanf(reply,"HTTP/1.1 %d",&status);if(status!=expected)fprintf(stderr,"Unexpected %d wanted %d: %s\n",status,expected,reply);
    assert(status==expected);
    close(f[1]);close(photo_listen);photo_listen=-1;photo_close_client();
}
int main(int argc,char **argv){
    assert(argc==4);
    assert(setenv("MINILAUNCHER_DATEN",argv[1],1)==0);
    assert(prefs_probe());
    strcpy(kachel[0].name,"Mini-IPTV");strcpy(kachel[0].id,"tv.miniiptv.app");strcpy(kachel[0].symbol,"tv");
    prefs.hintergrund=7;prefs.wechsel=3;
    assert(prefs_speichern());
    char conf[700];snprintf(conf,sizeof conf,"%s/launcher-design.txt",argv[1]);
    FILE *cf=fopen(conf,"r");assert(cf);char cbuf[2048];size_t cn=fread(cbuf,1,sizeof cbuf-1,cf);
    fclose(cf);cbuf[cn]=0;assert(strstr(cbuf,"Mini-IPTV;tv.miniiptv.app;tv"));prefs_reset();prefs_parse(cbuf);
    assert(prefs.hintergrund==7&&prefs.wechsel==3);
    assert(unlink(conf)==0);
    puts("Persistent private directory and atomic settings save: OK");
    FILE *f=fopen(argv[2],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    unsigned char *b=malloc(n);assert(b&&fread(b,1,n,f)==(size_t)n);fclose(f);
    int w,h,c;assert(stbi_info_from_memory(b,n,&w,&h,&c));printf("Sample: %dx%d\n",w,h);
    assert(foto_count()==0&&foto_next(-1)==-1);
    strcpy(photo_token,"123abc");
    const char *u="http://192.168.1.25:8765/9b10df8e342b4c928263dbf09e7531aa";
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
    assert(qrcodegen_encodeText(u,tmp,photo_qr,qrcodegen_Ecc_LOW,1,QR_VERSION,qrcodegen_Mask_AUTO,true));
    int q=qrcodegen_getSize(photo_qr),sz=10;f=fopen(argv[3],"w");assert(f);
    fprintf(f,"P1\n%d %d\n",(q+8)*sz,(q+8)*sz);
    for(int y=0;y<(q+8)*sz;y++){for(int x=0;x<(q+8)*sz;x++)fprintf(f,"%d ",qrcodegen_getModule(photo_qr,x/sz-4,y/sz-4)?1:0);fputc('\n',f);}fclose(f);
    request("GET /123abc HTTP/1.1\r\nHost: local\r\n\r\n",NULL,0,200);
    request("GET /wrong HTTP/1.1\r\nHost: local\r\n\r\n",NULL,0,404);
    request("POST /123abc/image HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n",NULL,0,413);
    request("POST /123abc/image HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n",NULL,0,400);
    char req[200];snprintf(req,sizeof req,"POST /123abc/image HTTP/1.1\r\nContent-Type: application/octet-stream\r\nContent-Length: %ld\r\n\r\n",n);
    request(req,b,n,200);assert(foto_count()==1&&foto_slot==0);
    request(req,b,n,200);assert(foto_count()==2&&foto_slot==1);
    assert(foto_next(0)==1&&foto_next(1)==0);
    assert(!foto_save((unsigned char*)"fake",4));
    assert(foto_remove(0)&&foto_remove(1)&&foto_count()==0);
    free(b);puts("QR, valid/invalid HTTP, multiple image upload and gallery cycling: OK");
}
