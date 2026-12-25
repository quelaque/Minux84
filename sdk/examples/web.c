/* web.c - Web: read today's web as text, through a helper on another
 * computer joined to the modem port by a serial cable.
 *     web [address or words to search]
 * The helper (tools/m84proxy.py) fetches the page, also from https sites
 * that a 68000 could never decrypt, and sends it as lines of text; links
 * are underlined: click one to follow it.
 * File: Open Location (Command-L), Back (Command-B), Reload, Home, Quit.
 * Space or Return shows the next screen of the page, Backspace the last.  */
#include "minux84.h"

static const m84_api *os;
#define PX0 8                      /* the page on the screen */
#define PY0 40
#define PX1 494
#define PY1 318
#define LH 9
#define ROWS ((PY1-PY0-4)/LH)
#define MAXP 8200
#define MAXL 700
static char page[MAXP+1]; static int plen;
static unsigned short ls[MAXL]; static int nl, top;
static char addr[64], msg[64];

static const char *const titles[]={"File",0};
static const char *const m_file[]={"Open Location...|L","Back|B","Reload|R","Home|H","-","Quit|Q",0};
static const char *const *const items[]={m_file};

static int slen(const char*s){ int n=0; while(s[n]) n++; return n; }
static void scpy(char*d,const char*s,int m){ int i=0; while(s[i]&&i<m-1){ d[i]=s[i]; i++; } d[i]=0; }
static void num(int v,char*o){ char b[8]; int i=0,k=0; do{ b[i++]='0'+v%10; v/=10; }while(v); while(i) o[k++]=b[--i]; o[k]=0; }

/* ---- drawing ---- */
static void status(const char*s){ scpy(msg,s,64); os->fill(PX0,PY1+3,PX1+16,PY1+17,M84_WHITE); os->text2(PX0+4,PY1+5,msg,M84_FONT_SMALL,0); }
static void addr_bar(void){ os->fill(PX0,22,PX1+16,37,M84_WHITE); os->frame(PX0,22,PX1+16,37);
  os->text2(PX0+6,24,"Address:",M84_FONT_SMALL,0); os->text2(PX0+56,24,addr,M84_FONT_SMALL,0); }
static void scrollbar(void){ int x=PX1, y0=PY0, y1=PY1, k;
  os->fill(x,y0,x+16,y1,M84_WHITE); os->frame(x,y0,x+16,y1);
  os->frame(x,y0,x+16,y0+16); os->frame(x,y1-16,x+16,y1);
  for(k=0;k<5;k++){ os->fill(x+8-k,y0+5+k,x+9+k,y0+6+k,M84_BLACK); os->fill(x+8-k,y1-6-k,x+9+k,y1-5-k,M84_BLACK); }
  if(nl>ROWS){ int t0=y0+16, t1=y1-16, max=nl-ROWS, y=t0+(t1-t0-16)*top/max; os->fill(x+1,t0,x+15,t1,M84_GRAY); os->fill(x+1,y,x+15,y+16,M84_WHITE); os->frame(x,y,x+16,y+16); } }
/* lines: text without the link marks, then a line under each link's part */
static void draw_page(void){
  int r, inl=0; static char t[64];
  os->fill(PX0+1,PY0+1,PX1,PY1-1,M84_WHITE);
  { int i; for(i=0;i<ls[top]&&i<plen;i++) if(page[i]==1) inl=1; else if(page[i]==2) inl=0; }
  for(r=0;r<ROWS&&top+r<nl;r++){ int a=ls[top+r], b=top+r+1<nl?ls[top+r+1]-1:plen, k=0, i, y=PY0+3+r*LH, u0=inl?0:-1;
    for(i=a;i<b&&k<62;i++){ char c=page[i];
      if(c==1){ inl=1; u0=k; continue; }
      if(c==2){ if(u0>=0&&k>u0) os->fill(PX0+6+u0*8,y+8,PX0+6+k*8,y+9,M84_BLACK); inl=0; u0=-1; continue; }
      t[k++]=c>=32&&c<127?c:' '; }
    t[k]=0; os->text2(PX0+6,y,t,M84_FONT_MONO,0);
    if(inl&&u0>=0&&k>u0) os->fill(PX0+6+u0*8,y+8,PX0+6+k*8,y+9,M84_BLACK); }
  scrollbar(); }
static void index_lines(void){ int i; nl=0; ls[nl++]=0; for(i=0;i<plen&&nl<MAXL;i++) if(page[i]=='\n') ls[nl++]=i+1; top=0; }
static void screen_all(void){
  os->fill(0,20,512,342,M84_LTGRAY); os->menubar(titles,items); addr_bar();
  os->frame(PX0,PY0,PX1+1,PY1); os->fill(PX0+2,PY1,PX1+18,PY1+2,M84_BLACK);
  draw_page(); status(msg); }

/* ---- the cable ---- */
static void say(const char*s){ while(*s) os->ser_put(*s++); }
static int get_wait(int ticks){ unsigned long t=os->ticks()+ticks; int c,n;
  for(;;){ for(n=0;n<150;n++){ c=os->ser_get(); if(c>=0) return c; } if(os->ticks()>t) return -1; } }
static void no_answer(void){
  scpy(page,"NO ANSWER FROM THE HELPER\n=========================\n\nThe web comes to this Macintosh through a helper program\non another computer, joined to the modem port (the one with\nthe telephone sign) by a serial cable.\n\nOn that computer, run:\n\n  python3 m84proxy.py --port /dev/ttyUSB0\n\n(the name of its serial port), then choose Reload.\nThe helper is in the Minux84 SDK, folder tools.",MAXP);
  plen=slen(page); index_lines(); }
/* send a command, take in the page that comes back */
static void request(const char*cmd){
  char h[80]; int n=0,c,len=0,i,got=0; static char st[48];
  os->busy(1); status("Waiting for the page...");
  say(cmd); os->ser_put('\n');
  /* the helper sends a dot each second while it fetches the page */
  while(n<79&&(c=get_wait(n?120:300))>=0&&c!='\n'){ if(c=='.'&&!n) continue; h[n++]=c; }   /* no drawing here: the port must be read at once */
  h[n]=0;
  if(n<5||h[0]!='M'||h[1]!='8'||h[2]!='4'){ no_answer(); os->busy(0); scpy(msg,"No answer.",64); return; }
  for(i=4;h[i]>='0'&&h[i]<='9';i++) len=len*10+h[i]-'0';
  while(h[i]==' ') i++; scpy(addr,h+i,64); if(len>MAXP) len=MAXP;
  while(got<len){
    os->ser_put('+');
    int k=0; while(k<256&&got<len){ c=get_wait(300); if(c<0) break; page[got++]=c; k++; }
    if(c<0) break;
    scpy(st,"Loading... ",48); num(got,st+11); scpy(st+slen(st)," bytes",8); status(st); }
  plen=got; page[plen]=0; index_lines(); os->busy(0);
  if(got<len) scpy(msg,"The page stopped coming: choose Reload.",64);
  else { scpy(msg,"Done: ",64); num(plen,msg+6); scpy(msg+slen(msg)," bytes. Click an underlined link to follow it.",58); } }
static void go(const char*cmd){ request(cmd); addr_bar(); draw_page(); status(msg); }

/* the link under x,y: count the link marks up to that place */
static int link_at(int x,int y){
  int r=(y-PY0-3)/LH, col=(x-PX0-6)/8, i, n=0, inl=0, k=0;
  if(r<0||r>=ROWS||top+r>=nl||col<0) return 0;
  int a=ls[top+r], b=top+r+1<nl?ls[top+r+1]-1:plen;
  for(i=0;i<a;i++) if(page[i]==1){ n++; inl=1; } else if(page[i]==2) inl=0;
  for(i=a;i<b;i++){ if(page[i]==1){ n++; inl=1; continue; } if(page[i]==2){ inl=0; continue; } if(k==col) return inl?n:0; k++; }
  return 0; }
static void scroll(int d){ int t=top+d, max=nl>ROWS?nl-ROWS:0; if(t>max) t=max; if(t<0) t=0; if(t!=top){ top=t; draw_page(); } }

int main(const m84_api *api,int argc,char**argv){
  int x,y,i; static char cmd[72]; os=api;
  if(os->version<2||!os->ser_open){ os->puts("web: needs Minux84 0.4 or later\n"); return 1; }
  os->ser_open(19200);
  scpy(msg,"",64); scpy(addr,"",64); screen_all();
  cmd[0]='G'; cmd[1]=' '; cmd[2]=0; for(i=1;i<argc;i++){ if(i>1) scpy(cmd+slen(cmd)," ",2); scpy(cmd+slen(cmd),argv[i],70-slen(cmd)); }
  go(cmd);
  for(;;){
    int k=os->pollkey2();
    if(k>=0){ char c=k&0xFF;
      if(k&M84_CMD){ if(c>='a') c-=32;
        if(c=='Q') break;
        if(c=='L'){ static char b[60]; b[0]=0; if(os->ask("Address, or words to search for:",b,60)&&b[0]){ cmd[0]='G'; cmd[1]=' '; scpy(cmd+2,b,68); screen_all(); go(cmd); } else screen_all(); }
        if(c=='B') go("B"); if(c=='R') go("R"); if(c=='H') go("G "); }
      else if(c==' '||c=='\r') scroll(ROWS-1); else if(c==8) scroll(-(ROWS-1)); }
    os->mouse(&x,&y);
    if(!os->button()) continue;
    if(y<20){ int r=os->menuselect(x,y);
      if(r==0){ static char b[60]; b[0]=0; if(os->ask("Address, or words to search for:",b,60)&&b[0]){ cmd[0]='G'; cmd[1]=' '; scpy(cmd+2,b,68); screen_all(); go(cmd); continue; } }
      else if(r==1) go("B"); else if(r==2) go("R"); else if(r==3) go("G "); else if(r==5) break;
      screen_all(); continue; }
    if(x>=PX1&&x<PX1+16&&y>=PY0&&y<PY1){                 /* the scroll bar */
      do{ int d, max=nl>ROWS?nl-ROWS:1, th=PY0+16+(PY1-PY0-48)*top/max;
        d=y<PY0+16?-1:y>=PY1-16?1:y<th?-(ROWS-1):y>=th+16?ROWS-1:0;
        scroll(d); unsigned long t=os->ticks()+(d==1||d==-1?3:12); while(os->ticks()<t&&os->button()); os->mouse(&x,&y); }while(os->button());
      continue; }
    if(x>PX0&&x<PX1&&y>PY0&&y<PY1){ int n=link_at(x,y); if(n){ char b[12]; b[0]='L'; b[1]=' '; num(n,b+2); while(os->button()) os->mouse(&x,&y); go(b); continue; } }
    while(os->button()) os->mouse(&x,&y);
  }
  os->redraw();
  return 0;
}
