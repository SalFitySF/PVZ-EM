#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>
#include "EMReceive.h"

namespace em {
// Storage safety only. No per-trajectory admission limit.
constexpr uint64_t cap=std::numeric_limits<uint64_t>::max();
constexpr uint64_t addCounts(uint64_t a,uint64_t b){return a>cap-b?cap:a+b;}
constexpr int peaDamage(uint64_t n){return int(std::min<uint64_t>(50000,n)*20);}
// The projectile plane is 24 artwork pixels from each row's top.
constexpr int muzzleY=24;
constexpr int liftPixels=50-muzzleY;
constexpr double screenY(double y){return 80-liftPixels+100*y;}
constexpr double screenX(double x){return 40+80*x;}
// A field on an outer tile extends half a cell beyond the planting grid.
// Keep the complete orbit, including the bottom tangent at pixel 604.
constexpr bool inFlight(double x,double y){
    return x>-.55 && x<9.55 && y>-.6 && y<5.55;
}
inline double edgeAlpha(double x,double y){
    double t=std::clamp(std::min({x,800-x,y,600-y})/16.,0.,1.);
    return t*t*(3-2*t);
}
constexpr double tick=3.33/80.0; // logical time per 10 ms board update
enum Device { empty, source, peaRelay, repeat, split, magnet, electric, torch };
enum ShotKind : uint8_t { kindPea=0, kindPuff=1 };
enum ElectricDir : int { eRight=0, eDown=1, eLeft=2, eUp=3 };
constexpr int electricDirX(int d){return d==eRight?1:d==eLeft?-1:0;}
constexpr int electricDirY(int d){return d==eDown?1:d==eUp?-1:0;}
struct Packet {
    double x,y,vx=1,vy=0;
    int q=1;
    uint64_t count=1;
    int ignore=-1, inside=-1;
    int route=-1;
    uint64_t trace=0;
    double lift=0; // sprite altitude relative to the logical lane, in artwork pixels
    uint16_t age=0; // ticks elapsed on the current route (separates lasso stems from orbits)
    uint32_t birth=0; // emission clock tick for jitter-free dense stream thinning
    uint32_t uid=0;   // stable visual identity for height jitter & native puff trail attachment
    uint8_t kind=kindPea;
};
struct Key {
    int x,y,vx,vy,q,ignore,inside,kind;
    bool operator==(const Key&) const = default;
};
struct Hash {
    size_t operator()(const Key& k) const {
        size_t h=0;
        for(int v:{k.x,k.y,k.vx,k.vy,k.q,k.ignore,k.inside,k.kind}) h=h*1000003u+unsigned(v);
        return h;
    }
};
inline void advance(Packet& p,double t,double w,double ax,double ay=0){
    if(!w){
        p.x+=t*(p.vx+.5*ax*t); p.y+=t*(p.vy+.5*ay*t);
        p.vx+=ax*t; p.vy+=ay*t;
        return;
    }
    // Exact constant-field flow, y points down. In the drift frame this is a rotation.
    double s=sin(w*t),h=sin(w*t*.5),d=2*h*h,u=p.vy+ax/w,v=p.vx-ay/w;
    p.x+=(s*v+d*u+ay*t)/w; p.y+=(s*u-d*v-ax*t)/w;
    p.vx+=s*u-d*v; p.vy-=s*v+d*u;
}
#include "EMLoops.inc"
struct Model {
    Loops loops;
    std::array<Device,45> cells{};
    std::array<int,45> electricDir{};
    struct Mouth { double distance=0,lift=0; };
    std::array<std::array<Mouth,2>,45> mouths{};
    std::vector<Packet> shots,next;
    std::unordered_map<Key,size_t,Hash> bins;
    uint64_t peak=0,liveMax=0,clock=0;
    uint32_t nextUid=1;
    int binTier=0;
    // A bounded timing wheel. The second shot is a distinct event, never a clone
    // at the first shot's position. Simultaneous arrivals share one counter.
    static constexpr int delay=25,firePeriod=100;
    std::array<std::array<uint64_t,45>,delay> due{};
    std::array<int,45> sourceTimer{};
    std::array<unsigned,45> fired{};
    struct RelayHit { double x=0,y=0; int q=1; uint8_t kind=kindPea; bool hit=false; };
    std::array<RelayHit,45> relayHit{};
    void cancel(int i){for(auto& slot:due)slot[i]=0;sourceTimer[i]=0;}
    void put(Packet p){
        if(!p.count||!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.vx)||!std::isfinite(p.vy))return;
        // Adaptive spatial/velocity binning prevents packet-cluster explosion in dense
        // chaotic circuits while preserving exact uint64_t pea counts with zero cap.
        const double posScale=binTier==0?40.:(binTier==1?24.:14.);
        const double velScale=binTier==0?512.:(binTier==1?96.:28.);
        Key k{int(lround(p.x*posScale)),int(lround(p.y*posScale)),
              int(lround(p.vx*velScale)),int(lround(p.vy*velScale)),
              p.q,p.ignore,p.inside,int(p.kind)};
        auto [it,added]=bins.emplace(k,next.size());
        if(added)next.push_back(p);
        else{
            auto& dst=next[it->second];
            if(p.trace){
                // A probe that is merged away must not block subsequent flights.
                if(!dst.trace){
                    dst.trace=p.trace;
                    dst.route=p.route;
                    dst.age=p.age;
                }else loops.observe(p,-2);
            }else if(!dst.trace){
                // Prefer cyclic routes over stem/orphan routes so merged loop
                // packets are never unhidden by stray feeders or post-edit orphans.
                int dstIdx=loops.index(dst),pIdx=loops.index(p);
                if(dstIdx<0 && pIdx>=0){dst.route=p.route;dst.age=p.age;}
                else if(dst.route<0 && p.route>=0){dst.route=p.route;dst.age=p.age;}
                else if(dst.route==p.route && p.age>dst.age)dst.age=p.age;
            }
            if((dst.birth%7u)!=0u && (p.birth%7u)==0u)dst.birth=p.birth;
            dst.count=addCounts(dst.count,p.count);
        }
    }
    Packet launch(int i,int dir,uint64_t n)const{
        Packet p{i%9+.5,i/9+.5,double(dir),0,1,n,i};
        auto mouth=mouths[i][dir<0];
        // The exit point of a tangential shot lies on its orbit. Moving purely
        // along x here would put it outside the magnetic disk.
        double y0=p.y;
        if((dir>0?i>=9:i<36) && fields(p)==16 && cells[i+(dir>0?-9:9)]==magnet)
            advance(p,asin(mouth.distance),1,0);
        else if(fields(p)>=16 && mouth.distance>0){
            // A muzzle can lie inside the neighbouring disk. Integrate the
            // hidden part too, otherwise the first half-cell of bending is lost.
            double target=p.x+dir*mouth.distance;
            for(int j=0;j<64 && dir*p.vx>.01;++j){
                Packet before=p;move(p,.015);
                if((p.x-target)*dir>=0){
                    double lo=0,hi=.015;
                    for(int k=0;k<20;k++){
                        p=before;move(p,(lo+hi)*.5);
                        if((p.x-target)*dir>=0)hi=(lo+hi)*.5;else lo=(lo+hi)*.5;
                    }
                    break;
                }
            }
        }else p.x+=dir*mouth.distance;
        p.lift=mouth.lift+(y0-p.y)*100;
        p.birth=uint32_t(clock);
        p.kind=(cells[i]==source?kindPuff:kindPea);
        return p;
    }
    struct Vec2 { double x=0,y=0; };
    int fields(const Packet& p)const{
        int eCode=0,baseB=0;
        double aEx=0,aEy=0;
        int c=int(std::floor(p.x)),r=int(std::floor(p.y));
        struct Boundary { double dx,dy,r2,rv,cross; };
        Boundary boundary[6];
        int nBoundary=0;
        for(int y=std::max(0,r-1);y<=std::min(4,r+1);++y)
        for(int x=std::max(0,c-1);x<=std::min(8,c+1);++x){
            double dx=p.x-x-.5,dy=p.y-y-.5;
            auto t=cells[x+9*y];
            if(t==electric && std::abs(dx)<=1 && std::abs(dy)<=1){
                ++eCode;
                int d=electricDir[x+9*y];
                aEx+=1.125*electricDirX(d);
                aEy+=1.125*electricDirY(d);
            }
            if(t==magnet){
                double r2=dx*dx+dy*dy;
                if(r2<1-1e-11)++baseB;
                else if(r2<=1+1e-11){
                    // On a magnetic boundary, only disks the trajectory actually
                    // enters or hugs act on the packet. This prevents an externally
                    // tangent neighbour disk from injecting a spurious double field
                    // even when sampled slightly before the tangency point.
                    double rv=dx*p.vx+dy*p.vy;
                    if(rv>1e-9){if(r2<1.)++baseB;}
                    else if(rv<-1e-3){if(r2<=1.+1e-13)++baseB;}
                    else if(nBoundary<6)
                        boundary[nBoundary++]={dx,dy,r2,rv,dx*p.vy-dy*p.vx};
                }
            }
        }
        // Overlapping magnetic disks do not stack field strength: the magnetic
        // region is a uniform B = 1 union across all active Magnet-shrooms.
        int b=baseB>0?1:0;
        if(!b && nBoundary>0){
            double v2=p.vx*p.vx+p.vy*p.vy;
            double ax=p.q*aEx,ay=p.q*aEy;
            double w=double(p.q);
            for(int k=0;k<nBoundary;++k){
                const auto& cand=boundary[k];
                double g2=v2+w*cand.cross+cand.dx*ax+cand.dy*ay;
                double g3=3*(p.vx*ax+p.vy*ay)+w*(cand.dx*ay-cand.dy*ax);
                bool active=false;
                if(g2<=1e-9)
                    active=cand.rv<-1e-9 || (g2<-1e-9 || g3<=1e-9);
                else
                    active=cand.rv<0 && (cand.r2-1)-(cand.rv*cand.rv)/g2<-1e-11;
                if(active){b=1;break;}
            }
        }
        return (b<<4)+eCode;
    }
    Vec2 electricAcceleration(const Packet& p)const{
        Vec2 a{};
        int c=int(std::floor(p.x)),r=int(std::floor(p.y));
        for(int y=std::max(0,r-1);y<=std::min(4,r+1);++y)
        for(int x=std::max(0,c-1);x<=std::min(8,c+1);++x){
            if(cells[x+9*y]==electric && std::abs(p.x-x-.5)<=1 && std::abs(p.y-y-.5)<=1){
                int d=electricDir[x+9*y];
                a.x+=1.125*electricDirX(d);
                a.y+=1.125*electricDirY(d);
            }
        }
        return a;
    }
    void move(Packet& p,double dt)const{
        double rem=dt;
        for(int seg=0;seg<8 && rem>1e-13;++seg){
            int f=fields(p);
            auto e0=electricAcceleration(p);
            double ax=p.q*e0.x,ay=p.q*e0.y;
            double stepDt=rem;
            bool directSplit=false;
            // A tangent or short grazing chord can cross a magnetic disk between
            // substep endpoints at any angle (including after a 90-degree exit
            // from an earlier magnet). Find the earliest active entry/tangent.
            if(f<16){
                Packet end=p; advance(end,stepDt,0,ax,ay);
                const bool linear=(std::abs(ax)<=1e-12 && std::abs(ay)<=1e-12);
                const double v2=p.vx*p.vx+p.vy*p.vy;
                int c=int(std::floor(p.x)),r=int(std::floor(p.y));
                double bestT=stepDt;
                for(int y=std::max(0,r-1);y<=std::min(4,r+1);++y)
                for(int x=std::max(0,c-1);x<=std::min(8,c+1);++x){
                    if(cells[x+9*y]!=magnet)continue;
                    double mx=x+.5,my=y+.5;
                    double q0=(p.x-mx)*p.vx+(p.y-my)*p.vy;
                    double q1=(end.x-mx)*end.vx+(end.y-my)*end.vy;
                    if(q0>=0 || q1<0)continue;
                    double t=0;
                    if(linear){
                        if(v2<=1e-20)continue;
                        t=-q0/v2;
                    }else{
                        double lo=0,hi=stepDt;
                        for(int k=0;k<24;++k){
                            double mid=(lo+hi)*.5;
                            Packet probe=p; advance(probe,mid,0,ax,ay);
                            if((probe.x-mx)*probe.vx+(probe.y-my)*probe.vy>=0)hi=mid;
                            else lo=mid;
                        }
                        t=(lo+hi)*.5;
                    }
                    if(t<=1e-10 || t>=bestT)continue;
                    Packet test=p; advance(test,t,0,ax,ay);
                    double dx=test.x-mx,dy=test.y-my,r2=dx*dx+dy*dy;
                    if(r2>1+1e-11)continue;
                    if(linear && r2<1-1e-11){
                        double enter=t-sqrt((1-r2)/v2);
                        if(enter>1e-10 && enter<bestT){
                            Packet entry=p; advance(entry,enter,0,0,0);
                            if(fields(entry)>=16){bestT=enter;directSplit=true;}
                        }
                    }else if(fields(test)>=16){
                        bestT=t;
                        directSplit=(linear || r2>=1-1e-11);
                    }
                }
                if(bestT<stepDt){
                    stepDt=bestT;
                    if(directSplit){
                        Packet test=p; advance(test,stepDt,0,ax,ay);
                        auto eMid=electricAcceleration(test);
                        if(eMid.x==e0.x && eMid.y==e0.y){
                            p=test; rem-=stepDt; continue;
                        }
                    }
                }
            }
            Packet nextP=p;
            advance(nextP,stepDt,p.q*(f>>4),ax,ay);
            auto e1=electricAcceleration(nextP);
            if(f==fields(nextP) && e0.x==e1.x && e0.y==e1.y){
                p=nextP; rem-=stepDt; continue;
            }
            // Bounded iterative bisection to the earliest boundary crossing (O(36),
            // never exponential recursion even on grazing or sliding-mode corners).
            double lo=0,hi=stepDt;
            for(int k=0;k<36;++k){
                double mid=(lo+hi)*.5;
                Packet probe=p;
                advance(probe,mid,p.q*(f>>4),ax,ay);
                auto em=electricAcceleration(probe);
                if(fields(probe)==f && em.x==e0.x && em.y==e0.y)lo=mid;
                else hi=mid;
            }
            advance(p,hi,p.q*(f>>4),ax,ay);
            rem-=hi;
        }
        if(rem>1e-13){
            int f=fields(p);
            auto e0=electricAcceleration(p);
            advance(p,rem,p.q*(f>>4),p.q*e0.x,p.q*e0.y);
        }
    }
    // The same substeps and contact rules are used for live shots and path tracing.
    static int substeps(const Packet& p){
        double speed=std::hypot(p.vx,p.vy);
        if(!std::isfinite(speed))return 1;
        return std::clamp(int(ceil((speed+.15)*tick/.02)),1,32);
    }
    // -3 outside lawn, -2 out of flight, -1 inside lawn, otherwise a relay.
    int travel(Packet& p,double dt)const{
        Packet prior=p;
        double ox=p.x,oy=p.y;
        move(p,dt);
        if(!inFlight(p.x,p.y))return -2;
        if(p.x<0||p.y<0||p.x>=9||p.y>=5){
            p.ignore=p.inside=-1;
            return -3;
        }
        int i=int(p.x)+9*int(p.y);
        double cx=i%9+.5,cy=i/9+.5;
        bool in=std::abs(p.x-cx)<=hitHalf&&std::abs(p.y-cy)<=hitHalf;
        if(!in||p.ignore!=i)p.ignore=-1;
        if(!in||cells[i]!=torch)p.inside=-1;
        else if(i!=p.inside){
            // Invert charge at the closest approach to the Torchwood centre so a
            // pea entering or orbiting an adjacent magnetic disk flips cleanly on
            // the tangent line and enters or leaves along the exact tangent.
            double d0=(prior.x-cx)*prior.vx+(prior.y-cy)*prior.vy;
            double d1=(p.x-cx)*p.vx+(p.y-cy)*p.vy;
            if(d1>=0){
                if(d0<0){
                    double lo=0,hi=dt;
                    for(int k=0;k<36;++k){
                        double mid=(lo+hi)*.5;
                        Packet probe=prior;
                        move(probe,mid);
                        double dm=(probe.x-cx)*probe.vx+(probe.y-cy)*probe.vy;
                        if(dm>=0)hi=mid;else lo=mid;
                    }
                    p=prior;
                    move(p,lo);
                    p.inside=i;
                    p.q=-p.q;
                    move(p,dt-lo);
                }else{
                    p.inside=i;
                    p.q=-p.q;
                }
                if(!inFlight(p.x,p.y))return -2;
                if(p.x<0||p.y<0||p.x>=9||p.y>=5){
                    p.ignore=p.inside=-1;
                    return -3;
                }
                i=int(p.x)+9*int(p.y);
                cx=i%9+.5;cy=i/9+.5;
                in=std::abs(p.x-cx)<=hitHalf&&std::abs(p.y-cy)<=hitHalf;
                if(!in||cells[i]!=torch)p.inside=-1;
            }
        }
        if(in&&p.ignore!=i&&(cells[i]==peaRelay||cells[i]==repeat||cells[i]==split)){
            unsigned side=entrySide(ox,oy,p.x,p.y,cx,cy);
            unsigned mask=cells[i]==peaRelay?peaReceive:(cells[i]==repeat?repeatReceive:splitReceive);
            if(mask&side)return i;
            // A rejected entry stays transparent until this packet leaves.
            p.ignore=i;
        }
        return -1;
    }
    void emit(int i,int dir,uint64_t n){
        int id=i+(dir<0?45:0);
        Packet p=launch(i,dir,n);
        if(!inFlight(p.x,p.y))return;
        p.uid=nextUid++;
        if(!p.uid)p.uid=nextUid++;
        loops.start(p,id);
        put(p);
        fired[i]|=dir>0?1u:2u;
    }
    template<class Hit> void step(Hit hit){
        loops.sync(cells,electricDir,shots);
        binTier=shots.size()<256?0:(shots.size()<512?1:2);
        next.clear();bins.clear();fired.fill(false);relayHit.fill({});
        if(next.capacity()<shots.size()+64)next.reserve(std::min<size_t>(shots.size()+64,2048));
        auto& slot=due[clock%delay];
        auto delayed=slot;
        slot.fill(0);
        std::array<uint64_t,90> relay{};
        for(auto p:shots){
            if(!p.count||!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.vx)||!std::isfinite(p.vy))continue;
            int steps=substeps(p);
            bool consumed=false;
            for(int j=0;j<steps;j++){
                int i=travel(p,tick/steps);
                p.lift*=exp(-tick*7/steps);
                if(i>=0){
                    loops.observe(p,i);
                    relay[i]=addCounts(relay[i],p.count);
                    if(cells[i]==split)relay[i+45]=addCounts(relay[i+45],p.count);
                    if(cells[i]==repeat||cells[i]==split)slot[i]=addCounts(slot[i],p.count);
                    relayHit[i]={p.x,p.y,p.q,p.kind,true};
                    consumed=true;break;
                }
                if(i==-2||((i==-1||i==-3)&&hit(p))){consumed=true;break;}
            }
            loops.observe(p,consumed?-2:-1);
            if(!consumed){
                if(p.age<65000)++p.age;
                put(p);
            }
        }
        // Counts are aggregated, while delayed doubles remain separate events.
        for(int i=0;i<90;++i)if(relay[i])emit(i%45,i<45?1:-1,relay[i]);
        for(int i=0;i<45;++i)if(delayed[i]&&(cells[i]==repeat||cells[i]==split))
            emit(i,cells[i]==repeat?1:-1,delayed[i]);
        ++clock;
        for(int i=0;i<45;++i){
            if(cells[i]!=source){sourceTimer[i]=0;continue;}
            if(sourceTimer[i]==0)sourceTimer[i]=firePeriod;
            if(--sourceTimer[i]==0){
                emit(i,1,1);
                sourceTimer[i]=firePeriod;
            }
        }
        if(loops.dirty){loops.rebuild();loops.attach(next);}
        shots.swap(next);
        liveMax=0;
        for(const auto& p:shots)liveMax=std::max(liveMax,p.count);
        peak=std::max(peak,liveMax);
    }
};
}
