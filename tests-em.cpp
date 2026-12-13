#include "src/Lawn/EMPhysics.h"
#include "src/Lawn/EMMode.h"
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace em;
static bool miss(const Packet&){return false;}
static void near(double a,double b){assert(std::abs(a-b)<1e-5);}
#include "src/Lawn/EMOpening.h"
// Exercise generation past the native 100-wave index range with a fixed seed.
// Use the land roster's point costs and equal pick weights for this test.
static void testSurvival(){
    struct Definition {int mZombieValue,mFirstAllowedWave=1,mPickWeight=100;};
    auto definition=[](ZombieType z)->Definition{
        switch(z){
        case ZOMBIE_NORMAL:case ZOMBIE_FLAG:return {1};
        case ZOMBIE_TRAFFIC_CONE:case ZOMBIE_NEWSPAPER:case ZOMBIE_POLEVAULTER:return {2};
        case ZOMBIE_JACK_IN_THE_BOX:return {3};
        case ZOMBIE_PAIL:case ZOMBIE_DOOR:case ZOMBIE_POGO:case ZOMBIE_LADDER:return {4};
        case ZOMBIE_DANCER:return {5};
        case ZOMBIE_FOOTBALL:return {7};
        case ZOMBIE_GARGANTUAR:case ZOMBIE_REDEYE_GARGANTUAR:return {10};
        default:assert(false);return {1};
        }
    };
    static_assert(firstSpawn==2400 && budget(1)==1 && budget(10)==3 && budget(11)==3 && budget(20)==8 && budget(30)==20);
    static_assert(stageForWave(1)==1 && stageForWave(10)==1 && stageForWave(11)==2 && stageForWave(20)==2 && stageForWave(21)==3);
    static_assert(cardPeriodForStage(1)>cardPeriodForStage(2) && cardPeriodForStage(2)>cardPeriodForStage(3));
    static_assert(beltRateForStage(1)<beltRateForStage(2) && beltRateForStage(2)<beltRateForStage(3));
    int totals[3]{};
    Survival s;
    std::mt19937 rng(1221);
    for(int wave=1;wave<=1000;++wave){
        s.wave=wave;
        int base=1+2*(wave-1)/5,old=wave%10==0?base*5/2:base;
        assert(wave<=30?budget(wave)==openingPoints[wave-1]:budget(wave)==old);
        if(wave<=30)totals[(wave-1)/10]+=budget(wave);
        assert(s.localWave()>=1 && s.localWave()<=10 && (s.flag()-1)*10+s.localWave()==wave);
        s.group.plan(wave,definition,[&](int n){assert(n>0);return int(rng()%n);});
        assert(s.group.size>0 && s.group.size<=maxWaveSize);
        std::array<int,NUM_ZOMBIE_TYPES> counts{};
        int cost=0;
        for(int i=0;i<s.group.size;++i){
            auto z=s.group.types[i];++counts[z];cost+=definition(z).mZombieValue;
            // Stage 1 (waves 1..10) must strictly contain only Normal, Conehead, and Flag.
            if(wave<=10)assert(z==ZOMBIE_NORMAL||z==ZOMBIE_TRAFFIC_CONE||z==ZOMBIE_FLAG);
        }
        if(wave<=10)assert(counts[ZOMBIE_PAIL]==0 && counts[ZOMBIE_TRAFFIC_CONE]<=1);
        assert(cost<=budget(wave) && (cost==budget(wave)||s.group.size==maxWaveSize));
        assert(counts[ZOMBIE_FLAG]==int(huge(wave)));
        if(huge(wave))assert(s.group.types[0]==ZOMBIE_FLAG);
        for(auto e:roster){
            assert(counts[e.type]<=e.limit);
            if(wave<e.debut)assert(!counts[e.type]);
            if(wave==e.debut)assert(counts[e.type]);
        }
    }
    // Verify 3-stage pacing falls comfortably in the ~8-9 minute target window.
    int totalTicks=firstSpawn+3*restTime;
    for(int w=1;w<=30;++w)totalTicks+=huge(w)?2000:waveDelay(w,(w-1)/10+1,0);
    assert(totalTicks>=47000 && totalTicks<=58000);
    printf("PASS 1000 survival waves, 3 stages (%d/%d/%d pts), ~%.1f min pacing, Stage 1 restricted to Normal/Cone\n",
           totals[0],totals[1],totals[2],totalTicks/6000.0);
}
static void testOpenings(){
    std::mt19937 rng(20261213);
    int previous=-1;
    std::array<int,7> totals{};
    for(int n=0;n<30000;++n){
        const int old=previous;
        auto plants=openingLayout(rng,previous);
        assert(previous!=old && plants.size()>=4 && plants.size()<=5);
        ++totals[plants.size()];
        const int lane=plants[0].row;
        assert(lane==2 && plants[0].col==0 && plants[0].type==SEED_SCAREDYSHROOM);
        assert(plants[1].type==SEED_PEASHOOTER);
        assert(plants[1].row==lane);
        assert(plants[1].col>=4 && plants[1].col<=7);
        std::array<bool,5> occupied{};
        occupied[lane]=true;
        for(size_t i=2;i<plants.size();++i){
            auto p=plants[i];
            assert(p.type==SEED_PEASHOOTER);
            assert(p.row>=0 && p.row<5 && !occupied[p.row]);
            assert(p.col>=2 && p.col<=6 && p.col!=plants[1].col+2);
            assert(p.row!=lane-1 || p.col!=plants[1].col);
            occupied[p.row]=true;
        }
    }
    for(int n=4;n<=5;++n)assert(totals[n]>14000 && totals[n]<16000);
    printf("PASS 30000 openings (1 col-0 row-2 Scaredy-shroom + sleeping Peashooters): 4=%d 5=%d\n",totals[4],totals[5]);
}
static void testConveyor(){
    std::mt19937 rng(20261213);
    for(int stage=1;stage<=3;++stage){
        ConveyorBag bag;
        int magnetN=0,goldN=0,torchN=0,fishN=0,scaredyN=0,peaN=0,repN=0,splitN=0;
        for(int i=0;i<60000;++i){
            auto card=bag.draw(stage,true,[&](int n){return std::uniform_int_distribution<int>(0,n-1)(rng);});
            if(card==SEED_MAGNETSHROOM)++magnetN;
            else if(card==SEED_GOLD_MAGNET)++goldN;
            else if(card==SEED_TORCHWOOD)++torchN;
            else if(card==fishCard)++fishN;
            else if(card==SEED_SCAREDYSHROOM)++scaredyN;
            else if(card==SEED_PEASHOOTER)++peaN;
            else if(card==SEED_REPEATER)++repN;
            else if(card==SEED_SPLITPEA)++splitN;
            else assert(false);
        }
        if(stage==1){
            assert(repN==0 && torchN==0 && splitN==0);
            assert(peaN>17000 && magnetN>17000 && goldN>8500 && scaredyN>10000 && fishN>900);
        }else if(stage==2){
            assert(splitN==0);
            assert(repN>18000 && torchN>11000 && peaN>7000 && magnetN>7000);
        }else{
            assert(splitN>18000 && repN>10000 && torchN>7000 && magnetN>7000);
        }
        printf("PASS conveyor stage %d (60k): magnet=%d gold=%d pea=%d scaredy=%d torch=%d repeat=%d split=%d fish=%d\n",
               stage,magnetN,goldN,peaN,scaredyN,torchN,repN,splitN,fishN);
    }
}
static void testFish(){
    int rolls=0;
    for(int i=0;i<100;++i)rolls+=fishRoll(i);
    assert(rolls==2);
    for(bool occupied:{false,true}){
        Fish f{3,2,0,{}};
        assert(f.onTile(2,270,20) && f.onTile(2,349,20));
        assert(!f.onTile(1,270,20) && !f.onTile(2,350,20) && !f.onTile(2,269,20));
        if(occupied)f.targets.push_back(ZombieID(1));
        int slaps=0,flops=0,peaks=0;
        for(int tick=1;tick<=f.duration();++tick){
            auto event=f.step();
            if(event==Fish::impact)++slaps;
            if(event==Fish::landing)++flops;
            assert((event==Fish::expired)==(tick==f.duration()));
            if(!occupied && f.pose().rise>0 && (tick%Fish::hop==Fish::hop/2))++peaks;
        }
        assert(f.pose().alpha==0);
        assert(slaps==int(occupied) && flops==(occupied?0:Fish::hops) && peaks==flops);
        if(occupied){
            f.age=Fish::slap-1;
            assert(f.pose().scaleY>1 && f.pose().scaleX<1);
            f.age=Fish::slap;
            assert(f.pose().scaleY<1 && f.pose().scaleX>1);
            float previousHeadY=-100;
            for(int tick=18;tick<Fish::slap;++tick){
                f.age=tick;
                auto pose=f.pose();
                // A local tail joint stays at (28,-48); the nose sweeps down.
                float c=std::cos(pose.angle),s=std::sin(pose.angle);
                float cx=28-(Fish::pivotX*c-Fish::pivotY*s)*pose.scaleX;
                float cy=-48-(Fish::pivotX*s+Fish::pivotY*c)*pose.scaleY;
                near(cx+(Fish::pivotX*c-Fish::pivotY*s)*pose.scaleX,28);
                near(cy+(Fish::pivotX*s+Fish::pivotY*c)*pose.scaleY,-48);
                float headY=cy+(-28*s+22*c)*pose.scaleY;
                assert(headY>=previousHeadY && pose.rise==0);
                previousHeadY=headY;
            }
        }
    }
    puts("PASS fish probability, tile boundaries, fixed-tail pivot slap, squash/stretch, four flops, expiry");
}
int main(){
    testConveyor();
    testFish();
    testOpenings();
    // Each of the 16 masks is independent for both receivers.
    const Packet arrivals[]={{4.,2.5,1,0},{5.,2.5,-1,0},{4.5,2.,0,1},{4.5,3.,0,-1}};
    for(auto device:{repeat,split})for(unsigned mask=0;mask<16;++mask)for(int side=0;side<4;++side){
        repeatReceive=device==repeat?mask:15;
        splitReceive=device==split?mask:3;
        Model receiver;receiver.cells[22]=device;receiver.shots={arrivals[side]};
        bool received=false;
        for(int t=0;t<32;++t){receiver.step(miss);received|=receiver.fired[22]!=0;}
        assert(received==bool(mask&(1u<<side)));
    }
    repeatReceive=fromLeft|fromTop|fromBottom;splitReceive=fromTop|fromBottom;
    assert(repeatReceive==13 && splitReceive==12);
    puts("PASS both receivers, 16 masks, four entry sides, transparent rejection");
    testSurvival();
    static_assert(screenY(1.5)+100==screenY(2.5) && screenY(2.5)==304);
    // Off-lawn shots remain live with full hit detection until exiting the window.
    {
        Model exiting;exiting.shots={{9.,2.5}};
        int rightChecks=0;
        double prior=1;
        for(int i=0;i<16;i++){
            exiting.step([&](const Packet& p){if(p.x>=9. && p.x<9.55)++rightChecks;return false;});
            if(exiting.shots.empty())break;
            double opacity=edgeAlpha(screenX(exiting.shots.front().x),304);
            assert(opacity<=prior || opacity==0);
            prior=opacity;
        }
        assert(exiting.shots.empty() && prior<.05 && rightChecks>=8);
        // Verify actual damage consumption at right window edge (x=9.25) and left mower strip (x=-0.25).
        Model offHit;offHit.shots={{9.15,2.5,1,0,1,5},{-0.15,2.5,-1,0,1,7}};
        uint64_t offDamage=0;
        for(int i=0;i<10;++i){
            offHit.step([&](const Packet& p){
                if(p.x>=9.20 || p.x<=-0.20){offDamage+=p.count;return true;}
                return false;
            });
        }
        assert(offDamage==12 && offHit.shots.empty());
        near(edgeAlpha(8,304),.5);near(edgeAlpha(310,600),0);
        puts("PASS off-lawn window-edge hitboxes & damage until exiting viewport");
    }
    for(int q:{1,-1})for(double v:{1.,2.}){
        Packet p{0,0,v,0,q};advance(p,acos(-1.)/2,q,0);
        near(p.x,v);near(p.y,-q*v);near(hypot(p.vx,p.vy),v);
    }
    // Electric field E = 1.125: exact kinematics in all 4 directions, plus user layout
    // (0,2) Scaredy-shroom -> (2,2) Gold Magnet (eUp/eDown) -> (3,0)/(3,4) sleeping Peashooter.
    Model e;e.cells[22]=electric;
    const double vfRight=sqrt(5.5),tCross=(vfRight-1.)/1.125;
    Packet p{3.5,2.5};for(int i=0;i<80;i++)e.move(p,tCross/80.);
    near(p.x,5.5);near(p.vx,vfRight);
    e.electricDir[22]=eLeft;
    Packet reverse{3.5,2.5,1,0};
    for(int i=0;i<80;i++)e.move(reverse,1./90.);
    near(reverse.vx,0);
    // Downward and upward electric fields accelerate along y and bend horizontal beams.
    e.electricDir[22]=eDown;
    Packet downShot{4.5,1.5,0,1};
    for(int i=0;i<80;i++)e.move(downShot,tCross/80.);
    near(downShot.y,3.5);near(downShot.vy,vfRight);near(downShot.vx,0);
    Packet bendDown{3.5,2.5,1,0};
    for(int i=0;i<60;i++)e.move(bendDown,1./60);
    near(bendDown.vx,1);near(bendDown.vy,1.125);near(bendDown.y,2.5+.5625);
    e.electricDir[22]=eUp;
    Packet upShot{4.5,3.5,0,-1};
    for(int i=0;i<80;i++)e.move(upShot,tCross/80.);
    near(upShot.y,1.5);near(upShot.vy,-vfRight);near(upShot.vx,0);
    Packet bendUp{3.5,2.5,1,0};
    for(int i=0;i<60;i++)e.move(bendUp,1./60);
    near(bendUp.vx,1);near(bendUp.vy,-1.125);near(bendUp.y,2.5-.5625);
    // User screenshot verification: (0,2) Scaredy -> (2,2) Gold Magnet (eUp/eDown) -> (3,0)/(3,4) Peashooter!
    for(int dir:{eUp,eDown}){
        Model g;
        int targetRow=dir==eUp?0:4;
        g.cells[0+9*2]=source;
        g.cells[2+9*2]=electric;g.electricDir[2+9*2]=dir;
        g.cells[3+9*targetRow]=peaRelay;
        g.mouths[0+9*2][0]={30./80.,0};g.mouths[3+9*targetRow][0]={32./80.,0};
        bool activated=false,emittedPea=false;
        for(int t=0;t<250;++t){
            g.step(miss);
            if(g.relayHit[3+9*targetRow].hit && g.fired[3+9*targetRow])activated=true;
            for(const auto& s:g.shots){
                if(s.x>4.0 && std::abs(s.y-(targetRow+0.5))<1e-6 && s.kind==kindPea && s.vx>0.99)emittedPea=true;
            }
        }
        assert(activated && emittedPea);
    }
    puts("PASS Gold Magnet E=1.125 upward/downward redirect activates (col+1, row+-2) sleeping Peashooter dead-center");
    // Verify analytical 2D E x B flow against fine numerical integration.
    for(double w:{1.,-1.})for(double ax:{0.,1.125,-1.125})for(double ay:{1.125,-1.125}){
        Packet exact{1.2,2.3,.8,-.5,1};
        advance(exact,.8,w,ax,ay);
        Packet num{1.2,2.3,.8,-.5,1};
        const int N=8000;const double h=.8/N;
        for(int k=0;k<N;++k){
            auto deriv=[&](double vx,double vy){return std::pair<double,double>{w*vy+ax,-w*vx+ay};};
            auto [a1x,a1y]=deriv(num.vx,num.vy);
            auto [a2x,a2y]=deriv(num.vx+.5*h*a1x,num.vy+.5*h*a1y);
            auto [a3x,a3y]=deriv(num.vx+.5*h*a2x,num.vy+.5*h*a2y);
            auto [a4x,a4y]=deriv(num.vx+h*a3x,num.vy+h*a3y);
            num.x+=h*(num.vx+(num.vx+.5*h*a1x)*2+(num.vx+.5*h*a2x)*2+(num.vx+h*a3x))/6;
            num.y+=h*(num.vy+(num.vy+.5*h*a1y)*2+(num.vy+.5*h*a2y)*2+(num.vy+h*a3y))/6;
            num.vx+=h*(a1x+2*a2x+2*a3x+a4x)/6;
            num.vy+=h*(a1y+2*a2y+2*a3y+a4y)/6;
        }
        near(exact.x,num.x);near(exact.y,num.y);near(exact.vx,num.vx);near(exact.vy,num.vy);
    }
    // Crossing directly between two adjacent differently-oriented electric fields.
    {
        Model seam;seam.cells[20]=electric;seam.cells[22]=electric;
        seam.electricDir[20]=eRight;seam.electricDir[22]=eUp;
        Packet cross{3.45,2.5,1,0};
        seam.move(cross,.1);
        assert(cross.x>3.5 && cross.vy<-.02);
    }
    e.electricDir[22]=eRight;
    // Keep the accelerated speed into the next magnet without a relay.
    e.cells[24]=magnet;
    for(int i=0;i<16;i++)e.move(p,1./60);
    near(hypot(p.vx,p.vy),vfRight);near(hypot(p.x-5.5,p.y-(2.5-vfRight)),vfRight);
    e.cells[24]=empty;
    // The two overlapping fields from the live game accelerate the input,
    // but the repeater in column five launches fresh unit-speed peas.
    for(bool relay:{false,true}){
        Model lane;
        lane.cells[20]=lane.cells[21]=electric;
        if(relay)lane.cells[22]=repeat;
        lane.cells[23]=torch;lane.cells[24]=magnet;
        lane.mouths[19][0]=lane.mouths[22][0]={.44,0};
        lane.emit(19,1,1);lane.shots.swap(lane.next);
        bool reached=false;
        for(int i=0;i<80;++i){
            lane.step(miss);
            assert(!lane.shots.empty());
            auto& shot=lane.shots.front();
            if(lane.fields(shot)<16)continue;
            assert(shot.q==-1);
            near(hypot(shot.vx,shot.vy),relay?1.:sqrt(1+2.25*(1.56+2)));
            reached=true;break;
        }
        assert(reached);
    }
    p={3.5,2.5,1,0,-1};for(int i=0;i<80;i++)e.move(p,1./60);near(p.vx,-.5);
    Model f;f.cells[22]=torch;f.shots={{4.,2.5}};
    for(int i=0;i<23;i++)f.step(miss);
    assert(f.shots[0].q==-1);f.shots[0].vx=-1;
    for(int i=0;i<10;i++)f.step(miss);
    assert(f.shots[0].q==-1); // still before Torchwood centre (x=4.54 > 4.5)
    for(int i=0;i<2;i++)f.step(miss);
    assert(f.shots[0].q==1);  // cleanly inverted after crossing centre x=4.5
    // Torchwood on a magnetic disk's tangent: flips +1->-1 to enter the magnet
    // on pass 1, orbits one full revolution, then flips -1->+1 at the exact
    // tangent centre and leaves perfectly horizontally.
    {
        Model tm;
        tm.cells[0]=source;tm.cells[1]=torch;tm.cells[10]=magnet; // (0,0)->(1,0)->(1,1)
        tm.mouths[0][0]={.42,0};
        for(int t=0;t<Model::firePeriod;++t)tm.step(miss);
        tm.cells[0]=empty;
        bool sawBlueBottom=false,sawOrangeHorizontalExit=false;
        for(int t=1;t<=300;++t){
            tm.step(miss);
            if(tm.shots.empty())break;
            auto& s=tm.shots[0];
            if(s.q==-1 && s.y>2.4)sawBlueBottom=true;
            if(sawBlueBottom && s.q==1 && s.x>4.0){
                near(s.y,0.5);near(s.vx,1.0);near(s.vy,0.0);
                sawOrangeHorizontalExit=true;
                break;
            }
        }
        assert(sawBlueBottom && sawOrangeHorizontalExit);
        // Symmetric CCW orange orbit around (1,1) hitting Torchwood at (1,0) leaves horizontally LEFT.
        Model tmLeft;
        tmLeft.cells[1]=torch;tmLeft.cells[10]=magnet;
        tmLeft.shots={{1.5,2.5,1,0,1,1}}; // starts at bottom of (1,1) going right, orbits CCW
        bool exitedLeft=false;
        for(int t=1;t<=250;++t){
            tmLeft.step(miss);
            if(tmLeft.shots.empty())break;
            auto& s=tmLeft.shots[0];
            if(s.q==-1 && s.x<0.5){
                near(s.y,0.5);near(s.vx,-1.0);near(s.vy,0.0);
                exitedLeft=true;
                break;
            }
        }
        assert(exitedLeft);
        // Vertical tangent: Torchwood at (2,1) right of Magnet (1,1), CCW orange orbit exits straight UP.
        Model tmUp;
        tmUp.cells[11]=torch;tmUp.cells[10]=magnet;
        tmUp.shots={{1.5,2.5,1,0,1,1}};
        bool exitedUp=false;
        for(int t=1;t<=200;++t){
            tmUp.step(miss);
            if(tmUp.shots.empty())break;
            auto& s=tmUp.shots[0];
            if(s.q==-1 && s.y<0.5){
                near(s.x,2.5);near(s.vx,0.0);near(s.vy,-1.0);
                exitedUp=true;
                break;
            }
        }
        assert(exitedUp);
        puts("PASS Torchwood centre-crossing: clean magnetic entry & exact horizontal/vertical tangent exit");
    }
    splitReceive=15;
    for(double d:{1.,-1.}){
        Model s;s.cells[22]=split;s.shots={{4.5-.5*d,2.5,2*d,0,-1,5}};
        for(int i=0;i<4;i++)s.step(miss);
        assert(s.shots.size()==2&&s.shots[0].count==5&&s.shots[1].count==5);
        assert(s.shots[0].vx==1&&s.shots[1].vx==-1&&s.shots[0].q==1&&s.shots[1].q==1);
    }
    for(auto t:{repeat,split})for(bool removed:{true,false}){
        Model s;s.cells[22]=t;s.shots={{4.,2.5,1,0,-1,151}};
        while(!s.fired[22])s.step(miss);
        assert(s.shots[0].count==151 && s.shots[0].vx==1 && s.shots[0].q==1);
        if(removed){s.cancel(22);s.cells[22]=empty;}
        for(int i=1;i<25;i++){s.step(miss);assert(!s.fired[22]);}
        s.step(miss);assert(s.fired[22]==(removed?0u:t==repeat?1u:2u));
        if(!removed){
            auto& second=s.shots.back();
            near(second.x,4.5);near(second.vx,t==repeat?1:-1);
            assert(second.count==151&&second.q==1);
            near(s.shots.front().x,4.5+25*tick);
            assert(s.shots.front().count==151);
        }
    }
    for(int dir:{1,-1}){
        Model launch;launch.mouths[22][dir<0]={.4,2};
        launch.emit(22,dir,1);
        near(launch.next[0].x,4.5+dir*.4);near(screenY(launch.next[0].y)+launch.next[0].lift,306);
        launch.cells[22-9*dir]=magnet;launch.emit(22,dir,2);
        auto p=launch.next.back();
        near(hypot(p.x-4.5,p.y-2.5+dir),1);
        near(p.x,4.5+dir*.4);near(screenY(p.y)+p.lift,306);
    }
    int layouts=0;
    for(int turn=3;turn<=6;turn++)for(int mid=1;mid<turn-1;mid++)for(int src=0;src<mid;src++){
        Model w;w.cells[18+src]=source;w.cells[18+mid]=repeat;w.cells[9+turn]=repeat;
        for(auto& muzzle:w.mouths)muzzle[0]={.44,0};
        int hits[2]={};
        for(int i=0;i<1600;i++){
            if(i==800)w.cells[18+turn]=magnet;
            w.step([&](const Packet& p){
                if(p.x<8.75)return false;
                if(int(p.y)==2||int(p.y)==1)hits[2-int(p.y)]+=int(p.count);return true;
            });
        }
        assert(hits[0]>=10&&hits[1]>=20);layouts++;
    }
    static_assert(firstCard==200 && secondCardDelay==550 && cardPeriodForStage(1,1,1)==550 &&
                  cardPeriodForStage(1,1,2)==1100 && cardPeriodForStage(2,2,2)==850 &&
                  cardPeriodForStage(3,3,2)==450 && beltTicks(800,1)==800 && beltTicks(800,3)==1600);
    // Passive sleeping Peashooter (peaRelay): never auto-fires, redirects 1x rightward
    // from all 4 sides with NO delayed second shot, and records relayHit for splat/flash.
    {
        Model pr;pr.cells[22]=peaRelay;
        for(int t=0;t<300;++t){pr.step(miss);assert(!pr.fired[22] && pr.shots.empty());}
        const Packet sides[]={{4.,2.5,1,0},{5.,2.5,-1,0},{4.5,2.,0,1},{4.5,3.,0,-1}};
        for(int s=0;s<4;++s){
            Model r;r.cells[22]=peaRelay;r.shots={sides[s]};
            bool sawHit=false;int fires=0;
            for(int t=0;t<60;++t){
                r.step(miss);
                if(r.relayHit[22].hit)sawHit=true;
                if(r.fired[22])++fires;
            }
            assert(sawHit && fires==1);
        }
        // Diagonally adjacent Magnet-shroom (4,2) must NOT clip (3,3) Repeater's smaller hitbox!
        Model diagNoLoop;
        diagNoLoop.cells[1+9*3]=source;
        diagNoLoop.cells[3+9*3]=repeat;
        diagNoLoop.cells[4+9*2]=magnet;
        diagNoLoop.mouths[1+9*3][0]={.375,0};
        diagNoLoop.mouths[3+9*3][0]={.4,0};
        // Emit one pulse from (1,3) then remove source; (3,3) must fire ONLY once (2 peas), never loop!
        for(int t=0;t<Model::firePeriod;++t)diagNoLoop.step(miss);
        diagNoLoop.cells[1+9*3]=empty;
        int repHits=0;
        for(int t=0;t<600;++t){
            diagNoLoop.step(miss);
            if(diagNoLoop.relayHit[3+9*3].hit)++repHits;
        }
        assert(repHits==1 && diagNoLoop.peak<=2);
        // Scaredy-shroom emits kindPuff spores; relays record kindPuff on hit and emit kindPea.
        Model spore;
        spore.cells[18]=source;spore.cells[20]=peaRelay;
        spore.mouths[18][0]={.375,0};spore.mouths[20][0]={.4,0};
        bool sawPuff=false,sawRelayPuffHit=false,sawPeaAfterRelay=false;
        for(int t=0;t<200;++t){
            spore.step(miss);
            if(spore.relayHit[20].hit && spore.relayHit[20].kind==kindPuff)sawRelayPuffHit=true;
            for(const auto& s:spore.shots){
                if(s.x<2.3 && s.kind==kindPuff)sawPuff=true;
                if(s.x>2.8 && s.kind==kindPea)sawPeaAfterRelay=true;
            }
        }
        assert(sawPuff && sawRelayPuffHit && sawPeaAfterRelay);
        // Overlapping Magnet-shrooms do NOT stack magnetic field strength (B remains 1 in the overlap lens).
        Model overlap;
        overlap.cells[20]=magnet;overlap.cells[21]=magnet; // (2,2) & (3,2) centers (2.5,2.5) & (3.5,2.5)
        Packet mid{3.0,2.5,1,0,1,1};
        assert((overlap.fields(mid)>>4)==1);
        // Trajectory inside overlap region must keep constant radius R = 1.0 (not 0.5).
        Packet orbit{3.0,2.5,0,-1,1,1};
        for(int t=0;t<15;++t)overlap.move(orbit,tick);
        // Center of curvature for (3.0, 2.5) moving UP (0,-1) with w = +1 is (2.0, 2.5), radius 1.0!
        near(std::hypot(orbit.x-2.0,orbit.y-2.5),1.0);
        puts("PASS sleeping Peashooter 1x redirector, Scaredy-shroom puff/pea kind, non-stacking overlapping B=1, and smaller hitbox");
    }
    auto sprites=[](Model& m){
        int count=0;
        m.loops.draw(m.shots,m.clock,[&](double,double,double,double,int,uint8_t,double sc){
            assert(std::abs(sc-1.)<1e-9);
            ++count;
        });
        return count;
    };
    auto total=[](const Model& m){
        uint64_t sum=0;
        for(auto& p:m.shots)sum=addCounts(sum,p.count);
        return sum;
    };
    static_assert(addCounts(cap,1)==cap && peaDamage(cap)==1000000);
    Model direct;direct.cells[18]=source;
    for(int t=1;t<Model::firePeriod;++t){direct.step(miss);assert(!direct.fired[18]);}
    direct.shots={{7.,2.5,1,0,1,1000},{4.,2.5,2,0,-1,1000}};
    direct.step(miss);
    assert(total(direct)==2001 && direct.fired[18]);
    uint64_t hits=0;
    direct.step([&](const Packet& p){hits+=p.count;return true;});
    assert(hits==2001 && direct.shots.empty());
    // Independent firing timers calculated from each Peashooter's planting instant.
    Model staggered;
    staggered.cells[18]=source;
    int firstA=-1,firstB=-1,shotsA=0,shotsB=0;
    for(int t=1;t<=350;++t){
        if(t==38)staggered.cells[27]=source;
        staggered.step(miss);
        if(staggered.fired[18]){if(firstA<0)firstA=t;++shotsA;assert(t%Model::firePeriod==0);}
        if(staggered.fired[27]){if(firstB<0)firstB=t;++shotsB;assert((t-37)%Model::firePeriod==0);}
    }
    assert(firstA==100 && firstB==137 && shotsA==3 && shotsB==3);
    staggered.cancel(18);
    for(int t=1;t<Model::firePeriod;++t){staggered.step(miss);assert(!staggered.fired[18]);}
    staggered.step(miss);assert(staggered.fired[18]);
    puts("PASS per-peashooter firing timer from planting instant and replant reset");
    Model join;join.cells[20]=repeat;join.cells[23]=split;
    join.shots={{3.,2.5,1,0,1,1000},{6.,2.5,1,0,1,1000}};
    join.step(miss);join.cells[23]=empty;join.step(miss);
    assert(total(join)==2000);
    Model pair;
    for(int i:{11,38}){
        pair.cells[i]=repeat;pair.cells[i-9]=magnet;
        pair.mouths[i][0]={.44,0};
        pair.shots.push_back({2.5,i/9+.5,1,0,1,1,i});
    }
    for(int t=0;t<2400;++t){
        if(t==1500)pair.cells[26]=torch;
        pair.step(miss);
    }
    assert(total(pair)>600 && sprites(pair)>=48);
    // Even the upper tangent beyond the grid must survive a full revolution.
    Model top;top.cells[9]=source;top.cells[11]=repeat;top.cells[2]=magnet;
    for(auto& mouth:top.mouths)mouth[0]={.44,0};
    for(int i=0;i<6500;++i)top.step(miss);
    assert(top.peak>(1ULL<<32) && sprites(top)>=60);
    // With and without an inverter, one steering magnet reaches either side.
    int steering=0;
    for(int row=1;row<=3;++row)for(int end=2;end<=5;++end)
    for(int relay=1;relay<end;++relay)for(int start=0;start<relay;++start)
    for(bool down:{false,true}){
        Model m;
        m.cells[9*row+start]=source;m.cells[9*row+relay]=repeat;m.cells[9*row+end]=repeat;
        if(down)m.cells[9*row+end+1]=torch;
        m.cells[9*row+end+2]=magnet;
        for(auto& muzzle:m.mouths)muzzle[0]={.4,0};
        bool reached=false;
        for(int step=0;step<400;++step)m.step([&](const Packet& p){
            if((down?p.y>4.5:p.y<.5)&&std::abs(p.x-end-2.5)<.01)reached=true;
            return false;
        });
        assert(reached);++steering;
    }
    printf("Steering routes: %d\n",steering);
    Model tangent;tangent.cells[13]=magnet;tangent.cells[22]=electric;
    Packet grazing{4.495,2.5,.7,0};
    tangent.move(grazing,.015);
    assert(grazing.vy<-.002);
    Packet outward{4.495,2.5,.7,0,-1};
    tangent.move(outward,.015);
    assert(std::abs(outward.vy)<.00001);
    tangent.electricDir[22]=eLeft;
    Packet revGrazing{4.495,2.5,1.,0};
    tangent.move(revGrazing,.015);
    assert(revGrazing.vy<-.002);
    // Vertical grazing entry with downward electric field decelerating an upward pea.
    {
        Model vt;vt.cells[21]=magnet;vt.cells[22]=electric;vt.electricDir[22]=eDown;
        Packet vg{4.5,2.505,0,-1.};
        vt.move(vg,.015);
        assert(vg.vx<-.002);
    }
    // Externally tangent neighbour magnets must not inject a double field and eject orbiting peas.
    {
        Model twin;
        twin.cells[18]=source;twin.cells[11]=magnet;twin.cells[29]=magnet;
        twin.mouths[18][0]={.4,0};
        for(int t=0;t<Model::firePeriod;++t)twin.step(miss);
        twin.cells[18]=empty;
        for(int t=1;t<=4000;++t){
            twin.step(miss);
            assert(twin.shots.size()==1);
            if(t>45)assert(std::abs(std::hypot(twin.shots[0].x-2.5,twin.shots[0].y-1.5)-1.)<1e-9);
        }
        // Surround (2,1) with externally tangent magnets on left, right, and bottom.
        twin.cells[9]=magnet;twin.cells[13]=magnet;
        for(int t=0;t<2500;++t){
            twin.step(miss);
            assert(twin.shots.size()==1);
            assert(std::abs(std::hypot(twin.shots[0].x-2.5,twin.shots[0].y-1.5)-1.)<1e-9);
        }
        // Negative charge chooses the lower tangent disk cleanly.
        Model twinNeg;twinNeg.cells[11]=magnet;twinNeg.cells[29]=magnet;
        twinNeg.shots.push_back({1.,2.5,1,0,-1,1});
        for(int t=1;t<=1500;++t){
            twinNeg.step(miss);
            assert(twinNeg.shots.size()==1);
            if(t>45)assert(std::abs(std::hypot(twinNeg.shots[0].x-2.5,twinNeg.shots[0].y-3.5)-1.)<1e-9);
        }
        // Horizontal tangent pair with vertical incidence.
        Model twinHoriz;twinHoriz.cells[19]=magnet;twinHoriz.cells[21]=magnet;
        twinHoriz.shots.push_back({2.5,4.,0,-1,1,1});
        for(int t=1;t<=1500;++t){
            twinHoriz.step(miss);
            assert(twinHoriz.shots.size()==1);
            if(t>45)assert(std::abs(std::hypot(twinHoriz.shots[0].x-1.5,twinHoriz.shots[0].y-2.5)-1.)<1e-9);
        }
        // Source directly between two tangent magnets.
        Model between;between.cells[20]=source;between.cells[11]=magnet;between.cells[29]=magnet;
        between.mouths[20][0]={.4,0};
        for(int t=0;t<Model::firePeriod;++t)between.step(miss);
        between.cells[20]=empty;
        for(int t=1;t<=1500;++t){
            between.step(miss);
            assert(between.shots.size()==1);
            assert(std::abs(std::hypot(between.shots[0].x-2.5,between.shots[0].y-1.5)-1.)<1e-9);
        }
        puts("PASS externally tangent magnet pairs (vertical, horizontal, negative, between, surrounded)");
    }
    // 90-degree magnet exit into a second tangential magnet (all mouth phases, 1-row and 4-row spans, and diagonal grazing).
    {
        for(int k=0;k<50;++k){
            Model chain;
            chain.cells[3]=magnet;chain.cells[21]=split;chain.cells[22]=magnet;
            chain.mouths[21][0]={0.30+0.0046*k,0};
            chain.emit(21,1,1);chain.shots.swap(chain.next);
            for(int t=1;t<=300;++t){
                chain.step(miss);
                assert(chain.shots.size()==1);
                if(t>=65)assert(std::abs(std::hypot(chain.shots[0].x-3.5,chain.shots[0].y-0.5)-1.)<1e-9);
            }
        }
        // Long 4-row vertical travel after 90-degree exit + Torchwood flip into right-side tangent magnet.
        {
            Model longChain;
            longChain.cells[39]=split;longChain.cells[40]=magnet; // row 4: (3,4)->(4,4) exits up along x=4.5
            longChain.cells[22]=torch;                            // row 2: flips to negative
            longChain.cells[5]=magnet;                            // row 0: (5,0) left tangent at (4.5,0.5)
            longChain.mouths[39][0]={.42,0};
            longChain.emit(39,1,1);longChain.shots.swap(longChain.next);
            for(int t=1;t<=400;++t){
                longChain.step(miss);
                assert(longChain.shots.size()==1);
                if(t>=130)assert(std::abs(std::hypot(longChain.shots[0].x-5.5,longChain.shots[0].y-0.5)-1.)<1e-9);
            }
        }
        // Arbitrary diagonal tangent approach.
        {
            Model diag;diag.cells[22]=magnet; // center (4.5, 2.5)
            const double s=sqrt(.5);
            // Ray tangent to (4.5 + s, 2.5 + s) moving up-right (s, -s)
            diag.shots={{4.5+s-.05*s,2.5+s+.05*s,s,-s,1,1}};
            for(int t=1;t<=300;++t){
                diag.step(miss);
                assert(diag.shots.size()==1);
                if(t>=5)assert(std::abs(std::hypot(diag.shots[0].x-4.5,diag.shots[0].y-2.5)-1.)<1e-9);
            }
        }
        puts("PASS 90-degree magnet-to-tangent chains (50 mouth phases, 4-row span + torch, diagonal tangent)");
    }
    // Dense chaotic circuit stability: cluster count stays bounded, NaN/extreme speed safely handled.
    {
        Model chaos;
        chaos.cells[3]=magnet;chaos.cells[21]=split;chaos.cells[22]=magnet;
        chaos.cells[29]=magnet;chaos.cells[30]=split;chaos.cells[36]=source;
        chaos.cells[37]=repeat;chaos.cells[13]=electric;chaos.electricDir[13]=eUp;
        chaos.cells[14]=torch;
        repeatReceive=15;splitReceive=15;
        // Inject corrupted NaN packet and extreme speed packet to verify guards.
        chaos.shots.push_back({std::numeric_limits<double>::quiet_NaN(),2.5,1,0,1,1});
        assert(Model::substeps({1.,1.,1000.,0.,1,1})==32);
        size_t maxPackets=0;
        for(int t=1;t<=2500;++t){
            for(int i:{21,30,36,37}){
                double bob=0.04*std::sin(t*0.13+i);
                chaos.mouths[i][0]={0.42+bob,0};
                chaos.mouths[i][1]={0.45-bob,0};
            }
            chaos.step(miss);
            maxPackets=std::max(maxPackets,chaos.shots.size());
        }
        assert(maxPackets<1200);
        repeatReceive=fromLeft|fromTop|fromBottom;splitReceive=fromTop|fromBottom;
        printf("PASS dense chaos stability: maxPackets=%zu (bounded, NaN/substeps guarded)\n",maxPackets);
    }
    // Gold Magnet electromagnetic interference mask envelope sanity.
    {
        static_assert(GoldGlitch::duration==32);
        assert(GoldGlitch::envelope(0)==0.f && GoldGlitch::envelope(GoldGlitch::duration)==1.f);
        assert(GoldGlitch::envelope(1)>0.f && GoldGlitch::envelope(1)<0.2f);
        int shifted=0;
        for(int r=0;r<40;++r)shifted+=GoldGlitch::rowShift(r,GoldGlitch::duration,12345u,1)!=0;
        assert(shifted>0 && shifted<40);
        puts("PASS Gold Magnet glitch envelope and scanline shift distribution");
    }
    Model adjacent;adjacent.cells[22]=magnet;adjacent.mouths[21][0]={.4,0};
    adjacent.emit(21,1,1);near(adjacent.next[0].vx,sqrt(.84));near(adjacent.next[0].vy,-.4);
    // Loop activation threshold: sparse loops (too few distinct live packets OR too few total peas)
    // must NOT prematurely trigger synthetic loop animation (prevents sudden visual pea surges).
    Model sparseLoop;sparseLoop.cells[22]=magnet;
    sparseLoop.shots={{4.5,3.1,.6,0,1,1000},{5.1,2.5,0,-.6,1,1000}};
    for(int i=0;i<200;++i)sparseLoop.step(miss);
    assert(sprites(sparseLoop)==0 && !sparseLoop.loops.hidden(sparseLoop.shots[0]));
    // Even 30 spread packets with low total count (30 < 48) must stay individual real peas.
    Model freeLoop;freeLoop.cells[22]=magnet;
    for(int k=0;k<30;++k){
        double ang=6.28318530718*k/30.;
        freeLoop.shots.push_back({4.5+.6*std::cos(ang),2.5+.6*std::sin(ang),.6*std::sin(ang),-.6*std::cos(ang),1,1});
    }
    for(int i=0;i<200;++i)freeLoop.step(miss);
    assert(total(freeLoop)==30 && sprites(freeLoop)==0);
    // Once count crosses the smooth activation threshold (>=48 peas & >=12 packets per 2*pi),
    // synthetic loop rendering activates smoothly without exceeding real pea count,
    // scales monotonically with count, keeps jitter <=1.8px with zero angular gaps,
    // and breaking the loop immediately resumes strict tangent straight flight.
    for(auto& s:freeLoop.shots)s.count=3; // total = 90
    int nLow=sprites(freeLoop);
    assert(nLow>=12 && nLow<=90);
    for(auto& s:freeLoop.shots)s.count=70; // total = 2100
    int nMed=sprites(freeLoop);
    assert(total(freeLoop)==2100 && nMed>=60 && nMed>nLow);
    for(uint64_t checkClock:{freeLoop.clock,uint64_t(50000)}){
        double maxDev=0.;
        std::vector<double> angles;
        freeLoop.loops.draw(freeLoop.shots,checkClock,[&](double sx,double sy,double,double,int,uint8_t,double){
            double dx=(sx-screenX(4.5))/80.,dy=(sy-screenY(2.5))/100.;
            maxDev=std::max(maxDev,std::abs(std::hypot(dx,dy)-.6)*80.);
            angles.push_back(std::atan2(dy,dx));
        });
        assert(maxDev>.3 && maxDev<=1.8);
        std::sort(angles.begin(),angles.end());
        double maxGap=angles.front()+6.28318530718-angles.back();
        for(size_t i=1;i<angles.size();++i)maxGap=std::max(maxGap,angles[i]-angles[i-1]);
        assert(maxGap<.35); // strictly zero C-shaped gaps at any timestamp!
    }
    for(auto& s:freeLoop.shots)s.count=5000; // total = 150000
    int nHigh=sprites(freeLoop);
    assert(nHigh>nMed && nHigh>=120);
    freeLoop.cells[22]=empty;
    Packet snap=freeLoop.shots[0];
    for(int i=0;i<10;++i)freeLoop.step(miss);
    assert(sprites(freeLoop)==0);
    near(freeLoop.shots[0].x,snap.x+snap.vx*10*tick);
    near(freeLoop.shots[0].y,snap.y+snap.vy*10*tick);
    puts("PASS no-premature-surge loop gate, zero-gap dense loops (+-1.5px jitter), & strict tangent flight after break");
    // Complex multi-Split-Pea + Gold Magnet + Torchwood figure-8 loop where a
    // shorter sub-loop finishes before a longer 505-tick shared branch.
    {
        Model fig8;
        auto cell=[](int c,int r){return c+9*r;};
        fig8.cells[cell(0,2)]=source;
        fig8.cells[cell(1,1)]=magnet;
        fig8.cells[cell(2,1)]=split;
        fig8.cells[cell(2,3)]=magnet;
        fig8.cells[cell(3,0)]=split;
        fig8.cells[cell(3,2)]=torch;
        fig8.cells[cell(4,1)]=torch;
        fig8.cells[cell(4,2)]=magnet;
        fig8.cells[cell(4,4)]=electric;
        fig8.electricDir[cell(4,4)]=eUp;
        fig8.cells[cell(7,0)]=torch;
        fig8.cells[cell(7,1)]=magnet;
        fig8.cells[cell(7,2)]=torch;
        for(int i=0;i<45;++i){fig8.mouths[i][0]={32./80.,6.};fig8.mouths[i][1]={39./80.,6.};}
        int lastSprites=0;
        for(int t=0;t<2000;++t){
            fig8.step(miss);
            lastSprites=sprites(fig8);
        }
        assert(fig8.loops.curves.size()==4 && lastSprites>=80);
        for(int id:{cell(3,0),cell(2,1),cell(3,0)+45,cell(2,1)+45})
            assert(fig8.loops.paths[id].cycle>=0);
        assert(fig8.loops.paths[cell(0,2)].cycle==-1);
        for(const auto& s:fig8.shots){
            bool onStem=(s.route==cell(0,2)) ||
                        (s.route>=0 && fig8.loops.paths[s.route].loopStart>0 && int(s.age)<fig8.loops.paths[s.route].loopStart);
            assert(fig8.loops.hidden(s)==!onStem);
        }
        // Lasso orbit: Peashooter feeds a pure magnetic loop (no relay).
        // While sparsely populated (<48 peas), the loop curve is tracked but does
        // NOT prematurely trigger synthetic loop rendering. Once >=48 real peas
        // accumulate, the stem stays visible while the closed orbit hides & animates.
        Model lasso;
        lasso.cells[cell(0,2)]=source;
        lasso.cells[cell(2,1)]=magnet;
        lasso.mouths[cell(0,2)][0]={.4,0};
        for(int t=0;t<3000;++t){
            lasso.step(miss);
            sprites(lasso);
        }
        assert(lasso.loops.curves.size()==1 && sprites(lasso)==0);
        for(int t=3000;t<5600;++t){
            lasso.step(miss);
            sprites(lasso);
        }
        assert(lasso.loops.curves.size()==1 && sprites(lasso)>=20);
        assert(lasso.loops.paths[cell(0,2)].loopStart>0);
        int stemVisible=0,orbitHidden=0;
        for(const auto& s:lasso.shots){
            if(int(s.age)<lasso.loops.paths[cell(0,2)].loopStart){
                assert(!lasso.loops.hidden(s));++stemVisible;
            }else{
                assert(lasso.loops.hidden(s));++orbitHidden;
            }
        }
        assert(orbitHidden>0);
        // Post-edit orphan re-attachment: >38 packets orbiting a pure magnet when
        // an unrelated cell changes must all re-attach and hide once rediscovered.
        Model orphans;
        orphans.cells[cell(4,2)]=magnet;
        for(int k=0;k<80;++k){
            double ang=6.28318530718*k/80.;
            orphans.shots.push_back({4.5+std::cos(ang),2.5+std::sin(ang),std::sin(ang),-std::cos(ang),1,2});
        }
        orphans.step(miss);
        orphans.cells[cell(0,0)]=torch; // triggers sync() with 80 flying packets
        for(int t=0;t<200;++t){orphans.step(miss);sprites(orphans);}
        assert(sprites(orphans)>=24);
        for(const auto& s:orphans.shots)assert(orphans.loops.hidden(s));
        puts("PASS SCC figure-8 multi-loop, lasso orbit stem/ring split, and >38 post-edit orphan re-attachment");
    }
    repeatReceive=15;splitReceive=fromLeft|fromRight;
    Model back;back.cells[19]=source;back.cells[21]=repeat;back.cells[24]=split;
    uint64_t maxReturn=0,maxExit=0;
    for(int i=0;i<1600;++i){
        back.step(miss);
        uint64_t cycle=0,exit=0;
        for(auto& p:back.shots){
            if(p.route==21||p.route==24+45)cycle=addCounts(cycle,p.count);
            if(p.route==24)exit=addCounts(exit,p.count);
        }

        maxReturn=std::max(maxReturn,cycle);maxExit=std::max(maxExit,exit);
    }
    assert(maxReturn>300 && maxExit>0 && sprites(back)>0);
    repeatReceive=fromLeft|fromTop|fromBottom;splitReceive=fromTop|fromBottom;
    printf("PASS unrestricted straight, damage, edit, double rings, relay loop %llu and exit %llu\n",maxReturn,maxExit);
    back.cells[24]=empty;back.step(miss);assert(sprites(back)==0);
    Model ring;ring.cells[20]=repeat;ring.cells[11]=magnet;
    ring.mouths[20][0]={.44,0};
    ring.shots={{2.5,2.5,1,0,1,1,20}};
    for(int i=0;i<12000;i++)ring.step(miss);
    assert(ring.peak==cap);assert(sprites(ring)>=60);
    ring.cells[18]=source;size_t max=0;
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<6000;i++){ring.step(miss);max=std::max(max,ring.shots.size());}
    for(auto& a:ring.shots)assert(a.count<=cap);
    printf("PASS %d routes, peak %llu, max %zu packets, 60s simulation %.1f ms\n",layouts,ring.peak,max,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
}
