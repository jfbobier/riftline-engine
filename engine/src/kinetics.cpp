// SPDX-License-Identifier: MIT
#include "kinetics.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>

namespace kinetics {
namespace j=JPH;
static j::Vec3 vec(V a){return j::Vec3(a.x,a.y,a.z);}
static V vec(j::Vec3 a){return {a.GetX(),a.GetY(),a.GetZ()};}
struct Runtime {
    Runtime(){j::RegisterDefaultAllocator();j::Factory::sInstance=new j::Factory;j::RegisterTypes();}
    ~Runtime(){j::UnregisterTypes();delete j::Factory::sInstance;j::Factory::sInstance=nullptr;}
};
struct Layers final:j::BroadPhaseLayerInterface,j::ObjectVsBroadPhaseLayerFilter,j::ObjectLayerPairFilter{
    j::uint GetNumBroadPhaseLayers()const override{return 2;}
    j::BroadPhaseLayer GetBroadPhaseLayer(j::ObjectLayer n)const override{return j::BroadPhaseLayer(n?1:0);}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(j::BroadPhaseLayer n)const override{return n.GetValue()?"Movers":"Architecture";}
#endif
    bool ShouldCollide(j::ObjectLayer a,j::BroadPhaseLayer b)const override{return a!=0||b.GetValue()!=0;}
    // Ragdoll members overlap at joint seams. Collide against architecture
    // and flying fragments, never the neighbouring limb of the same rig.
    bool ShouldCollide(j::ObjectLayer a,j::ObjectLayer b)const override{return (a||b)&&!(a==1&&b==1);}
};
struct Rigid {
    j::BodyID id;V pivot;
};
struct Puppet {
    int id=0;
    float life=0;
    bool bot=false;
    Rigid limb[10];
    vector<j::Ref<j::Constraint>> joints;
};
struct Fragment {j::BodyID id;V size;int kind;float life;};
struct Scene final:World {
    Layers filter;
    j::TempAllocatorImpl temp{6*1024*1024};
    j::JobSystemSingleThreaded jobs{j::cMaxPhysicsJobs};
    j::PhysicsSystem physics;
    j::BodyInterface &bodies;
    vector<j::BodyID> walls;
    struct Prop {int key; j::BodyID body;float kg;bool driven;};
    vector<Prop> props;
    vector<Puppet> actors;
    vector<Fragment> debris;
    Rng random;
    int next=1;
    float clock=0;
    Scene(const vector<Solid>& shapes,bool low):bodies(physics.GetBodyInterface()){
        physics.Init(2048,0,4096,2048,filter,filter,filter);
        physics.SetGravity(j::Vec3(0,low?-3.75f:-9.81f,0));
        for(auto &w:shapes)walls.push_back(box(w.center,w.size,j::Quat::sIdentity(),0,{}));
        physics.OptimizeBroadPhase();
    }
    j::BodyID box(V center,V size,j::Quat rotation,int layer,V velocity,float mass=0,bool driven=false){
        V half={max(.013f,size.x*.5f),max(.013f,size.y*.5f),max(.013f,size.z*.5f)};
        j::BodyCreationSettings cfg(new j::BoxShape(vec(half),min({.023f,half.x*.65f,half.y*.65f,half.z*.65f})),
            vec(center),rotation,layer?j::EMotionType::Dynamic:j::EMotionType::Static,j::ObjectLayer(layer));
        if(driven)cfg.mMotionType=j::EMotionType::Kinematic;
        else if(mass>0){
            cfg.mOverrideMassProperties=j::EOverrideMassProperties::CalculateInertia;
            cfg.mMassPropertiesOverride.mMass=mass;
            cfg.mMotionQuality=j::EMotionQuality::LinearCast;
        }
        cfg.mLinearVelocity=vec(velocity);
        cfg.mFriction=layer==1?.68f:.53f;cfg.mRestitution=layer==2?.47f:.034f;
        cfg.mAngularDamping=.43f;
        if(layer==2){cfg.mAngularVelocity=vec(random.jitter()*8);cfg.mMotionQuality=j::EMotionQuality::LinearCast;}
        j::BodyID id=bodies.CreateAndAddBody(cfg,layer?j::EActivation::Activate:j::EActivation::DontActivate);
        if(id.IsInvalid())throw std::runtime_error("Rigid body limit");
        return id;
    }
    void remove(j::BodyID id){bodies.RemoveBody(id);bodies.DestroyBody(id);}
    void release(Puppet& a){
        for(auto& link:a.joints)physics.RemoveConstraint(link);
        a.joints.clear();
        for(auto& bone:a.limb)remove(bone.id);
    }
    ~Scene(){
        for(auto& a:actors)release(a);
        for(auto& b:debris)remove(b.id);
        for(auto& p:props)remove(p.body);
        for(auto id:walls)remove(id);
    }
    void gravity(V acceleration)override{
        physics.SetGravity(vec(acceleration));
        for(auto& p:props)if(!p.driven)bodies.ActivateBody(p.body);
        for(auto& b:debris)bodies.ActivateBody(b.id);
        for(auto& a:actors)for(auto& b:a.limb)bodies.ActivateBody(b.id);
    }
    int prop(V centre,V size,float kg,bool driven)override{
        if(props.size()>=96||!(kg>0)||size.x<=0||size.y<=0||size.z<=0)
            throw std::invalid_argument("Invalid rigid prop or limit exceeded");
        int key=next++;
        props.push_back({key,box(centre,size,j::Quat::sIdentity(),3,{},kg,driven),kg,driven});
        return key;
    }
    bool pose(int key,PropPose& out)const override{
        for(auto& p:props)if(p.key==key){
            out={frame(p.body),vec(bodies.GetLinearVelocity(p.body))};return true;
        }
        return false;
    }
    void drive(int key,V at,float dt)override{
        if(!(dt>0))return;
        for(auto& p:props)if(p.key==key&&p.driven)
            bodies.MoveKinematic(p.body,vec(at),j::Quat::sIdentity(),dt);
    }
    void kick(int key,V point,V dv)override{
        if(length(dv)>19)dv=norm(dv)*19;
        for(auto& p:props)if(p.key==key&&!p.driven)
            bodies.AddImpulse(p.body,vec(dv*p.kg),vec(point));
    }
    void retire(int key)override{
        std::erase_if(props,[&](const Prop& p){
            if(p.key!=key)return false;
            remove(p.body);return true;
        });
    }
    int fall(Frame base,V velocity,bool bot,Strike hit)override{
        if(actors.size()>=4){release(actors.front());actors.erase(actors.begin());}
        auto &a=actors.emplace_back();a.id=next++;a.bot=bot;a.life=2.4f;
        auto q=j::Quat::sRotation(j::Vec3::sAxisY(),atan2f(base.z.x,base.z.z));
        // Pivots are in the bind space of the two authored rigs. Joint
        // offsets then deform the same skin palette as a live actor.
        auto add=[&](int i,int parent,V center,V size,V joint,float swing){
            V impulse=velocity*(.27f+sat(center.y*.48f))+random.jitter()*.26f;
            a.limb[i]={box(base.pt(center),size,q,1,impulse),center};
            if(parent<0)return;
            j::SwingTwistConstraintSettings c;
            c.mPosition1=c.mPosition2=vec(base.pt(joint));
            c.mTwistAxis1=c.mTwistAxis2=j::Vec3::sAxisY();
            c.mPlaneAxis1=c.mPlaneAxis2=vec(base.z);
            c.mNormalHalfConeAngle=swing;c.mPlaneHalfConeAngle=swing*.76f;
            c.mTwistMinAngle=-swing*.68f;c.mTwistMaxAngle=swing*.68f;
            c.mMaxFrictionTorque=bot?3.f:1.3f;
            auto* link=bodies.CreateConstraint(&c,a.limb[parent].id,a.limb[i].id);
            a.joints.emplace_back(link);physics.AddConstraint(link);
        };
        float h=bot?1.035f:.936f;
        add(0,-1,{0,h+.046f,0},{.33f,.235f,.238f},{},0);
        add(1,0,{0,bot?1.44f:1.345f,0},{bot?.478f:.366f,.54f,.288f},{0,h+.156f,0},.48f);
        for(int k=0;k<2;k++){
            float side=k?1.f:-1.f;
            int i=2+k*2;
            V shoulder=bot?V{side*.317f,1.567f,0}:V{side*.184f,1.484f,-.084f};
            V elbow=bot?V{side*.409f,1.27f,0}:k?V{.323f,1.255f,.093f}:V{-.268f,1.199f,.02f};
            V wrist=bot?V{side*.502f,1.002f,.027f}:V{side*.16f,1.35f,.15f};
            add(i,1,(shoulder+elbow)*.5f,{.133f,.265f,.135f},shoulder,1.21f);
            add(i+1,i,(elbow+wrist)*.5f,bot?V{.149f,.301f,.194f}:V{.169f,.18f,.164f},elbow,1.07f);
            V hip={side*(bot?.15f:.084f),h,0},knee={side*(bot?.219f:.135f),bot?.598f:.5f,.028f};
            add(i+4,0,(hip+knee)*.5f,{.166f,.396f,.186f},hip,.91f);
            add(i+5,i+4,{side*(bot?.253f:.158f),knee.y*.5f,0},{.144f,knee.y-.031f,.181f},knee,1.01f);
        }
        bodies.SetAngularVelocity(a.limb[1].id,vec(cross(Y,velocity)*.71f));
        if(length(hit.delta)>.001f){
            float best=1e9f;int index=0;
            for(int i=0;i<10;++i){
                float d=length(base.pt(a.limb[i].pivot)-hit.point);
                if(d<best){index=i;best=d;}
            }
            auto part=a.limb[index].id;
            bodies.AddImpulse(part,vec(hit.delta*(bot?8.f:5.f)),vec(hit.point));
        }
        return a.id;
    }
    Frame frame(j::BodyID id)const{
        j::RVec3 p;j::Quat q;bodies.GetPositionAndRotation(id,p,q);
        return {vec(p),vec(q*j::Vec3::sAxisX()),vec(q*j::Vec3::sAxisY()),vec(q*j::Vec3::sAxisZ())};
    }
    bool read(int id,BodyPose& out)const override{
        static constexpr int tr[]={0,1,1,2,3,3,4,5,5,6,7,7,8,9,9,1};
        static constexpr int an[]={1,0,2,3,4,5,6,7,7,8,9,9};
        for(auto& a:actors)if(id==a.id){
            Frame basis[10];
            for(int i=0;i<10;i++){auto &part=a.limb[i];basis[i]=frame(part.id).at(-part.pivot);}
            for(int i=0;i<(a.bot?12:16);i++)out.bones[i]=basis[a.bot?an[i]:tr[i]];
            return true;
        }
        return false;
    }
    void burst(V at,V velocity,int count,int kind)override{
        for(int i=0;i<count;i++){
            if(debris.size()>=64){remove(debris.front().id);debris.erase(debris.begin());}
            V size=kind==0?V{.029f,.014f,.014f}:V{random.range(.039f,.23f),random.range(.038f,.119f),random.range(.045f,.18f)};
            V dir=random.jitter();
            V pos=kind==0?at:at+dir*.21f;
            j::BodyID id=box(pos,size,j::Quat::sIdentity(),2,velocity+dir*(kind==0?.32f:2.26f));
            debris.push_back({id,size,kind,random.range(1.42f,3.05f)});
        }
    }
    int count()const override{return int(actors.size()*10+debris.size()+props.size());}
    void pieces(vector<Debris>& out)const override{
        for(auto &d:debris)out.push_back({frame(d.id),d.size*sat(d.life*4),d.kind});
    }
    void step(float dt)override{
        if(!count()){clock=0;return;}
        constexpr float fixed=1.f/90;
        clock+=min(dt,.1f);
        while(clock+1.e-7f>=fixed){
            // Brief active recovery. Torso tries to stay upright until the
            // muscles lose strength. Apply a bounded angular velocity change.
            for(auto& a:actors)if(a.life>2.07f){
                auto chest=a.limb[1].id;
                V omega=vec(bodies.GetAngularVelocity(chest));
                V righting=cross(frame(chest).y,Y);
                float damping=sat((a.life-2.07f)*3.f);
                bodies.SetAngularVelocity(chest,vec(omega+(righting*52.f-omega*6.f)*(fixed*damping)));
            }
            auto error=physics.Update(fixed,1,&temp,&jobs);
            if(error!=j::EPhysicsUpdateError::None)throw std::runtime_error("Jolt contact budget exceeded");
            clock-=fixed;
        }
        for(auto &b:debris)if((b.life-=dt)<=0)remove(b.id);
        std::erase_if(debris,[](auto& d){return d.life<=0;});
        for(auto &a:actors)if((a.life-=dt)<=0)release(a);
        std::erase_if(actors,[](auto& a){return a.life<=0;});
    }
};
std::shared_ptr<World> makeWorld(const vector<Solid>& shapes,bool low){
    static Runtime init;
    return std::make_shared<Scene>(shapes,low);
}
}
