// Observe one real flight per muzzle. No extra projectile simulation or
// per-pea history. Relay edges are recorded only after a real collision.
struct Loops {
    struct Point {double x,y,vx,vy;int q;uint8_t kind=0;};
    struct Track {
        std::vector<Point> line;
        std::vector<double> dist;
        uint64_t stamp=0;
        int to=-1,other=-1,cycle=-1,loopStart=0;
        bool done=false,freeOrbit=false;
    };
    struct Curve {
        std::vector<Point> points;
        std::vector<double> arc;
        double length=0;
        double minX=0,maxX=0,minY=0,maxY=0;
        int comp=-1,repRoute=-1,repLoopStart=0;
        bool closed=false;
    };
    static constexpr int maxTracks=128;
    static constexpr size_t maxCurves=96;
    std::array<Track,maxTracks> paths{};
    std::vector<Curve> curves;
    std::vector<uint64_t> compCount,compPackets,curveCount,curvePackets;
    std::vector<double> compLen;
    std::vector<uint8_t> curveActive;
    std::array<Device,45> layout{};
    std::array<int,45> layoutDir{};
    uint64_t serial=0;
    bool dirty=false;
    void start(Packet& p,int id){
        auto& a=paths[id];p.route=id;p.age=0;
        if(a.done||a.stamp)return;
        a.stamp=p.trace=++serial;
        a.line.clear();a.dist.clear();
        a.line.push_back({p.x,p.y,p.vx,p.vy,p.q,p.kind});
        a.dist.push_back(0.);
    }
    void sync(const std::array<Device,45>& cells,const std::array<int,45>& dirs,std::vector<Packet>& shots){
        if(layout==cells && layoutDir==dirs)return;
        layout=cells;layoutDir=dirs;curves.clear();compCount.clear();
        compPackets.clear();compLen.clear();curveCount.clear();curvePackets.clear();curveActive.clear();
        dirty=false;
        for(auto& a:paths)a=Track{};
        int id=90;
        for(auto& p:shots){
            p.route=-1;p.trace=0;p.age=0;
            if(id<int(paths.size()))start(p,id++);
        }
    }
    void observe(const Packet& p,int end=-1){
        if(p.route<0||p.route>=maxTracks||!p.trace)return;
        auto& a=paths[p.route];
        if(a.done||a.stamp!=p.trace)return;
        if(end==-2){a.line.clear();a.dist.clear();a.stamp=0;return;}
        Point pt{p.x,p.y,p.vx,p.vy,p.q,p.kind};
        auto prev=a.line.back();
        double dx=pt.x-prev.x,dy=pt.y-prev.y;
        double seg2=dx*dx+dy*dy;
        double curDist=a.dist.back()+std::sqrt(seg2);
        if(end>=0){
            a.line.push_back(pt);a.dist.push_back(curDist);
            a.done=dirty=true;a.to=end;a.loopStart=0;a.freeOrbit=false;
            if(layout[end]==split)a.other=end+45;
            return;
        }
        double speed=std::hypot(pt.vx,pt.vy);
        if(a.line.size()>12 && speed>.05 && seg2>1e-12 && pt.q==prev.q){
            // Detect both direct self-loops (k == 0) and lasso orbits (k > 0)
            // that enter a closed magnetic/electric loop without returning to the muzzle.
            const double posTol=.008;
            const double velTol=std::max(.012,.012*speed);
            const double xlo=std::min(prev.x,pt.x)-posTol,xhi=std::max(prev.x,pt.x)+posTol;
            const double ylo=std::min(prev.y,pt.y)-posTol,yhi=std::max(prev.y,pt.y)+posTol;
            const size_t limit=a.line.size()-12;
            for(size_t k=0;k<limit;++k){
                if(curDist-a.dist[k]<.5)break;
                const auto& ref=a.line[k];
                if(ref.q!=pt.q||ref.kind!=pt.kind||ref.x<xlo||ref.x>xhi||ref.y<ylo||ref.y>yhi)continue;
                double u=((ref.x-prev.x)*dx+(ref.y-prev.y)*dy)/seg2;
                if(u<0.||u>1.)continue;
                if(std::hypot(prev.x+dx*u-ref.x,prev.y+dy*u-ref.y)<posTol &&
                   std::hypot(prev.vx+(pt.vx-prev.vx)*u-ref.vx,prev.vy+(pt.vy-prev.vy)*u-ref.vy)<velTol){
                    a.loopStart=int(k);a.freeOrbit=true;
                    a.done=dirty=true;a.to=p.route;
                    return;
                }
            }
        }
        if(a.line.size()>=4096){a.done=true;return;}
        a.line.push_back(pt);a.dist.push_back(curDist);
    }
    // After editing, several already flying packets may rediscover the same
    // orbit at different phases. Compare directed samples before drawing it.
    int equivalent(const Curve& candidate)const{
        for(int i=0;i<int(curves.size());++i){
            const auto& c=curves[i];
            if(c.closed!=candidate.closed)continue;
            if(std::abs(c.length-candidate.length)>std::max(.05,.01*c.length))continue;
            bool same=true;
            for(size_t k=0;k<8&&same;k++){
                auto p=candidate.points[k*(candidate.points.size()-1)/8];
                double vtol=std::max(.06,.06*std::hypot(p.vx,p.vy));
                same=std::any_of(c.points.begin(),c.points.end(),[&](const Point& a){
                    return a.q==p.q && a.kind==p.kind && hypot(a.x-p.x,a.y-p.y)<.04 &&
                        hypot(a.vx-p.vx,a.vy-p.vy)<vtol;
                });
            }
            if(same)return i;
        }
        return -1;
    }
    void rebuild(){
        if(!dirty)return;
        dirty=false;
        curves.clear();
        compCount.clear();
        compPackets.clear();
        compLen.clear();
        curveCount.clear();
        curvePackets.clear();
        curveActive.clear();
        for(auto& a:paths)a.cycle=-1;
        // Exact reachability on the finished track graph: a track belongs to a
        // repeating loop iff it can reach itself in >= 1 directed step. This
        // captures every branch of figure-8 / multi-Split-Pea circuits regardless
        // of which sub-loop finishes first.
        std::array<std::array<bool,maxTracks>,maxTracks> reach{};
        for(int u=0;u<maxTracks;++u){
            if(!paths[u].done || paths[u].to<0)continue;
            int stack[maxTracks],top=0;
            auto push=[&](int v){
                if(v>=0 && v<maxTracks && !reach[u][v]){reach[u][v]=true;stack[top++]=v;}
            };
            push(paths[u].to);
            push(paths[u].other);
            while(top){
                int cur=stack[--top];
                if(!paths[cur].done || paths[cur].to<0)continue;
                push(paths[cur].to);
                push(paths[cur].other);
            }
        }
        std::array<int,maxTracks> sccId{};
        sccId.fill(-1);
        int numComp=0;
        for(int u=0;u<maxTracks;++u){
            if(!reach[u][u] || sccId[u]>=0)continue;
            int cid=numComp++;
            for(int v=u;v<maxTracks;++v)
                if(reach[v][v] && reach[u][v] && reach[v][u])sccId[v]=cid;
        }
        for(int u=0;u<maxTracks;++u){
            if(sccId[u]<0)continue;
            const auto& a=paths[u];
            if(a.loopStart<0 || size_t(a.loopStart)+2>a.line.size())continue;
            Curve c;
            c.points.assign(a.line.begin()+a.loopStart,a.line.end());
            c.closed=(a.freeOrbit || a.to==u || a.other==u);
            if(c.closed)c.points.push_back(c.points.front());
            c.arc.reserve(c.points.size());
            c.arc.push_back(0);
            c.minX=c.maxX=c.points[0].x;
            c.minY=c.maxY=c.points[0].y;
            for(size_t n=1;n<c.points.size();++n){
                auto p0=c.points[n-1],p1=c.points[n];
                c.length+=hypot(p0.x-p1.x,p0.y-p1.y);
                c.arc.push_back(c.length);
                c.minX=std::min(c.minX,p1.x);c.maxX=std::max(c.maxX,p1.x);
                c.minY=std::min(c.minY,p1.y);c.maxY=std::max(c.maxY,p1.y);
            }
            if(c.length<.2)continue;
            int match=equivalent(c);
            if(match>=0){
                paths[u].cycle=match;
            }else if(curves.size()<maxCurves){
                c.comp=sccId[u];
                c.repRoute=u;
                c.repLoopStart=a.loopStart;
                paths[u].cycle=int(curves.size());
                curves.push_back(std::move(c));
            }
        }
        compCount.assign(numComp,0);
        compPackets.assign(numComp,0);
        compLen.assign(numComp,0.);
        for(const auto& c:curves)if(c.comp>=0 && c.comp<numComp)compLen[c.comp]+=c.length;
        curveCount.assign(curves.size(),0);
        curvePackets.assign(curves.size(),0);
        curveActive.assign(curves.size(),0);
    }
    // Re-attach orphaned in-flight packets (created beyond the probe cap after
    // a board edit) to any matching detected loop curve.
    void attach(std::vector<Packet>& shots)const{
        if(curves.empty())return;
        for(auto& p:shots){
            if(p.trace || p.inside>=0 || p.ignore>=0)continue;
            if(p.route>=0 && (p.route<90 || index(p)>=0))continue;
            double speed=std::hypot(p.vx,p.vy);
            double vtol=std::max(.08,.08*speed);
            for(const auto& c:curves){
                if(p.x<c.minX-.05||p.x>c.maxX+.05||p.y<c.minY-.05||p.y>c.maxY+.05)continue;
                for(const auto& a:c.points){
                    if(a.q==p.q && a.kind==p.kind && hypot(a.x-p.x,a.y-p.y)<.045 && hypot(a.vx-p.vx,a.vy-p.vy)<vtol){
                        p.route=c.repRoute;
                        p.age=uint16_t(std::min(c.repLoopStart,65000));
                        goto attached;
                    }
                }
            }
            attached:;
        }
    }
    int index(const Packet& p)const{
        if(p.route<0||p.route>=maxTracks)return -1;
        const auto& a=paths[p.route];
        if(a.cycle<0)return -1;
        if(a.loopStart>0 && int(p.age)<a.loopStart)return -1;
        return a.cycle;
    }
    bool hidden(const Packet& p)const{
        int i=index(p);
        return i>=0 && i<int(curveActive.size()) && curveActive[i]!=0;
    }
    static uint32_t mixHash(uint32_t x){
        x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
        return x;
    }
    static double hashSigned(uint32_t h){
        return double(h&0xffffu)*(2./65535.)-1.;
    }
    template<class Paint> void draw(const std::vector<Packet>& shots,uint64_t clock,Paint paint){
        rebuild();
        std::fill(compCount.begin(),compCount.end(),0);
        std::fill(compPackets.begin(),compPackets.end(),0);
        std::fill(curveCount.begin(),curveCount.end(),0);
        std::fill(curvePackets.begin(),curvePackets.end(),0);
        std::fill(curveActive.begin(),curveActive.end(),0);
        for(auto& p:shots){
            int i=index(p);
            if(i>=0 && i<int(curves.size())){
                curveCount[i]=addCounts(curveCount[i],p.count);
                ++curvePackets[i];
                int c=curves[i].comp;
                if(c>=0 && c<int(compCount.size())){
                    compCount[c]=addCounts(compCount[c],p.count);
                    ++compPackets[c];
                }
            }
        }
        // Activate loop-ribbon rendering only once a component has enough real
        // peas AND distinct in-flight packet positions proportional to arc
        // length (48 peas & 12 live packet positions per 2*pi cells ~= 7.6 peas
        // and ~2 packets per 80px cell; or 8+ positions once merged count >= 500).
        // This prevents premature sudden pea surges on sparsely populated loops
        // while keeping the handoff from individual peas to ribbons seamless.
        constexpr int maxLoopSprites=2200;
        std::array<int,maxCurves> counts{};
        std::array<double,maxCurves> chaos{};
        int totalN=0;
        for(size_t ci=0;ci<curves.size();++ci){
            const auto& c=curves[ci];
            if(c.comp<0 || c.comp>=int(compCount.size()))continue;
            const double lenC=std::max(1.,compLen[c.comp]);
            const uint64_t minCompCount=std::max<uint64_t>(48,uint64_t(std::ceil(lenC*48./6.28318530718)));
            const uint64_t minCompPkts=std::max<uint64_t>(10,uint64_t(std::ceil(lenC*12./6.28318530718)));
            const uint64_t minCompPktsMerged=std::max<uint64_t>(8,uint64_t(std::ceil(lenC*8./6.28318530718)));
            if(compCount[c.comp]<minCompCount)continue;
            const uint64_t reqPkts=compCount[c.comp]>=500?minCompPktsMerged:minCompPkts;
            if(compPackets[c.comp]<reqPkts)continue;
            if(curveCount[ci]==0)continue;
            curveActive[ci]=1;
            double logRatio=std::clamp(std::log2(double(compCount[c.comp])/double(minCompCount))/10.,0.,1.);
            int baseN=std::max(c.closed?12:8,int(lround(c.length*20/6.28318530718)));
            double densityMult=1.+10.*logRatio; // smooth 1.0x handoff -> 11.0x saturated surge
            int desired=int(lround(baseN*densityMult));
            int n=std::clamp(int(std::min<uint64_t>(uint64_t(desired),curveCount[ci])),c.closed?12:8,360);
            counts[ci]=n;
            chaos[ci]=.25+.75*logRatio;
            totalN+=n;
        }
        double scale=totalN>maxLoopSprites?double(maxLoopSprites)/double(totalN):1.;
        const double tSec=double(clock)*tick;
        for(size_t ci=0;ci<curves.size();++ci){
            int n=counts[ci];
            if(!n)continue;
            if(scale<1.)n=std::max(10,int(lround(n*scale)));
            const auto& c=curves[ci];
            const double ch=chaos[ci];
            const int baseCount=std::max(c.closed?12:8,int(lround(n*.56)));
            const int surgeCount=std::max(0,n-baseCount);
            const double baseSpacing=c.length/double(baseCount);
            const int numSurges=std::clamp(int(std::ceil(c.length/2.6)),2,6);
            auto emitAt=[&](double d,uint32_t h2){
                d=std::fmod(d,c.length);
                if(d<0.)d+=c.length;
                size_t k=std::upper_bound(c.arc.begin(),c.arc.end(),d)-c.arc.begin();
                if(k==0||k>=c.arc.size())return;
                double span=c.arc[k]-c.arc[k-1];
                double f=span>1e-12?(d-c.arc[k-1])/span:0.;
                auto a=c.points[k-1],b=c.points[k];
                double vx=a.vx+(b.vx-a.vx)*f,vy=a.vy+(b.vy-a.vy)*f;
                if(vx*vx+vy*vy<1e-8){vx=a.vx;vy=a.vy;}
                int q=(a.q==b.q||f<.5)?a.q:b.q;
                uint8_t kind=(a.kind==b.kind||f<.5)?a.kind:b.kind;
                double sx=screenX(a.x+(b.x-a.x)*f),sy=screenY(a.y+(b.y-a.y)*f);
                double tx=vx*80.,ty=vy*100.,tLen=std::hypot(tx,ty);
                double nx=0.,ny=-1.;
                if(tLen>1e-6){nx=-ty/tLen;ny=tx/tLen;}
                // Tightly converged +-1.2..1.5 px normal micro-bulge + shimmer.
                double arcBulge=(.60*std::sin(d*3.1+double(ci)*1.3+tSec*.55)
                                +.40*std::sin(d*7.3-tSec*1.1+double(ci)*2.1))*(.62+.23*ch);
                double peaJitter=(.55*hashSigned(h2)+.45*std::sin(double(clock)*.28+double(h2&1023u)*.13))*.58;
                double normalOff=std::clamp(arcBulge+peaJitter,-1.5,1.5);
                paint(sx+nx*normalOff,sy+ny*normalOff,vx,vy,q,kind,1.);
            };
            // Layer 1: Unified-speed stratified base (mathematically gap-free).
            for(int j=0;j<baseCount;++j){
                uint32_t h0=mixHash(uint32_t(ci)*2654435761u+uint32_t(j)*2246822519u+0x9e3779b9u);
                uint32_t h1=mixHash(h0^0x85ebca6bu);
                double d=tSec+(double(j)+.28*hashSigned(h0))*baseSpacing;
                emitAt(d,h1);
            }
            // Layer 2: Moving ultra-dense clump surges layered over the unbroken base.
            const double surgeWidth=std::min(c.length*.18,.48);
            for(int j=0;j<surgeCount;++j){
                int m=j%numSurges;
                uint32_t h0=mixHash(uint32_t(ci)*1597334677u+uint32_t(j)*3812015801u+0x517cc1b7u);
                uint32_t h1=mixHash(h0^0x27d4eb2du);
                uint32_t h2=mixHash(h1^0xc2b2ae35u);
                double surgeSpeed=1.08+.06*double(m%3);
                double center=tSec*surgeSpeed+double(m)*(c.length/double(numSurges));
                double spread=.5*(hashSigned(h0)+hashSigned(h1))*surgeWidth;
                emitAt(center+spread,h2);
            }
        }
    }
};
