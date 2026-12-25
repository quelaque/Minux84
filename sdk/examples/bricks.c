/* bricks.c - Bricks: keep the ball in play with the paddle and knock out
 * the wall of bricks. The mouse moves the paddle; click to serve.
 * Three balls; each cleared wall comes back faster. Game menu: New Game
 * (Command-N), Pause (Command-P), Quit (Command-Q).                       */
#include "minux84.h"

static const m84_api *os;
static unsigned char *scr;
#define FX0 96                     /* the playing field */
#define FY0 40
#define FX1 416
#define FY1 332
#define NC 10                      /* bricks: columns of 32 pixels */
#define NR 6
#define BW 32
#define BH 12
#define BY0 72
#define PW 48                      /* paddle */
#define PY 312
#define PH 6
#define BS 6                       /* ball */
static unsigned char brick[NR][NC];
static int left, score, balls, level, px, bx, by, vx, vy, served, paused, hiscore;

static const char *const titles[]={"Game",0};
static const char *const m_game[]={"New Game|N","Pause|P","-","Quit|Q",0};
static const char *const *const items[]={m_game};

static void num(int v,char*o){ char b[8]; int i=0,k=0; do{ b[i++]='0'+v%10; v/=10; }while(v); while(i) o[k++]=b[--i]; o[k]=0; }
static void put(char*b,int*k,const char*s){ while(*s) b[(*k)++]=*s++; }
static void status(void){
  char b[64],t[8]; int k=0;
  put(b,&k,"Score "); num(score,t); put(b,&k,t); put(b,&k,"    Balls "); num(balls,t); put(b,&k,t);
  put(b,&k,"    Wall "); num(level,t); put(b,&k,t); put(b,&k,"    Best "); num(hiscore,t); put(b,&k,t); b[k]=0;
  os->fill(FX0,22,FX1,37,M84_WHITE); os->text2(FX0+8,24,b,M84_FONT_SMALL,0); }
static void message(const char*s){ int w=os->textwidth(s,M84_FONT_SYSTEM);
  os->fill(FX0+1,250,FX1-1,268,M84_WHITE); if(*s) os->text2((FX0+FX1)/2-w/2,252,s,M84_FONT_SYSTEM,0); }
static void draw_brick(int r,int c){ int x=FX0+c*BW, y=BY0+r*BH;
  static const int pat[NR]={M84_BLACK,M84_BLACK,M84_GRAY,M84_GRAY,M84_LTGRAY,M84_LTGRAY};
  os->fill(x,y,x+BW,y+BH,M84_WHITE); if(brick[r][c]){ os->fill(x+1,y+1,x+BW-1,y+BH-1,pat[r]); os->frame(x+1,y+1,x+BW-1,y+BH-1); } }
static void wall(void){ int r,c; left=0; for(r=0;r<NR;r++) for(c=0;c<NC;c++){ brick[r][c]=1; left++; draw_brick(r,c); } }
static void paddle(int on){ os->fill(px,PY,px+PW,PY+PH,on?M84_BLACK:M84_WHITE); }
static void ball(int on){ int x=bx>>4, y=by>>4; os->fill(x,y,x+BS,y+BS,on?M84_BLACK:M84_WHITE); }
static void park(void){ served=0; bx=(px+PW/2-BS/2)<<4; by=(PY-BS-1)<<4; }
static void screen(void){
  scr=os->screen(); os->fill(0,20,512,342,M84_GRAY); os->menubar(titles,items);
  os->fill(FX0-1,21,FX1+1,FY1+1,M84_WHITE); os->frame(FX0-1,38,FX1+1,FY1+1);
  int r,c; for(r=0;r<NR;r++) for(c=0;c<NC;c++) draw_brick(r,c);
  paddle(1); ball(1); status(); }
static void new_game(void){ score=0; balls=3; level=1; px=(FX0+FX1)/2-PW/2; park(); screen(); wall(); message("Click to serve"); }

/* hit the brick that holds the point x,y (in pixels) */
static int knock(int x,int y){
  int c=(x-FX0)/BW, r=(y-BY0)/BH;
  if(x<FX0||y<BY0||c<0||c>=NC||r<0||r>=NR||!brick[r][c]) return 0;
  brick[r][c]=0; left--; draw_brick(r,c); score+=(NR-r)*10; return 1; }
static void step(void){
  int x,y,hit=0, s=0;
  ball(0); bx+=vx; by+=vy; x=bx>>4; y=by>>4;
  if(x<=FX0){ bx=(FX0+1)<<4; vx=-vx; s=880; }
  if(x+BS>=FX1){ bx=(FX1-BS-1)<<4; vx=-vx; s=880; }
  if(y<=FY0-1){ by=FY0<<4; vy=-vy; s=880; }
  x=bx>>4; y=by>>4;
  if(vy>0&&y+BS>=PY&&y+BS<=PY+PH+4&&x+BS>px&&x<px+PW){     /* the paddle: where it hits sets the angle */
    int off=x+BS/2-(px+PW/2); vy=-vy; vx=off*3+(vx>0?4:-4)/4; if(vx>56) vx=56; if(vx<-56) vx=-56;
    by=(PY-BS-1)<<4; s=660; }
  if(vy<0?knock(x+BS/2,y):knock(x+BS/2,y+BS)){ vy=-vy; hit=1; }
  else if(knock(vx<0?x:x+BS,y+BS/2)){ vx=-vx; hit=1; }
  if(hit){ s=1320; status(); }
  if((by>>4)+BS>=FY1){                                     /* missed: never drawn past the bottom */ balls--; status(); os->sound(196,12); park(); ball(1);
    if(!balls){ if(score>hiscore) hiscore=score; char b[40]; int k=0; put(b,&k,"Game over. Your score: "); num(score,b+k);
      os->cursor(1); int again=os->alert(b,"Play again?",1); os->cursor(0); if(again) new_game(); else { paused=2; screen(); } }
    else message("Click to serve");
    return; }
  ball(1);
  if(s) os->sound(s,1);
  if(!left){ level++; message("A new wall!"); os->sound(523,6); os->sound(784,10); wall(); park(); ball(1); status(); message("Click to serve"); } }

int main(const m84_api *api,int argc,char**argv){
  int mx,my; unsigned long t; os=api; (void)argc; (void)argv;
  if(os->version<3){ os->puts("bricks: needs Minux84 0.4.2 or later\n"); return 1; }
  new_game(); os->cursor(0);
  for(t=os->ticks();;){
    int k=os->pollkey2();
    if(k>=0&&(k&M84_CMD)){ char c=k&0xFF; if(c>='a') c-=32;
      if(c=='Q') break; if(c=='N'){ new_game(); paused=0; } if(c=='P'&&paused<2){ paused=!paused; message(paused?"Paused: Command-P goes on":""); } }
    os->mouse(&mx,&my);
    if(os->button()&&my<20){ os->cursor(1); int r=os->menuselect(mx,my); os->cursor(0); screen();
      if(r==0){ new_game(); paused=0; } else if(r==1&&paused<2){ paused=!paused; message(paused?"Paused: Command-P goes on":""); } else if(r==3) break;
      continue; }
    if(paused){ if(os->button()&&paused==2){ new_game(); paused=0; } continue; }
    while(os->ticks()==t);                                  /* one step a sixtieth of a second */
    t=os->ticks();
    int np=mx-PW/2; if(np<FX0) np=FX0; if(np>FX1-PW) np=FX1-PW;
    if(np!=px){ scr=os->screen(); paddle(0); px=np; paddle(1); if(!served){ ball(0); park(); ball(1); } }
    if(!served){ if(os->button()){ served=1; message(""); vx=(level&1?24:-24); vy=-40-level*6; if(vy<-80) vy=-80; } continue; }
    step();
  }
  os->cursor(1); os->redraw();
  return 0;
}
