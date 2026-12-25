#include <EngineCore/Scenes/Manager.hpp>
#include <EngineCore/AssetRenderer/AssetRendererManager.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>
#include <EngineCore/CoreComponents/Lights/DirectionalLightComponent.hpp>
#include <EngineCore/CoreComponents/Lights/PointLightComponent.hpp>
#include <EngineCore/CoreComponents/Lights/SpotLightComponent.hpp>
#include <EngineCore/CoreComponents/Tag/TagComponent.hpp>
#include <Common/Console/Cvars.hpp>

#include <Grindstone.Renderer.Deferred/include/DeferredRendererCommon.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/Shadow.hpp>

static Grindstone::Rendering::GeometryRenderStats RenderShadowMap(
	const std::string& passName,
	Grindstone::WorldContextSet* cxtSet,
	Grindstone::Rendering::RenderViewData renderViewData,
	Grindstone::EngineCore& engineCore,
	Grindstone::GraphicsAPI::CommandBuffer* cmd
) {
	Grindstone::GraphicsAPI::ClearAttachment clearAttachment{
		.aspectMask = GraphicsAPI::ImageAspectBits::Depth,
		.clearValue = GraphicsAPI::ClearDepthStencil(1.0f, 0u)
	};

	Grindstone::GraphicsAPI::ClearRect clearRect{
		.rect = renderViewData.renderArea,
		.baseArrayLayer = 0u,
		.layerCount = 1u
	};

	cmd->ClearAttachments(&clearAttachment, 1u, &clearRect, 1u);

	Grindstone::Rendering::AssetRenderQueueContext renderQueueCxt{
		.viewData = renderViewData,
		.registry = cxtSet->GetEntityRegistry(),
		.renderQueueHash = shadowMapRenderPassKey,
		.filter = {}
	};
	return engineCore.assetRendererManager->RenderQueue(passName, cmd, renderQueueCxt);
}

static void RenderPointLightComponent(
	const std::string& passName,
	Grindstone::Math::IntRect2D renderArea,
	Grindstone::GraphicsAPI::CommandBuffer* cmd,
	Grindstone::WorldContextSet* cxtSet,
	const ECS::Entity entity,
	Grindstone::PointLightComponent& pointLightComponent,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback,
	size_t faceIndex
) {
	struct DirectionPair {
		glm::vec3 forward;
		glm::vec3 up;
	};

	const std::array<DirectionPair, 6> directions{
		DirectionPair{ glm::vec3(1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0) },
		DirectionPair{ glm::vec3(-1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0) },
		DirectionPair{ glm::vec3(0.0, 1.0, 0.0), glm::vec3(0.0, 0.0, 1.0) },
		DirectionPair{ glm::vec3(0.0,-1.0, 0.0), glm::vec3(0.0, 0.0,-1.0) },
		DirectionPair{ glm::vec3(0.0, 0.0, 1.0), glm::vec3(0.0,-1.0, 0.0) },
		DirectionPair{ glm::vec3(0.0, 0.0,-1.0), glm::vec3(0.0,-1.0, 0.0) }
	};

	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	const static float fov = glm::radians(90.0f);
	const static float aspectRatio = 1.0f;
	const static float nearDist = 0.1f;
	const float farDist = pointLightComponent.attenuationRadius;

	const glm::vec3 pos = entity.GetWorldPosition();

	glm::mat4 projectionMatrix = glm::perspective(fov, aspectRatio, nearDist, farDist);
	const glm::mat4 viewMatrix = glm::lookAt(pos, pos + directions[faceIndex].forward, directions[faceIndex].up);

	engineCore.GetGraphicsCore()->AdjustPerspective(&projectionMatrix[0][0]);

	const glm::mat4 projView = projectionMatrix * viewMatrix;
	pointLightComponent.shadowData[faceIndex].shadowMatrix = projView;
	pointLightComponent.shadowMapUniformBufferObjects[faceIndex]->UploadData(&projView);
	float shadowAtlasResolutionF = static_cast<float>(shadowAtlasResolution);
	pointLightComponent.shadowData[faceIndex].shadowRenderArea = Math::Rect2D(
		static_cast<float>(renderArea.offset.x) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.offset.y) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.extent.x) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.extent.y) / shadowAtlasResolutionF
	);
	engineCore.assetRendererManager->SetEngineDescriptorSet(pointLightComponent.shadowMapDescriptorSets[faceIndex]);

	Grindstone::Rendering::RenderViewData renderViewData{
		.projectionMatrix = projectionMatrix,
		.viewMatrix = viewMatrix,
		.renderArea = renderArea
	};

	Grindstone::Rendering::GeometryRenderStats stats = RenderShadowMap(passName, cxtSet, renderViewData, engineCore, cmd);
	pushGeometryRenderingStatsCallback(stats);
}

static void RenderSpotLightComponent(
	const std::string& passName,
	Grindstone::Math::IntRect2D renderArea,
	Grindstone::GraphicsAPI::CommandBuffer* cmd,
	Grindstone::WorldContextSet* cxtSet,
	const ECS::Entity entity,
	Grindstone::SpotLightComponent& spotLightComponent,
	uint8_t imageIndex,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback
) {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	float fov = glm::radians(spotLightComponent.outerAngle * 2.0f);
	float aspectRatio = 1.0f;
	float nearDist = 0.1f;
	float farDist = spotLightComponent.attenuationRadius;

	const glm::vec3 forwardVector = entity.GetWorldForward();
	const glm::vec3 pos = entity.GetWorldPosition();

	glm::mat4 projectionMatrix = glm::perspective(fov, aspectRatio, nearDist, farDist);
	const glm::mat4 viewMatrix = glm::lookAt(pos, pos + forwardVector, entity.GetWorldUp());

	engineCore.GetGraphicsCore()->AdjustPerspective(&projectionMatrix[0][0]);

	spotLightComponent.shadowMatrix = projectionMatrix * viewMatrix;
	spotLightComponent.shadowMapUniformBufferObject[imageIndex]->UploadData(&spotLightComponent.shadowMatrix);
	float shadowAtlasResolutionF = static_cast<float>(shadowAtlasResolution);
	spotLightComponent.shadowRenderArea = Math::Rect2D(
		static_cast<float>(renderArea.offset.x) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.offset.y) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.extent.x) / shadowAtlasResolutionF,
		static_cast<float>(renderArea.extent.y) / shadowAtlasResolutionF
	);
	engineCore.assetRendererManager->SetEngineDescriptorSet(spotLightComponent.shadowMapDescriptorSet[imageIndex]);

	Grindstone::Rendering::RenderViewData renderViewData{
		.projectionMatrix = projectionMatrix,
		.viewMatrix = viewMatrix,
		.renderArea = renderArea
	};

	Grindstone::Rendering::GeometryRenderStats stats = RenderShadowMap(passName, cxtSet, renderViewData, engineCore, cmd);
	pushGeometryRenderingStatsCallback(stats);
}

static std::array<glm::vec4, 8> GetFrustumCornersWorldSpace(const glm::mat4& proj, const glm::mat4& view) {
	const auto inv = glm::inverse(proj * view);

	std::array<glm::vec4, 8> frustumCorners{};
	for (uint32_t x = 0; x < 2; ++x) {
		for (uint32_t y = 0; y < 2; ++y) {
			for (uint32_t z = 0; z < 2; ++z) {
				const glm::vec4 pt = inv * glm::vec4(2.0f * x - 1.0f, 2.0f * y - 1.0f, static_cast<float>(z), 1.0f);

				uint32_t index = z * 4 + y * 2 + x;
				frustumCorners[index] = (pt / pt.w);
			}
		}
	}

	return frustumCorners;
}

static std::tuple<glm::mat4, glm::mat4> GenerateCascadeMatrixFromCorners(
	const std::array<glm::vec4, 8>& cascadeFrustumCorners,
	const float cascadeSphereRadius, 
	const glm::vec3 cameraFrustumCenter,
	const glm::vec3 lightDir
) {
	glm::vec3 up = glm::vec3(0, 1, 0);

	if (abs(glm::dot(up, lightDir)) > 0.99f) {
		up = glm::vec3(0, 0, 1);
	}

	const float zMultiplier = 128.0f;

	const glm::mat4 lightView = glm::lookAt(
		cameraFrustumCenter - lightDir * cascadeSphereRadius * 16.0f,
		cameraFrustumCenter,
		up
	);

	glm::mat4 lightProjection = glm::ortho<float>(
		-cascadeSphereRadius,
		cascadeSphereRadius,
		-cascadeSphereRadius,
		cascadeSphereRadius,
		-cascadeSphereRadius * zMultiplier,
		cascadeSphereRadius * zMultiplier
	);

	return { lightProjection, lightView };
}

static std::array<glm::vec4, 8> GetCascadeFrustumCorners(const std::array<glm::vec4, 8>& cameraFrustumCorners, float cascadeNearFactor, float cascadeFarFactor) {
	const std::array<glm::vec4, 8> transformedCorners{
		glm::mix(cameraFrustumCorners[0], cameraFrustumCorners[4], cascadeNearFactor),
		glm::mix(cameraFrustumCorners[1], cameraFrustumCorners[5], cascadeNearFactor),
		glm::mix(cameraFrustumCorners[2], cameraFrustumCorners[6], cascadeNearFactor),
		glm::mix(cameraFrustumCorners[3], cameraFrustumCorners[7], cascadeNearFactor),
		glm::mix(cameraFrustumCorners[0], cameraFrustumCorners[4], cascadeFarFactor),
		glm::mix(cameraFrustumCorners[1], cameraFrustumCorners[5], cascadeFarFactor),
		glm::mix(cameraFrustumCorners[2], cameraFrustumCorners[6], cascadeFarFactor),
		glm::mix(cameraFrustumCorners[3], cameraFrustumCorners[7], cascadeFarFactor)
	};

	return transformedCorners;
}

static std::tuple<glm::mat4, glm::mat4> GenerateCascadeProjectionViewMatrix(
	const std::array<glm::vec4, 8>& cameraFrustumCorners,
	const glm::vec3 lightDirection,
	const float cascadeNearFactor,
	const float cascadeFarFactor
) {
	const std::array<glm::vec4, 8> cascadeFrustumCorners = GetCascadeFrustumCorners(cameraFrustumCorners, cascadeNearFactor, cascadeFarFactor);

	// TODO: We can probably find a better center than this.
	float radius = 0.0f;
	glm::vec3 cameraFrustumCenter = glm::vec3(0, 0, 0);
	for (const glm::vec4& v : cascadeFrustumCorners) {
		cameraFrustumCenter += glm::vec3(v);
	}
	cameraFrustumCenter /= cascadeFrustumCorners.size();

	for (const glm::vec4& corner : cascadeFrustumCorners) {
		radius = glm::max(radius, glm::length(glm::vec3(corner) - cameraFrustumCenter));
	}

	return GenerateCascadeMatrixFromCorners(cascadeFrustumCorners, radius, cameraFrustumCenter, lightDirection);
}

static void RenderDirectionalLightComponent(
	const std::string& passName,
	Grindstone::Math::IntRect2D renderArea,
	Grindstone::GraphicsAPI::CommandBuffer* cmd,
	Grindstone::WorldContextSet* cxtSet,
	const ECS::Entity entity,
	Grindstone::DirectionalLightComponent& directionalLightComponent,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback,
	const glm::mat4& lightProjectionMatrix,
	const glm::mat4& lightViewMatrix,
	uint8_t imageIndex,
	uint32_t cascadeIndex
) {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	engineCore.assetRendererManager->SetEngineDescriptorSet(directionalLightComponent.imageSets[imageIndex].shadowMapDescriptorSets[cascadeIndex]);
	Grindstone::Rendering::RenderViewData renderViewData{
		.projectionMatrix = lightProjectionMatrix,
		.viewMatrix = lightViewMatrix,
		.renderArea = renderArea
	};

	Grindstone::Rendering::GeometryRenderStats stats = RenderShadowMap(passName, cxtSet, renderViewData, engineCore, cmd);
	pushGeometryRenderingStatsCallback(stats);
}

static Grindstone::Renderer::RenderGraphBuilderResourceRef AddSpotShadowPass(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	const std::string& entityName,
	Grindstone::Renderer::RenderGraphBuilderResourceRef shadowAtlasRef,
	Grindstone::Renderer::MetaRect renderingArea,
	ECS::Entity entity,
	Grindstone::SpotLightComponent& spotLightComponent,
	uint8_t imageIndex,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback
) {
	std::string passName = std::format("'{}' Shadow Pass Spot", entityName.c_str());
	return renderGraphBuilder.CreateGraphicsPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>(
		passName.c_str(),
		renderingArea,
		[shadowAtlasRef](Renderer::GraphicsRenderGraphBuilderPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>& renderPass) -> Grindstone::Renderer::RenderGraphBuilderResourceRef {
			Grindstone::Renderer::RenderGraphBuilderResourceRef ref = renderPass.WriteDepthStencilAttachment(
				shadowAtlasRef,
				GraphicsAPI::LoadOp::Load,
				Grindstone::GraphicsAPI::ClearDepthStencil(1.0f, 0u)
			);

			return ref;
		},
		[entity, &spotLightComponent, pushGeometryRenderingStatsCallback, imageIndex, passName](
			Grindstone::Math::IntRect2D viewportArea,
			const Renderer::RenderGraphContext& cxt,
			const Grindstone::Renderer::RenderGraphFrameResources& frameResources,
			Grindstone::Renderer::RenderGraphBuilderResourceRef& data
		) {
			RenderSpotLightComponent(
				passName,
				viewportArea,
				cxt.commandBuffer,
				cxt.worldContextSet,
				entity,
				spotLightComponent,
				imageIndex,
				pushGeometryRenderingStatsCallback
			);
		}
	);
}

static Grindstone::Renderer::RenderGraphBuilderResourceRef AddPointShadowPass(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	const std::string& entityName,
	Grindstone::Renderer::RenderGraphBuilderResourceRef shadowAtlasRef,
	Grindstone::Renderer::MetaRect renderingArea,
	ECS::Entity entity,
	Grindstone::PointLightComponent& pointLightComponent,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback,
	size_t faceIndex
) {
	std::string passName = std::format("'{}' Shadow Pass Point {}", entityName.c_str(), faceIndex);
	return renderGraphBuilder.CreateGraphicsPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>(
		passName.c_str(),
		renderingArea,
		[shadowAtlasRef](Renderer::GraphicsRenderGraphBuilderPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>& renderPass) -> Grindstone::Renderer::RenderGraphBuilderResourceRef {
			Grindstone::Renderer::RenderGraphBuilderResourceRef ref = renderPass.WriteDepthStencilAttachment(
				shadowAtlasRef,
				GraphicsAPI::LoadOp::Load,
				Grindstone::GraphicsAPI::ClearDepthStencil(1.0f, 0u)
			);

			return ref;
		},
		[entity, &pointLightComponent, faceIndex, pushGeometryRenderingStatsCallback, passName](
			Grindstone::Math::IntRect2D viewportArea,
			const Renderer::RenderGraphContext& cxt,
			const Grindstone::Renderer::RenderGraphFrameResources& frameResources,
			Grindstone::Renderer::RenderGraphBuilderResourceRef& data
		) {
			RenderPointLightComponent(
				passName,
				viewportArea,
				cxt.commandBuffer,
				cxt.worldContextSet,
				entity,
				pointLightComponent,
				pushGeometryRenderingStatsCallback,
				faceIndex
			);
		}
	);
}

static Grindstone::Renderer::RenderGraphBuilderResourceRef AddDirectionalShadowPass(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	const std::string& entityName,
	Grindstone::Renderer::RenderGraphBuilderResourceRef shadowAtlasRef,
	Grindstone::Renderer::MetaRect renderingArea,
	ECS::Entity entity,
	Grindstone::DirectionalLightComponent& directionalLight,
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> pushGeometryRenderingStatsCallback,
	const glm::mat4& lightProjectionMatrix,
	const glm::mat4& lightViewMatrix,
	uint8_t imageIndex,
	uint32_t cascadeIndex
) {
	std::string passName = std::format("'{}' Shadow Pass Directional Cascade {}", entityName.c_str(), cascadeIndex);
	return renderGraphBuilder.CreateGraphicsPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>(
		passName.c_str(),
		renderingArea,
		[shadowAtlasRef](Renderer::GraphicsRenderGraphBuilderPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>& renderPass) -> Grindstone::Renderer::RenderGraphBuilderResourceRef {
			Grindstone::Renderer::RenderGraphBuilderResourceRef ref = renderPass.WriteDepthStencilAttachment(
				shadowAtlasRef,
				GraphicsAPI::LoadOp::Load,
				Grindstone::GraphicsAPI::ClearDepthStencil(1.0f, 0u)
			);

			return ref;
		},
		[entity, &directionalLight, lightProjectionMatrix, lightViewMatrix, pushGeometryRenderingStatsCallback, imageIndex, cascadeIndex, passName](
			Grindstone::Math::IntRect2D viewportArea,
			const Renderer::RenderGraphContext& cxt,
			const Grindstone::Renderer::RenderGraphFrameResources& frameResources,
			Grindstone::Renderer::RenderGraphBuilderResourceRef& data
		) {
			RenderDirectionalLightComponent(
				passName,
				viewportArea,
				cxt.commandBuffer,
				cxt.worldContextSet,
				entity,
				directionalLight,
				pushGeometryRenderingStatsCallback,
				lightProjectionMatrix,
				lightViewMatrix,
				imageIndex,
				cascadeIndex
			);
		}
	);
}

static float GetCascadePlane(const uint32_t cascadeIndex, const uint32_t cascadeCount) {
	const float factor = static_cast<float>(cascadeIndex) / (cascadeCount + 1);
	return factor * factor;
}

void Grindstone::Renderer::Shadow::Initialize() {
	// Static so that we only create one CVAR, not one per camera/RenderPass.
	static bool isFreezeCvarCreated = false;
	if (!isFreezeCvarCreated) {
		isFreezeCvarCreated = true;
		Grindstone::CvarSystem* cvarSystem = Grindstone::CvarSystem::GetInstance();
		cvarSystem->CreateBooleanCvar("render.lights.freezeCsm", "Freeze Cascaded Shadow Map cascade generation.", false, false);
	}
}

void Grindstone::Renderer::Shadow::Bind(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	Grindstone::Renderer::RenderFrameContext& context
) {
	for (const RenderFrameViewContext& view : context.views) {
		const glm::vec3& eyePos = view.eyePos;
		const glm::mat4& cameraProjectionMatrix = view.projectionMatrix;
		const glm::mat4& cameraViewMatrix = view.viewMatrix;
		Grindstone::WorldContextSet& worldContextSet = context.worldContextSet;
		uint8_t imageIndex = context.imageIndex;

		auto pushGeometryRenderingStatsCallback = context.blackboard.GetValue<std::function<void(const Grindstone::Rendering::GeometryRenderStats&)>>("PushGeometryRenderingStatsCallback").GetValue();

		Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();

		uint32_t totalShadowMapCount = 0;

		entt::registry& registry = worldContextSet.GetEntityRegistry();
		Renderer::RenderGraphBuilderResourceRef shadowAtlasRef = renderGraphBuilder.AddImage(attachmentShadowDepthStencil, Renderer::invalidPassId);
		auto spotLightView = registry.view<const entt::entity, Grindstone::TagComponent, Grindstone::SpotLightComponent>();
		auto directionalLightView = registry.view<const entt::entity, Grindstone::TagComponent, Grindstone::DirectionalLightComponent>();
		auto pointLightView = registry.view<const entt::entity, Grindstone::TagComponent, Grindstone::PointLightComponent>();

		// I think reusing the view is faster than pulling a separate view without the tag component for this but I'm not sure.
		spotLightView.each(
			[&totalShadowMapCount](const entt::entity entityHandle, Grindstone::TagComponent&, const Grindstone::SpotLightComponent& spotLightComponent) {
				++totalShadowMapCount;
			}
		);

		directionalLightView.each(
			[&totalShadowMapCount](const entt::entity entityHandle, Grindstone::TagComponent&, const Grindstone::DirectionalLightComponent& directionalLightComponent) {
				totalShadowMapCount += directionalLightComponent.cascadeCount;
			}
		);

		pointLightView.each(
			[&totalShadowMapCount](const entt::entity entityHandle, Grindstone::TagComponent&, const Grindstone::PointLightComponent& pointLightComponent) {
				totalShadowMapCount += 6;
			}
		);

		PrepareAtlas(totalShadowMapCount);

		spotLightView.each(
			[this, &renderGraphBuilder, &shadowAtlasRef, &worldContextSet, imageIndex, pushGeometryRenderingStatsCallback](const entt::entity entityHandle, const Grindstone::TagComponent& tag, Grindstone::SpotLightComponent& spotLightComponent) {
				const ECS::Entity entity = ECS::Entity(entityHandle, &worldContextSet);
				Grindstone::Math::IntRect2D renderArea;
				if (GetAtlasRenderArea(renderArea)) {
					Grindstone::Renderer::MetaRect metaRect = MetaRect::Pixels(
						static_cast<uint32_t>(renderArea.offset.x),
						static_cast<uint32_t>(renderArea.offset.y),
						renderArea.extent.x,
						renderArea.extent.y
					);
					shadowAtlasRef = AddSpotShadowPass(renderGraphBuilder, tag.tag, shadowAtlasRef, metaRect, entity, spotLightComponent, imageIndex, pushGeometryRenderingStatsCallback);
				}
			}
		);

		Grindstone::CvarSystem* cvarSystem = Grindstone::CvarSystem::GetInstance();
		bool isFrozen = cvarSystem->GetBoolCvar(cvarSystem->GetCvar("render.lights.freezeCsm"_hash)->arrayIndex);
		if (!isFrozen) {
			const std::array<glm::vec4, 8> cameraFrustumCorners = GetFrustumCornersWorldSpace(cameraProjectionMatrix, cameraViewMatrix);

			float projection_43 = cameraProjectionMatrix[3][2];
			float projection_33 = cameraProjectionMatrix[2][2];
			float nearDistance = projection_43 / (projection_33);
			float farDistance = projection_43 / (projection_33 + 1.0f);

			// TODO: Storing these matrices kind of breaks things when we have multiple cameras viewing multiple lights.
			directionalLightView.each(
				[this, imageIndex, &renderGraphBuilder, &shadowAtlasRef, &cameraFrustumCorners, &cameraProjectionMatrix, &cameraViewMatrix, &worldContextSet, eyePos, nearDistance, farDistance](
					const entt::entity entityHandle,
					const Grindstone::TagComponent& tag,
					DirectionalLightComponent& directionalLightComponent
				) {
					directionalLightComponent.eyePosForShadowing = eyePos;
					directionalLightComponent.debugCameraProjectionMatrix = cameraProjectionMatrix;
					directionalLightComponent.debugCameraViewMatrix = cameraViewMatrix;
					const ECS::Entity entity = ECS::Entity(entityHandle, &worldContextSet);
					uint32_t cascadeCount = glm::clamp(directionalLightComponent.cascadeCount, 0u, 8u);

					float cascadeDistances[9]{};
					for (size_t cascadeIndex = 0; cascadeIndex <= cascadeCount; ++cascadeIndex) {
						cascadeDistances[cascadeIndex] = GetCascadePlane(cascadeIndex, cascadeCount - 1);
					}

					const Math::Float3 lightDirection = entity.GetWorldForward();
					for (size_t cascadeIndex = 0; cascadeIndex < cascadeCount; ++cascadeIndex) {
						auto [lightProjectionMatrix, lightViewMatrix] = GenerateCascadeProjectionViewMatrix(
							cameraFrustumCorners,
							lightDirection,
							cascadeDistances[cascadeIndex + 0],
							cascadeDistances[cascadeIndex + 1]
						);

						directionalLightComponent.debugShadowProjectionMatrix[cascadeIndex] = lightProjectionMatrix;
						Grindstone::EngineCore::GetInstance().GetGraphicsCore()->AdjustPerspective(&lightProjectionMatrix[0][0]);

						float cascadeDistance = glm::mix(nearDistance, farDistance, cascadeDistances[cascadeIndex + 1]);
						directionalLightComponent.cascadeDistances[cascadeIndex] = cascadeDistance;
						directionalLightComponent.shadowProjectionMatrix[cascadeIndex] = lightProjectionMatrix;
						directionalLightComponent.shadowViewMatrix[cascadeIndex] = lightViewMatrix;
						directionalLightComponent.shadowProjViewMatrix[cascadeIndex] = lightProjectionMatrix * lightViewMatrix;
						directionalLightComponent.imageSets[imageIndex].shadowMapUniformBufferObjects[cascadeIndex]->UploadData(&directionalLightComponent.shadowProjViewMatrix[cascadeIndex]);
					}
				}
			);
		}

		directionalLightView.each(
			[this, imageIndex, &renderGraphBuilder, &shadowAtlasRef, &worldContextSet, pushGeometryRenderingStatsCallback](
				const entt::entity entityHandle,
				const Grindstone::TagComponent& tag,
				DirectionalLightComponent& directionalLightComponent
			) {
				const ECS::Entity entity = ECS::Entity(entityHandle, &worldContextSet);

				Grindstone::Math::IntRect2D renderArea;
				// TODO: should freeze cascadeCount
				for (size_t cascadeIndex = 0; cascadeIndex < directionalLightComponent.cascadeCount; ++cascadeIndex) {
					if (GetAtlasRenderArea(renderArea)) {
						Grindstone::Renderer::MetaRect metaRect = MetaRect::Pixels(
							static_cast<uint32_t>(renderArea.offset.x),
							static_cast<uint32_t>(renderArea.offset.y),
							renderArea.extent.x,
							renderArea.extent.y
						);

						float shadowAtlasResolutionF = static_cast<float>(shadowAtlasResolution);
						directionalLightComponent.shadowRenderArea[cascadeIndex] = Math::Rect2D(
							static_cast<float>(renderArea.offset.x) / shadowAtlasResolutionF,
							static_cast<float>(renderArea.offset.y) / shadowAtlasResolutionF,
							static_cast<float>(renderArea.extent.x) / shadowAtlasResolutionF,
							static_cast<float>(renderArea.extent.y) / shadowAtlasResolutionF
						);

						const glm::mat4& lightProjectionMatrix = directionalLightComponent.shadowProjectionMatrix[cascadeIndex];
						const glm::mat4& lightViewMatrix = directionalLightComponent.shadowViewMatrix[cascadeIndex];
						shadowAtlasRef = AddDirectionalShadowPass(renderGraphBuilder, tag.tag, shadowAtlasRef, metaRect, entity, directionalLightComponent, pushGeometryRenderingStatsCallback, lightProjectionMatrix, lightViewMatrix, imageIndex, cascadeIndex);
					}
				}
			}
		);

		pointLightView.each(
			[this, &renderGraphBuilder, &shadowAtlasRef, &worldContextSet, pushGeometryRenderingStatsCallback](const entt::entity entityHandle, const Grindstone::TagComponent& tag, Grindstone::PointLightComponent& pointLightComponent) {
				const ECS::Entity entity = ECS::Entity(entityHandle, &worldContextSet);
				Grindstone::Math::IntRect2D renderArea;
				for (size_t i = 0; i < 6; ++i) {
					if (GetAtlasRenderArea(renderArea)) {
						Grindstone::Renderer::MetaRect metaRect = MetaRect::Pixels(
							static_cast<uint32_t>(renderArea.offset.x),
							static_cast<uint32_t>(renderArea.offset.y),
							renderArea.extent.x,
							renderArea.extent.y
						);
						shadowAtlasRef = AddPointShadowPass(renderGraphBuilder, tag.tag, shadowAtlasRef, metaRect, entity, pointLightComponent, pushGeometryRenderingStatsCallback, i);
					}
				}
			}
		);

		context.blackboard.SetValue<Grindstone::Renderer::RenderGraphBuilderResourceRef>("ShadowAtlasRef", shadowAtlasRef);
	}
}

void Grindstone::Renderer::Shadow::PrepareAtlas(uint32_t totalShadowMapCount) {
	currentAtlasIndex = 0;

	maxAtlasCount = 1;
	shadowResolution = shadowAtlasResolution;

	for (uint32_t i = 1; i < 16; i *= 2) {
		maxAtlasCount = i * i;
		if (maxAtlasCount >= totalShadowMapCount) {
			shadowResolution = shadowAtlasResolution / i;
			break;
		}
	}
}

bool Grindstone::Renderer::Shadow::GetAtlasRenderArea(Grindstone::Math::IntRect2D& rect) {
	if (currentAtlasIndex > maxAtlasCount) {
		GS_ASSERT_ENGINE_WITH_MESSAGE(false, "Too many shadows! {} found, {} maximum expected.", currentAtlasIndex, maxAtlasCount);
		return false;
	}

	int32_t x = (currentAtlasIndex * shadowResolution) % shadowAtlasResolution;
	int32_t y = shadowResolution * ((currentAtlasIndex * shadowResolution) / shadowAtlasResolution);

	rect = Grindstone::Math::IntRect2D(x, y, shadowResolution, shadowResolution);
	++currentAtlasIndex;

	return true;
}
