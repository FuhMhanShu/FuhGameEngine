#include <fuhgame/core/version.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/editor/physics_debug.hpp>
#include <fuhgame/physics/world.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhgame/project/level_scene.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include <iostream>
#include <string_view>

int main() {
    const auto versions = fuhgame::buildInfo();
    std::cout << "FuhGameEngine " << versions.engineVersion
              << ", FuhGlGraphics " << versions.graphicsVersion << '\n';
    // Link and execute the default physics backend using only the installed SDK.
    if (fuhgame::physics::World::backendAvailable()) {
        auto physics = fuhgame::physics::World::create();
        if (!physics) return 1;
        auto body = physics->add({});
        if (!body || !physics->step(1.f/60.f)) return 1;
        auto state = physics->state(*body);
        if (!state || state->pose.position.y >= 0.f) return 1;
        if (!physics->remove(*body) || physics->state(*body)) return 1;
        // A connection is also fully usable via the installed SDK.
        fuhgame::physics::RigidBodyDescription anchorDescription;
        anchorDescription.motion = fuhgame::physics::MotionType::Static;
        anchorDescription.pose.position = {0, 3, 0};
        const auto anchor = physics->add(anchorDescription);
        fuhgame::physics::RigidBodyDescription armDescription;
        armDescription.pose.position = {1, 3, 0};
        const auto arm = physics->add(armDescription);
        if (!anchor || !arm) return 1;
        fuhgame::physics::JointDescription connection;
        connection.type = fuhgame::physics::JointType::Hinge;
        connection.a = *anchor; connection.b = *arm;
        connection.worldFrame.position = {0, 3, 0};
        connection.hingeLimits = fuhgame::physics::HingeLimits{-.8f,.8f};
        connection.motor = fuhgame::physics::HingeMotor{1.f,100.f};
        const auto joint = physics->addJoint(connection);
        if (!joint || !physics->step(1.f/60.f) || !physics->jointState(*joint) || !physics->jointState(*joint)->motor
            || !physics->setHingeMotor(*joint, std::nullopt) || physics->jointState(*joint)->motor
            || !physics->removeJoint(*joint) || physics->jointState(*joint)) return 1;
        connection.type = fuhgame::physics::JointType::Slider;
        connection.hingeLimits.reset(); connection.motor.reset();
        connection.sliderLimits = fuhgame::physics::SliderLimits{0.f,2.f};
        connection.sliderMotor = fuhgame::physics::SliderMotor{1.f,100.f};
        const auto slider = physics->addJoint(connection);
        if (!slider || !physics->step(1.f/60.f) || !physics->jointState(*slider)->sliderMotor
            || !physics->setSliderMotor(*slider,std::nullopt) || physics->jointState(*slider)->sliderMotor
            || !physics->removeJoint(*slider) || physics->jointState(*slider)) return 1;
        connection.type = fuhgame::physics::JointType::Ball;
        connection.sliderLimits.reset(); connection.sliderMotor.reset();
        const auto ballJoint = physics->addJoint(connection);
        if (!ballJoint || !physics->step(1.f/60.f) || !physics->jointState(*ballJoint)->ballPivots
            || !physics->removeJoint(*ballJoint)) return 1;
        connection.type = fuhgame::physics::JointType::Spring;
        connection.spring = fuhgame::physics::SpringSettings{50.f,8.f,.25f};
        const auto spring = physics->addJoint(connection);
        if (!spring || !physics->step(1.f/60.f) || !physics->jointState(*spring)->spring
            || !physics->removeJoint(*spring)) return 1;
        connection.type=fuhgame::physics::JointType::Fixed; connection.spring.reset();
        connection.breakLimits=fuhgame::physics::JointBreakLimits{1.f,{}};
        const auto weak=physics->addJoint(connection);
        if (!weak || !physics->applyForce(*arm,{50,0,0}) || !physics->step(1.f/60.f)
            || physics->jointState(*weak) || physics->jointBreakEvents().size()!=1
            || !physics->jointBreakEvents()[0].forceExceeded
            || !physics->remove(*anchor) || !physics->remove(*arm)) return 1;
        // The installed SDK also owns complex collider input; no Bullet
        // headers or third-party collision library are needed from the game.
        fuhgame::physics::HeightfieldDescription field;
        field.width = field.depth = 2;
        field.sizeX = field.sizeZ = 4;
        field.heights = {1,1,1,1};
        const auto terrain = physics->addHeightfield(field);
        const auto hit = physics->raycast({0,5,0},{0,-5,0},fuhgame::physics::terrainLayer);
        if (!terrain || !hit || hit->body != *terrain) return 1;
        fuhgame::physics::RigidBodyDescription probe;
        probe.collider = fuhgame::physics::ColliderType::Sphere;
        probe.radius = .5f;
        probe.pose.position = {0, 3, 0};
        const auto swept = physics->sweep(probe, {0,0,0});
        probe.pose.position = {0, 1, 0};
        if (!swept || swept->body != *terrain || physics->overlap(probe).empty() ||
            !physics->remove(*terrain)) return 1;
        // CCD is available through the installed engine headers alone.
        fuhgame::physics::RigidBodyDescription wall;
        wall.motion = fuhgame::physics::MotionType::Static;
        wall.halfExtents = {.02f,2,2};
        const auto wallId = physics->add(wall);
        fuhgame::physics::RigidBodyDescription fast;
        fast.collider = fuhgame::physics::ColliderType::Sphere;
        fast.radius = .2f;
        fast.continuousCollision = true;
        fast.pose.position = {-3,0,0};
        const auto fastId = physics->add(fast);
        if (!wallId || !fastId || !physics->setVelocity(*fastId,{360,0,0},{}) ||
            !physics->step(1.f/60.f) || physics->state(*fastId)->pose.position.x >= 0.f) return 1;
    }
    fuhgame::project::LevelCollider collider;
    fuhgame::project::LevelCollider parsedCollider;
    std::string colliderError;
    collider.shape="capsule";collider.size={.75,2,.75};collider.offset={0,.25,0};
    if(!fuhgame::project::parseLevelCollider(fuhgame::project::levelColliderJson(collider),parsedCollider,colliderError) ||
       parsedCollider.shape!="capsule" || parsedCollider.offset[1]!=.25) return 1;
    // A real gameplay component uses the correct backend through the SDK,
    // including the explicit no-Bullet build, without any renderer context.
    fuhglgraphics::procedural::GeneratedWorld ground;
    ground.gridW = ground.gridH = 2;
    ground.sizeX = ground.sizeZ = 10.f;
    ground.heightmap = {0, 0, 0, 0};
    ground.heightScale = 1.f;
    fuhgame::physics::CollisionWorld collision(ground);
    fuhgame::runtime::PlayObjects objects;
    fuhgame::project::PlacedGameObject crate;
    crate.placement = "crate";
    crate.origin = {0, 2, 0};
    crate.body = fuhgame::project::GameBody{};
    std::string physicsError;
    if (!objects.build({crate}, collision, physicsError) ||
        objects.bodies().usingBullet() != fuhgame::physics::World::backendAvailable() ||
        !objects.bodies().settings(0).continuousCollision) return 1;
    if (!objects.step(collision, 1.f/60.f, {4, 0, 4}, {}, {}, 1) ||
        objects.placementOffset("crate").y >= 0.f) return 1;
    fuhgame::physics::CharacterController controller;
    fuhgame::physics::CharacterState character;
    if (!controller.spawn(collision, -3, 0, character) ||
        !objects.alignPlayer(collision, controller, character) ||
        !objects.movePlayer(collision, controller, character, {1,0}, false, 1.f/60.f) ||
        character.feet.x <= -3.f || !character.grounded) return 1;
    // Exercise the new headless API through the installed CMake package.
    fuhgame::project::Manifest project;
    project.projectId = "package-consumer";
    project.name = "Package consumer";
    project.engineVersion = versions.engineVersion;
    std::string json, error;
    fuhgame::project::Manifest loaded;
    if (!fuhgame::project::encodeManifest(project, json, error) ||
        !fuhgame::project::decodeManifest(json, loaded, error) ||
        loaded.projectId != project.projectId) {
        std::cerr << "Project manifest package check failed: " << error << '\n';
        return 1;
    }
    // Prove that the installed headers and library materialize a native component.
    struct Marker {};
    fuhgame::project::ComponentSchemas schemas;
    if (!schemas.add({"marker", 1, {}},
        [](fuhgame::entity::Registry& registry, fuhgame::entity::Entity entity,
           const fuhglgraphics::io::Json&, std::string&) {
            return registry.emplace<Marker>(entity) != nullptr;
        }, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    fuhglgraphics::io::Json fields;
    if (!fuhglgraphics::io::parseJson("{}", fields)) return 1;
    fuhgame::project::Prefab prefab, reopened;
    prefab.id = "consumer-prefab";
    prefab.entities = {{"root", "", {{"marker", 1, fields}}}};
    fuhgame::entity::Registry registry;
    fuhgame::project::PrefabInstance instance;
    if (!fuhgame::project::encodePrefab(prefab, schemas, loaded, json, error) ||
        !fuhgame::project::decodePrefab(json, schemas, loaded, reopened, error) ||
        !fuhgame::project::instantiatePrefab(reopened, nullptr, schemas, loaded, registry, instance, error) ||
        !registry.get<Marker>(instance.at("root"))) {
        std::cerr << "Prefab package check failed: " << error << '\n';
        return 1;
    }
    // The installed SDK materializes the same validated data in the graphics scene.
    fuhglgraphics::scene::Node root("scene-root");
    fuhgame::entity::SceneBindings bindings(registry);
    fuhglgraphics::assets::AssetDatabase database;
    fuhgame::project::SceneComponentFactories sceneFactories;
    if (!fuhgame::project::registerSceneTransform(schemas, sceneFactories, error)) return 1;
    reopened.entities.front().components.push_back({"scene.transform", 1, fields});
    if (!fuhgame::project::instantiateScenePrefab(reopened, nullptr, schemas, loaded, ".",
        database, sceneFactories, bindings, root, instance, error) ||
        root.childCount() != 1 || !registry.get<Marker>(instance.at("root")) ||
        registry.get<fuhgame::entity::SceneBinding>(instance.at("root"))->node() != root.children().front().get()) {
        std::cerr << "Scene prefab package check failed: " << error << '\n';
        return 1;
    }
    fuhgame::project::LevelContactMaterial contact{.625,.25}, parsedContact;
    std::string contactError;
    if (!fuhgame::project::parseLevelContactMaterial(fuhgame::project::levelContactMaterialJson(contact),parsedContact,contactError) ||
        parsedContact.friction!=.625 || parsedContact.bounce!=.25 ||
        fuhgame::project::builtinContactMaterials().count("ice")!=1) return 1;

    // An empty authored level is valid without a seed or registered generator.
    fuhgame::project::LevelDocument level, loadedLevel;
    level.id = "package-level";
    fuhgame::project::LevelGenerators generators;
    fuhgame::project::LevelInstance levelInstance;
    if (!fuhgame::project::encodeLevel(level, loaded, json, error) ||
        !fuhgame::project::decodeLevel(json, loaded, loadedLevel, error) ||
        !fuhgame::project::instantiateLevel(loadedLevel, loaded, generators, schemas, ".",
            database, sceneFactories, bindings, root, levelInstance, error) ||
        !registry.alive(levelInstance.root) || root.childCount() != 2 ||
        !registry.destroy(levelInstance.root) || !bindings.synchronize() || root.childCount() != 1) {
        std::cerr << "Level package check failed: " << error << '\n';
        return 1;
    }
    const fuhgame::project::LevelBodyProperties properties{3.125,.25,.75,false};
    fuhgame::project::LevelBodyProperties parsedProperties;
    if (!fuhgame::project::parseLevelBodyProperties(fuhgame::project::levelBodyPropertiesJson(properties),parsedProperties,error) ||
        parsedProperties.mass!=3.125 || parsedProperties.friction!=.75 || parsedProperties.continuousCollision) return 1;
    // Public level geometry codec is also available without Bullet.
    fuhgame::project::LevelJoint geometry, parsedGeometry;
    geometry.id="adjustable"; geometry.a="post"; geometry.b="arm";
    geometry.kind="hinge"; geometry.axis="x";
    geometry.limitDegrees=72.125;
    geometry.pivotOffset=std::array<double,3>{.125,-.375,.5};
    geometry.servo=fuhgame::project::LevelServo{20,90,100,{}};
    if (!fuhgame::project::parseLevelJoint(fuhgame::project::levelJointJson(geometry),parsedGeometry,error) ||
        parsedGeometry.axis!="x" || parsedGeometry.pivotOffset!=geometry.pivotOffset ||
        parsedGeometry.limitDegrees!=geometry.limitDegrees || !parsedGeometry.servo ||
        parsedGeometry.servo->target!=20) return 1;
    // The installed SDK exposes the same GL-free diagnostic contract.
    fuhgame::editor::Session session;
    const auto diagnostics=fuhgame::editor::capturePhysicsDebug(session);
    fuhgame::editor::PhysicsDebugRay ray;
    if(diagnostics.running||diagnostics.backend!="authored"||diagnostics.contactsAvailable||
        fuhgame::editor::tracePhysicsDebugRay(session,{0,1,0},{0,0,0},1,ray,error)) return 1;
    return std::string_view(versions.engineVersion) == EXPECTED_ENGINE_VERSION
        && !std::string_view(versions.graphicsVersion).empty() ? 0 : 1;
}
