#include "krakenPasses.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <type_traits>

#include <ext/matrix_transform.hpp>

#include "log_utils.hpp"
#include "model.hpp"
#include "renderContext.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
static_assert(std::is_standard_layout_v<OverlayVertex>);


// <<<< ShadowPass >>>>


bool ShadowPass::init(RenderContext &)
{
    return true;
}

void ShadowPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    const auto drawShadowCaster = [](const Renderable &renderable, Shader &depthShader) {
        if (!renderable.model)
        {
            return;
        }
        glFrontFace(glm::determinant(glm::mat3(renderable.modelMatrix)) < 0.0f ? GL_CW : GL_CCW);
        depthShader.setMat4("model", renderable.modelMatrix);
        const auto &materials = renderable.model->materials;
        for (auto &mesh : renderable.model->meshes)
        {
            bool doubleSided = false;
            if (mesh.materialIndex >= 0 && mesh.materialIndex < static_cast<int>(materials.size()))
            {
                const auto &mat = materials[static_cast<std::size_t>(mesh.materialIndex)];
                if (mat.alphaMode == AlphaMode::Blend)
                {
                    continue;
                }
                doubleSided = mat.doubleSided;
            }
            if (doubleSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);
            mesh.draw();
        }
    };

    auto &shadowMap = ctx.shadowMap();
    shadowMap.updateCascades(view, scene.sunLight.direction);
    if (scene.sunLight.castShadows && scene.sunLight.intensity > 0.0f)
    {
        const unsigned int cascades = shadowMap.getCascadeCount();
        for (unsigned int cascade = 0; cascade < cascades; ++cascade)
        {
            shadowMap.beginCascade(cascade);
            for (const auto &renderable : scene.renderables)
            {
                drawShadowCaster(renderable, shadowMap.getDepthShader());
            }
        }
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        shadowMap.endPass();
    }

    auto &pointShadowMap = ctx.pointShadowMap();
    const auto pointShadowIndices = ctx.pointShadowLightIndices();
    for (std::size_t slot = 0; slot < pointShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = pointShadowIndices[slot];
        if (lightIndex >= scene.pointLights.size())
        {
            continue;
        }
        const PointLight &light = scene.pointLights[lightIndex];
        const glm::vec3 lightPos = light.position;
        const float farPlane = std::max(light.radius, 0.5f);
        const glm::mat4 captureViews[6] = {
            glm::lookAt(lightPos, lightPos + glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        };

        pointShadowMap.beginPass(slot, lightPos, 0.1f, farPlane);
        for (int face = 0; face < 6; ++face)
        {
            pointShadowMap.bindFace(face, captureViews[face]);
            for (const auto &renderable : scene.renderables)
            {
                drawShadowCaster(renderable, pointShadowMap.getDepthShader());
            }
        }
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        pointShadowMap.endPass();
    }

    auto &spotShadowMap = ctx.spotShadowMap();
    const auto spotShadowIndices = ctx.spotShadowLightIndices();
    for (std::size_t slot = 0; slot < spotShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = spotShadowIndices[slot];
        if (lightIndex >= scene.spotLights.size())
        {
            continue;
        }
        const SpotLight &light = scene.spotLights[lightIndex];
        spotShadowMap.updateLightMatrix(slot, light);
        spotShadowMap.beginPass(slot);
        for (const auto &renderable : scene.renderables)
        {
            drawShadowCaster(renderable, spotShadowMap.getDepthShader());
        }
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        spotShadowMap.endPass();
    }
}

void ShadowPass::shutdown()
{
}

// <<<< DepthPrepass >>>>

bool DepthPrepass::init(RenderContext &ctx)
{
    if (!prepassShader_.load(ctx.engineResourcePath("shaders/depth_prepass.vertex"),
                             ctx.engineResourcePath("shaders/depth_prepass.fragment")))
    {
        return false;
    }

    prepassShader_.use();
    prepassShader_.setInt("uTexture", 0);
    prepassShader_.setInt("uMetallicRoughnessTexture", 6);
    prepassShader_.setInt("uNormalMap", 7);
    return true;
}

void DepthPrepass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.bindPrepassFramebuffer();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    prepassShader_.use();
    ctx.uploadSceneUniforms(scene, view);

    if (scene.queues)
    {
        for (const auto &item : scene.queues->opaque)
        {
            if (item.renderableIndex >= scene.renderables.size())
                continue;
            const auto &renderable = scene.renderables[item.renderableIndex];
            if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
                continue;

            if (item.doubleSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);

            glFrontFace(item.mirrored ? GL_CW : GL_CCW);
            prepassShader_.setMat4("model", renderable.modelMatrix);
            prepassShader_.setMat4("uNormalMatrix", renderable.normalMatrix);
            prepassShader_.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

            auto &modelMesh = renderable.model->meshes[item.meshIndex];
            if (modelMesh.materialIndex >= 0 &&
                modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
            {
                ctx.bindPrepassMaterial(prepassShader_,
                                        renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                                        renderable.model->textures);
            }
            else
            {
                ctx.bindDefaultPrepassMaterial(prepassShader_);
            }
            modelMesh.draw();
        }
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glActiveTexture(GL_TEXTURE0);
    ctx.setDepthPrepassCompleted(true);
}

void DepthPrepass::shutdown()
{
    prepassShader_.destroy();
}

// <<<< TileLightCullPass >>>>

bool TileLightCullPass::init(RenderContext &ctx)
{
    if (!cullShader_.loadCompute(ctx.engineResourcePath("shaders/light_cull.comp")))
    {
        return false;
    }

    cullShader_.use();
    cullShader_.setInt("uDepthTexture", 0);
    return true;
}

void TileLightCullPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (ctx.tileCountX() == 0 || ctx.tileCountY() == 0)
    {
        return;
    }

    ctx.uploadSceneUniforms(scene, view);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    cullShader_.use();
    cullShader_.setMat4("uInverseProjection", glm::inverse(view.projection));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());

    cullShader_.dispatch(ctx.tileCountX(), ctx.tileCountY(), 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    glBindTexture(GL_TEXTURE_2D, 0);
    ctx.setTileCullingCompleted(true);
}

void TileLightCullPass::shutdown()
{
    cullShader_.destroy();
}

// <<<< ForwardGeometryPass >>>>

bool ForwardGeometryPass::init(RenderContext &ctx)
{
    if (!basicShader_.load(ctx.engineResourcePath("shaders/basic.vertex"),
                           ctx.engineResourcePath("shaders/basic.fragment")))
    {
        return false;
    }

    basicShader_.use();
    basicShader_.setInt("uTexture", 0);
    basicShader_.setInt("uShadowMap", 1);
    basicShader_.setInt("uPointShadowMaps", 2);
    basicShader_.setInt("uSpotShadowMaps", 3);
    basicShader_.setInt("uMetallicRoughnessTexture", 6);
    basicShader_.setInt("uNormalMap", 7);
    basicShader_.setInt("uBRDFLUT", 8);
    basicShader_.setInt("uIrradianceMap", 9);
    basicShader_.setInt("uPrefilterMap", 10);
    basicShader_.setInt("uLTCMat", 11);
    basicShader_.setInt("uLTCMag", 12);
    return true;
}

void ForwardGeometryPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.sceneFramebuffer().bind();

    const bool usePrepass = ctx.depthPrepassCompleted();
    glClearColor(view.clearColor.r, view.clearColor.g, view.clearColor.b, view.clearColor.a);
    if (usePrepass)
    {
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
    }
    else
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    basicShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    basicShader_.setInt("uUseTiledLighting", ctx.tileCullingCompleted() ? 1 : 0);
    ctx.bindPbrGlobalTextures();

    glDisable(GL_BLEND);

    if (scene.queues)
    {
        for (const auto &item : scene.queues->opaque)
        {
            if (item.renderableIndex >= scene.renderables.size())
                continue;
            const auto &renderable = scene.renderables[item.renderableIndex];
            if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
                continue;

            if (item.doubleSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);

            glFrontFace(item.mirrored ? GL_CW : GL_CCW);
            basicShader_.setMat4("model", renderable.modelMatrix);
            basicShader_.setMat4("uNormalMatrix", renderable.normalMatrix);
            basicShader_.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

            auto &modelMesh = renderable.model->meshes[item.meshIndex];
            if (modelMesh.materialIndex >= 0 &&
                modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
            {
                ctx.bindMaterial(basicShader_,
                                 renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                                 renderable.model->textures);
            }
            else
            {
                ctx.bindDefaultMaterial(basicShader_);
            }
            modelMesh.draw();
        }
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ForwardGeometryPass::shutdown()
{
    basicShader_.destroy();
}

// <<<< SkyboxPass >>>>

bool SkyboxPass::init(RenderContext &)
{
    return true;
}

void SkyboxPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (scene.environment.backgroundMode != BackgroundMode::Sky)
    {
        return;
    }
    ctx.skybox().draw(view.view,
                      view.projection,
                      glm::radians(scene.environment.skyRotationDegrees),
                      std::max(scene.environment.backgroundEnergy, 0.0f));
}

void SkyboxPass::shutdown()
{
}

// <<<< ForwardTransparentPass >>>>

bool ForwardTransparentPass::init(RenderContext &ctx)
{
    if (!transparentShader_.load(ctx.engineResourcePath("shaders/basic.vertex"),
                                 ctx.engineResourcePath("shaders/basic.fragment")))
    {
        return false;
    }

    transparentShader_.use();
    transparentShader_.setInt("uTexture", 0);
    transparentShader_.setInt("uShadowMap", 1);
    transparentShader_.setInt("uPointShadowMaps", 2);
    transparentShader_.setInt("uSpotShadowMaps", 3);
    transparentShader_.setInt("uMetallicRoughnessTexture", 6);
    transparentShader_.setInt("uNormalMap", 7);
    transparentShader_.setInt("uBRDFLUT", 8);
    transparentShader_.setInt("uIrradianceMap", 9);
    transparentShader_.setInt("uPrefilterMap", 10);
    transparentShader_.setInt("uLTCMat", 11);
    transparentShader_.setInt("uLTCMag", 12);
    return true;
}

void ForwardTransparentPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (!scene.queues || scene.queues->transparent.empty())
    {
        return;
    }

    ctx.sceneFramebuffer().bind();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    transparentShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    transparentShader_.setInt("uUseTiledLighting", 0);
    ctx.bindPbrGlobalTextures();

    for (const auto &item : scene.queues->transparent)
    {
        if (item.renderableIndex >= scene.renderables.size())
            continue;
        const auto &renderable = scene.renderables[item.renderableIndex];
        if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
            continue;

        if (item.doubleSided)
            glDisable(GL_CULL_FACE);
        else
            glEnable(GL_CULL_FACE);

        glFrontFace(item.mirrored ? GL_CW : GL_CCW);
        transparentShader_.setMat4("model", renderable.modelMatrix);
        transparentShader_.setMat4("uNormalMatrix", renderable.normalMatrix);
        transparentShader_.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

        auto &modelMesh = renderable.model->meshes[item.meshIndex];
        if (modelMesh.materialIndex >= 0 &&
            modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
        {
            ctx.bindMaterial(transparentShader_,
                             renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                             renderable.model->textures);
        }
        else
        {
            ctx.bindDefaultMaterial(transparentShader_);
        }
        modelMesh.draw();
    }

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ForwardTransparentPass::shutdown()
{
    transparentShader_.destroy();
}

// <<<< PostProcessPass >>>>

bool PostProcessPass::init(RenderContext &ctx)
{
    if (!postProcessShader_.load(ctx.engineResourcePath("shaders/postprocess.vertex"),
                                 ctx.engineResourcePath("shaders/postprocess.fragment")))
    {
        return false;
    }

    postProcessShader_.use();
    postProcessShader_.setInt("uHdrScene", 0);
    glGenVertexArrays(1, &fullscreenVAO_);
    return fullscreenVAO_ != 0;
}

void PostProcessPass::execute(RenderContext &ctx, const RenderScene &, const RenderView &)
{
    ctx.outputFramebuffer().bind();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);

    postProcessShader_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getColorTexture());

    glBindVertexArray(fullscreenVAO_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);

    // Carry scene depth/stencil into output target for editor grid, preview, and outlines.
    ctx.sceneFramebuffer().blitDepthStencilTo(ctx.outputFramebuffer());
    ctx.outputFramebuffer().bind();

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void PostProcessPass::shutdown()
{
    postProcessShader_.destroy();
    if (fullscreenVAO_ != 0)
    {
        glDeleteVertexArrays(1, &fullscreenVAO_);
        fullscreenVAO_ = 0;
    }
}

// <<<< EditorScenePass >>>>

bool EditorScenePass::init(RenderContext &ctx)
{
    gridShader_.load(ctx.engineResourcePath("shaders/grid.vertex"), ctx.engineResourcePath("shaders/grid.fragment"));
    previewShader_.load(ctx.engineResourcePath("shaders/outline.vertex"),
                        ctx.engineResourcePath("shaders/outline.fragment"));
    grid_.setupGrid();
    return true;
}

void EditorScenePass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    if (view.gridVisible && gridShader_.getId() != 0)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        gridShader_.use();
        gridShader_.setMat4("inverseViewProjection", view.inverseViewProjection);
        gridShader_.setFloat("baseSpacing", std::max(view.gridSpacing, 0.0001f));
        gridShader_.setFloat("farDistance", view.farPlane);
        grid_.draw();

        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }

    if (scene.preview.model && previewShader_.getId() != 0)
    {
        // Blend each pixel once, even where the preview's surfaces overlap.
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xFF);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT);
        glStencilFunc(GL_EQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);

        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendColor(0.0f, 0.0f, 0.0f, 0.38f);
        glBlendFuncSeparate(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA, GL_ZERO, GL_ONE);

        previewShader_.use();
        previewShader_.setVec3("outlineColor", glm::vec3(0.25f, 0.72f, 1.0f));
        previewShader_.setVec3("clipOffset", glm::vec3(0.0f));
        previewShader_.setMat4("mvp", glm::translate(view.viewProjection, scene.preview.position));
        for (auto &mesh : scene.preview.model->meshes)
        {
            mesh.draw();
        }

        glBlendColor(0.0f, 0.0f, 0.0f, 0.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glDisable(GL_STENCIL_TEST);
    }
}

void EditorScenePass::shutdown()
{
    grid_.destroy();
    gridShader_.destroy();
    previewShader_.destroy();
}

// <<<< DebugLinePass >>>>

bool DebugLinePass::init(RenderContext &ctx)
{
    lineShader_.load(ctx.engineResourcePath("shaders/debugLine.vertex"),
                     ctx.engineResourcePath("shaders/debugLine.fragment"));
    glGenVertexArrays(1, &lineVAO_);
    glGenBuffers(1, &lineVBO_);
    glBindVertexArray(lineVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVBO_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(DebugVertex) * 1000), nullptr, GL_DYNAMIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(DebugVertex)), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,
                          3,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<GLsizei>(sizeof(DebugVertex)),
                          reinterpret_cast<const void *>(sizeof(glm::vec3)));

    glBindVertexArray(0);
    return true;
}

void DebugLinePass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    if (!scene.debugLines || !scene.persistentLines)
    {
        return;
    }

    auto &debugLines = *scene.debugLines;
    auto &persistentLines = *scene.persistentLines;

    for (std::size_t i = 0; i < persistentLines.size();)
    {
        persistentLines[i].lifetime -= view.deltaTime;
        if (persistentLines[i].lifetime <= 0.0f)
        {
            persistentLines[i] = persistentLines.back();
            persistentLines.pop_back();
        }
        else
        {
            debugLines.push_back({persistentLines[i].start, persistentLines[i].color});
            debugLines.push_back({persistentLines[i].end, persistentLines[i].color});
            ++i;
        }
    }

    if (!debugLines.empty())
    {
        if (lineShader_.getId() != 0 && lineVAO_ != 0)
        {
            glDisable(GL_DEPTH_TEST);
            lineShader_.use();
            lineShader_.setMat4("projection", view.projection);
            lineShader_.setMat4("view", view.view);

            glBindVertexArray(lineVAO_);
            glBindBuffer(GL_ARRAY_BUFFER, lineVBO_);
            const auto bytes = static_cast<GLsizeiptr>(debugLines.size() * sizeof(DebugVertex));
            glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_DYNAMIC_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, debugLines.data());

            glLineWidth(3.0f);
            glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(debugLines.size()));
            glLineWidth(1.0f);

            glBindVertexArray(0);
            glEnable(GL_DEPTH_TEST);
        }
        debugLines.clear();
    }
}

void DebugLinePass::shutdown()
{
    lineShader_.destroy();
    if (lineVAO_ != 0)
    {
        glDeleteVertexArrays(1, &lineVAO_);
        lineVAO_ = 0;
    }
    if (lineVBO_ != 0)
    {
        glDeleteBuffers(1, &lineVBO_);
        lineVBO_ = 0;
    }
}

// <<<< EditorOverlayPass >>>>

bool EditorOverlayPass::init(RenderContext &ctx)
{
    outlineShader_.load(ctx.engineResourcePath("shaders/outline.vertex"),
                        ctx.engineResourcePath("shaders/outline.fragment"));

    if (overlayShader_.load(ctx.engineResourcePath("shaders/overlay.vertex"),
                            ctx.engineResourcePath("shaders/overlay.fragment")))
    {
        glGenVertexArrays(1, &overlayVAO_);
        glGenBuffers(1, &overlayVBO_);
        glBindVertexArray(overlayVAO_);
        glBindBuffer(GL_ARRAY_BUFFER, overlayVBO_);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,
                              3,
                              GL_FLOAT,
                              GL_FALSE,
                              static_cast<GLsizei>(sizeof(OverlayVertex)),
                              reinterpret_cast<const void *>(offsetof(OverlayVertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,
                              4,
                              GL_FLOAT,
                              GL_FALSE,
                              static_cast<GLsizei>(sizeof(OverlayVertex)),
                              reinterpret_cast<const void *>(offsetof(OverlayVertex, color)));

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if (billboardShader_.load(ctx.engineResourcePath("shaders/gizmo_billboard.vertex"),
                             ctx.engineResourcePath("shaders/gizmo_billboard.fragment")))
    {
        billboardShader_.use();
        billboardShader_.setInt("uIconAtlas", 0);
        lightGizmoAtlas_.load(ctx.engineResourcePath("images/light_gizmos.png"));

        glGenVertexArrays(1, &billboardVAO_);
        glGenBuffers(1, &billboardVBO_);
        glBindVertexArray(billboardVAO_);
        glBindBuffer(GL_ARRAY_BUFFER, billboardVBO_);

        constexpr GLsizei stride = static_cast<GLsizei>(sizeof(float) * 9);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(sizeof(float) * 3));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(sizeof(float) * 5));

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    return true;
}

void EditorOverlayPass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    drawBillboardIcons(scene.billboardIcons, view);
    drawOutlines(scene, view);
    drawOverlayTriangles(scene.overlayVertices, view);
}

void EditorOverlayPass::drawBillboardIcons(std::span<const BillboardIcon> icons, const RenderView &view)
{
    if (icons.empty() || billboardVAO_ == 0 || billboardShader_.getId() == 0 || lightGizmoAtlas_.getID() == 0)
    {
        return;
    }

    struct BillboardVertex
    {
        glm::vec3 pos;
        glm::vec2 uv;
        glm::vec4 color;
    };

    const glm::vec3 camRight{view.view[0][0], view.view[1][0], view.view[2][0]};
    const glm::vec3 camUp{view.view[0][1], view.view[1][1], view.view[2][1]};

    std::vector<std::pair<float, std::size_t>> order;
    order.reserve(icons.size());
    for (std::size_t i = 0; i < icons.size(); ++i)
    {
        const glm::vec3 d = icons[i].position - view.cameraPosition;
        order.emplace_back(glm::dot(d, d), i);
    }
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });

    std::vector<BillboardVertex> vertices;
    vertices.reserve(icons.size() * 6);

    for (const auto &[distSq, idx] : order)
    {
        const auto &icon = icons[idx];
        const float dist = std::sqrt(std::max(distSq, 0.0f));
        const float halfSize = std::clamp(dist * 0.045f, 0.20f, 1.0f) * std::max(icon.size, 0.1f);

        const int clampedSlot = std::clamp(icon.iconIndex, 0, 3);
        const float u0 = static_cast<float>(clampedSlot) * 0.25f;
        const float u1 = u0 + 0.25f;

        const glm::vec3 r = camRight * halfSize;
        const glm::vec3 u = camUp * halfSize;
        const glm::vec3 bl = icon.position - r - u;
        const glm::vec3 br = icon.position + r - u;
        const glm::vec3 tr = icon.position + r + u;
        const glm::vec3 tl = icon.position - r + u;

        vertices.push_back({bl, {u0, 0.0f}, icon.color});
        vertices.push_back({br, {u1, 0.0f}, icon.color});
        vertices.push_back({tr, {u1, 1.0f}, icon.color});
        vertices.push_back({bl, {u0, 0.0f}, icon.color});
        vertices.push_back({tr, {u1, 1.0f}, icon.color});
        vertices.push_back({tl, {u0, 1.0f}, icon.color});
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    billboardShader_.use();
    billboardShader_.setMat4("viewProjection", view.viewProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, lightGizmoAtlas_.getID());

    glBindVertexArray(billboardVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, billboardVBO_);
    const auto bytes = static_cast<GLsizeiptr>(vertices.size() * sizeof(BillboardVertex));
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, vertices.data());

    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

void EditorOverlayPass::drawOutlines(const RenderScene &scene, const RenderView &view)
{
    if (scene.outlineTargets.empty() || outlineShader_.getId() == 0 || view.width == 0 || view.height == 0)
    {
        return;
    }

    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    outlineShader_.use();
    outlineShader_.setVec3("outlineColor", glm::vec3(1.0f, 0.45f, 0.0f));

    const auto drawSelected = [&]() {
        for (const auto &renderable : scene.renderables)
        {
            if (!renderable.model)
            {
                continue;
            }
            if (std::find(scene.outlineTargets.begin(), scene.outlineTargets.end(), renderable.entityId) ==
                scene.outlineTargets.end())
            {
                continue;
            }

            glFrontFace(glm::determinant(glm::mat3(renderable.modelMatrix)) < 0.0f ? GL_CW : GL_CCW);
            outlineShader_.setMat4("mvp", view.viewProjection * renderable.modelMatrix);

            for (auto &mesh : renderable.model->meshes)
            {
                mesh.draw();
            }
        }
        glFrontFace(GL_CCW);
    };

    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    glDisable(GL_DEPTH_TEST);
    outlineShader_.setVec3("clipOffset", glm::vec3(0.0f));
    drawSelected();
    glEnable(GL_DEPTH_TEST);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilMask(0x00);
    glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);

    constexpr glm::vec2 offsets[] = {{-1.0f, -1.0f},
                                     {0.0f, -1.0f},
                                     {1.0f, -1.0f},
                                     {-1.0f, 0.0f},
                                     {1.0f, 0.0f},
                                     {-1.0f, 1.0f},
                                     {0.0f, 1.0f},
                                     {1.0f, 1.0f}};

    constexpr float thicknessPixels = 2.0f;
    const glm::vec2 pixelOffset{2.0f * thicknessPixels / static_cast<float>(view.width),
                                2.0f * thicknessPixels / static_cast<float>(view.height)};

    for (const auto &offset : offsets)
    {
        outlineShader_.setVec3("clipOffset", glm::vec3(offset * pixelOffset, 0.0f));
        drawSelected();
    }

    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void EditorOverlayPass::drawOverlayTriangles(std::span<const OverlayVertex> vertices, const RenderView &view)
{
    if (vertices.empty() || overlayVAO_ == 0 || overlayShader_.getId() == 0)
    {
        return;
    }

    const std::size_t maximum =
        std::min(static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()),
                 static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) / sizeof(OverlayVertex));
    if (vertices.size() % 3 != 0 || vertices.size() > maximum)
    {
        Log::Print("Invalid overlay triangle batch", "EditorOverlayPass", LogType::LOG_ERROR);
        return;
    }

    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    overlayShader_.use();
    overlayShader_.setMat4("viewProjection", view.viewProjection);
    glBindVertexArray(overlayVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVBO_);

    const auto bytes = static_cast<GLsizeiptr>(vertices.size_bytes());
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, vertices.data());

    const auto transparentTriangle = [&](std::size_t first) {
        return vertices[first].color.a < 1.0f || vertices[first + 1].color.a < 1.0f ||
               vertices[first + 2].color.a < 1.0f;
    };

    const auto drawBatch = [&](bool transparent) {
        std::size_t first = 0;
        while (first < vertices.size())
        {
            while (first < vertices.size() && transparentTriangle(first) != transparent)
            {
                first += 3;
            }

            std::size_t end = first;
            while (end < vertices.size() && transparentTriangle(end) == transparent)
            {
                end += 3;
            }

            if (end > first)
            {
                glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first), static_cast<GLsizei>(end - first));
            }
            first = end;
        }
    };

    glDisable(GL_BLEND);
    drawBatch(false);

    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    drawBatch(true);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void EditorOverlayPass::shutdown()
{
    outlineShader_.destroy();
    overlayShader_.destroy();
    if (overlayVAO_ != 0)
    {
        glDeleteVertexArrays(1, &overlayVAO_);
        overlayVAO_ = 0;
    }
    if (overlayVBO_ != 0)
    {
        glDeleteBuffers(1, &overlayVBO_);
        overlayVBO_ = 0;
    }
    billboardShader_.destroy();
    lightGizmoAtlas_.destroy();
    if (billboardVAO_ != 0)
    {
        glDeleteVertexArrays(1, &billboardVAO_);
        billboardVAO_ = 0;
    }
    if (billboardVBO_ != 0)
    {
        glDeleteBuffers(1, &billboardVBO_);
        billboardVBO_ = 0;
    }
}

// <<<< PresentPass >>>>

bool PresentPass::init(RenderContext &)
{
    return true;
}

void PresentPass::execute(RenderContext &ctx, const RenderScene &, const RenderView &view)
{
    ctx.outputFramebuffer().unbind();

    glViewport(0, 0, static_cast<GLsizei>(view.width), static_cast<GLsizei>(view.height));
    glClearColor(view.screenClearColor.r, view.screenClearColor.g, view.screenClearColor.b, view.screenClearColor.a);
    glClear(GL_COLOR_BUFFER_BIT);

    ctx.outputFramebuffer().blitToScreen(view.destX, view.destY, view.width, view.height);
}

void PresentPass::shutdown()
{
}
} // namespace Cthulhu::Rendering