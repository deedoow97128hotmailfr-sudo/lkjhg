#pragma once
// Moteur TD-PSOLA : hauteur et formants independants. C++ pur, sans dependance.
#include <vector>
#include <cmath>
#include <algorithm>

struct ChoirParams { int mode=0, lead=0, voices=10; float human=0.5f, width=0.8f, mix=0.8f, reverb=0.25f, outDb=0.f; };

class ChoirEngine {
    static constexpr int N=65536, M=N-1, MK=256, MAXV=16;
    static constexpr float PI=3.14159265f;
    struct Mark { long long pos=0; float period=200; bool voiced=false; };
    struct Voice { double next=0; float phase=0, rate=5, drift=0, target=0; unsigned seed=1; };
    struct Comb { std::vector<float> b; int i=0; float z=0;
        float run(float x){ float y=b[i]; z=y*0.65f+z*0.35f; b[i]=x+z*0.80f; if(++i>=(int)b.size()) i=0; return y; } };
    struct Allpass { std::vector<float> b; int i=0;
        float run(float x){ float y=b[i]; b[i]=x+y*0.5f; if(++i>=(int)b.size()) i=0; return y-x; } };
    std::vector<float> in, outL, outR;
    Mark marks[MK]; Voice v[MAXV]; Comb comb[2][4]; Allpass ap[2][2];
    double sr=48000; long long n=0; int maxP=600, lat=2400, markCount=0, hop=0;
    float period=240, hpx[2]{}, hpy[2]{}, lim=1; bool voiced=false;

    static float rnd(unsigned& s){ s=s*1664525u+1013904223u; return (s>>8)/8388608.f-1.f; }
    float at(long long i) const { return i<0?0.f:in[i&M]; }
    float read(double p) const { // interpolation cubique
        long long i=(long long)std::floor(p); float f=float(p-i);
        float a=at(i-1),b=at(i),c=at(i+1),d=at(i+2);
        return b+0.5f*f*(c-a+f*(2*a-5*b+4*c-d+f*(3*(b-c)+d-a))); }

    void detect(){ // YIN decime
        int D=std::max(1,int(sr/16000)), hi=maxP/D, lo=std::max(2,int(sr/900)/D), W=hi;
        float x[1400]; long long start=n-(long long)(W+hi)*D;
        for(int i=0;i<W+hi;++i){ float s=0; for(int k=0;k<D;++k) s+=at(start+i*D+k); x[i]=s/D; }
        float d[700], sum=0; int best=0;
        for(int t=1;t<hi;++t){ float e=0; for(int i=0;i<W;++i){ float q=x[i]-x[i+t]; e+=q*q; }
            sum+=e; d[t]= sum>1e-9f ? e*t/sum : 1.f; }
        for(int t=lo;t<hi-1;++t) if(d[t]<0.18f){ while(t<hi-2 && d[t+1]<d[t]) ++t; best=t; break; }
        voiced=best>0;
        if(voiced){ float a=d[best-1],b=d[best],c=d[best+1], den=a-2*b+c;
            period=(best+(std::fabs(den)>1e-9f?0.5f*(a-c)/den:0.f))*D; }
    }
    void mark(){ // marques d'analyse synchrones avec la periode
        const Mark last=marks[(markCount+MK-1)%MK];
        float P=voiced?period:float(sr/200);
        long long c=last.pos+(long long)P; int s=voiced?int(P/8):0, half=int(P/2);
        if(c+s+half+2>=n) return;
        long long best=c; float score=-1e30f;
        for(int o=-s;o<=s;++o){ float xy=0,yy=1e-9f;
            for(int i=-half;i<half;i+=2){ float y=at(c+o+i); xy+=at(last.pos+i)*y; yy+=y*y; }
            float r=xy/std::sqrt(yy); if(r>score){score=r;best=c+o;} }
        marks[markCount%MK]={best,P,voiced}; ++markCount;
    }
    const Mark& nearest(double t) const {
        int best=(markCount+MK-1)%MK; double bd=1e18;
        for(int k=1;k<=std::min(markCount,MK);++k){ int i=(markCount-k)%MK; double d=std::fabs(marks[i].pos-t);
            if(d<bd){bd=d;best=i;} else if(marks[i].pos<t) break; }
        return marks[best];
    }
    void grain(int k,const ChoirParams& p){
        Voice& s=v[k]; const Mark m=nearest(s.next);
        // demi-tons et formants par pupitre : Hommes, Femmes, Enfants, Cri
        int type=p.mode==4 ? k%3 : p.mode; bool low=p.lead==0;
        float semi=0, form=1;
        if(type==0){ semi= low ? (k%2?-12.f:0.f) : -12.f; form=0.86f; }
        else if(type==1){ semi= low ? (k%4==3?0.f:12.f) : 0.f; form=low?1.16f:1.02f; }
        else if(type==2){ semi= low ? 12.f : (k%4==3?12.f:0.f); form=low?1.32f:1.20f; }
        else { semi= (k%4==3) ? (low?12.f:-12.f) : 0.f; form=1.07f; }
        form*=1.f+0.05f*std::sin(k*2.39f);
        float P=m.period, gap=P, ratio=1;
        if(m.voiced){
            s.phase+=2*PI*s.rate*P/float(sr);
            if(rnd(s.seed)>0.96f) s.target=rnd(s.seed);
            s.drift+=0.03f*(s.target-s.drift);
            float cents=p.human*(14*s.drift+(type==3?6.f:16.f)*std::sin(s.phase))+9*std::sin(k*4.1f);
            ratio=std::pow(2.f,(semi+cents/100)/12); gap=P/ratio;
        } else { form=1; gap=P*(1+0.3f*rnd(s.seed)); }
        float half=P/form, g=std::min(1.5f,form/ratio)*1.6f/std::sqrt((float)p.voices);
        float pos=p.voices>1 ? 2.f*((k*7)%p.voices)/(p.voices-1)-1 : 0;
        float a=(pos*p.width+1)*PI/4, gl=g*std::cos(a), gr=g*std::sin(a);
        double delay=sr*p.human*(0.004+0.030*((k*5)%16)/16.0);
        long long centre=(long long)(s.next+lat+delay); int h=(int)half;
        for(int i=-h;i<=h;++i){ long long o=centre+i; if(o<n) continue;
            float w=0.5f+0.5f*std::cos(PI*i/half), x=w*read(m.pos+double(i)*form);
            outL[o&M]+=x*gl; outR[o&M]+=x*gr; }
        s.next+=gap;
    }
public:
    int latency() const { return lat; }
    void prepare(double rate){
        sr=std::min(rate,192000.0); maxP=int(sr/80); lat=4*maxP;
        in.assign(N,0); outL.assign(N,0); outR.assign(N,0);
        n=0; markCount=0; hop=0; lim=1; voiced=false; period=float(sr/200);
        for(auto& m:marks) m=Mark();
        for(int k=0;k<MAXV;++k){ v[k]=Voice(); v[k].seed=7919u*(k+1); v[k].phase=k*1.7f; v[k].rate=4.6f+0.11f*k; }
        const int cl[4]={1116,1188,1277,1356}, al[2]={556,441};
        for(int c=0;c<2;++c){ hpx[c]=hpy[c]=0;
            for(int i=0;i<4;++i){ comb[c][i]=Comb(); comb[c][i].b.assign(size_t((cl[i]+c*23)*sr/44100),0); }
            for(int i=0;i<2;++i){ ap[c][i]=Allpass(); ap[c][i].b.assign(size_t((al[i]+c*23)*sr/44100),0); } }
    }
    void process(float* L,float* R,int count,const ChoirParams& p){
        float hp=std::exp(-2*PI*110.f/float(sr)), rel=std::exp(-1.f/float(0.08*sr));
        float gain=std::pow(10.f,p.outDb/20), ceil=0.891f; // -1 dBFS
        for(int j=0;j<count;++j){
            in[n&M]=0.5f*(L[j]+R[j]);
            if(++hop>=256){ hop=0; detect(); }
            mark();
            for(int k=0;k<p.voices;++k){
                if(v[k].next<n-4*maxP) v[k].next=double(n-2*maxP);
                while(v[k].next<=n-2*maxP) grain(k,p);
            }
            float ch[2]={outL[n&M],outR[n&M]}; outL[n&M]=outR[n&M]=0;
            float dry=at(n-lat), o[2];
            for(int c=0;c<2;++c){
                float x=ch[c];
                if(p.mode==3) x=std::tanh(2.5f*x)*0.6f; // cri : saturation
                float y=hp*(hpy[c]+x-hpx[c]); hpx[c]=x; hpy[c]=y;
                float wet=0; for(auto& cb:comb[c]) wet+=cb.run(y*0.2f);
                for(auto& a:ap[c]) wet=a.run(wet);
                o[c]=((y+wet*p.reverb)*p.mix+dry*(1-p.mix))*gain;
            }
            float peak=std::max(std::fabs(o[0]),std::fabs(o[1]));
            float need=peak>ceil?ceil/peak:1.f;
            lim=need<lim?need:need+(lim-need)*rel;
            L[j]=o[0]*lim; R[j]=o[1]*lim; ++n;
        }
    }
};
