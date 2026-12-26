// tree.c - a Christmas tree, written letter by letter, under northern lights
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 1080
#define H 1920
#define STAGE 1440          // the rest is the live source panel
#define FPS 30
#define DURATION 17.5f
#define FLOOR -.62f
#define PI 3.14159265f

typedef struct { float x, y, z; } V;
static V v3(float x, float y, float z) { return (V){x, y, z}; }
static V add(V a, V b) { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static V sub(V a, V b) { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static V mul(V a, float s) { return v3(a.x*s, a.y*s, a.z*s); }
static float dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static V cross(V a, V b) { return v3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
static V norm(V a) { return mul(a, 1.f/sqrtf(dot(a, a)+1e-12f)); }
static V mix(V a, V b, float t) { return add(a, mul(sub(b, a), t)); }
static float clamp(float x, float a, float b) { return x<a?a:x>b?b:x; }
static float lerp(float a, float b, float t) { return a+(b-a)*t; }
static float ease(float a, float b, float x) {
    float t = clamp((x-a)/(b-a), 0, 1); return t*t*t*(t*(t*6-15)+10); }
static float outc(float a, float b, float x) {
    float t = 1-clamp((x-a)/(b-a), 0, 1); return 1-t*t*t; }
static float hash(int n) {
    unsigned x = (unsigned)n*2654435761u; x ^= x>>15; x *= 2246822519u; x ^= x>>13;
    x *= 3266489917u; x ^= x>>16; return (x & 0xffffff)/16777216.f; }

// ---- palette -------------------------------------------------
static const V PINE0 = {.01f,.10f,.08f}, PINE1 = {.12f,.62f,.36f};
static const V SNOW  = {.90f,.97f,1.f};
static const V GOLD0 = {.62f,.34f,.08f}, GOLD1 = {1.f,.84f,.46f};

// ---- frame buffers -------------------------------------------
static float img[H*W*3], zb[STAGE*W];
#define QW (W/4)
#define QH (H/4)
static float qa[QH*QW*3], qb[QH*QW*3], tmp[QH*QW*3], zq[QH*QW], zs[QH*QW], occ[QH*QW];

typedef struct { float x, y, z, size, ang, a; V c; unsigned char ch; } Glyph;
static Glyph *gl; static int ng, capg;
static void glyph(Glyph g) {
    if (ng == capg) { capg = capg ? capg*2 : 1<<18; gl = realloc(gl, capg*sizeof *gl); }
    gl[ng++] = g; }

// ---- camera --------------------------------------------------
static float T, zoom, cyaw, syaw, cpit, spit, camx, camy; static V target;
#define DIST 10.f
static V view(V p) {
    p = sub(p, target);
    float x = p.x*cyaw + p.z*syaw, z = -p.x*syaw + p.z*cyaw;
    return v3(x, p.y*cpit - z*spit, p.y*spit + z*cpit); }
static V screen(V p) {                       // x, y in pixels, z towards the viewer
    V q = view(p); float k = zoom*DIST/(DIST-q.z);
    return v3(camx+q.x*k, camy-q.y*k, q.z); }

// ---- letters -------------------------------------------------
static const char WORDS[] = "snowpinestarlightjoywinterpeace";
static const int MIP[9] = {96,68,48,34,24,17,12,8,6};
static float *atlas[9];
static void stamp(const Glyph *g, int hmax) {
    float s = g->size*1.45f; if (s < 2.2f || g->a < .01f) return;
    int m = 0; while (m < 8 && MIP[m+1] >= s) m++;
    int n = MIP[m]; const float *A = atlas[m] + (g->ch-'a')*n*n;
    float c = cosf(g->ang)*n/s, d = sinf(g->ang)*n/s, r = s*.62f;
    int x0 = ceilf(g->x-r), x1 = floorf(g->x+r), y0 = ceilf(g->y-r), y1 = floorf(g->y+r);
    if (x0<0) x0=0; if (y0<0) y0=0; if (x1>=W) x1=W-1; if (y1>=hmax) y1=hmax-1;
    for (int y=y0; y<=y1; y++) for (int x=x0; x<=x1; x++) {
        float dx = x-g->x, dy = y-g->y;
        float u = dx*c+dy*d+n*.5f-.5f, v = -dx*d+dy*c+n*.5f-.5f;
        if (u<0||v<0||u>=n-1||v>=n-1) continue;
        int i=u, j=v; float fu=u-i, fv=v-j; const float *p=A+j*n+i;
        float a = ((p[0]*(1-fu)+p[1]*fu)*(1-fv) + (p[n]*(1-fu)+p[n+1]*fu)*fv)*g->a;
        float *o = img+(y*W+x)*3;
        o[0]+=(g->c.x-o[0])*a; o[1]+=(g->c.y-o[1])*a; o[2]+=(g->c.z-o[2])*a;
    }
}

// ---- a surface patch: mesh for depth, letters for looks ------
#define MU 30
#define MV 30
typedef struct { V p[MV][MU], c[MV][MU]; float body, ao[MV][MU]; } Mesh;
static V light, eye; static float gloss=.28f;
static float lamps, burst=-1, glowing;           // fairy lights on, seconds since the star lit
// Cold moonlight before the lights, warm light around the garland after, and
// one bright ring that runs down the tree when the star comes on.
static V tint(V p) {
    float up=clamp((p.y+.6f)/4.3f,0,1), on=clamp((lamps*1.15f-up)*6,0,1);
    float turn=(p.y-.16f)/(3.72f*.885f)*6.5f-atan2f(p.z,p.x)/(2*PI), d=fabsf(turn-roundf(turn));
    float pool=on*expf(-d*d*26);
    V c=mix(v3(.50f,.66f,.86f),v3(.86f,.84f,.80f),on*.55f+glowing*.45f);
    c=add(c,mul(v3(.62f,.40f,.16f),pool));
    if (burst>0) { float y=(4.0f-p.y)-burst*3.4f; c=add(c,mul(v3(1.f,.80f,.45f),1.1f*expf(-y*y*7)*clamp(1.8f-burst,0,1))); }
    return c; }
static void triangle(V a, V b, V c, V ca, V cb, V cc, float solid) {
    float ar = (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x); if (fabsf(ar)<1e-6f) return;
    int x0=floorf(fminf(a.x,fminf(b.x,c.x))), x1=ceilf(fmaxf(a.x,fmaxf(b.x,c.x)));
    int y0=floorf(fminf(a.y,fminf(b.y,c.y))), y1=ceilf(fmaxf(a.y,fmaxf(b.y,c.y)));
    if (x0<0) x0=0; if (y0<0) y0=0; if (x1>=W) x1=W-1; if (y1>=STAGE) y1=STAGE-1;
    float inv=1/ar;
    for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
        float w1=((x-a.x)*(c.y-a.y)-(y-a.y)*(c.x-a.x))*inv;
        float w2=((b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x))*inv, w0=1-w1-w2;
        if (w0<-.001f||w1<-.001f||w2<-.001f) continue;
        float z=w0*a.z+w1*b.z+w2*c.z; int k=y*W+x;
        if (z<=zb[k]) continue;
        zb[k]=z; float *o=img+k*3;
        o[0]=lerp(o[0],w0*ca.x+w1*cb.x+w2*cc.x,solid);
        o[1]=lerp(o[1],w0*ca.y+w1*cb.y+w2*cc.y,solid);
        o[2]=lerp(o[2],w0*ca.z+w1*cb.z+w2*cc.z,solid);
    }
}
static V bil(V m[MV][MU], float u, float v) {
    float x=u*(MU-1), y=v*(MV-1); int i=x, j=y; if(i>MU-2)i=MU-2; if(j>MV-2)j=MV-2;
    return mix(mix(m[j][i],m[j][i+1],x-i), mix(m[j+1][i],m[j+1][i+1],x-i), y-j); }

// fly: 0..1 progress of letters gathering; r0..r1: revealed range of v
static void surface(Mesh *m, int cols, int rows, float cell, int seed, float fly,
                    V home, float r0, float r1, float twinkle) {
    static V s[MV][MU], lit[MV][MU], body[MV][MU];
    float solid = ease(.72f, 1.f, fly);
    for (int j=0;j<MV;j++) for (int i=0;i<MU;i++) s[j][i]=screen(m->p[j][i]);
    for (int j=0;j<MV;j++) for (int i=0;i<MU;i++) {
        int i0=i?i-1:0,i1=i<MU-1?i+1:i,j0=j?j-1:0,j1=j<MV-1?j+1:j;
        V n=norm(cross(sub(m->p[j][i1],m->p[j][i0]),sub(m->p[j1][i],m->p[j0][i])));
        V q=view(add(m->p[j][i],n)), o=view(m->p[j][i]); if (q.z<o.z) n=mul(n,-1);
        float d=clamp(dot(n,light)*.62f+.38f,0,1);
        float sh=m->ao[j][i]*(.20f+.98f*d*sqrtf(d));
        V hv=norm(add(light,eye)); float sp=powf(clamp(dot(n,hv),0,1),22)*gloss*m->ao[j][i];
        lit[j][i]=add(mul(m->c[j][i],sh),mul(mix(m->c[j][i],v3(1,1,1),.35f),sp));
        V tn=tint(m->p[j][i]); lit[j][i]=v3(lit[j][i].x*tn.x,lit[j][i].y*tn.y,lit[j][i].z*tn.z);
        body[j][i]=mul(lit[j][i],m->body);
    }
    if (solid>.02f) for (int j=0;j<MV-1;j++) {
        float v=(j+.5f)/(MV-1); if (v<r0||v>r1) continue;
        for (int i=0;i<MU-1;i++) {
            triangle(s[j][i],s[j][i+1],s[j+1][i],body[j][i],body[j][i+1],body[j+1][i],solid);
            triangle(s[j][i+1],s[j+1][i+1],s[j+1][i],body[j][i+1],body[j+1][i+1],body[j+1][i],solid);
        }
    }
    int L=sizeof(WORDS)-1;
    for (int r=0;r<rows;r++) for (int c=0;c<cols;c++) {
        float u=(c+.5f)/cols, v=(r+.85f)/rows; if (v<r0||v>r1) continue;
        int id=seed*7919+r*131+c;
        V p=bil(s,u,v), a=bil(s,fmaxf(u-.5f/cols,0),v), b=bil(s,fminf(u+.5f/cols,1),v);
        float k=zoom*DIST/(DIST-p.z), dx=b.x-a.x, dy=b.y-a.y, w=sqrtf(dx*dx+dy*dy);
        float ang=atan2f(dy,dx); if (ang>PI/2) ang-=PI; if (ang<-PI/2) ang+=PI;
        V col=bil(lit,u,v); float al=1, e=1;
        if (fly<1) {
            float d=hash(id)*.42f; e=outc(d,d+.55f,fly);
            float th=hash(id+1)*2*PI+(1-e)*4.6f, ph=hash(id+2)*1.3f-1, R=.9f+1.1f*hash(id+3);
            V far=add(home,v3(cosf(th)*R,ph*R*.9f,sinf(th)*R*.8f));
            V q=screen(far); float bend=sinf(e*PI)*70*(hash(id+4)-.5f);
            p=v3(lerp(q.x,p.x,e)+bend,lerp(q.y,p.y,e)-bend*.6f,lerp(q.z,p.z,e));
            al=clamp((fly-d*.55f)*6,0,1)*lerp(.55f,1,e); ang=lerp(th-PI,ang,e);
        }
        if (twinkle>0) { float t=sinf(T*(1.6f+2*hash(id+5))+hash(id+6)*40);
            col=mul(col,1+twinkle*powf(fmaxf(t,0),24)); }
        if (p.x<-20||p.x>W+20||p.y<-20||p.y>STAGE+10) continue;
        glyph((Glyph){p.x,p.y,p.z, cell*k*1.22f*clamp(.35f+.75f*w/(cell*k),.6f,1.05f),
              ang*.85f, e<1?-al:al, col, WORDS[(c+r*7+seed)%L]});
    }
}

// ---- picture tools --------------------------------------------
static void blur1(float *b, int w, int h, int ch, int r) {       // two box passes
    if (r<1) return; float k=1.f/(2*r+1);
    for (int pass=0;pass<2;pass++) {
        for (int y=0;y<h;y++) for (int c=0;c<ch;c++) { float s=0, *p=b+y*w*ch+c;
            for (int x=-r;x<=r;x++) s+=p[(x<0?0:x)*ch];
            for (int x=0;x<w;x++) { tmp[x]=s*k; s+=p[(x+r+1<w?x+r+1:w-1)*ch]-p[(x-r>0?x-r:0)*ch]; }
            for (int x=0;x<w;x++) p[x*ch]=tmp[x]; }
        int n=w*ch; static float sum[QW*3]; memset(sum,0,sizeof sum);
        for (int y=-r;y<=r;y++) for (int x=0;x<n;x++) sum[x]+=b[(y<0?0:y)*n+x];
        for (int y=0;y<h;y++) { const float *A=b+(y+r+1<h?y+r+1:h-1)*n, *B=b+(y-r>0?y-r:0)*n;
            for (int x=0;x<n;x++) { tmp[y*n+x]=sum[x]*k; sum[x]+=A[x]-B[x]; } }
        memcpy(b,tmp,sizeof(float)*n*h);
    }
}
static void addup(const float *q, float gain) {                   // bilinear 4x, additive
    for (int y=0;y<H;y++) { float fy=clamp((y+.5f)/4-.5f,0,QH-1.01f); int j=fy; fy-=j;
        for (int x=0;x<W;x++) { float fx=clamp((x+.5f)/4-.5f,0,QW-1.01f); int i=fx; fx-=i;
            const float *a=q+(j*QW+i)*3, *b=a+QW*3; float *o=img+(y*W+x)*3;
            for (int c=0;c<3;c++) o[c]+=gain*((a[c]*(1-fx)+a[c+3]*fx)*(1-fy)+(b[c]*(1-fx)+b[c+3]*fx)*fy); } } }

// ---- pictures prepared by prep.py ----------------------------
static unsigned char *load(const char *f, size_t n) {
    FILE *h=fopen(f,"rb"); unsigned char *p=malloc(n);
    if (!h||fread(p,1,n,h)!=n) { fprintf(stderr,"missing %s\n",f); exit(1); } fclose(h); return p; }
#define CAPH 220
static int ltr;                              // Latin captions are written left to right
static void caption(const unsigned char *m, int y0, float in, float out) {
    if (in<=0||out>=1) return;
    for (int y=0;y<CAPH;y++) for (int x=0;x<W;x++) {
        float a=m[y*W+x]/255.f; if (a<=0) continue;
        a*=ease(0,.16f,in*1.16f-(ltr?x:W-x)/(float)W)*(1-out);           // in reading order
        float *o=img+((y0+y)*W+x)*3; o[0]=lerp(o[0],1,a); o[1]=lerp(o[1],.95f,a); o[2]=lerp(o[2],.86f,a); } }
// ---- the tree ------------------------------------------------
// Every branch is one drooping, saw-edged surface; nineteen rings make a fir.
#define RINGS 19
#define TOP 3.72f
static float reach(float y) {                    // outline of the tree at height y
    return 1.72f*powf(clamp(1-y/TOP,0,1),.90f)+.05f; }

static void branch(float y, float ang, float len, int seed, float fly) {
    static Mesh m; m.body=.42f;
    V out=v3(cosf(ang),0,sinf(ang)), side=v3(-sinf(ang),0,cosf(ang));
    float f=hash(seed)*6.28f, wide=(.085f+.135f*len)*(1+.25f*hash(seed+1));
    float wind=.012f*len*sinf(T*1.3f+ang*2+y);
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float v=j/(MV-1.f), u=k/(MU-1.f)*2-1, au=fabsf(u);
        float saw=1+.30f*sinf(v*(20+22*len)+f+au*3);                       // needles
        float w=wide*powf(sinf(PI*powf(clamp(v*.95f+.04f,0,1),.62f)),.85f)*saw;
        float r=len*v*(1-.10f*au*au);
        float drop=.66f*len*powf(v,1.15f)-.17f*len*powf(v,4);     // droop, then a lifted tip
        float h=y+.49f*len+.03f-drop-.55f*au*au*w+.020f*sinf(u*9+v*14+f)+wind*v*v;
        m.p[j][k]=add(add(mul(out,r+.04f),mul(side,u*w)),v3(0,h,0));
        float vein=expf(-u*u*60), tip=ease(.45f,1,v);
        V c=mix(PINE0,PINE1,clamp(.08f+.50f*tip+.30f*vein+.22f*sinf(v*(20+22*len)+f+au*3),0,1));
        float frost=ease(.66f,1.08f,v+.14f*au+.14f*sinf(u*7+v*9+f*3))*(.35f+.55f*hash(seed+5));
        m.c[j][k]=mix(c,SNOW,frost);
        m.ao[j][k]=lerp(.16f,1.12f,ease(.18f,.95f,v));
    }
    int cols=clamp(2*wide/.029f,6,26), rows=clamp(len*1.12f/.031f,9,60);
    surface(&m,cols,rows,.0300f,seed*3+11,fly,v3(0,y,0),-1,2,.7f);
}
static void tree(void) {
    for (int k=0;k<RINGS;k++) {
        float q=k/(RINGS-1.f), y=TOP*powf(q,.93f)*.965f, len=reach(y);
        int n=lerp(23,6,powf(q,.75f));
        for (int i=0;i<n;i++) { int id=k*31+i;
            float ang=(i+(k&1)*.5f+.35f*(hash(id)-.5f))/n*2*PI+k*.7f;
            float t0=.05f+2.7f*q+.35f*hash(id+7), fly=clamp((T-t0)/2.5f,0,1);
            if (fly<=0) continue;
            branch(y+.09f*(hash(id+9)-.5f),ang,len*(.84f+.24f*hash(id+3)),500+id,fly); }
    }
    for (int i=0;i<7;i++) branch(TOP*.97f,i*.8976f,.15f,1300+i,clamp((T-3.0f)/2.4f,0,1));
    static Mesh m; m.body=.42f;                                   // the leader shoot, up to the star
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) { float v=j/(MV-1.f), a=k/(MU-1.f)*2*PI, r=.085f*(1-.72f*v)*(1+.25f*sinf(v*30+a*3));
        m.p[j][k]=v3(r*cosf(a),TOP*.93f+v*.42f,r*sinf(a)); m.c[j][k]=mix(PINE1,SNOW,.25f+.25f*sinf(v*30+a*3)); m.ao[j][k]=.95f; }
    surface(&m,18,14,.029f,1400,clamp((T-3.1f)/2.4f,0,1),v3(0,TOP,0),-1,2,.7f);
}

// ---- baubles, garland, star ----------------------------------
static void ball(V c, float r, V col, int seed, float shine) {
    static Mesh m; if (r<.004f) return; m.body=.62f;
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float b=j/(MV-1.f)*PI, a=k/(MU-1.f)*2*PI;
        m.p[j][k]=add(c,v3(r*cosf(a)*sinf(b),r*cosf(b),r*sinf(a)*sinf(b)));
        m.c[j][k]=j<3?v3(1,.86f,.55f):mix(col,v3(1,1,1),.10f*(sinf(b*7)>.55f)); m.ao[j][k]=1.05f; }
    gloss=shine; surface(&m,clamp(r*2*PI/.030f,14,40),clamp(r*PI/.032f,7,20),.030f,seed,1,c,-1,2,1.2f); gloss=.28f;
}
#define TURNS 6.5f
static V spiral(float s) {                       // s: 0 at the foot, 1 under the star
    float y=.16f+s*TOP*.885f, a=s*TURNS*2*PI, r=reach(y)*.965f+.05f;
    return v3(r*cosf(a),y-.055f*(1-.6f*s)*fabsf(sinf(a*2.5f)),r*sinf(a)); }
static void garland(float show) {
    static Mesh m; if (show<=0) return; m.body=.50f;
    const int N=44;
    for (int s=0;s<N;s++) { if (s/(float)N>show) break;
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float t=(s+j/(MV-1.f))/N, u=k/(MU-1.f)*2-1; V p=spiral(t);
            V o=norm(v3(p.x,.35f,p.z));
            m.p[j][k]=add(p,add(v3(0,u*.030f*(1.15f-.4f*t),0),mul(o,.022f*sinf(t*260))));
            m.c[j][k]=mix(GOLD0,GOLD1,.45f+.35f*cosf(t*260)+.3f*(fabsf(u)>.7f)); m.ao[j][k]=1.25f; }
        float hi=show*N-s; surface(&m,3,26-13*s/N,.025f,3000+s,1,v3(0,0,0),-1,hi>=1?2:hi,2.2f);
    }
}
static void star(float g, float on) {
    static Mesh m; if (g<=.02f) return; m.body=.70f; gloss=.5f;
    float sp=atan2f(-syaw,cyaw)+(1-g)*5+.38f*sinf(T*.9f);      // it sways, facing us
    for (int face=0;face<2;face++) {
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float v=j/(MV-1.f), a=k/(MU-1.f)*2*PI, w=fabsf(fmodf(a/(2*PI)*5,1)*2-1);
            float r=g*lerp(.35f,.130f,1-w)*v, z=(face?-1:1)*g*.095f*(1-v)*(.55f+.45f*w);
            float x=r*sinf(a+PI), y=-r*cosf(a+PI);
            m.p[j][k]=v3(x*cosf(sp)+z*sinf(sp),TOP+.42f+y,-x*sinf(sp)+z*cosf(sp));
            m.c[j][k]=mul(mix(GOLD0,GOLD1,.35f+.65f*w),1+.25f*on); m.ao[j][k]=1.15f; }
        surface(&m,70,14,.023f,4000+face*99,1,v3(0,0,0),-1,2,1.5f);
    }
    gloss=.28f;
}

// ---- gifts and snow ------------------------------------------
static void face(V o, V a, V b, V paper, V tie, int seed) {
    static Mesh m; m.body=.55f; float la=sqrtf(dot(a,a)), lb=sqrtf(dot(b,b));
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float u=k/(MU-1.f), v=j/(MV-1.f); m.p[j][k]=add(o,add(mul(a,u),mul(b,v)));
        int r=fabsf(u-.5f)<.10f||fabsf(v-.5f)<.10f;
        m.c[j][k]=r?tie:mul(paper,.86f+.14f*(sinf(u*22)*sinf(v*22)>0)); m.ao[j][k]=1.1f; }
    surface(&m,la/.030f,lb/.032f,.0305f,seed,1,o,-1,2,.8f);
}
static V bowAt, bowR; static float bowS;
static V bowc(float s, int id) { float x=id&1?1:-1;
    V p=add(mul(bowR,x*.22f*bowS*powf(sinf(PI*s),.85f)),v3(0,bowS*(.09f*sinf(2*PI*s)+.11f*sinf(PI*s)),0));
    return add(bowAt,p); }
static void gift(float ang, float dist, V size, V paper, V tie, int seed, float t0) {
    float t=T-t0; if (t<=0) return;
    float fall=t<.45f?(1-t*t/.2025f)*2.6f:.16f*fabsf(sinf((t-.45f)*8))*expf(-(t-.45f)*5);
    float ca=cosf(ang+.5f*hash(seed)), sa=sinf(ang+.5f*hash(seed));
    V X=v3(-sa,0,ca), Z=v3(ca,0,sa), c=v3(dist*cosf(ang),FLOOR+fall,dist*sinf(ang));
    V a=mul(X,size.x), b=v3(0,size.y,0), d=mul(Z,size.z);
    V o=sub(sub(c,mul(a,.5f)),mul(d,.5f));
    face(o,a,b,paper,tie,seed); face(add(o,d),a,b,paper,tie,seed+31);
    face(o,d,b,paper,tie,seed+62); face(add(o,a),d,b,paper,tie,seed+93);
    face(add(o,b),a,d,mul(paper,1.08f),tie,seed+124);
    bowAt=add(c,v3(0,size.y,0)); bowR=X; bowS=.55f+size.x*.7f;
    static Mesh m; m.body=.55f;
    for (int id=0;id<2;id++) { for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float s=j/(MV-1.f), u=k/(MU-1.f)*2-1;
            m.p[j][k]=add(bowc(s,id),mul(norm(add(mul(Z,.8f),v3(0,.45f,0))),u*.045f*bowS));
            m.c[j][k]=mul(tie,.85f+.3f*fabsf(u)); m.ao[j][k]=1.3f; }
        surface(&m,4,17,.028f,seed+150+id,1,c,-1,2,1.5f); }
}
static void ground(float show) {                 // a snowfield that runs to the horizon
    static Mesh m; m.body=.62f; if (show<=0) return;
    for (int s=0;s<24;s++) { int far=s>=12;
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float v=j/(MV-1.f), a=(s%12+k/(MU-1.f))/12*2*PI, r=far?2.2f+5.6f*powf(v,1.3f):.05f+v*2.15f, x=r*cosf(a), z=r*sinf(a);
            float y=FLOOR-.015f+.10f*expf(-r*r*2.2f)+.016f*sinf(x*2.3f+1)*cosf(z*2.0f);
            m.p[j][k]=v3(x,y,z); float near=expf(-r*r/3.6f);
            m.c[j][k]=mul(mix(v3(.30f,.46f,.80f),SNOW,near),show*(.27f+.66f*near)); m.ao[j][k]=lerp(.45f,1,ease(.2f,1.0f,r)); }
        surface(&m,far?30:24,far?26:44,far?.13f:.049f,5000+s,1,v3(0,0,0),-1,2,1.8f);
    }
}
static void trunk(float fly) {
    static Mesh m; if (fly<=0) return; m.body=.40f;
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float v=j/(MV-1.f), a=k/(MU-1.f)*2*PI, r=.17f*(1+.35f*powf(v,4))*(1+.06f*sinf(a*9));
        m.p[j][k]=v3(r*cosf(a),lerp(.75f,FLOOR-.02f,v),r*sinf(a));
        m.c[j][k]=mix(v3(.20f,.10f,.07f),v3(.62f,.38f,.24f),.4f+.4f*sinf(a*9+v*5)); m.ao[j][k]=.4f+.5f*v; }
    surface(&m,34,36,.034f,6000,fly,v3(0,0,0),-1,2,0);
}

// ---- northern lights and falling snow ------------------------
static void sky(float power) {
    for (int y=0;y<QH;y++) for (int x=0;x<QW;x++) { float *o=qa+(y*QW+x)*3;
        float u=x/(float)QW, v=y/(STAGE/4.f), r=0,g=0,b=0;
        for (int c=0;c<3;c++) {
            float line=.50f-.10f*c+.10f*sinf(u*3.1f+c*2+T*.16f)+.05f*sinf(u*7.7f-T*.23f+c);
            float up=line-v, ray=.55f+.45f*sinf(u*46+4*sinf(u*9+T*.3f+c)+c*3+T*.5f);
            float a=up>0?expf(-up*(5.2f+c))*(.35f+.65f*ray):expf(up*34); a*=.5f+.5f*sinf(u*4.5f+c*2.4f+T*.21f);
            r+=a*(c==2?.30f:.03f); g+=a*(c==2?.12f:.42f); b+=a*(c==2?.46f:.27f); }
        float e=power*clamp((1-v)*4,0,1); o[0]=r*e; o[1]=g*e; o[2]=b*e; }
    blur1(qa,QW,QH,3,2);
}
static void dot2(float *b, int w, int h, float x, float y, float r, V c, float a) {   // soft additive dot
    int R=r*2.6f+1; for (int j=y-R;j<=y+R;j++) for (int i=x-R;i<=x+R;i++) {
        if (i<0||j<0||i>=w||j>=h) continue; float d=((i-x)*(i-x)+(j-y)*(j-y))/(r*r), g=expf(-d)*a;
        float *o=b+(j*w+i)*3; o[0]+=c.x*g; o[1]+=c.y*g; o[2]+=c.z*g; } }
static void snow(int layer, int n) {
    for (int i=0;i<n;i++) { int id=layer*5000+i*13; float h=hash(id), sp=layer==0?60:layer==1?105:210;
        float y=fmodf(hash(id+1)*1560+T*sp*(.7f+.6f*h),1560)-60;
        float x=fmodf(hash(id+2)*1240+T*(14+10*layer)+30*sinf(T*(.5f+h)+i)+1240,1240)-80;
        if (layer==2) dot2(qb,QW,STAGE/4,x/4,y/4,3.0f+3.5f*h,v3(.75f,.86f,1),.30f);
        else dot2(img,W,STAGE,x,y,layer?2.0f+1.6f*h:1.0f+.8f*h,v3(.80f,.90f,1),layer?.75f:.45f); } }

static void scrim(int y0, float a) {             // a soft shade behind a caption
    if (a<=0) return; for (int y=y0-120;y<STAGE;y++) { float d=(y-y0-105)/105.f, k=1-.74f*a*(y>y0+105?1:expf(-d*d*1.3f));
        for (int x=0;x<W*3;x++) img[y*W*3+x]*=k; } }
static int byz(const void *a, const void *b) { float x=((Glyph*)a)->z,y=((Glyph*)b)->z; return (x>y)-(x<y); }
#define LIT 10.6f                                // the star comes on

int main(int argc, char **argv) {
    int from=atoi(argv[1]), to=atoi(argv[2]), step=argc>3?atoi(argv[3]):1, codeh=atoi(getenv("CODEH"));
    const char *lang=getenv("LANG_CODE"); ltr=lang&&strcmp(lang,"ar");
    size_t n=0; for (int i=0;i<9;i++) n+=26*MIP[i]*MIP[i];
    unsigned char *at=load("atlas.raw",n), *p=at;
    for (int i=0;i<9;i++) { int c=26*MIP[i]*MIP[i]; atlas[i]=malloc(c*4); for (int k=0;k<c;k++) atlas[i][k]=*p++/255.f; }
    unsigned char *c1=load("cap1.raw",W*CAPH), *c2=load("cap2.raw",W*CAPH);
    unsigned char *code=load("code.raw",(size_t)W*codeh*3), *out=malloc(W*H*3);
    static const V BALL[4]={{.92f,.05f,.13f},{1.f,.70f,.22f},{.45f,.80f,1.f},{.95f,.93f,.98f}};

    for (int f=from; f<to; f+=step) {
        T=f/(float)FPS; ng=0;
        // camera: rise with the growing tree, then one long pull back
        float pull=ease(4.6f,8.6f,T), rise=ease(.4f,5.0f,T);
        zoom=expf(lerp(logf(lerp(330,372,rise)),logf(lerp(218,226,ease(9,17.5f,T))),pull));
        float yaw=-2.2f+.34f*T-.0085f*T*T, pit=lerp(lerp(.02f,.26f,rise),.17f,pull);
        cyaw=cosf(yaw); syaw=sinf(yaw); cpit=cosf(pit); spit=sinf(pit);
        target=mix(v3(0,lerp(.55f,2.55f,rise),0),v3(0,1.98f,0),pull); camx=W/2; camy=lerp(620,624,pull);
        V L=norm(v3(-.45f,.78f,.60f));
        light=v3(L.x*cyaw-L.z*syaw,L.y,L.x*syaw+L.z*cyaw); eye=v3(-syaw,.15f,cyaw);
        lamps=ease(8.4f,10.4f,T); burst=T-LIT; glowing=ease(LIT-.05f,LIT+.35f,T);

        for (int y=0;y<H;y++) { float v=clamp(y/(float)STAGE,0,1), e=y<STAGE?clamp((STAGE-y)/160.f,0,1):0;
            for (int x=0;x<W;x++) { float *o=img+(y*W+x)*3, dx=(x-W/2)/560.f, dy=(y-620)/620.f, g=expf(-(dx*dx+dy*dy)*1.5f);
                o[0]=.004f+e*(.010f+.018f*v+g*(.020f+.085f*lamps)); o[1]=.006f+e*(.020f+.028f*v+g*(.035f+.045f*lamps)); o[2]=.012f+e*(.055f+.050f*v+g*(.055f+.012f*lamps)); } }
        sky(.80f*ease(0,2,T)*lerp(1,.80f,lamps)); addup(qa,1);
        for (int i=0;i<150;i++) { float tw=.55f+.45f*sinf(T*(1+2*hash(i+9000))+i);
            dot2(img,W,STAGE,hash(i+9200)*W,hash(i+9400)*900,.8f+.9f*powf(hash(i+9600),6),v3(.8f,.9f,1),.75f*tw*(1-hash(i+9400)*.7f)); }
        for (int i=0;i<STAGE*W;i++) zb[i]=-99;
        memset(qb,0,sizeof qb); snow(0,190);

        ground(ease(.2f,2.2f,T)); trunk(clamp((T-.1f)/2.2f,0,1)); tree();
        for (int i=0;i<58;i++) { float q=powf((i+.5f)/58,1.25f), y=.02f+q*TOP*.77f+.34f, a=i*2.39996f+.4f, r=reach(y)*(.97f+.05f*hash(i+70));
            float s=5.2f+2.9f*q+.25f*hash(i+71), t=T-s; if (t<=0) continue;
            float g=t>1.1f?1:1-expf(-6*t)*cosf(t*13);                          // a small spring
            float R=(.098f+.034f*hash(i+72))*(1-.40f*q)*g, sw=.05f*sinf(T*1.6f+i);
            ball(v3(r*cosf(a+sw*.4f),y-R*.75f,r*sinf(a+sw*.4f)),R,BALL[i%4],2000+i*17,.85f); }
        garland(ease(7.2f,9.6f,T));
        float sg=T-9.7f; star(sg<=0?0:sg>1.4f?1:1-expf(-5*sg)*cosf(sg*10),glowing);
        static const float G[9][5]={{0,1.02f,.52f,.40f,0},{.75f,1.18f,.36f,.52f,1},{1.45f,1.02f,.50f,.30f,2},{2.2f,1.15f,.40f,.44f,3},
            {2.9f,1.0f,.56f,.36f,1},{3.6f,1.2f,.38f,.30f,0},{4.25f,1.04f,.46f,.50f,2},{4.95f,1.2f,.54f,.32f,3},{5.62f,1.12f,.36f,.42f,1}};
        static const V PAP[4]={{.80f,.04f,.12f},{.06f,.42f,.30f},{.94f,.90f,.88f},{.12f,.22f,.52f}}, TIE[4]={{1.f,.80f,.38f},{.96f,.92f,.88f},{.86f,.06f,.14f},{.92f,.94f,1.f}};
        for (int i=0;i<9;i++) { int k=G[i][4];
            gift(G[i][0],G[i][1]+.12f,v3(G[i][2],G[i][3],G[i][2]*.9f),PAP[k],TIE[k],7000+i*400,8.7f+.13f*((i*4)%9)); }

        // ambient occlusion from the depth buffer
        for (int y=0;y<STAGE/4;y++) for (int x=0;x<QW;x++) { float s=0; for (int j=0;j<4;j+=2) for (int i=0;i<4;i+=2) {
            float z=zb[(y*4+j)*W+x*4+i]; s+=z<-50?-1.6f:z; } zq[y*QW+x]=s/4; }
        for (int i=0;i<QW*(STAGE/4);i++) occ[i]=1;
        for (int k=0;k<2;k++) { memcpy(zs,zq,sizeof zs); int r=clamp(zoom*(k?.085f:.024f)/4,1,30); blur1(zs,QW,STAGE/4,1,r);
            for (int i=0;i<QW*(STAGE/4);i++) occ[i]*=1-clamp((zs[i]-zq[i])*(k?1.6f:4.0f),-.10f,k?.52f:.42f); }
        for (int y=0;y<STAGE;y++) for (int x=0;x<W;x++) if (zb[y*W+x]>-50) { float o=occ[(y/4)*QW+x/4]; o*=o;
            float *q=img+(y*W+x)*3; q[0]*=o; q[1]*=o; q[2]*=o; }
        qsort(gl,ng,sizeof *gl,byz);
        for (int i=0;i<ng;i++) { Glyph *g=gl+i; int x=clamp(g->x,0,W-1), y=clamp(g->y,0,STAGE-1);
            if (g->a<0) g->a=-g->a;
            else { float d=zb[y*W+x]-g->z; g->a*=1-clamp((d-.022f)/.030f,0,1); if (g->a<.01f) continue;
                g->c=mul(g->c,occ[(y/4)*QW+x/4]); }
            g->c=mul(g->c,1.26f); stamp(g,STAGE); }

        // fairy lights along the garland
        for (int i=0;i<170;i++) { float s=(i+.5f)/170; if (s>lamps) break;
            V w=spiral(s); w=add(w,mul(norm(v3(w.x,.3f,w.z)),.05f)); w.y-=.075f; V q=screen(w);
            if (q.x<2||q.y<2||q.x>W-3||q.y>STAGE-3) continue;
            float d=zb[(int)q.y*W+(int)q.x]-q.z, vis=1-clamp((d-.05f)/.10f,0,1); if (vis<=0) continue;
            float age=clamp((lamps-s)*8,0,1), tw=.72f+.28f*sinf(T*(2+3*hash(i+20))+i*2.1f); tw*=age*vis*(1+.7f*(1-age));
            V c=i%5==2?v3(1,.30f,.25f):i%5==4?v3(.50f,.80f,1):v3(1,.80f,.46f); float r=zoom*.0155f;
            dot2(img,W,STAGE,q.x,q.y,r*3.1f,c,.55f*tw); dot2(img,W,STAGE,q.x,q.y,r,mix(c,v3(1,1,1),.55f),1.7f*tw); }

        // the star lights up
        if (T>9.8f) { V q=screen(v3(0,TOP+.42f,0)); float fl=glowing*(.62f+.08f*sinf(T*2.3f)+1.4f*expf(-fmaxf(burst,0)*2.4f)), k=zoom/232;
            for (int y=0;y<STAGE;y++) for (int x=0;x<W;x++) { float dx=(x-q.x)/k, dy=(y-q.y)/k, r2=dx*dx+dy*dy; if (r2>520*520) continue;
                float r=sqrtf(r2)+1, a=.50f*expf(-r2/(74*74))+.16f*expf(-r/110);
                a+=.75f*expf(-fabsf(dx)/2.6f-fabsf(dy)/120)+.75f*expf(-fabsf(dy)/2.6f-fabsf(dx)/120);
                float d1=(dx+dy)*.7071f, d2=(dx-dy)*.7071f; a+=.35f*(expf(-fabsf(d1)/2.2f-fabsf(d2)/52)+expf(-fabsf(d2)/2.2f-fabsf(d1)/52));
                a*=fl; float *o=img+(y*W+x)*3; o[0]+=a; o[1]+=a*.80f; o[2]+=a*.46f; }
            for (int i=0;i<46;i++) { float t=burst-hash(i+31)*.25f; if (t<=0||t>2.4f) continue;      // sparks
                float a=hash(i+32)*2*PI, v=(170+260*hash(i+33))*k, e=1-expf(-t*2.2f);
                dot2(img,W,STAGE,q.x+cosf(a)*v*e,q.y+sinf(a)*v*e+60*t*t,1.8f+1.6f*hash(i+34),v3(1,.82f,.45f),1.1f*(1-t/2.4f)); } }

        snow(1,85); snow(2,20); blur1(qb,QW,QH,3,1); addup(qb,1);
        scrim(1190,ease(1.5f,2.5f,T)*(1-ease(4.8f,5.6f,T))); scrim(1240,ease(11.9f,12.9f,T));
        caption(c1,1190,ease(1.5f,2.9f,T),ease(4.8f,5.6f,T));
        caption(c2,1240,ease(11.9f,13.4f,T),0);

        for (int pass=0;pass<3;pass++) {
            if (!pass) for (int y=0;y<QH;y++) for (int x=0;x<QW;x++) for (int c=0;c<3;c++) { float s=0;
                for (int j=0;j<4;j++) for (int i=0;i<4;i++) s+=fmaxf(img[((y*4+j)*W+x*4+i)*3+c]-.42f,0); qa[(y*QW+x)*3+c]=fminf(s/16,1.1f); }
            blur1(qa,QW,QH,3,pass==0?1:pass==1?6:20);
            if (!pass) memcpy(qb,qa,sizeof qb); else if (pass==1) for (int i=0;i<QW*QH*3;i++) qb[i]=qb[i]*.22f+qa[i]*.36f;
            else for (int i=0;i<QW*QH*3;i++) qb[i]+=qa[i]*.60f; }
        addup(qb,1);

        float sc=(codeh-(H-STAGE))*clamp(T/DURATION,0,1); int s0=sc; float sf=sc-s0;
        for (int y=STAGE;y<H;y++) { float e=clamp((y-STAGE-6)/70.f,0,1)*clamp((H-y)/90.f,0,1); int j=y-STAGE+s0; if (j>codeh-2) j=codeh-2;
            for (int x=0;x<W*3;x++) img[y*W*3+x]+=(code[j*W*3+x]*(1-sf)+code[(j+1)*W*3+x]*sf)/255*e*.80f; }
        for (int x=0;x<W;x++) { float e=sinf(PI*x/W); float *o=img+(STAGE*W+x)*3; o[0]+=.05f*e; o[1]+=.22f*e; o[2]+=.17f*e; }
        float in=ease(0,.5f,T);
        for (int i=0;i<W*H;i++) { float d=hash(i+f*7919)*1.6f-.8f; for (int c=0;c<3;c++) { float v=img[i*3+c]*in;
            if (v>.72f) v=.72f+.28f*tanhf((v-.72f)/.40f); out[i*3+c]=clamp(v*255+d+.5f,0,255); } }
        fwrite(out,1,W*H*3,stdout); fprintf(stderr,"%d %d\n",f,ng);
    }
    return 0;
}
