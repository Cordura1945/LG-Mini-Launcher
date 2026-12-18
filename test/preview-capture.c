/* Testhaken: spielt Tasten ein und speichert Bilder, ohne den Launcher zu aendern. */
#define _GNU_SOURCE
#include <SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
time_t time(time_t *p) {const char *v=getenv("PREVIEW_TIME"); static time_t(*real)(time_t*); if(!real)*(void**)&real=dlsym(RTLD_NEXT,"time"); if(!v)return real(p); time_t t=(time_t)strtoll(v,NULL,10);if(p)*p=t;return t;}
static unsigned char bild[1920*1080*3]; static int bilder, nickerchen;
void SDL_RenderPresent(SDL_Renderer *r){ static void(*f)(SDL_Renderer*); if(!f)*(void**)&f=dlsym(RTLD_NEXT,"SDL_RenderPresent");
  SDL_RenderReadPixels(r,NULL,SDL_PIXELFORMAT_RGB24,bild,1920*3); bilder++; f(r);}
void SDL_Delay(Uint32 ms){ static void(*f)(Uint32); if(!f)*(void**)&f=dlsym(RTLD_NEXT,"SDL_Delay"); nickerchen++; f(ms);}
static Uint32 bis; static char *sk; static int da;
static int sc(const char*n){ return !strcmp(n,"RECHTS")?79:!strcmp(n,"LINKS")?80:!strcmp(n,"HOCH")?82:!strcmp(n,"RUNTER")?81:!strcmp(n,"OK")?40:!strcmp(n,"ZEIGERAN")?484:482; }
int SDL_PollEvent(SDL_Event *e){
  static int(*f)(SDL_Event*); if(!f)*(void**)&f=dlsym(RTLD_NEXT,"SDL_PollEvent");
  SDL_Event weg; while(f(&weg)){}
  if(!da){da=1;char*x=getenv("TEST"); sk=strdup(x?x:""); bis=SDL_GetTicks()+250;}
  if(SDL_GetTicks()<bis) return 0;
  char *a=strsep(&sk,"; "); if(!a) return 0; if(!*a) return 0;
  char n[64]=""; int x=0,y=0; memset(e,0,sizeof*e);
  if(sscanf(a,"warte:%d",&x)==1){bis=SDL_GetTicks()+x;return 0;}
  if(sscanf(a,"bild:%63s",n)==1){char p[200];snprintf(p,200,"%s/%s.ppm",getenv("ZIEL"),n);FILE*o=fopen(p,"wb");fprintf(o,"P6\n1920 1080\n255\n");fwrite(bild,1,sizeof bild,o);fclose(o);fprintf(stderr,"[test] bild %s (%d gezeichnet, %d Pausen)\n",n,bilder,nickerchen);return 0;}
  if(sscanf(a,"taste:%63s",n)==1){e->type=SDL_KEYDOWN;e->key.keysym.scancode=sc(n);e->key.state=1;bis=SDL_GetTicks()+20;
    if(getenv("LGFELD")){Uint32*w=(Uint32*)e;w[6]=w[5];w[5]=w[4];w[4]=0x7e4b0001|(getenv("WDH")?256:0);w[3]=atoi(getenv("LGFELD"));}return 1;}
  if(sscanf(a,"zeiger:%d,%d",&x,&y)==2){e->type=SDL_MOUSEMOTION;e->motion.x=x;e->motion.y=y;return 1;}
  if(sscanf(a,"klick:%d,%d",&x,&y)==2){e->type=SDL_MOUSEBUTTONDOWN;e->button.button=1;e->button.x=x;e->button.y=y;return 1;}
  if(!strcmp(a,"fokusweg")){e->type=SDL_WINDOWEVENT;e->window.event=SDL_WINDOWEVENT_FOCUS_LOST;return 1;}
  if(!strcmp(a,"verdeckt")){e->type=SDL_WINDOWEVENT;e->window.event=SDL_WINDOWEVENT_MINIMIZED;return 1;}
  if(!strcmp(a,"fokusda")){e->type=SDL_WINDOWEVENT;e->window.event=SDL_WINDOWEVENT_FOCUS_GAINED;return 1;}
  if(!strcmp(a,"ram")){char z[200];FILE*s=fopen("/proc/self/status","r");while(s&&fgets(z,200,s))if(!strncmp(z,"VmRSS",5)||!strncmp(z,"VmHWM",5))fprintf(stderr,"[test] %s",z);if(s)fclose(s);return 0;}
  if(!strcmp(a,"ende")){e->type=SDL_QUIT;return 1;}
  fprintf(stderr,"[test] unbekannt: %s\n",a); return 0;}
