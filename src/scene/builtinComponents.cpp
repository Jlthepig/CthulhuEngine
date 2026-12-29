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
    type.defaultValue = FieldValue{static_cast<int>(PhysicsComponent{}.type)};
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

FieldDescriptor withSlider(FieldDescriptor field, float sliderMin, float sliderMax)
{
    field.useSlider = true;
    field.sliderMin = sliderMin;
    field.sliderMax = sliderMax;
    return field;
}

ComponentDescriptor describeViewmodel()
{
    auto d = makeComponentDescriptor<ViewmodelComponent>("Viewmodel");

    auto fov = withSlider(
        makeField<ViewmodelComponent, &ViewmodelComponent::fov>("fov", FieldType::Float, 10.0f, 150.0f, 1.0f),
        20.0f,
        120.0f);
    fov.displayName = "FOV";
    d.fields.push_back(std::move(fov));

    auto nearPlane = withSlider(
        makeField<ViewmodelComponent, &ViewmodelComponent::nearPlane>(
            "nearPlane", FieldType::Float, 0.001f, 1.0f, 0.005f),
        0.001f,
        0.2f);
    nearPlane.displayName = "Near Plane";
    d.fields.push_back(std::move(nearPlane));

    return d;
}

ComponentDescriptor describeDirectionalLight()
{
    auto d = makeComponentDescriptor<DirectionalLightComponent>("DirectionalLight");
    d.fields.push_back(
        makeField<DirectionalLightComponent, &DirectionalLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(withSlider(
        makeField<DirectionalLightComponent, &DirectionalLightComponent::intensity>(
            "intensity", FieldType::Float, 0.0f, unbounded, 0.1f),
        0.0f,
        20.0f));
    d.fields.push_back(
        makeField<DirectionalLightComponent, &DirectionalLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describePointLight()
{
    auto d = makeComponentDescriptor<PointLightComponent>("PointLight");
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(withSlider(
        makeField<PointLightComponent, &PointLightComponent::intensity>(
            "intensity", FieldType::Float, 0.0f, unbounded, 0.1f),
        0.0f,
        20.0f));
    d.fields.push_back(withSlider(
        makeField<PointLightComponent, &PointLightComponent::radius>("radius", FieldType::Float, 0.1f, unbounded, 0.25f),
        0.1f,
        50.0f));
    d.fields.push_back(
        makeField<PointLightComponent, &PointLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describeSpotLight()
{
    auto d = makeComponentDescriptor<SpotLightComponent>("SpotLight");
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(withSlider(
        makeField<SpotLightComponent, &SpotLightComponent::intensity>(
            "intensity", FieldType::Float, 0.0f, unbounded, 0.1f),
        0.0f,
        20.0f));
    d.fields.push_back(withSlider(
        makeField<SpotLightComponent, &SpotLightComponent::range>("range", FieldType::Float, 0.1f, unbounded, 0.25f),
        0.1f,
        50.0f));
    d.fields.push_back(withSlider(
        makeField<SpotLightComponent, &SpotLightComponent::innerConeDegrees>(
            "innerConeDegrees", FieldType::Float, 0.5f, 89.0f, 1.0f),
        0.5f,
        89.0f));
    d.fields.push_back(withSlider(
        makeField<SpotLightComponent, &SpotLightComponent::outerConeDegrees>(
            "outerConeDegrees", FieldType::Float, 1.0f, 89.5f, 1.0f),
        1.0f,
        89.5f));
    d.fields.push_back(
        makeField<SpotLightComponent, &SpotLightComponent::castShadows>("castShadows", FieldType::Bool));
    return d;
}

ComponentDescriptor describeAreaLight()
{
    auto d = makeComponentDescriptor<AreaLightComponent>("AreaLight");
    d.fields.push_back(
        makeField<AreaLightComponent, &AreaLightComponent::color>("color", FieldType::Color, 0.0f, 1.0f, 0.02f));
    d.fields.push_back(withSlider(
        makeField<AreaLightComponent, &AreaLightComponent::intensity>(
            "intensity", FieldType::Float, 0.0f, unbounded, 0.1f),
        0.0f,
        20.0f));
    d.fields.push_back(withSlider(
        makeField<AreaLightComponent, &AreaLightComponent::width>("width", FieldType::Float, 0.05f, unbounded, 0.1f),
        0.05f,
        20.0f));
    d.fields.push_back(withSlider(
        makeField<AreaLightComponent, &AreaLightComponent::height>("height", FieldType::Float, 0.05f, unbounded, 0.1f),
        0.05f,
        20.0f));
    d.fields.push_back(withSlider(
        makeField<AreaLightComponent, &AreaLightComponent::range>("range", FieldType::Float, 0.1f, unbounded, 0.25f),
        0.1f,
        50.0f));
    d.fields.push_back(makeField<AreaLightComponent, &AreaLightComponent::twoSided>("twoSided", FieldType::Bool));
    return d;
}

template <typename Component, auto Member>
FieldDescriptor makeEnumField(std::string name, std::vector<std::string> enumNames)
{
    using EnumT = std::remove_cvref_t<decltype(std::declval<Component>().*Member)>;
    auto field = makeField(
        std::move(name),
        FieldType::Enum,
        [](flecs::entity e) -> FieldValue { return static_cast<int>(e.get<Component>().*Member); },
        [](flecs::entity e, const FieldValue &v) {
            e.get_mut<Component>().*Member = static_cast<EnumT>(std::get<int>(v));
            e.modified<Component>();
        });
    field.enumNames = std::move(enumNames);
    field.defaultValue = FieldValue{static_cast<int>(Component{}.*Member)};
    return field;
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
    add("Background", "Mode",
        makeEnumField<SceneEnvironmentComponent, &SceneEnvironmentComponent::backgroundMode>(
            "backgroundMode", {"ClearColor", "CustomColor", "Sky"}));
    add("Background", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::backgroundColor>(
            "backgroundColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Background", "Energy",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::backgroundEnergy>(
                       "backgroundEnergy", FieldType::Float, 0.0f, 16.0f, 0.05f),
                   0.0f, 8.0f));

    // Sky
    auto skyTex = makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::skyTexturePath>(
        "skyTexturePath", FieldType::AssetRef);
    skyTex.assetType = Assets::AssetType::Texture;
    add("Sky", "Texture", std::move(skyTex));
    add("Sky", "Rotation",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::skyRotationDegrees>(
                       "skyRotationDegrees", FieldType::Float, -360.0f, 360.0f, 1.0f),
                   -360.0f, 360.0f));

    // Ambient Light
    add("Ambient Light", "Source",
        makeEnumField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientSource>(
            "ambientSource", {"Sky", "Color", "Disabled"}));
    add("Ambient Light", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientColor>(
            "ambientColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Ambient Light", "Energy",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientEnergy>(
                       "ambientEnergy", FieldType::Float, 0.0f, 16.0f, 0.05f),
                   0.0f, 8.0f));
    add("Ambient Light", "Sky Mix",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ambientSkyMix>(
                       "ambientSkyMix", FieldType::Float, 0.0f, 1.0f, 0.05f),
                   0.0f, 1.0f));

    // Fog
    add("Fog", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogEnabled>("fogEnabled", FieldType::Bool));
    add("Fog", "Color",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogColor>(
            "fogColor", FieldType::Color, 0.0f, 1.0f, 0.02f));
    add("Fog", "Density",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogDensity>(
                       "fogDensity", FieldType::Float, 0.0f, 2.0f, 0.002f),
                   0.0f, 0.5f));
    add("Fog", "Start Distance",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogStart>(
                       "fogStart", FieldType::Float, 0.0f, 200.0f, 0.5f),
                   0.0f, 100.0f));
    add("Fog", "Base Height",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogHeight>(
                       "fogHeight", FieldType::Float, -100.0f, 200.0f, 0.5f),
                   -50.0f, 100.0f));
    add("Fog", "Height Falloff",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogHeightFalloff>(
                       "fogHeightFalloff", FieldType::Float, 0.0f, 5.0f, 0.02f),
                   0.0f, 2.0f));
    add("Fog", "Sun Scatter",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogSunScatter>(
                       "fogSunScatter", FieldType::Float, 0.0f, 1.0f, 0.05f),
                   0.0f, 1.0f));
    add("Fog", "Sky Affect",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::fogSkyAffect>(
                       "fogSkyAffect", FieldType::Float, 0.0f, 1.0f, 0.05f),
                   0.0f, 1.0f));

    // Tonemap
    add("Tonemapping", "Mode",
        makeEnumField<SceneEnvironmentComponent, &SceneEnvironmentComponent::tonemapMode>(
            "tonemapMode", {"Linear", "AgX", "ACES", "PBR Neutral"}));
    add("Tonemapping", "Exposure",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::tonemapExposure>(
                       "tonemapExposure", FieldType::Float, 0.05f, 16.0f, 0.05f),
                   0.05f, 8.0f));
    add("Tonemapping", "White Point",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::tonemapWhitePoint>(
                       "tonemapWhitePoint", FieldType::Float, 1.0f, 32.0f, 0.25f),
                   1.0f, 16.0f));

    // Color Correction
    add("Color Correction", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::colorCorrectionEnabled>(
            "colorCorrectionEnabled", FieldType::Bool));
    add("Color Correction", "Brightness",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::colorBrightness>(
                       "colorBrightness", FieldType::Float, 0.0f, 4.0f, 0.02f),
                   0.0f, 2.5f));
    add("Color Correction", "Contrast",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::colorContrast>(
                       "colorContrast", FieldType::Float, 0.0f, 4.0f, 0.02f),
                   0.0f, 2.5f));
    add("Color Correction", "Saturation",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::colorSaturation>(
                       "colorSaturation", FieldType::Float, 0.0f, 4.0f, 0.02f),
                   0.0f, 2.5f));
    add("Color Correction", "Tint",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::colorTint>(
            "colorTint", FieldType::Color, 0.0f, 1.0f, 0.02f));

    // Glow / Bloom
    add("Bloom", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowEnabled>("glowEnabled", FieldType::Bool));
    add("Bloom", "Intensity",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowIntensity>(
                       "glowIntensity", FieldType::Float, 0.0f, 4.0f, 0.05f),
                   0.0f, 2.0f));
    add("Bloom", "Threshold",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowThreshold>(
                       "glowThreshold", FieldType::Float, 0.0f, 10.0f, 0.05f),
                   0.0f, 4.0f));
    add("Bloom", "Soft Knee",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::glowSoftKnee>(
                       "glowSoftKnee", FieldType::Float, 0.0f, 1.0f, 0.05f),
                   0.0f, 1.0f));

    // SSAO
    add("AO", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoEnabled>("ssaoEnabled", FieldType::Bool));
    add("AO", "Radius",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoRadius>(
                       "ssaoRadius", FieldType::Float, 0.05f, 8.0f, 0.05f),
                   0.05f, 4.0f));
    add("AO", "Intensity",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoIntensity>(
                       "ssaoIntensity", FieldType::Float, 0.0f, 8.0f, 0.05f),
                   0.0f, 4.0f));
    add("AO", "Bias",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssaoBias>(
                       "ssaoBias", FieldType::Float, 0.0f, 0.5f, 0.005f),
                   0.0f, 0.25f));

    // SSR
    add("SSR", "Enabled",
        makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrEnabled>("ssrEnabled", FieldType::Bool));
    add("SSR", "Max Distance",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrMaxDistance>(
                       "ssrMaxDistance", FieldType::Float, 1.0f, 128.0f, 1.0f),
                   1.0f, 64.0f));
    add("SSR", "Thickness",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrThickness>(
                       "ssrThickness", FieldType::Float, 0.01f, 4.0f, 0.02f),
                   0.01f, 2.0f));
    add("SSR", "Fade In",
        withSlider(makeField<SceneEnvironmentComponent, &SceneEnvironmentComponent::ssrFadeIn>(
                       "ssrFadeIn", FieldType::Float, 0.0f, 1.0f, 0.02f),
                   0.0f, 1.0f));

    return d;
}

} // namespace

bool registerBuiltinComponents(ComponentRegistry &registry)
{
    return registry.registerComponent(describeTransform()) && registry.registerComponent(describeMesh()) &&
           registry.registerComponent(describePhysics()) && registry.registerComponent(describeWeapon()) &&
           registry.registerComponent(describeAudioSource()) &&
           registry.registerComponent(describeCharacterController()) && registry.registerComponent(describeCamera()) &&
           registry.registerComponent(describeViewmodel()) &&
           registry.registerComponent(describeDirectionalLight()) &&
           registry.registerComponent(describePointLight()) &&
           registry.registerComponent(describeSpotLight()) &&
           registry.registerComponent(describeAreaLight()) &&
           registry.registerComponent(describeSceneEnvironment()) &&
           registry.registerComponent(makeComponentDescriptor<TagPlayer>("Player"));
}

} // namespace Cthulhu::Scene
