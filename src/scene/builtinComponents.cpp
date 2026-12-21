#include "builtinComponents.hpp"

#include <limits>

#include "componentRegistry.hpp"
#include "components.hpp"

namespace Cthulhu::Scene
{

namespace
{

constexpr float unbounded = std::numeric_limits<float>::max();

ComponentDescriptor describeTransform()
{
    auto d = makeComponentDescriptor<TransformComponent>("Transform");
    d.core = true;

    d.fields.push_back(
        makeField<TransformComponent, &TransformComponent::position>("position", FieldType::Vec3, 0.0f, 0.0f, 0.1f));

    auto rotation = makeField<TransformComponent, &TransformComponent::rotation>("rotation", FieldType::Vec3);
    rotation.hint = FieldHint::Degrees;
    d.fields.push_back(std::move(rotation));

    d.fields.push_back(
        makeField<TransformComponent, &TransformComponent::scale>("scale", FieldType::Vec3, 0.0f, 0.0f, 0.1f));

    auto shear = makeField<TransformComponent, &TransformComponent::shear>("shear", FieldType::Vec3, 0.0f, 0.0f, 0.1f);
    shear.hint = FieldHint::Hidden;
    d.fields.push_back(std::move(shear));

    return d;
}

ComponentDescriptor describeMesh()
{
    auto d = makeComponentDescriptor<MeshComponent>("Mesh");

    auto model = makeField<MeshComponent, &MeshComponent::modelPath>("modelPath", FieldType::AssetRef);
    model.assetType = Assets::AssetType::Model;
    d.fields.push_back(std::move(model));

    auto material = makeField<MeshComponent, &MeshComponent::materialPath>("materialPath", FieldType::AssetRef);
    material.assetType = Assets::AssetType::Material;
    material.displayName = "Material Override";
    d.fields.push_back(std::move(material));

    return d;
}

ComponentDescriptor describePhysics()
{
    auto d = makeComponentDescriptor<PhysicsComponent>("Physics");

    auto type = makeField(
        "type",
        FieldType::Enum,
        [](flecs::entity e) -> FieldValue { return static_cast<int>(e.get<PhysicsComponent>().type); },
        [](flecs::entity e, const FieldValue &v) {
            auto c = e.get<PhysicsComponent>();
            c.type = static_cast<PhysicsBodyType>(std::get<int>(v));
            e.set(c);
        });
    type.enumNames = {"Static", "Dynamic"}; // HAS TO match PhysicsBodyType order >> IMPORTANT
    d.fields.push_back(std::move(type));

    d.fields.push_back(
        makeField<PhysicsComponent, &PhysicsComponent::halfExtent>("halfExtent", FieldType::Vec3, 0.0f, 0.0f, 0.05f));

    d.fields.push_back(
        makeField<PhysicsComponent, &PhysicsComponent::mass>("mass", FieldType::Float, 0.001f, unbounded, 0.1f));

    return d;
}

ComponentDescriptor describeWeapon()
{
    auto d = makeComponentDescriptor<WeaponComponent>("Weapon");

    auto definition = makeField<WeaponComponent, &WeaponComponent::definitionPath>("definitionPath", FieldType::AssetRef);
    definition.assetType = Assets::AssetType::Weapon;
    d.fields.push_back(std::move(definition));

    return d;
}

ComponentDescriptor describeAudioSource()
{
    auto d = makeComponentDescriptor<AudioSourceComponent>("AudioSource");

    auto file = makeField<AudioSourceComponent, &AudioSourceComponent::filePath>("filePath", FieldType::AssetRef);
    file.assetType = Assets::AssetType::Audio;
    d.fields.push_back(std::move(file));

    d.fields.push_back(makeField<AudioSourceComponent, &AudioSourceComponent::volume>("volume",
                                                                                      FieldType::Float,
                                                                                      0.0f,
                                                                                      unbounded,
                                                                                      0.05f));

    d.fields.push_back(makeField<AudioSourceComponent, &AudioSourceComponent::loop>("loop", FieldType::Bool));

    return d;
}

ComponentDescriptor describeCharacterController()
{
    auto d = makeComponentDescriptor<CharacterControllerComponent>("CharacterController");

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::moveSpeed>("moveSpeed",
                                                                                          FieldType::Float,
                                                                                          0.0f,
                                                                                          unbounded,
                                                                                          0.1f));

    d.fields.push_back(makeField<CharacterControllerComponent, &CharacterControllerComponent::gravity>("gravity",
                                                                                                       FieldType::Float,
                                                                                                       0.0f,
                                                                                                       0.0f,
                                                                                                       0.1f));

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::jumpVelocity>("jumpVelocity",
                                                                                             FieldType::Float,
                                                                                             0.0f,
                                                                                             unbounded,
                                                                                             0.1f));

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::capsuleRadius>("capsuleRadius",
                                                                                              FieldType::Float,
                                                                                              0.01f,
                                                                                              unbounded,
                                                                                              0.01f));

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::capsuleHeight>("capsuleHeight",
                                                                                              FieldType::Float,
                                                                                              0.01f,
                                                                                              unbounded,
                                                                                              0.05f));

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::maxWalkableSlope>("maxWalkableSlope",
                                                                                                 FieldType::Float,
                                                                                                 0.0f,
                                                                                                 90.0f,
                                                                                                 1.0f));

    d.fields.push_back(
        makeField<CharacterControllerComponent, &CharacterControllerComponent::maxPushStrength>("maxPushStrength",
                                                                                                FieldType::Float,
                                                                                                0.0f,
                                                                                                unbounded,
                                                                                                1.0f));

    return d;
}

ComponentDescriptor describeCamera()
{
    auto d = makeComponentDescriptor<CameraComponent>("Camera");

    d.fields.push_back(makeField<CameraComponent, &CameraComponent::primary>("primary", FieldType::Bool));

    d.fields.push_back(makeField<CameraComponent, &CameraComponent::fov>("fov", FieldType::Float, 1.0f, 179.0f, 1.0f));

    return d;
}

ComponentDescriptor describeDirectionalLight()
{
    auto d = makeComponentDescriptor<DirectionalLightComponent>("DirectionalLight");
    d.fields.push_back(
        makeField<DirectionalLightComponent, &DirectionalLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(makeField<DirectionalLightComponent, &DirectionalLightComponent::intensity>(
        "intensity", FieldType::Float, 0.0f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<DirectionalLightComponent, &DirectionalLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describePointLight()
{
    auto d = makeComponentDescriptor<PointLightComponent>("PointLight");
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::intensity>("intensity", FieldType::Float, 0.0f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::radius>("radius", FieldType::Float, 0.1f, unbounded, 0.25f));
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describeSpotLight()
{
    auto d = makeComponentDescriptor<SpotLightComponent>("SpotLight");
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::intensity>("intensity", FieldType::Float, 0.0f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::range>("range", FieldType::Float, 0.1f, unbounded, 0.25f));
    d.fields.push_back(makeField<SpotLightComponent, &SpotLightComponent::innerConeDegrees>(
        "innerConeDegrees", FieldType::Float, 0.5f, 89.0f, 1.0f));
    d.fields.push_back(makeField<SpotLightComponent, &SpotLightComponent::outerConeDegrees>(
        "outerConeDegrees", FieldType::Float, 1.0f, 89.5f, 1.0f));
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describeAreaLight()
{
    auto d = makeComponentDescriptor<AreaLightComponent>("AreaLight");
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::intensity>("intensity", FieldType::Float, 0.0f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::width>("width", FieldType::Float, 0.05f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::height>("height", FieldType::Float, 0.05f, unbounded, 0.1f));
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::range>("range", FieldType::Float, 0.1f, unbounded, 0.25f));
        d.fields.push_back(makeField<AreaLightComponent, &AreaLightComponent::twoSided>("twoSided", FieldType::Bool));
    return d;
}

ComponentDescriptor describeSceneEnvironment()
{
    auto d = makeComponentDescriptor<SceneEnvironmentComponent>("SceneEnvironment");
    auto add = [&](std::string group, std::string label, FieldDescriptor field) {
        field.group = std::move(group);
        field.displayName = std::move(label);
        d.fields.push_back(std::move(field));
    };

    // Background
    auto bgMode = makeField(
        "backgroundMode",
        FieldType::Enum,
        [](flecs::entity e) -> FieldValue { return static_cast<int>(e.get<SceneEnvironmentComponent>().backgroundMode); },
        [](flecs::entity e, const FieldValue &v) {
            auto c = e.get<SceneEnvironmentComponent>();
            c.backgroundMode = static_cast<Rendering::BackgroundMode>(std::get<int>(v));
            e.set(c);
        });
    bgMode.enumNames = {"ClearColor", "CustomColor", "Sky"};
    add("Background", "Mode", std::move(bgMode));
    add("Background", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::backgroundColor>(
            "backgroundColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Background", "Energy",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::backgroundEnergy>(
            "backgroundEnergy", FieldType::Float, 0.0f, 16.0f, 0.05f));

        // Sky
    auto skyTex = makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::skyTexturePath>(
        "skyTexturePath", FieldType::AssetRef);
    skyTex.assetType = Assets::AssetType::Texture;
    add("Sky", "Texture", std::move(skyTex));
    add("Sky", "Rotation",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::skyRotationDegrees>(
            "skyRotationDegrees", FieldType::Float, -360.0f, 360.0f, 1.0f));

    // Ambient Light
    auto ambientSrc = makeField(
        "ambientSource",
        FieldType::Enum,
        [](flecs::entity e) -> FieldValue { return static_cast<int>(e.get<SceneEnvironmentComponent>().ambientSource); },
        [](flecs::entity e, const FieldValue &v) {
            auto c = e.get<SceneEnvironmentComponent>();
            c.ambientSource = static_cast<Rendering::AmbientLightSource>(std::get<int>(v));
            e.set(c);
        });
    ambientSrc.enumNames = {"Sky", "Color", "Disabled"};
    add("Ambient Light", "Source", std::move(ambientSrc));
    add("Ambient Light", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientColor>(
            "ambientColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Ambient Light", "Energy",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientEnergy>(
            "ambientEnergy", FieldType::Float, 0.0f, 16.0f, 0.05f));
    add("Ambient Light", "Sky Mix",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientSkyMix>(
            "ambientSkyMix", FieldType::Float, 0.0f, 1.0f, 0.05f));

    // Fog
    add("Fog", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogEnabled>("fogEnabled", FieldType::Bool));
    add("Fog", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogColor>(
            "fogColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Fog", "Density",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogDensity>(
            "fogDensity", FieldType::Float, 0.0f, 2.0f, 0.002f));
    add("Fog", "Height Falloff",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogHeightFalloff>(
            "fogHeightFalloff", FieldType::Float, 0.0f, 5.0f, 0.02f));

    // Tonemap
    auto tonemap = makeField(
        "tonemapMode",
        FieldType::Enum,
        [](flecs::entity e) -> FieldValue { return static_cast<int>(e.get<SceneEnvironmentComponent>().tonemapMode); },
        [](flecs::entity e, const FieldValue &v) {
            auto c = e.get<SceneEnvironmentComponent>();
            c.tonemapMode = static_cast<Rendering::TonemapMode>(std::get<int>(v));
            e.set(c);
        });
    tonemap.enumNames = {"Linear", "Reinhard", "Filmic", "ACES"};
    add("Tonemap", "Mode", std::move(tonemap));
    add("Tonemap", "Exposure",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::tonemapExposure>(
            "tonemapExposure", FieldType::Float, 0.05f, 16.0f, 0.05f));
    add("Tonemap", "White Point",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::tonemapWhitePoint>(
            "tonemapWhitePoint", FieldType::Float, 1.0f, 32.0f, 0.25f));

    // Glow / Bloom
    add("Bloom", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowEnabled>("glowEnabled", FieldType::Bool));
    add("Bloom", "Intensity",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowIntensity>(
            "glowIntensity", FieldType::Float, 0.0f, 4.0f, 0.05f));
    add("Bloom", "Threshold",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowThreshold>(
            "glowThreshold", FieldType::Float, 0.0f, 10.0f, 0.05f));
    add("Bloom", "Soft Knee",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowSoftKnee>(
            "glowSoftKnee", FieldType::Float, 0.0f, 1.0f, 0.05f));

    // SSAO
    add("AO", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoEnabled>("ssaoEnabled", FieldType::Bool));
    add("AO", "Radius",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoRadius>(
            "ssaoRadius", FieldType::Float, 0.05f, 8.0f, 0.05f));
    add("AO", "Intensity",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoIntensity>(
            "ssaoIntensity", FieldType::Float, 0.0f, 8.0f, 0.05f));
    add("AO", "Bias",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoBias>(
            "ssaoBias", FieldType::Float, 0.0f, 0.5f, 0.005f));

    // SSR
    add("SSR", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrEnabled>("ssrEnabled", FieldType::Bool));
    add("SSR", "Max Distance",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrMaxDistance>(
            "ssrMaxDistance", FieldType::Float, 1.0f, 128.0f, 1.0f));
    add("SSR", "Thickness",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrThickness>(
            "ssrThickness", FieldType::Float, 0.01f, 4.0f, 0.02f));
    add("SSR", "Fade In",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrFadeIn>(
            "ssrFadeIn", FieldType::Float, 0.0f, 1.0f, 0.02f));

    return d;
}

} // namespace

bool registerBuiltinComponents(ComponentRegistry &registry)
{
    return registry.registerComponent(describeTransform()) && registry.registerComponent(describeMesh()) &&
           registry.registerComponent(describePhysics()) && registry.registerComponent(describeWeapon()) &&
           registry.registerComponent(describeAudioSource()) &&
           registry.registerComponent(describeCharacterController()) && registry.registerComponent(describeCamera()) &&
           registry.registerComponent(describeDirectionalLight()) &&
           registry.registerComponent(describePointLight()) &&
           registry.registerComponent(describeSpotLight()) &&
           registry.registerComponent(describeAreaLight()) &&
           registry.registerComponent(describeSceneEnvironment()) &&
           registry.registerComponent(makeComponentDescriptor<TagPlayer>("Player"));
}

} // namespace Cthulhu::Scene
