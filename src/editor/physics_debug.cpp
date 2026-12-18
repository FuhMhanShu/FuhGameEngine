#include <fuhgame/editor/physics_debug.hpp>
#include <fuhgame/editor/session.hpp>
#include <cmath>

namespace fuhgame::editor {
using namespace fuhgl::math;
using namespace fuhgame::physics;
using runtime::PlayObjects;

PhysicsDebugSnapshot capturePhysicsDebug(const Session& session) {
    PhysicsDebugSnapshot snapshot;
    const auto& play=session.play();
    const auto* objects=play.objects();
    snapshot.running=play.running();
    snapshot.tick=play.ticks();
    const auto add=[&](DebugCollider collider) {
        ++snapshot.colliderCount;
        if(snapshot.colliders.size()<snapshot.colliderLimit)
            snapshot.colliders.push_back(std::move(collider));
    };
    const auto fromObject=[&](const project::PlacedGameObject& object) {
        const auto settings=PlayObjects::bodySettings(object);
        return DebugCollider{object.placement,object.entity,settings.shape,
            PlayObjects::bodyCenter(object),settings.halfExtents,PlayObjects::bodyOrientation(object),object.body->stationary,false,false,
            object.body->stationary?0.f:settings.mass*DynamicBodies::gravity};
    };
    if (!objects) {
        for(const auto& object:session.gameObjects()) if(object.body) add(fromObject(object));
        return snapshot;
    }
    const auto& bodies=objects->bodies();
    const bool native=bodies.usingBullet();
    snapshot.backend=native?"bullet":"lightweight";
    // Show the player envelope even when the camera hides the visual mesh.
    const auto& character=play.characterSettings();
    add({"","",native?BodyShape::Capsule:BodyShape::Box,
        play.playerFeet()+Vec3{0,character.height*.5f,0},
        {character.radius,character.height*.5f,character.radius},{},false,!native,true,0.f});
    for(std::size_t i=0;i<bodies.count();++i) {
        const auto& state=bodies.state(i);
        if(state.lost) continue;
        auto collider=fromObject(objects->objects()[objects->bodyObject(i)]);
        collider.center=state.center; collider.orientation=state.orientation;
        const auto& settings=bodies.settings(i);
        collider.halfExtents=settings.halfExtents;
        collider.shape=settings.shape;
        if(!native && (settings.shape==BodyShape::Capsule || settings.shape==BodyShape::Cylinder)) {
            collider.shape=BodyShape::Box; collider.approximate=true;
        }
        add(std::move(collider));
    }
    for(const auto index:objects->stationaryObjects()) add(fromObject(objects->objects()[index]));
    snapshot.contactSeconds=bodies.debugContactSeconds();
    snapshot.contactsAvailable=native && snapshot.contactSeconds>0.f;
    snapshot.contactCount=bodies.debugContactCount();
    if(snapshot.contactsAvailable) {
        const auto name=[&](BodyHandle handle) {
            const auto body=bodies.bodyIndex(handle);
            return body?objects->objects()[objects->bodyObject(*body)].placement:std::string{};
        };
        for(const auto& contact:bodies.debugContacts()) {
            snapshot.contacts.push_back({name(contact.a),name(contact.b),contact.pointOnB,
                contact.normalOnB,contact.normalImpulse,contact.normalImpulse/snapshot.contactSeconds});
        }
    }
    return snapshot;
}

bool tracePhysicsDebugRay(const Session& session, Vec3 start, Vec3 end, LayerMask mask,
                          PhysicsDebugRay& output, std::string& error) {
    const auto valid=[](Vec3 v) {
        return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&
            std::abs(v.x)<=1e6f&&std::abs(v.y)<=1e6f&&std::abs(v.z)<=1e6f;
    };
    if(!valid(start)||!valid(end)||lengthSq(end-start)<1e-12f||mask==0||
        (mask&~(terrainLayer|staticLayer|dynamicLayer|characterLayer))) {
        error="Ray needs different finite XYZ endpoints within +/-1000000 m and a layer mask from 1 to 15";
        return false;
    }
    const auto& play=session.play();
    const auto* objects=play.objects();
    const auto* collision=play.collision();
    if(!objects||!collision) { error="Start the game before tracing a physics ray";return false; }
    PhysicsDebugRay candidate;
    candidate.start=start;candidate.end=end;candidate.mask=mask;
    candidate.backend=objects->bodies().usingBullet()?"bullet":"lightweight";
    candidate.tick=play.ticks();
    if(const auto hit=objects->bodies().debugRaycast(*collision,start,end,mask)) {
        candidate.hit=hit->hit;
        if(hit->bodyIndex) {
            const auto& object=objects->objects()[objects->bodyObject(*hit->bodyIndex)];
            candidate.placement=object.placement;candidate.entity=object.entity;
        }
    }
    output=std::move(candidate);return true;
}
} // namespace fuhgame::editor
