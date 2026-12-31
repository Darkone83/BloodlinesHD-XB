// Bloodlines HD XB r0.2.0. Proportional glyph atlas and measured layout,
// following the EOS Updater approach. The game keeps its own pixel grid.
#include "launcher.h"

namespace {
using bench::U32;
using bench::Canvas;
using bench::Panel;
enum Face { Small, Body, Head, Brand };
struct Glyph { int code, u, v, w, h, left, top, advance; };
#include "glyphs.inc"
// Taken from the title artwork.
const U32 ink=0xff080a14, white=0xfff0e8d8, muted=0xffa9a294;
const U32 edge=0xff57472a, field=0xff141828, gold=0xffe0b85c, crimson=0xffb3121f;
const U32 green=0xff5be6ac, blue=0xff83b5ff, orange=0xffffb545, red=0xffff8474;

// The second half of the table holds the same faces for 720 line output.
enum { Faces=Brand+1 };
const Glyph& glyph(int face, char c) {
    for(unsigned i=first[face];i<first[face+1];++i)
        if(glyphs[i].code==c) return glyphs[i];
    return glyphs[first[face<Faces?Small:Small+Faces]+36]; // space
}
// Lay out every page on a 480 line grid. On 720 line output, place each edge
// and glyph on a real pixel so nothing goes through a second resize.
struct Pen {
    Canvas& canvas;
    int w,l,r;
    bool hd;
    Pen(Canvas& out, bool wide, bool fine) : canvas(out), hd(fine) {
        w=wide?854:640; l=wide?46:36; r=w-l;
        out.count=0; out.overflow=false; out.w=px(w); out.h=px(480);
        out.scene=bench::Plain;
    }
    int px(int n) const { return hd?n*3/2:n; }
    // Thin rules keep one thickness wherever they land on the grid.
    int size(int at,int n) const { return n<=4?px(n):px(at+n)-px(at); }
    void raw(int x,int y,int a,int b,int u,int v,int du,int dv,U32 c) {
        if(a<=0 || b<=0) return;
        if(canvas.count==Canvas::Capacity) { canvas.overflow=true; return; }
        canvas.items[canvas.count++]={x,y,a,b,u,v,du,dv,c};
    }
    void image(int x,int y,int a,int b,int u,int v,int du,int dv,U32 c) {
        if(a>0 && b>0) raw(px(x),px(y),size(x,a),size(y,b),u,v,du,dv,c);
    }
    int face(Face f) const { return hd?f+Faces:f; }
    int width(const char *s, Face f, int space=0) const {
        int n=0;
        for(;*s;++s) n+=glyph(face(f),*s).advance+(s[1]?px(space):0);
        return hd?(n*2+2)/3:n;
    }
    void rect(int x,int y,int a,int b,U32 c) {
        image(x,y,a,b,393,9,1,1,c);
    }
    void border(int x,int y,int a,int b,int t,U32 c) {
        // Work inward from the outer edges to meet the filled panel exactly.
        const int x0=px(x),y0=px(y),x1=px(x+a),y1=px(y+b),n=px(t);
        raw(x0,y0,x1-x0,n,393,9,1,1,c); raw(x0,y1-n,x1-x0,n,393,9,1,1,c);
        raw(x0,y0+n,n,y1-y0-2*n,393,9,1,1,c); raw(x1-n,y0+n,n,y1-y0-2*n,393,9,1,1,c);
    }
    int text(int x,int baseline,const char *s,U32 c,Face f=Body,int space=0) {
        int at=px(x);
        const int y=px(baseline);
        for(;*s;++s) {
            const Glyph& g=glyph(face(f),*s);
            raw(at+g.left,y+g.top,g.w,g.h,g.u,g.v,g.w,g.h,c);
            at+=g.advance+(s[1]?px(space):0);
        }
        return hd?(at*2+2)/3:at;
    }
    void center(int x,int y,const char *s,U32 c,Face f=Body,int tracking=0) {
        text(x-width(s,f,tracking)/2,y,s,c,f,tracking);
    }
    void right(int x,int y,const char *s,U32 c,Face f=Body,int tracking=0) {
        text(x-width(s,f,tracking),y,s,c,f,tracking);
    }
    int number(int x,int y,U32 n,U32 c,Face f=Body) {
        char buf[11]; buf[10]=0;
        int i=10;
        do {buf[--i]=(char)('0'+n%10); n/=10;} while(n);
        return text(x,y,buf+i,c,f);
    }
    void dot(int x,int y,int d,U32 c) {
        if(hd && d>16) image(x,y,d,d,448,8,48,48,c);
        else image(x,y,d,d,408,8,32,32,c);
    }
    void button(int x,int y,const char *key,const char *label,U32 tint) {
        if (*key=='+') {
            rect(x+1,y+10,24,8,muted); rect(x+9,y+2,8,24,muted);
            rect(x+11,y+12,4,4,edge);
        } else {
            dot(x,y,28,tint); center(x+14,y+20,key,ink);
        }
        text(x+36,y+20,label,white,Small,1);
    }
    void diamond(int x,int y,int n,U32 c) {
        // One row per output pixel, so that no gaps open up between them.
        const int size=px(n)|1, cx=px(x), top=px(y);
        for(int i=0;i<size;++i) {
            const int half=i<=size/2?i:size-1-i;
            raw(cx-half,top+i,2*half+1,1,393,9,1,1,c);
        }
    }
    // Lettering over artwork needs its own contrast.
    void shadowed(int x,int y,const char *s,U32 c,Face f,int space=0) {
        const int at=x-width(s,f,space)/2;
        text(at+2,y+2,s,0xc0000000,f,space);
        text(at,y,s,c,f,space);
    }
    void header(const char *title,U32 c) {
        center(w/2,70,title,c,Brand,1);
        rect(l,86,r-l,1,edge);
        rect(w/2-60,85,120,2,c==gold?crimson:c);
    }
    void footer(const ui::Launcher& m,const Panel& a) {
        if(!a.port) {center(w/2,442,"CONNECT A CONTROLLER",orange,Small,1);return;}
        if(m.page==ui::Loading) return;
        const char *aLabel=m.page==ui::States?(m.saving?"SAVE":"LOAD"):m.page==ui::Confirm?"RETURN":m.page==ui::Problem?"TRY AGAIN":"SELECT";
        const char *bLabel=m.page==ui::Confirm?"CANCEL":"BACK";
        const int one=36+width(aLabel,Small,1), all=one+34+36+width(bLabel,Small,1);
        button((w-all)/2,422,"A",aLabel,green);
        button((w-all)/2+one+34,422,"B",bLabel,red);
    }
    void title(const ui::Launcher& m,const Panel& a) {
        const bool wide=w!=640;
        const int cx=w/2, lw=wide?436:388, lh=lw*328/640, top=wide?58:66;
        canvas.scene=bench::Cover;
        canvas.logo={(float)px(cx-lw/2),(float)px(top),(float)px(lw),(float)px(lh)};
        if(!a.port) {shadowed(cx,360,"CONNECT A CONTROLLER",orange,Body,1);return;}
        const char *const items[]={"START GAME","LOAD STATE","OPTIONS"};
        for(int i=0;i<ui::TitleRows;++i) {
            const bool on=(unsigned)i==m.row;
            const int y=330+i*39;
            shadowed(cx,y,items[i],on?gold:0xffb9b0a0,Head,2);
            if(on) {
                const int half=width(items[i],Head,2)/2+22;
                diamond(cx-half,y-15,11,crimson); diamond(cx+half,y-15,11,crimson);
            }
        }
        const char *back=a.message?a.message:"BACK + START  /  DASHBOARD";
        text(cx-width(back,Small,1)/2,446,back,a.message?orange:0xff8d8779,Small,1);
    }
    void panel(int x,int y,int a,int b) {
        rect(x,y,a,b,0xc80a0d1a);
        border(x,y,a,b,1,edge);
    }
    void selected(int y,int height) {
        rect(l+8,y+2,r-l-16,height-4,0xff3a0a14);
        rect(l+8,y+2,3,height-4,crimson);
        rect(r-11,y+2,3,height-4,crimson);
    }
    void rows(const ui::Launcher& m,const char *const *names,const char *const *values,int count) {
        const int step=count>6?41:count>4?44:58, top=112, height=count*step+16;
        panel(l,top,r-l,height);
        for(int i=0;i<count;++i) {
            const bool on=(unsigned)i==m.row;
            const int y=top+8+i*step, base=y+(step+14)/2;
            if(on) selected(y,step);
            if(!values || !*values[i]) {
                center(w/2,base,names[i],on?white:muted,Body,1);
                continue;
            }
            // Names end and values start at the middle of the screen.
            right(w/2-26,base,names[i],on?white:muted,Body,1);
            const int end=text(w/2+26,base,values[i],on?gold:white,Body,1);
            if(on) {
                text(w/2+8,base,"-",gold,Body);
                text(end+9,base,"+",gold,Body);
            }
        }
    }
    // Append to a buffer that is long enough for every caller.
    static char *put(char *p,const char *s) { while(*s) *p++=*s++; *p=0; return p; }
    static char *put(char *p,unsigned n,int digits) {
        char d[8]; int c=0;
        do { d[c++]=(char)('0'+n%10); n/=10; } while(c<7 && (n || c<digits));
        while(c) *p++=d[--c];
        *p=0;
        return p;
    }
    void states(const ui::Launcher& m,const Panel& a) {
        header(m.saving?"SAVE STATE":"LOAD STATE",gold);
        const int step=58, top=112;
        panel(l,top,r-l,step*save::Slots+16);
        for(int i=0;i<save::Slots;++i) {
            const save::Slot& s=m.slots[i];
            const bool on=(unsigned)i==m.row, used=s.status==save::Used;
            const int y=top+8+i*step;
            char line[64], *p;
            if(on) selected(y,step);
            p=put(put(line,"SLOT "),(unsigned)i+1,1);
            p=put(p,"   ");
            if(!used) put(p,s.status==save::Damaged?"DAMAGED":"EMPTY");
            else if(!s.playing) put(p,"MENU");
            else { p=put(p,"STAGE "); p=put(p,s.place.stage,1); p=put(p,"-"); put(p,s.place.section,1); }
            center(w/2,y+(used?28:36),line,on?(used?gold:white):used?white:muted,Body,1);
            if(!used) continue;
            p=line;
            if(s.playing) p=put(p,s.place.eric?"ERIC LECARDE   /   ":"JOHN MORRIS   /   ");
            p=put(p,s.year,4); p=put(p,"-"); p=put(p,s.month,2); p=put(p,"-"); p=put(p,s.day,2);
            p=put(p,"  "); p=put(p,s.hour,2); p=put(p,":"); put(p,s.minute,2);
            center(w/2,y+46,line,muted,Small);
        }
        if(a.message) center(w/2,392,a.message,orange,Small,1);
        else if(m.replace) center(w/2,392,"PRESS A AGAIN TO REPLACE THIS STATE",orange,Small,1);
    }
    void menu(const ui::Launcher& m,const Panel& a) {
        canvas.scene=bench::Backdrop;
        if(m.page==ui::Options) {
            const char *const names[]={"PICTURE","SCREEN SIZE","FILTER","SLOWDOWN","GAME AUDIO","MENU MUSIC","DONE"};
            const char *const sizes[]={"FULL","90% SAFE","INTEGER"};
            const char *const filters[]={"HD EDGES","SHARP","SMOOTH","PIXELS"};
            const char *const values[]={!a.screenWide?"4:3":a.view.stretch?"16:9 STRETCH":"4:3",sizes[a.view.size],
                                        filters[a.view.filter],a.turbo?"REMOVED":"ORIGINAL",
                                        !a.audio?"OFFLINE":m.muted?"OFF":"ON",
                                        !a.audio?"OFFLINE":m.music?"ON":"OFF",""};
            header("OPTIONS",gold);
            rows(m,names,values,ui::OptionRows);
            return;
        }
        if(m.page==ui::States) { states(m,a); return; }
        if(m.page==ui::Pause) {
            const char *const names[]={"RESUME","SAVE STATE","LOAD STATE","OPTIONS","DIAGNOSTICS","RETURN TO TITLE"};
            header("PAUSED",gold);
            rows(m,names,nullptr,ui::PauseRows);
            if(a.message) { center(w/2,411,a.message,orange,Small,1); return; }
            const char *sound=!a.audio?"AUDIO OFFLINE":m.muted?"MUTED":"48 KHZ STEREO";
            char line[48];
            put(put(put(line,sound),"   /   AUDIO GAPS  "),a.gaps,1);
            center(w/2,411,line,a.gaps?orange:muted,Small);
            return;
        }
        const bool confirm=m.page==ui::Confirm, problem=m.page==ui::Problem;
        header(confirm?"END GAME":problem?"GAME DATA":"LOADING",gold);
        panel(l,112,r-l,150);
        center(w/2,160,confirm?"RETURN TO THE TITLE?":problem?m.problem:"CHECKING GAME DATA",white,Head);
        if(confirm) {
            center(w/2,200,"TO CONTINUE LATER, SAVE A STATE FIRST.",muted,Small);
        } else if(problem && m.file!=ui::Installed) {
            center(w/2,200,"RUN TOOLS / PREPARE.CMD WITH YOUR CARTRIDGE DUMP.",muted,Small);
            center(w/2,224,"THEN REBUILD AND COPY THE WHOLE INSTALL FOLDER.",muted,Small);
        } else if(problem) {
            center(w/2,200,"TRY AGAIN OR GO BACK TO THE TITLE.",muted,Small);
        }
    }
    void stalls(const Panel& a) {
        const bench::AudioEvent& e=a.worker.focus();
        const bench::FrameEvent *match=a.display.overlap(e);
        const bench::FrameEvent& f=match ? *match : a.display.slow;
        const int col=(r-l)/3;
        header("STALLS",gold);
        text(l,115,"GAME CORE",white,Small,1);
        right(r,115,a.worker.events?"AUDIO INCIDENT  /  MS":"LONGEST WORKER INTERVAL  /  MS",
              a.worker.events?orange:muted,Small);
        const char *const top[]={"BETWEEN CALLS","REFILL","CURSOR POLL"};
        const U32 time[]={e.idle,e.span,e.poll};
        for (int i=0;i<3;++i) {
            const int start=l+col*i;
            rect(start,128,i==2?r-start:col-8,57,field);
            text(start+10,147,top[i],muted,Small);
            if (e.window()) number(start+10,177,time[i],time[i]>=17?orange:green,Head);
            else text(start+10,177,"--",muted,Head);
        }
        const char *const keys[]={"GAME  ","SNAPSHOT  ","SOUND  ",
                                  "RESAMPLE  ","QUERY  ","WRITE  ",
                                  e.detailed?"Z80 BUS  ":"Z80 CYCLES  ",
                                  e.detailed?"FM PSG  ":"PAIRS  ","BLOCKS  "};
        const U32 values[]={e.gameMs(),e.snapshot,e.sound,e.pcm,e.query,e.write,
                            e.detailed?e.z80Ms():e.cycles,e.detailed?e.mix:e.samples,e.blocks};
        for(int i=0;i<9;++i) {
            const int y=207+i/3*22;
            int x=text(l+(i%3)*col,y,keys[i],muted,Small);
            if (e.window()) number(x,y,values[i],white,Small);
            else text(x,y,"--",muted,Small);
        }
        int x=text(l,274,"WARNINGS  ",muted,Small);
        number(x,274,e.gaps,e.gaps?orange:white,Small);
        x=text(l+col,274,"CANCELED LOCKS  ",muted,Small);
        number(x,274,e.retries,e.retries?orange:white,Small);
        x=text(l+2*col,274,"MIN LEAD MS  ",muted,Small);
        number(x,274,e.minLead/192,white,Small);
        rect(l,283,r-l,1,edge);
        text(l,304,match?"OVERLAPPING FRAME  /  MS":"LONGEST FRAME  /  MS",muted,Small);
        right(r,304,match?"SAME INTERVAL":"NO OVERLAP RECORDED",match?orange:muted,Small);
        x=text(l,328,"TOTAL  ",muted,Small);
        number(x,328,f.span,white,Small);
        x=text(l+col,328,"DRAW  ",muted,Small);
        number(x,328,f.draw,white,Small);
        x=text(l+2*col,328,"PRESENT  ",muted,Small);
        number(x,328,f.present,white,Small);
    }
    void telemetry(const Panel& a) {
        const bench::Timing& t=a.timing;
        const int m=w/2;
        if (a.pattern) {
            const U32 bars[]={white,0xffffdf62,green,0xff4bce68,0xffdb78df,red,blue,ink};
            for(int i=0;i<8;++i) rect(i*w/8,0,(i+1)*w/8-i*w/8,145,bars[i]);
            for(int y=145;y<480;y+=30) rect(0,y,w,1,edge);
            for(int x=m%30;x<w;x+=30) rect(x,145,1,335,edge);
            for(int i=0;i<16;++i) rect(m-256+i*32,292,32,36,0xff000000u+i*0x111111u);
            rect((int)(a.frame%(w-5)),150,5,121,green);
            rect(m-1,150,2,121,white); rect(m-40,210,80,2,white);
            border(0,0,w,480,2,white); border(25,25,w-50,430,2,orange);
            rect(m-172,62,344,32,ink);
            center(m,84,a.view.stretch?"320 X 224   /   16:9":"320 X 224   /   4:3",white);
            rect(l-4,340,r-l+8,108,ink);
        } else if (a.stalls) {
            stalls(a);
        } else {
            header("DIAGNOSTICS",gold);
            int x=text(l,116,"GAME CORE",white,Small,1);
            text(x+16,116,a.mode,muted,Small);
            const bench::Pipeline& v=a.costs;
            const char *tex=!v.presents?"":v.linear?"LINEAR":"SWIZZLED";
            if (a.sourceWidth) {
                x=number(x+82,116,a.sourceWidth,muted,Small);
                text(x,116," X 224",muted,Small);
            }
            const U32 total=v.reused+v.pictures;
            if (total) {
                x=text(r-224,116,"REUSE  ",muted,Small);
                x=number(x,116,(100u*v.reused+total/2)/total,white,Small);
                text(x,116,"%",white,Small);
            }
            right(r,116,tex,muted,Small);
            const int col=(r-l)/3;
            const char *const labels[]={"DISPLAY FPS","GAME TICKS/S","SNAPSHOTS/S"};
            const U32 rates[]={t.fps10,t.ticks10,t.pictures10};
            for (int i=0;i<3;++i) {
                const int start=l+i*col;
                rect(start,130,(i==2?r-start:col-8),68,field);
                text(start+12,151,labels[i],muted,Small);
                if (!t.fps10) text(start+12,186,"--",muted,Head);
                else {
                    const U32 goal=i==1?60u:a.hz;
                    const U32 c=rates[i]+15<goal*10?orange:green;
                    x=number(start+12,186,rates[i]/10,c,Head);
                    x=text(x,186,".",c,Head);
                    number(x,186,rates[i]%10,c,Head);
                }
            }
            x=text(l,221,"MAX MS  ",muted,Small); number(x,221,t.maxMs,white,Small);
            x=text(l+col,221,"FREE KIB  ",muted,Small); number(x,221,a.freeKiB,white,Small);
            x=text(l+2*col,221,"AUDIO GAPS  ",muted,Small); number(x,221,a.gaps,a.gaps?orange:green,Small);
            rect(l,230,r-l,29,field);
            for(int i=0;i<bench::kSamples;++i) {
                unsigned ms=t.samples[(t.next+i)%bench::kSamples];
                if (!ms) continue;
                int x0=l+i*(r-l)/bench::kSamples,x1=l+(i+1)*(r-l)/bench::kSamples;
                int h=ms>=56?28:(int)(ms+1)/2;
                rect(x0,258-h,x1-x0-1,h,ms*a.hz>1500?orange:green);
            }
            const char *const keys[]={"DRAW MS  ","LOCK MS  ","PRESENT MS  ",
                                      "WAIT MS  ","SUBMIT MS  ","AVG TICK MS  ",
                                      "PEAK TICK MS  ","POLL MS  ","LEAD MS  "};
            const U32 values[]={v.mean(v.renderMs,v.pictures),v.mean(v.lockMs,v.pictures),
                                v.mean(v.presentMs,v.presents),v.mean(v.waitMs,v.presents),
                                v.mean(v.submitMs,v.presents),a.mixMean,a.mixMax,a.pollMax,a.leadMin};
            for(int i=0;i<9;++i) {
                const int y=281+i/3*24;
                x=text(l+(i%3)*col,y,keys[i],muted,Small);
                number(x,y,values[i],white,Small);
            }
        }
        rect(l,346,r-l,1,edge);
        if (a.stalls && !a.pattern) {
            center(m,373,a.chipTiming?"UP  CHIP TIMING ON    /    TOGGLE RESETS STATS":
                                       "UP  CHIP TIMING OFF    /    TOGGLE RESETS STATS",white,Small);
            center(m,401,"LEFT  STATS      B  RESET      START  SAVE LOG      BACK  PAUSE",muted,Small);
        } else {
            center(m,373,"A  PICTURE      X  BARS      Y  STEREO TEST      B  RESET",white,Small);
            center(m,401,a.pattern?"START  SAVE LOG       BACK  PAUSE MENU":
                         "RIGHT  STALLS      START  SAVE LOG      BACK  PAUSE MENU",muted,Small);
        }
        const char *msg=a.port?a.message:"CONNECT A CONTROLLER";
        if(msg) center(m,431,msg,orange,Small);
        else center(m,431,"BLOODLINES HD XB  /  R0.2.0",green,Small,1);
    }
};
} // namespace

void bench::buildAtlas(Surface& out) {
    U32 *p=out.pixels;
    for(int i=0;i<kPitch*kAtlasRows;++i) p[i]=0x00ffffff;
    for(int y=6;y<=12;++y) for(int x=390;x<=396;++x) p[y*kPitch+x]=0xffffffff;
    for(int d=32,left=408;d<=48;d+=16,left+=40) for(int y=0;y<d;++y) for(int x=0;x<d;++x) {
        int dx=x*2-d+1,dy=y*2-d+1;
        int a=(d*d-dx*dx-dy*dy)*2;
        p[(8+y)*kPitch+left+x]=(U32)(a<0?0:a>255?255:a)<<24|0xffffff;
    }
    const unsigned char *alpha=coverage;
    for(const auto& g:glyphs)
        for(int y=0;y<g.h;++y) for(int x=0;x<g.w;++x)
            p[(g.v+y)*kPitch+g.u+x]=((U32)*alpha++<<24)|0x00ffffff;
}

void bench::draw(Canvas& canvas,const Panel& panel) {
    Pen p(canvas,panel.screenWide,panel.hd);
    p.rect(0,0,p.w,480,ink);
    p.telemetry(panel);
}

void ui::draw(Canvas& canvas,const Panel& a,const Launcher& m) {
    Pen p(canvas,a.screenWide,a.hd);
    if(m.page==Title) { p.title(m,a); return; }
    p.menu(m,a);
    p.footer(m,a);
}
