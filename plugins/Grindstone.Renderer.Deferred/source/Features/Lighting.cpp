#include <Common/Logger.hpp>
#include <EngineCore/Assets/AssetManager.hpp>
#include <EngineCore/Assets/PipelineSet/GraphicsPipelineAsset.hpp>
#include <EngineCore/CoreComponents/EnvironmentMap/EnvironmentMapComponent.hpp>
#include <EngineCore/CoreComponents/Lights/DirectionalLightComponent.hpp>
#include <EngineCore/CoreComponents/Lights/PointLightComponent.hpp>
#include <EngineCore/CoreComponents/Lights/SpotLightComponent.hpp>
#include <EngineCore/CoreComponents/Transform/TransformComponent.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include <Grindstone.Renderer.Deferred/include/DeferredRendererCommon.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/Gbuffer.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/Lighting.hpp>

using namespace Grindstone;

static void PerformImageBasedLighting(
	entt::registry& registry,
	GraphicsAPI::CommandBuffer* cmd,
	GraphicsAPI::DescriptorSet* ambientOcclusionDescriptorSet,
	GraphicsPipelineAsset* imageBasedLightingAsset,
	Grindstone::GraphicsAPI::Image*& currentEnvironmentMapImage
) {
	if (imageBasedLightingAsset == nullptr) {
		return;
	}

	GraphicsAPI::GraphicsPipeline* imageBasedLightingPipeline = imageBasedLightingAsset->GetFirstPassPipeline(&vertexLightPositionLayout);
	if (imageBasedLightingPipeline != nullptr) {
		cmd->BeginDebugLabelSection("Image Based Lighting", nullptr);
		cmd->BindGraphicsPipeline(imageBasedLightingPipeline);
		cmd->DrawVertices(3, 0, 1, 0);
		cmd->EndDebugLabelSection();
	}
}

void Renderer::Lighting::Initialize() {
	EngineCore& engineCore = EngineCore::GetInstance();
	GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();
	Assets::AssetManager* assetManager = engineCore.assetManager;

	{
		imageBasedLightingPipelineSet = assetManager->GetAssetReferenceByAddress<GraphicsPipelineAsset>("@CORESHADERS/lighting/ambientIbl");
		pointLightPipelineSet = assetManager->GetAssetReferenceByAddress<GraphicsPipelineAsset>("@CORESHADERS/lighting/point");
		spotLightPipelineSet = assetManager->GetAssetReferenceByAddress<GraphicsPipelineAsset>("@CORESHADERS/lighting/spot");
		directionalLightPipelineSet = assetManager->GetAssetReferenceByAddress<GraphicsPipelineAsset>("@CORESHADERS/lighting/directional");
		brdfLut = assetManager->GetAssetReferenceByAddress<TextureAsset>("@CORESHADERS/textures/ibl_brdf_lut");
	}

	{
		Grindstone::GraphicsAPI::Sampler::CreateInfo screenSamplerCreateInfo{
			.debugName = "Screen Sampler",
			.options = {
				.wrapModeU = GraphicsAPI::TextureWrapMode::Repeat,
				.wrapModeV = GraphicsAPI::TextureWrapMode::Repeat,
				.wrapModeW = GraphicsAPI::TextureWrapMode::Repeat,
				.minFilter = GraphicsAPI::TextureFilter::Linear,
				.magFilter = GraphicsAPI::TextureFilter::Linear,
				.anistropy = 0
			}
		};

		screenSampler = graphicsCore->GetOrCreateSampler(screenSamplerCreateInfo);
	}

	{
		GraphicsAPI::DescriptorSetLayout::Binding ambientOcclusionInputLayoutBinding{
			.bindingId = 0,
			.count = 1,
			.type = GraphicsAPI::BindingType::SampledImage,
			.stages = GraphicsAPI::ShaderStageBit::Fragment
		};

		GraphicsAPI::DescriptorSetLayout::CreateInfo ambientOcclusionInputLayoutCreateInfo{};
		ambientOcclusionInputLayoutCreateInfo.debugName = "Ambient Occlusion Descriptor Set Layout";
		ambientOcclusionInputLayoutCreateInfo.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, &ambientOcclusionInputLayoutBinding, 1u };
		ambientOcclusionDescriptorSetLayout = graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(ambientOcclusionInputLayoutCreateInfo);
	}

	{
		Grindstone::TextureAsset* brdfLutTextureAsset = brdfLut.Get();
		GraphicsAPI::DescriptorSet::Binding aoInputBinding =
			GraphicsAPI::DescriptorSet::Binding::SampledImage(brdfLutTextureAsset != nullptr ? brdfLutTextureAsset->imageView : nullptr);

		GraphicsAPI::DescriptorSet::CreateInfo aoInputCreateInfo{};
		aoInputCreateInfo.debugName = "Ambient Occlusion Descriptor Set";
		aoInputCreateInfo.layout = ambientOcclusionDescriptorSetLayout.Get();
		aoInputCreateInfo.bindingCount = 1u;
		aoInputCreateInfo.bindings = &aoInputBinding;
		ambientOcclusionDescriptorSet = graphicsCore->CreateDescriptorSet(aoInputCreateInfo);
	}
}

void Renderer::Lighting::Bind(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	Grindstone::Renderer::RenderFrameContext& context
) {
	auto gbufferDataResponse = context.blackboard.GetValue<Grindstone::Renderer::GbufferData>();
	if (gbufferDataResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "Lighting Pass: Unable to get Gbuffer: {}", gbufferDataResponse.GetError());
		return;
	}
	Grindstone::Renderer::GbufferData gbufferData = gbufferDataResponse.GetValue();

	auto shadowAtlasResponse = context.blackboard.GetValue<Grindstone::Renderer::RenderGraphBuilderResourceRef>("ShadowAtlasRef");
	if (shadowAtlasResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "Lighting Pass: Unable to get ShadowAtlasRef: {}", shadowAtlasResponse.GetError());
		return;
	}
	Grindstone::Renderer::RenderGraphBuilderResourceRef shadowAtlasRef = shadowAtlasResponse.GetValue();

	auto ambientOcclusionResponse = context.blackboard.GetValue<Grindstone::Renderer::RenderGraphBuilderResourceRef>("AmbientOcclusionBlurred");
	if (ambientOcclusionResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "Lighting Pass: Unable to get AmbientOcclusionBlurred: {}", ambientOcclusionResponse.GetError());
		return;
	}
	Grindstone::Renderer::RenderGraphBuilderResourceRef ambientOcclusionRef = ambientOcclusionResponse.GetValue();

	Renderer::RenderGraphBuilderResourceRef litPassRef = renderGraphBuilder.CreateGraphicsPass<Renderer::RenderGraphBuilderResourceRef>(
		"Lighting Pass",
		MetaRect::Swapchain(),
		[this, shadowAtlasRef, ambientOcclusionRef, &gbufferData](Renderer::GraphicsRenderGraphBuilderPass<Renderer::RenderGraphBuilderResourceRef>& renderPass) -> Renderer::RenderGraphBuilderResourceRef {
			renderPass.ReadExternalSampler(screenSampler.Get());
			renderPass.ReadSampledImage(gbufferData.depthRef);
			renderPass.ReadSampledImage(gbufferData.albedoRef);
			renderPass.ReadSampledImage(gbufferData.normalRef);
			renderPass.ReadSampledImage(gbufferData.specularRoughnessRef);
			renderPass.ReadSampledImage(shadowAtlasRef);
			renderPass.ReadSampledImage(ambientOcclusionRef);
			RenderGraphBuilderResourceRef litImgRef = renderPass.ReadWriteColorAttachment(gbufferData.sceneColorRef);

			return litImgRef;
		},
		[this](
			Grindstone::Math::IntRect2D viewportArea,
			const Renderer::RenderGraphContext& cxt,
			const Grindstone::Renderer::RenderGraphFrameResources& frameResources,
			Renderer::RenderGraphBuilderResourceRef& lightingImageRef
		) {
			GraphicsAPI::CommandBuffer* cmd = cxt.commandBuffer;
			EngineCore& engineCore = EngineCore::GetInstance();
			entt::registry& registry = cxt.worldContextSet->GetEntityRegistry();
			GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();
			Grindstone::WorldContextSet* worldContextSet = cxt.worldContextSet;

			const glm::mat4 bias = glm::mat4(
				0.5f, 0.0f, 0.0f, 0.0f,
				0.0f, 0.5f, 0.0f, 0.0f,
				0.0f, 0.0f, 1.0f, 0.0f,
				0.5f, 0.5f, 0.0f, 1.0f
			);

			GraphicsPipelineAsset* imageBasedLightingAsset = imageBasedLightingPipelineSet.Get();
			if (imageBasedLightingAsset != nullptr) {
				PerformImageBasedLighting(
					registry,
					cmd,
					ambientOcclusionDescriptorSet,
					imageBasedLightingPipelineSet.Get(),
					currentEnvironmentMapImage
				);
			}

			GraphicsPipelineAsset* pointLightAsset = pointLightPipelineSet.Get();
			if (pointLightAsset != nullptr) {
				GraphicsAPI::PipelineLayout* pointLightPipelineLayout = pointLightAsset->GetFirstPassPipelineLayout();
				GraphicsAPI::GraphicsPipeline* pointLightPipeline = pointLightAsset->GetFirstPassPipeline(&vertexLightPositionLayout);
				if (pointLightPipeline != nullptr) {
					cmd->BeginDebugLabelSection("Point Lighting", nullptr);
					cmd->BindGraphicsPipeline(pointLightPipeline);

					auto view = registry.view<const entt::entity, PointLightComponent>();
					view.each(
						[&](const entt::entity entityHandle, PointLightComponent& pointLightComponent) {
							const ECS::Entity entity(entityHandle, worldContextSet);
							PointLightComponent::UniformStruct lightStruct{
								.lightPosition = entity.GetWorldPosition(),
								.lightAttenuationRadius = pointLightComponent.attenuationRadius,
								.lightColor = pointLightComponent.color * pointLightComponent.intensity
							};

							for (size_t i = 0; i < 6; ++i) {
								lightStruct.shadowData[i].shadowMatrix = pointLightComponent.shadowData[i].shadowMatrix;
								lightStruct.shadowData[i].shadowRenderArea = pointLightComponent.shadowData[i].shadowRenderArea;
							}

							pointLightComponent.uniformBufferObject->UploadData(&lightStruct);
							cmd->BindGraphicsDescriptorSet(
								pointLightPipelineLayout,
								&pointLightComponent.descriptorSet,
								2u, // Offset
								1u // Count
							);
							cmd->DrawVertices(3, 0, 1, 0);
						}
					);
					cmd->EndDebugLabelSection();
				}
			}

			GraphicsPipelineAsset* spotLightAsset = spotLightPipelineSet.Get();
			if (spotLightAsset != nullptr) {
				GraphicsAPI::PipelineLayout* spotLightPipelineLayout = spotLightAsset->GetFirstPassPipelineLayout();
				GraphicsAPI::GraphicsPipeline* spotLightPipeline = spotLightAsset->GetFirstPassPipeline(&vertexLightPositionLayout);
				if (spotLightPipeline != nullptr) {
					cmd->BeginDebugLabelSection("Spot Lighting", nullptr);
					cmd->BindGraphicsPipeline(spotLightPipeline);

					auto view = registry.view<const entt::entity, SpotLightComponent>();
					view.each(
						[&](const entt::entity entityHandle, SpotLightComponent& spotLightComponent) {
							const ECS::Entity entity(entityHandle, worldContextSet);

							const SpotLightComponent::UniformStruct lightStruct{
								.shadowMatrix = bias * spotLightComponent.shadowMatrix,
								.position = entity.GetWorldPosition(),
								.attenuationRadius = spotLightComponent.attenuationRadius,
								.direction = entity.GetWorldForward(),
								.innerAngle = glm::cos(glm::radians(spotLightComponent.innerAngle)),
								.color = spotLightComponent.color * spotLightComponent.intensity,
								.outerAngle = glm::cos(glm::radians(spotLightComponent.outerAngle)),
								.shadowRenderArea = spotLightComponent.shadowRenderArea
							};
							spotLightComponent.uniformBufferObject[cxt.swapchainIndex]->UploadData(&lightStruct);

							cmd->BindGraphicsDescriptorSet(
								spotLightPipelineLayout,
								&spotLightComponent.descriptorSet[cxt.swapchainIndex],
								2u, // Offset
								1u // Count
							);
							cmd->DrawVertices(3, 0, 1, 0);
						}
					);
					cmd->EndDebugLabelSection();
				}
			}

			GraphicsPipelineAsset* directionalLightAsset = directionalLightPipelineSet.Get();
			if (directionalLightAsset != nullptr) {
				GraphicsAPI::PipelineLayout* directionalLightPipelineLayout = directionalLightAsset->GetFirstPassPipelineLayout();
				GraphicsAPI::GraphicsPipeline* directionalLightPipeline = directionalLightAsset->GetFirstPassPipeline(&vertexLightPositionLayout);
				if (directionalLightPipeline != nullptr) {
					cmd->BeginDebugLabelSection("Directional Lighting", nullptr);
					cmd->BindGraphicsPipeline(directionalLightPipeline);

					auto view = registry.view<const entt::entity, const TransformComponent, DirectionalLightComponent>();
					view.each(
						[&](const entt::entity entityHandle, const TransformComponent& transformComponent, DirectionalLightComponent& directionalLightComponent) {
							const ECS::Entity entity(entityHandle, worldContextSet);

							DirectionalLightComponent::UniformStruct lightStruct{
								.cameraViewMatrix = directionalLightComponent.debugCameraViewMatrix,
								.color = directionalLightComponent.color * directionalLightComponent.intensity,
								.cascadeCount = directionalLightComponent.cascadeCount,
								.direction = entity.GetWorldForward(),
								.eyePosForShadowing = directionalLightComponent.eyePosForShadowing,
							};

							for (size_t i = 0; i < 8; ++i) {
								glm::mat4 projView = directionalLightComponent.shadowProjViewMatrix[i];
								lightStruct.cascadeDistances[i] = directionalLightComponent.cascadeDistances[i];
								lightStruct.shadowData[i].shadowMatrix = projView;
								lightStruct.shadowData[i].shadowRenderArea = directionalLightComponent.shadowRenderArea[i];
							}

							directionalLightComponent.imageSets[cxt.swapchainIndex].uniformBufferObject->UploadData(&lightStruct);

							cmd->BindGraphicsDescriptorSet(
								directionalLightPipelineLayout,
								&directionalLightComponent
									 .imageSets[cxt.swapchainIndex]
									 .descriptorSet,
								2u, // Offset
								1u // Count
							);
							cmd->DrawVertices(3, 0, 1, 0);
						}
					);
					cmd->EndDebugLabelSection();
				}
			}
		}
	);

	context.blackboard.SetValue<RenderGraphBuilderResourceRef>("SceneColor", litPassRef);
}

Grindstone::Renderer::Lighting::~Lighting() {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

	graphicsCore->DeleteDescriptorSet(ambientOcclusionDescriptorSet);
	graphicsCore->DeleteImage(currentEnvironmentMapImage);
}
