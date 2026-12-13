// Included by Board.cpp to use the engine's plant, UI and render types.
#include "EMOpening.h"
#include <chrono>
#include "EMMode.h"
#include "EMPhysics.h"
#include "EMFields.h"
#include "imagelib/ImageLib.h"
#include "../Sexy.TodLib/ReanimAtlas.h"
namespace em {
struct Session {
    struct TargetBox { Zombie* z; double left,right; };
    struct PeaSprite { float u,v,cx,cy; Color color; };
    struct Placed { float x,y; };
    struct PuffTrail { ParticleSystemID id; bool negative; uint64_t seenClock; };
    static constexpr int maxPeaSprites=3200;
    static constexpr int denseGridW=140,denseGridH=108;
    Model model;
    FieldArt art;
    std::unique_ptr<GLImage> fishImage;
    std::vector<Fish> fish;
    Survival survival;
    int won=0,cardsDealt=0;
    ConveyorBag bag;
    std::array<std::vector<TargetBox>,5> rowTargets{};
    std::vector<PeaSprite> greenSprites,snowSprites,puffSprites;
    std::array<Placed,maxPeaSprites> placedBuf{};
    std::array<std::array<int16_t,denseGridW*denseGridH>,4> denseCellIdx{};
    std::unordered_map<uint32_t,PuffTrail> puffTrails;
    bool show=false;
    SeedType belt[10]{};
    int offsets[10]{};
    int beltQuarter=0;
    std::array<Plant*,45> owners{};
    std::array<int,45> electricDir{};
    std::array<int,45> electricGlitch{};
    std::array<uint32_t,45> electricGlitchSeed{};
    std::array<int,45> fieldLife{};
    int lastAudio=-10;
    std::array<uint64_t,5> nextImpact{};
    std::array<uint64_t,45> nextPlantImpact{};
    uint64_t nextSplat=0;
};
static Session state;
static constexpr SeedType supply[]={SEED_MAGNETSHROOM,SEED_GOLD_MAGNET,SEED_TORCHWOOD,SEED_SCAREDYSHROOM};
SeedType drawCard(){
    ++state.cardsDealt;
    return state.bag.draw(state.survival.stage(),bool(state.fishImage),[](int n){return Rand(n);});
}
int currentCardPeriod(){
    return cardPeriodForStage(state.survival.stage(),state.survival.flag(),state.cardsDealt);
}
int beltTick(){
    return state.beltQuarter/4;
}
bool advanceBeltTick(){
    const int prev=state.beltQuarter;
    state.beltQuarter+=beltRateForStage(state.survival.stage());
    return (state.beltQuarter/(4*CONVEYOR_SPEED)) != (prev/(4*CONVEYOR_SPEED));
}
static constexpr SeedType tools[]={
    SEED_SCAREDYSHROOM,SEED_PEASHOOTER,SEED_REPEATER,SEED_SPLITPEA,
    SEED_TORCHWOOD,SEED_MAGNETSHROOM,SEED_GOLD_MAGNET
};
void resetCell(int i){
    if(i<0||i>=45)return;
    state.model.cancel(i);
    state.electricDir[i]=eRight;
    state.electricGlitch[i]=0;
    state.fieldLife[i]=0;
}
static float cellFieldAlpha(int i){
    if(i<0||i>=45)return 1.f;
    const int rem=state.fieldLife[i];
    if(rem<=0||rem>fieldWarnTicks)return 1.f;
    // Last 5 seconds: progressive fade + accelerating blink warning.
    const float frac=float(rem)/float(fieldWarnTicks);
    const float freq=rem<200?0.42f:0.24f;
    const float blink=0.58f+0.42f*std::sin(float(fieldWarnTicks-rem)*freq);
    return std::clamp((0.28f+0.72f*frac)*blink,0.16f,1.f);
}
float fieldAlpha(const Plant* plant){
    if(!plant||!plant->IsOnBoard()||plant->NotOnGround())return 1.f;
    if(plant->mSeedType!=SEED_MAGNETSHROOM && plant->mSeedType!=SEED_GOLD_MAGNET)return 1.f;
    int i=plant->mPlantCol+plant->mRow*9;
    if(i<0||i>=45||state.owners[i]!=plant)return 1.f;
    return cellFieldAlpha(i);
}
int fieldFlash(const Plant* plant){
    if(!plant||!plant->IsOnBoard()||plant->NotOnGround())return 0;
    if(plant->mSeedType!=SEED_MAGNETSHROOM && plant->mSeedType!=SEED_GOLD_MAGNET)return 0;
    int i=plant->mPlantCol+plant->mRow*9;
    if(i<0||i>=45||state.owners[i]!=plant)return 0;
    const int rem=state.fieldLife[i];
    if(rem<=0||rem>fieldWarnTicks)return 0;
    const float freq=rem<200?0.42f:0.24f;
    const float pulse=0.5f+0.5f*std::sin(float(fieldWarnTicks-rem)*freq);
    return int(95.f*pulse);
}
bool toggleElectric(Board& b,Plant* plant){
    if(!plant||!plant->IsOnBoard()||plant->NotOnGround()||plant->mSeedType!=SEED_GOLD_MAGNET)return false;
    int i=plant->mPlantCol+plant->mRow*9;
    if(i<0||i>=45)return false;
    state.owners[i]=plant;
    state.electricDir[i]=(state.electricDir[i]+1)&3;
    state.electricGlitch[i]=GoldGlitch::duration;
    state.electricGlitchSeed[i]=GoldGlitch::hash(state.electricGlitchSeed[i]+uint32_t(b.mMainCounter)+uint32_t(i)*2654435761u+1u);
    b.mApp->PlaySample(SOUND_TAP);
    return true;
}
bool drawGoldMagnet(Plant* plant,Reanimation* body,Graphics* g){
    if(!plant||!body||!plant->IsOnBoard()||plant->NotOnGround()||plant->mSeedType!=SEED_GOLD_MAGNET)return false;
    int i=plant->mPlantCol+plant->mRow*9;
    if(i<0||i>=45)return false;
    int remaining=state.electricGlitch[i];
    if(remaining<=0)return false;

    const float env=GoldGlitch::envelope(remaining);
    const uint32_t seed=state.electricGlitchSeed[i];
    const int eDir=state.electricDir[i];
    const int dirX=electricDirX(eDir),dirY=electricDirY(eDir);
    const int dir=dirX?dirX:(dirY?dirY:1);
    const uint32_t phase=uint32_t((GoldGlitch::duration-remaining)/2);

    const FilterEffect savedFilter=body->mFilterEffect;
    const Color savedColor=body->mColorOverride;
    const bool savedAdditive=body->mEnableExtraAdditiveDraw;
    const bool savedOverlay=body->mEnableExtraOverlayDraw;

    constexpr int rows=(GoldGlitch::sliceBottom-GoldGlitch::sliceTop)/GoldGlitch::rowHeight;
    int shifts[rows]{};
    for(int r=0;r<rows;++r)shifts[r]=GoldGlitch::rowShift(r,remaining,seed,dir);

    auto drawClipped=[&](int rx,int ry,int rw,int rh,int dx,const Color* tint){
        Graphics slice(*g);
        slice.ClipRect(rx,ry,rw,rh);
        if(slice.mClipRect.mWidth<=0||slice.mClipRect.mHeight<=0)return;
        if(dx)slice.Translate(dx,0);
        if(tint){
            slice.SetColorizeImages(true);
            slice.SetColor(*tint);
        }
        body->Draw(&slice);
    };

    // Pass 1: Draw the Gold Magnet body with horizontal thin-scanline tearing.
    // Keep anything outside [sliceTop, sliceBottom) completely unclipped.
    drawClipped(-200,-400,480,400+GoldGlitch::sliceTop,0,nullptr);
    drawClipped(-200,GoldGlitch::sliceBottom,480,400,0,nullptr);
    for(int r=0;r<rows;){
        int run=1;
        while(r+run<rows && shifts[r+run]==shifts[r])++run;
        int y=GoldGlitch::sliceTop+r*GoldGlitch::rowHeight;
        int h=run*GoldGlitch::rowHeight;
        drawClipped(-200,y,480,h,shifts[r],nullptr);
        r+=run;
    }

    // Pass 2: Silhouette-masked horizontal thin-line mosaic ("横过来的细线状打码").
    // Using FILTER_EFFECT_WHITE clips every thin mosaic bar strictly to the
    // Gold Magnet's exact animated alpha silhouette.
    body->mFilterEffect=FilterEffect::FILTER_EFFECT_WHITE;
    body->mColorOverride=Color::White;
    body->mEnableExtraAdditiveDraw=false;
    body->mEnableExtraOverlayDraw=false;

    static const Color palette[]={
        Color(255,252,218,242), // electric white-gold flash
        Color(255,208,46,232),  // high-voltage gold
        Color(102,240,255,232), // cyan EM static
        Color(30,22,10,225),    // dark scanline signal dropout
        Color(210,235,255,228), // pale interference snow
    };

    for(int r=0;r<rows;++r){
        int y=GoldGlitch::sliceTop+r*GoldGlitch::rowHeight;
        float weight=env*GoldGlitch::patchWeight(y,remaining);
        uint32_t rh=GoldGlitch::hash(seed^0x517cc1b7u^(phase*0x27d4eb2du)^(uint32_t(r)*0x165667b1u));
        // Leave crisp thin gaps between mosaic scanlines so the horizontal lines read clearly.
        if((rh&255u)>=uint32_t(weight*178.f))continue;
        int x=GoldGlitch::sliceLeft-int((rh>>8)&7u);
        int col=0;
        while(x<GoldGlitch::sliceRight){
            uint32_t ch=GoldGlitch::hash(rh^(uint32_t(col++)*0x9e3779b9u));
            int segW=7+int(ch%13u); // elongated horizontal thin-line mosaic blocks (7..19 x 2 px)
            if(((ch>>8)&255u)<uint32_t(weight*192.f)){
                Color c=palette[(ch>>16)%5u];
                c.mAlpha=ClampInt(int(float(c.mAlpha)*(0.38f+0.62f*env)),0,245);
                drawClipped(x,y,segW,GoldGlitch::rowHeight,shifts[r],&c);
            }
            x+=segW+int((ch>>24)&1u);
        }
    }

    body->mFilterEffect=savedFilter;
    body->mColorOverride=savedColor;
    body->mEnableExtraAdditiveDraw=savedAdditive;
    body->mEnableExtraOverlayDraw=savedOverlay;

    // Pass 3: Subtle 1-2px glowing EM interference hairlines crackling off the edge.
    if(env>0.22f){
        Graphics spark(*g);
        spark.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        for(int k=0;k<4;++k){
            uint32_t sh=GoldGlitch::hash(seed^0x85ebca6bu^(phase*0xc2b2ae35u)^(uint32_t(k)*0x27d4eb2du));
            int y=4+int(sh%68u)+dirY*int(3.f+5.f*env);
            int w=12+int((sh>>8)%22u);
            int x=10+int((sh>>16)%56u)-w/2+dirX*int(4.f+6.f*env);
            int h=((sh>>24)&3u)==0?2:1;
            Color c=((sh>>26)&1u)?Color(115,242,255,int(145.f*env)):Color(255,246,170,int(155.f*env));
            spark.SetColor(c);
            spark.FillRect(x,y,w,h);
        }
    }
    return true;
}

// The uploaded PNG contains a 13 x 14 pixel character. Read the blocks
// inside its transparent margins, keeping a copy of their original shading.
// Adjacent frames shift the two lobes of the tail around the same root.
constexpr int block=8,fishSide=18*block;
static std::unique_ptr<GLImage> loadFish(GLInterface* gl){
    std::unique_ptr<ImageLib::Image> source(ImageLib::GetImage("reanim/EMSaltFish.png",false));
    if(!source)return {};
    int w=source->GetWidth(),h=source->GetHeight();
    constexpr int stride=3*fishSide;
    std::vector<uint32_t> texels(stride*fishSide);
    for(int y=0;y<14;++y)for(int x=0;x<13;++x){
        // Sample inside each source block, avoiding transparent edge noise.
        auto sample=[&](float u,float v){
            int sx=int((177+(x+u)*76.6f)*w/1312);
            int sy=int((122+(y+v)*76.0f)*h/1199);
            return source->mBits[sy*w+sx];
        };
        if((sample(.5f,.5f)>>24)<128)continue;
        for(int frame=0;frame<3;++frame){
            int col=x+2,row=y+2;
            if(x>=9 && y<=4){
                if(frame==1){
                    col-=y==0?2:y==1?1:0;
                    row-=x==12?1:0;
                }else if(frame==2){
                    col+=y<=1?1:0;
                    row+=x==12?2:x==11?1:0;
                }
            }
            for(int j=0;j<block;++j)for(int i=0;i<block;++i){
                uint32_t pixel=sample((i+1.f)/(block+1),(j+1.f)/(block+1));
                texels[(row*block+j)*stride+frame*fishSide+col*block+i]=pixel;
            }
        }
    }
    auto image=std::make_unique<GLImage>(gl);
    image->SetBits(texels.data(),stride,fishSide,true);
    return image;
}
void begin(Board& b){
    state=Session{};
    state.electricDir.fill(eRight);
    state.fishImage=loadFish(b.mApp->mGLInterface);
    editing=false;
    b.Move(0,0);
    b.mSodPosition=1000;
    b.mShowShovel=true;
    b.mMenuButton->mBtnNoDraw=false;
    static_assert(maxWaveSize<=MAX_ZOMBIES_IN_WAVE);
    b.mCurrentWave=0;
    b.mNumWaves=stage1Waves;b.mNumWaves=wavesPerFlag;
    b.mZombieCountDownStart=b.mZombieCountDown=firstSpawn;
    b.mSeedBank->Move(SEED_BANK_OFFSET_X_END,0);
    b.mSeedBank->mNumPackets=10;
    b.mSeedBank->UpdateWidth();
    for(auto t:supply)Plant::PreloadPlantResources(t);
    for(auto t:tools)Plant::PreloadPlantResources(t);
    for(auto& card:b.mSeedBank->mSeedPackets)card.mPacketType=SEED_NONE;
    b.mChallenge->mConveyorBeltCounter=firstCard;
    Zombie::PreloadZombieResources(ZOMBIE_FLAG);
    for(auto e:roster)Zombie::PreloadZombieResources(e.type);
    b.InitLawnMowers();
    LawnMower* mower=nullptr;
    while(b.IterateLawnMowers(mower)){mower->mPosX=-21;mower->mVisible=true;}
}
void plantOpening(Board& b){
    opening=true;
    static std::mt19937 layouts(std::random_device{}() ^ unsigned(std::chrono::steady_clock::now().time_since_epoch().count()));
    static int previous=-1;
    for(const auto& p:openingLayout(layouts,previous))b.AddPlant(p.col,p.row,p.type);
    opening=false;
    b.mApp->PlayFoley(FOLEY_PLANT);
}
bool isFish(SeedType seed){
    return seed==fishCard && state.fishImage!=nullptr;
}
void fishSprite(Graphics* g,float x,float y,float size,float angle,int tail,float scaleX,float scaleY){
    auto* image=state.fishImage.get();
    if(!image)return;
    SexyTransform2D transform(true);
    transform.RotateRad(-angle);
    transform.Scale(size/fishSide*scaleX,size/fishSide*scaleY);
    Graphics art(*g);
    art.SetLinearBlend(false);
    art.DrawImageMatrix(image,transform,Rect(tail*fishSide,0,fishSide,fishSide),x,y);
}
void placeFish(Board& b,int col,int row){
    Fish fish{col,row,0,{}};
    Zombie* z=nullptr;
    while(b.IterateZombies(z)){
        if(!z->IsOnBoard()||z->IsDeadOrDying()||!z->mHasHead||z->mMindControlled)continue;
        auto hit=z->GetZombieRect();
        if(fish.onTile(z->mRow,hit.mX,hit.mWidth))fish.targets.push_back(b.ZombieGetID(z));
    }
    state.fish.push_back(std::move(fish));
}
void updateFish(Board& b){
    std::erase_if(state.fish,[&](Fish& f){
        auto event=f.step();
        if(event==Fish::expired)return true;
        if(event==Fish::impact){
            // Snapshot IDs at placement so a passing zombie or a recycled slot
            // cannot become a new target during the short windup.
            for(auto id:f.targets){
                auto* z=b.ZombieTryToGet(id);
                if(z && !z->mDead && !z->IsDeadOrDying() && !z->mMindControlled){
                    // Fatal body damage bypasses armor but retains the native
                    // death animation, corpse fade and loot lifecycle.
                    z->TakeBodyDamage(std::max(1,z->mBodyHealth),0U);
                }
            }
            b.mApp->PlayFoley(FOLEY_THUMP);
            b.ShakeBoard(1,3);
            if(b.mApp->mEffectSystem && b.mApp->mEffectSystem->mParticleHolder &&
               b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize + 32 <
               b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mMaxSize)
                b.mApp->AddTodParticle(80+80*f.col,154+100*f.row,RENDER_LAYER_TOP,PARTICLE_DUST_SQUASH);
        }else if(event==Fish::landing)b.mApp->PlayFoley(FOLEY_SPLAT);
        return false;
    });
}
void drawFish(Graphics* g){
    for(const auto& f:state.fish){
        auto pose=f.pose();
        float x=80+80*f.col,ground=154+100*f.row;
        Graphics sprite(*g);
        sprite.SetLinearBlend(true);
        sprite.SetColorizeImages(true);
        sprite.SetColor(Color(255,255,255,int(255*pose.alpha)));
        float scale=.89f-pose.rise*.005f;
        auto* shadow=Sexy::IMAGE_PLANTSHADOW;
        TodDrawImageCelCenterScaledF(&sprite,shadow,x-shadow->GetCelWidth()*.5f,
            ground-shadow->GetCelHeight()*.5f,0,scale,scale);
        float centerX=x,centerY=ground-18-pose.rise;
        if(f.attacking()){
            // Keep the tail/body joint stationary while the head swings down.
            // Apply the same rotation and stretch to the joint as the sprite.
            float c=std::cos(pose.angle),s=std::sin(pose.angle);
            centerX=x+28-(Fish::pivotX*c-Fish::pivotY*s)*pose.scaleX;
            centerY=ground-48-(Fish::pivotX*s+Fish::pivotY*c)*pose.scaleY;
        }
        fishSprite(&sprite,centerX,centerY,90.f,pose.angle,pose.tail,pose.scaleX,pose.scaleY);
    }
}
void toggle(Board& b){
    if(state.survival.wave!=0)return;
    b.RefreshSeedPacketFromCursor();
    auto& bank=*b.mSeedBank;
    if(!editing)for(int i=0;i<10;i++){
        state.belt[i]=bank.mSeedPackets[i].mPacketType;
        state.offsets[i]=bank.mSeedPackets[i].mOffsetX;
    }
    editing=!editing;
    bank.mNumPackets=editing?7:10;
    bank.UpdateWidth();
    for(int i=0;i<10;i++){
        auto& p=bank.mSeedPackets[i];
        p.mX=b.GetSeedPacketPositionX(i);
        p.mOffsetX=editing?0:state.offsets[i];
        p.mPacketType=editing?(i<7?tools[i]:SEED_NONE):state.belt[i];
        p.mImitaterType=SEED_NONE;
        p.mRefreshing=false;p.mActive=true;p.mRefreshTime=p.mRefreshCounter=0;
    }
}
// The native board holds one flag at a time. Keep the global difficulty
// separate from the engine's bounded wave indices.
void advanceWaves(Board& b){
    auto& s=state.survival;
    if(editing||state.won)return;
    if(b.mFlagRaiseCounter>0)--b.mFlagRaiseCounter;
    if(s.rest){
        if(--s.rest)return;
        const int prevFlagWaves=s.flagWaves();
        for(int r=0;r<5;++r)
            b.mWaveRowGotLawnMowered[r]=std::max(-100,b.mWaveRowGotLawnMowered[r]-prevFlagWaves);
        b.mCurrentWave=0;
        s.next=1;
    }else if(s.localWave()==s.flagWaves() && !s.deploying()){
        if(b.CountZombiesOnScreen()==0)s.rest=restTime;
        return;
    }

    if(!s.deploying()){
        ++s.elapsed;
        const bool incoming=huge(s.wave+1);
        const int minWait=s.wave<=stage1Waves?1100:650;
        const int fastNext=s.wave<=stage1Waves?400:250;
        if(!incoming && s.wave>0 && s.elapsed>minWait && s.next>fastNext &&
           b.TotalZombiesHealthInWave(b.mCurrentWave-1)<=b.mZombieHealthToNextWave)
            s.next=fastNext;
        if(incoming && s.next==warningTime){
            b.ClearAdviceImmediately();
            b.DisplayAdviceAgain("[ADVICE_HUGE_WAVE]",MESSAGE_STYLE_HUGE_WAVE,ADVICE_HUGE_WAVE);
            b.mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
            b.mApp->mMusic->StartBurst();
        }
    }
    b.mZombieCountDown=--s.next;
    if(s.next>0)return;

    if(!s.deploying()){
        ++s.wave;
        s.sent=0;
        b.mNumWaves=s.flagWaves();
        if(s.localWave()==1)b.NextWaveComing();
        if(huge(s.wave)){
            b.ClearAdvice(ADVICE_HUGE_WAVE);
            b.mApp->PlaySample(Sexy::SOUND_SIREN);
            b.mFlagRaiseCounter=100;
        }
        s.group.plan(s.wave,GetZombieDefinition,[](int n){return Rand(n);});
    }

    // Spread a large flag wave over several groups. Never discard a queued
    // zombie when the native pool is temporarily full.
    const int count=huge(s.wave)?std::min(7,1+s.flag()):maxWaveSize;
    const int stop=std::min(s.group.size,s.sent+count);
    while(s.sent<stop){
        ZombieType zt=s.group.types[s.sent];
        // Bobsled teams require an active Zomboni ice trail; fall back safely if no ice exists.
        if(zt==ZOMBIE_BOBSLED && !b.CanAddBobSled())zt=ZOMBIE_NORMAL;
        if(!b.AddZombie(zt,s.localWave()-1)){
            // Bungee can return null if no valid cell exists; advance past it instead of stalling.
            if(zt==ZOMBIE_BUNGEE){++s.sent;continue;}
            break;
        }
        ++s.sent;
    }
    b.mCurrentWave=s.localWave();
    b.mNumWaves=s.flagWaves();
    if(s.deploying()){
        s.next=huge(s.wave)?(s.flag()==1?400:150):30;
    }else{
        s.elapsed=0;
        b.mZombieHealthWaveStart=b.TotalZombiesHealthInWave(b.mCurrentWave-1);
        b.mZombieHealthToNextWave=b.mZombieHealthWaveStart*(50+Rand(16))/100;
        s.next=waveDelay(s.wave,s.flag(),Rand(151));
    }
    b.mZombieCountDownStart=b.mZombieCountDown=s.next;
}
// Shared projectile impact splat & audio for both zombies and hit plants.
// Rate-limited independently of damage so saturated loops never overflow pools.
void spawnSplat(Board& b,float sx,float sy,int q,uint8_t kind,int renderOrder){
    if(!b.mApp->mEffectSystem||!b.mApp->mEffectSystem->mParticleHolder)return;
    auto& pool=b.mApp->mEffectSystem->mParticleHolder->mParticleSystems;
    if(pool.mSize+48>=pool.mMaxSize)return;
    ParticleEffect eff=q<0?ParticleEffect::PARTICLE_SNOWPEA_SPLAT
        :(kind==kindPuff?ParticleEffect::PARTICLE_PUFF_SPLAT:ParticleEffect::PARTICLE_PEA_SPLAT);
    b.mApp->AddTodParticle(sx,sy,renderOrder,eff);
}
bool particlePoolBusy(Board& b){
    if(!b.mApp->mEffectSystem||!b.mApp->mEffectSystem->mParticleHolder)return false;
    auto& pool=b.mApp->mEffectSystem->mParticleHolder->mParticleSystems;
    return pool.mSize*2>pool.mMaxSize;
}
void impact(Board& b,const Packet& p,const Zombie& target){
    if(target.mRow<0||target.mRow>=5)return;
    auto now=state.model.clock;
    auto& next=state.nextImpact[target.mRow];
    if(now<next)return;
    next=now+(particlePoolBusy(b)?14u:7u);
    spawnSplat(b,float(screenX(p.x)),float(screenY(p.y)+p.lift),p.q,p.kind,RENDER_LAYER_TOP);
    if(now>=state.nextSplat){
        bool playSplat=true;
        if(target.mHelmHealth>0){
            if(target.mHelmType==HELMTYPE_PAIL){
                b.mApp->PlayFoley(FOLEY_SHIELD_HIT);
                playSplat=false;
            }else if(target.mHelmType==HELMTYPE_TRAFFIC_CONE||target.mHelmType==HELMTYPE_DIGGER||
                     target.mHelmType==HELMTYPE_FOOTBALL||target.mHelmType==HELMTYPE_GIGA_FOOTBALL){
                b.mApp->PlayFoley(FOLEY_PLASTIC_HIT);
            }
        }
        if(playSplat)b.mApp->PlayFoley(FOLEY_SPLAT);
        state.nextSplat=now+8;
    }
}
void impactPlant(Board& b,int cell,const Model::RelayHit& h,Plant& target){
    target.mEatenFlashCountdown=std::max(target.mEatenFlashCountdown,25);
    auto now=state.model.clock;
    auto& next=state.nextPlantImpact[cell];
    if(now<next)return;
    next=now+(particlePoolBusy(b)?16u:8u);
    spawnSplat(b,float(screenX(h.x)),float(screenY(h.y)),h.q,h.kind,target.mRenderOrder+1);
    if(now>=state.nextSplat){
        b.mApp->PlayFoley(FOLEY_SPLAT);
        state.nextSplat=now+8;
    }
}
void update(Board& b){
    auto& m=state.model;
    if(b.mMainCounter==plantAt)plantOpening(b);
    updateFish(b);
    for(int& t:state.electricGlitch)if(t>0)--t;
    advanceWaves(b);
    if(b.mMainCounter<=plantAt+settle)return;
    m.cells.fill(empty);
    Plant* plants[45]={};
    Plant* a=nullptr;
    while(b.IteratePlants(a)){
        int i=a->mPlantCol+a->mRow*9;
        if(i<0||i>=45||!a->IsOnBoard()||a->NotOnGround())continue;
        plants[i]=a;
        if(a->mSeedType==SEED_SCAREDYSHROOM){
            m.mouths[i][0]={30./80.,-16.+liftPixels};
        }else if(a->mSeedType==SEED_PEASHOOTER||a->mSeedType==SEED_REPEATER||a->mSeedType==SEED_SPLITPEA){
            for(int rear=0;rear<=(a->mSeedType==SEED_SPLITPEA);rear++){
                auto* head=b.mApp->ReanimationTryToGet(rear?a->mHeadReanimID2:a->mHeadReanimID);
                const char* track=rear?"SplitPea_mouth":"idle_mouth";
                double dx=rear?-39.:32.,dy=-20.;
                if(head && head->TrackExists(track)){
                    SexyTransform2D pose;
                    head->GetTrackMatrix(head->FindTrackIndex(track),pose);
                    dx=pose.m02-40+(rear?-7:7);
                    dy=pose.m12-50;
                }
                m.mouths[i][rear]={std::clamp(std::abs(dx),24.,rear?50.:43.)/80.,std::clamp(dy,-36.,-5.)+liftPixels};
            }
        }
        switch(a->mSeedType){
            case SEED_SCAREDYSHROOM:m.cells[i]=source;break;
            case SEED_PEASHOOTER:m.cells[i]=peaRelay;break;
            case SEED_REPEATER:m.cells[i]=repeat;break;
            case SEED_SPLITPEA:m.cells[i]=split;break;
            case SEED_MAGNETSHROOM:m.cells[i]=magnet;break;
            case SEED_GOLD_MAGNET:m.cells[i]=electric;break;
            case SEED_TORCHWOOD:m.cells[i]=torch;break;
            default:break;
        }
    }
    for(int i=0;i<45;i++){
        if(state.owners[i]!=plants[i]){
            resetCell(i);
            state.owners[i]=plants[i];
            if(plants[i]){
                if(plants[i]->mSeedType==SEED_MAGNETSHROOM)state.fieldLife[i]=magnetLifetime;
                else if(plants[i]->mSeedType==SEED_GOLD_MAGNET)state.fieldLife[i]=goldMagnetLifetime;
            }
        }else if(plants[i] && !editing && !state.won && state.fieldLife[i]>0){
            if(--state.fieldLife[i]<=0){
                plants[i]->Die();
                plants[i]=nullptr;
                m.cells[i]=empty;
                resetCell(i);
                state.owners[i]=nullptr;
            }
        }
    }
    m.electricDir=state.electricDir;
    for(auto& row:state.rowTargets)row.clear();
    Zombie* z=nullptr;
    while(b.IterateZombies(z)){
        if(!z->mHasHead||z->IsDeadOrDying()||!z->IsOnBoard()||z->mRow<0||z->mRow>=5)continue;
        // Bungee zombies are only hittable while down at lawn level (not high in the sky).
        if(z->mZombieType==ZOMBIE_BUNGEE && z->mAltitude>35.f)continue;
        Rect r=z->GetZombieRect();
        state.rowTargets[z->mRow].push_back({z,double(r.mX-2),double(r.mX+r.mWidth+2)});
    }
    m.step([&](const Packet& p){
        double x=screenX(p.x);
        int r0=std::max(0,int(std::floor(p.y-.85)));
        int r1=std::min(4,int(std::floor(p.y+.35)));
        for(int row=r0;row<=r1;++row){
            if(std::abs(p.y-row-.5)>.32)continue;
            for(const auto& box:state.rowTargets[row]){
                Zombie* v=box.z;
                if(!v->mHasHead||v->IsDeadOrDying())continue;
                if(x>=box.left&&x<=box.right){
                    impact(b,p,*v);
                    v->TakeDamage(peaDamage(p.count),0);
                    return true;
                }
            }
        }
        return false;
    });
    for(int i=0;i<45;i++)if(plants[i] && m.relayHit[i].hit)
        impactPlant(b,i,m.relayHit[i],*plants[i]);
    for(int i=0;i<45;i++)if(plants[i]){
        if(m.cells[i]==source){
            auto* body=b.mApp->ReanimationTryToGet(plants[i]->mBodyReanimID);
            if(!body)continue;
            // Start Scaredy-shroom's native anim_shooting 25 ticks before emission
            // (matching Plant::Fire's mShootingCounter = 25) so the spore pops out
            // right as its mouth opens, accompanied by PARTICLE_PUFFSHROOM_MUZZLE.
            if(m.sourceTimer[i]==25){
                body->PlayReanim("anim_shooting",REANIM_PLAY_ONCE_AND_HOLD,20,35.f);
            }
            if(m.fired[i]&1u){
                if(body->mLoopType!=REANIM_PLAY_ONCE_AND_HOLD)
                    body->PlayReanim("anim_shooting",REANIM_PLAY_ONCE_AND_HOLD,20,35.f);
                if(!particlePoolBusy(b) && b.mApp->mEffectSystem && b.mApp->mEffectSystem->mParticleHolder &&
                   b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize+64 <
                   b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mMaxSize){
                    int muzzleOrder=Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN_MOWER,plants[i]->mRow,1);
                    b.mApp->AddTodParticle(float(plants[i]->mX+56),float(plants[i]->mY+34),
                        muzzleOrder,ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
                }
                if(int(m.clock)-state.lastAudio>=10){
                    b.mApp->PlayFoley(FOLEY_PUFF);state.lastAudio=int(m.clock);
                }
            }else if(body->mLoopType==REANIM_PLAY_ONCE_AND_HOLD && body->mLoopCount){
                body->PlayReanim("anim_idle",REANIM_LOOP,10,12.f);
            }
        }else if(m.cells[i]>=peaRelay&&m.cells[i]<=split){
            for(int j=0;j<=(m.cells[i]==split);j++){
                auto* head=b.mApp->ReanimationTryToGet(j?plants[i]->mHeadReanimID2:plants[i]->mHeadReanimID);
                if(!head)continue;
                if((m.fired[i]&(1u<<j))&&(head->mLoopType!=REANIM_PLAY_ONCE_AND_HOLD || head->mAnimTime>.72f)){
                    head->PlayReanim(j?"anim_splitpea_shooting":"anim_shooting",REANIM_PLAY_ONCE_AND_HOLD,2,j?60:110);
                    if(int(m.clock)-state.lastAudio>=10){
                        b.mApp->PlayFoley(FOLEY_THROW);state.lastAudio=int(m.clock);
                    }
                }
                else if(head->mLoopType==REANIM_PLAY_ONCE_AND_HOLD && head->mLoopCount)
                    head->PlayReanim(j?"anim_splitpea_idle":"anim_head_idle",REANIM_LOOP,3,4.f);
            }
        }
    }
    // Maintain one persistent native PARTICLE_PUFFSHROOM_TRAIL per flying
    // Scaredy-shroom spore (matching Projectile.cpp's attachment lifecycle),
    // tinted icy-blue when negatively charged and smoothly faded out on exit.
    {
        const bool poolOk=b.mApp->mEffectSystem && b.mApp->mEffectSystem->mParticleHolder &&
            b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize+64 <
            b.mApp->mEffectSystem->mParticleHolder->mParticleSystems.mMaxSize;
        for(const auto& p:m.shots){
            if(p.kind!=kindPuff || !p.uid || m.loops.hidden(p))continue;
            float sx=float(screenX(p.x)),sy=float(screenY(p.y)+p.lift);
            if(sx<-12.f||sx>812.f||sy<-12.f||sy>612.f)continue;
            auto it=state.puffTrails.find(p.uid);
            if(it==state.puffTrails.end()){
                if(poolOk && state.puffTrails.size()<28){
                    if(auto* ps=b.mApp->AddTodParticle(sx,sy,RENDER_LAYER_TOP,ParticleEffect::PARTICLE_PUFFSHROOM_TRAIL)){
                        if(p.q<0)ps->OverrideColor(nullptr,Color(110,235,255,255));
                        state.puffTrails.emplace(p.uid,Session::PuffTrail{b.mApp->ParticleGetID(ps),p.q<0,m.clock});
                    }
                }
            }else{
                if(auto* ps=b.mApp->ParticleTryToGet(it->second.id)){
                    ps->SystemMove(sx,sy);
                    bool neg=(p.q<0);
                    if(it->second.negative!=neg){
                        it->second.negative=neg;
                        ps->OverrideColor(nullptr,neg?Color(110,235,255,255):Color::White);
                    }
                    it->second.seenClock=m.clock;
                }
            }
        }
        for(auto it=state.puffTrails.begin();it!=state.puffTrails.end();){
            if(it->second.seenClock!=m.clock){
                if(auto* ps=b.mApp->ParticleTryToGet(it->second.id))ps->CrossFade("FadeOut");
                it=state.puffTrails.erase(it);
            }else ++it;
        }
    }
    if(state.won && ++state.won>=300)b.mLevelComplete=true;
    b.mProgressMeterWidth=PROGRESS_METER_COUNTER*b.mCurrentWave/state.survival.flagWaves();
}
void draw(Board& b,Graphics* g){
    auto& m=state.model;
    Graphics overlay(*g);
    if(state.show){
        state.art.init(b.mApp->mGLInterface);
        for(int i=0;i<45;i++)
            state.art.paint(overlay,m.cells[i],80+80*(i%9),int(screenY(i/9+.5)),m.clock,m.electricDir[i],cellFieldAlpha(i));
    }
    Image* peaImg=Sexy::IMAGE_PROJECTILEPEA;
    Image* snowImg=Sexy::IMAGE_PROJECTILESNOWPEA;
    Image* puffImg=Sexy::IMAGE_PUFFSHROOM_PUFF1;
    if(peaImg && snowImg){
        state.greenSprites.clear();
        state.snowSprites.clear();
        state.puffSprites.clear();
        constexpr int maxPeaSprites=Session::maxPeaSprites;
        int totalSprites=0;
        auto enqueue=[&](double x,double y,double vx,double vy,int q,uint8_t kind,double scale){
            if(totalSprites>=maxPeaSprites)return;
            if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(vx)||!std::isfinite(vy))return;
            int alpha=int(255*edgeAlpha(x,y));
            if(alpha<=0)return;
            if(kind==kindPuff && puffImg){
                // Scaredy-shroom purple spore (tinted icy-blue when negatively charged).
                Color tint=q>0?Color(255,255,255,alpha):Color(110,235,255,alpha);
                state.puffSprites.push_back({float(scale),0.f,float(x),float(y),tint});
            }else if(q>0){
                // Positive charge: upright normal green pea.
                state.greenSprites.push_back({float(scale),0.f,float(x),float(y),Color(255,255,255,alpha)});
            }else{
                // Negative charge: snow pea rotated along velocity so ice spikes trail cleanly.
                double angle=atan2(vy*100,vx*80);
                float u=float(scale*cos(angle)),v=float(scale*sin(angle));
                state.snowSprites.push_back({u,v,float(x),float(y),Color(255,255,255,alpha)});
            }
            ++totalSprites;
        };
        m.loops.draw(m.shots,m.clock,enqueue);
        // Non-loop flying projectiles: +-2.0..3.0 px visual vertical micro-jitter
        // (zero effect on physics or hitboxes) and wild 2..5 px dense uneven stacking
        // within the 3200-sprite batch budget.
        constexpr float cellSize=6.f;
        constexpr int gridW=Session::denseGridW,gridH=Session::denseGridH;
        int nPlaced=0;
        for(auto& gArr:state.denseCellIdx)gArr.fill(-1);
        auto tryDrawPacket=[&](const Packet& p){
            if(totalSprites>=maxPeaSprites)return;
            if(m.loops.hidden(p))return;
            if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.vx)||!std::isfinite(p.vy))return;
            uint32_t jh=Loops::mixHash(p.uid^0x517cc1b7u);
            float jitterY=float(1.9*std::sin(double(m.clock)*.23+double(jh&1023u)*.0613)
                               +.85*std::sin(double(m.clock)*.51+double((jh>>10)&1023u)*.0917));
            float sx=float(screenX(p.x)),sy=float(screenY(p.y)+p.lift)+jitterY;
            float sep=2.f+3.f*float((jh>>20)&255u)/255.f;
            float sep2=sep*sep;
            int cat=(p.kind==kindPuff?2:0)+(p.q<0?1:0);
            int cx=std::clamp(int(std::floor(sx/cellSize))+1,0,gridW-1);
            int cy=std::clamp(int(std::floor(sy/cellSize))+1,0,gridH-1);
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                int nx=cx+dx,ny=cy+dy;
                if(nx<0||nx>=gridW||ny<0||ny>=gridH)continue;
                int16_t idx=state.denseCellIdx[cat][nx+gridW*ny];
                if(idx>=0){
                    float ddx=state.placedBuf[idx].x-sx,ddy=state.placedBuf[idx].y-sy;
                    if(ddx*ddx+ddy*ddy<sep2)return;
                }
            }
            if(nPlaced<maxPeaSprites){
                state.denseCellIdx[cat][cx+gridW*cy]=int16_t(nPlaced);
                state.placedBuf[nPlaced++]={sx,sy};
            }
            double scale=p.count>=32?1.12:1.;
            if(p.kind==kindPuff){
                // Native Scaredy-shroom spore growth animation over its first 30 ticks.
                scale*=std::clamp(.3+.7*(double(p.age)/30.),.3,1.);
            }
            enqueue(sx,sy,p.vx,p.vy,p.q,p.kind,scale);
        };
        for(const auto& p:m.shots)if((p.birth%2u)==0u)tryDrawPacket(p);
        for(const auto& p:m.shots)if((p.birth%2u)!=0u)tryDrawPacket(p);
        TodTriangleGroup batch;
        auto submit=[&](const std::vector<Session::PeaSprite>& list,Image* img){
            if(!img||list.empty())return;
            Rect src(0,0,img->GetCelWidth(),img->GetCelHeight());
            for(const auto& sp:list){
                SexyMatrix3 mat;
                mat.LoadIdentity();
                mat.m00=sp.u;mat.m01=-sp.v;mat.m02=sp.cx+overlay.mTransX;
                mat.m10=sp.v;mat.m11=sp.u;mat.m12=sp.cy+overlay.mTransY;
                batch.AddTriangle(&overlay,img,mat,overlay.mClipRect,sp.color,overlay.mDrawMode,src);
            }
        };
        submit(state.greenSprites,peaImg);
        submit(state.snowSprites,snowImg);
        submit(state.puffSprites,puffImg);
        batch.DrawGroup(&overlay);
    }
    auto& s=state.survival;
    drawFish(g);
    std::string label;
    if(state.won)label=StrFormat("VICTORY!   STAGE %d CLEAR",s.stage());
    else if(s.rest)label=StrFormat("STAGE %d CLEAR    V: FINISH    NEXT IN %d",s.stage(),(s.rest+99)/100);
    else if(editing)label="T: PLAY";
    else if(!s.wave)label=StrFormat("STAGE 1   T: EDIT   %d",(s.next+99)/100);
    else label=StrFormat("STAGE %d   FLAG %d   WAVE %d / %d",s.stage(),s.flag(),s.localWave(),s.flagWaves());
    TodDrawString(g,label,48,598,FONT_DWARVENTODCRAFT12,Color::White,DS_ALIGN_LEFT);
}
}
