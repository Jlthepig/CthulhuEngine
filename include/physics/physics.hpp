#pragma once

#include <cstdint>
#include <optional>

#include <glm.hpp>
#include <gtc/quaternion.hpp>

namespace JPH
{
class PhysicsSystem;
class TempAllocatorImpl;
class JobSystemThreadPool;
class BroadPhaseLayerInterface;
class ObjectVsBroadPhaseLayerFilter;
class ObjectLayerPairFilter;
class ContactListener;
class Factory;
} // namespace JPH

namespace Cthulhu::Physics
{
struct BodyTransform
{
    glm::vec3 position = glm::vec3(0.0f);
    glm::quat rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
};

struct RaycastHitInfo
{
    bool didHit = false;
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 normal = glm::vec3(0.0f);
    float distance{};
    uint32_t bodyId{};
};

struct PhysicsConfig
{
    int tempAllocatorSizeMB{10};
    int threadCount{1};
    int maxBodies{1024};
    int maxBodyPairs{1024};
    int maxContactConstraints{1024};
    float fixedDeltaTime{1.0f / 60.0f};
    int collisionSteps{1};
    int maxStepsPerUpdate{16};
    float maxDeltaTime{0.25f};
    float groundWidth{100.0f};
    float groundHeight{0.5f};
    float groundDepth{100.0f};
    float groundFriction{0.8f};
};

class PhysicsWorld
{
  public:
    PhysicsWorld() = default;
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld &) = delete;
    PhysicsWorld &operator=(const PhysicsWorld &) = delete;
    PhysicsWorld(PhysicsWorld &&) = delete;
    PhysicsWorld &operator=(PhysicsWorld &&) = delete;

    bool init(const PhysicsConfig &config);
    void step(float deltaTime);
    void resetAccumulator() noexcept;
    void (*onFixedUpdate)(void *context, float fixedDt) = nullptr;
    void *onFixedUpdateContext = nullptr;
    float getInterpolationAlpha();
    void shutdown();

    std::optional<uint32_t> addStaticBox(glm::vec3 position, glm::quat rotation, glm::vec3 halfExtent);
    std::optional<uint32_t> addDynamicBox(glm::vec3 position, glm::quat rotation, glm::vec3 halfextent, float mass);
    void removeBody(uint32_t bodyId);
    uint32_t getBodyCount() const;
    BodyTransform getBodyTransform(uint32_t bodyId);
    void setStaticBodyTransform(uint32_t bodyId, const BodyTransform &transform);

    RaycastHitInfo raycast(const glm::vec3 &origin, const glm::vec3 &direction, float maxDistance);

    JPH::PhysicsSystem *getPhysicsSystem() const
    {
        return physicsSystem;
    }

    JPH::TempAllocatorImpl *getTempAllocator() const
    {
        return tempAllocator;
    }

    const PhysicsConfig &getConfig() const
    {
        return config;
    }

    float fixedDeltaTime() const
    {
        return config.fixedDeltaTime;
    }

  private:
    PhysicsConfig config;
    double physicsAccumulator{};
    JPH::Factory *factory = nullptr;

    // Jolt State
    JPH::TempAllocatorImpl *tempAllocator = nullptr;
    JPH::JobSystemThreadPool *jobSystem = nullptr;
    JPH::PhysicsSystem *physicsSystem = nullptr;

    // Layer interfaces (Concrete classes, not abstract!)
    JPH::BroadPhaseLayerInterface *bpLayerInterface = nullptr;
    JPH::ObjectVsBroadPhaseLayerFilter *objVsBpFilter = nullptr;
    JPH::ObjectLayerPairFilter *objLayerPairFilter = nullptr;
    JPH::ContactListener *contactListener = nullptr;
};
} // namespace Cthulhu::Physics
