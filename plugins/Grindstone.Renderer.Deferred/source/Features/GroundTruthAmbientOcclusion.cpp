#include <glm/glm.hpp>

#include <EngineCore/Assets/AssetManager.hpp>
#include <Common/Graphics/Core.hpp>

#include <Grindstone.Renderer.Deferred/include/Features/Gbuffer.hpp>
#include <Grindstone.Renderer.Deferred/include/DeferredRendererCommon.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/GroundTruthAmbientOcclusion.hpp>
#include <Common/Logger.hpp>

using namespace Grindstone::Renderer;

#define XE_GTAO_DEPTH_MIP_LEVELS						5
#define XE_GTAO_DEFAULT_RADIUS_MULTIPLIER               (1.457f)  // allows us to use different value as compared to ground truth radius to counter inherent screen space biases
#define XE_GTAO_DEFAULT_FALLOFF_RANGE                   (0.615f)  // distant samples contribute less
#define XE_GTAO_DEFAULT_SAMPLE_DISTRIBUTION_POWER       (2.0f)  // small crevices more important than big surfaces
#define XE_GTAO_DEFAULT_THIN_OCCLUDER_COMPENSATION      (0.0f)  // the new 'thickness heuristic' approach
#define XE_GTAO_DEFAULT_FINAL_VALUE_POWER               (2.2f)  // modifies the final ambient occlusion value using power function - this allows some of the above heuristics to do different things
#define XE_GTAO_DEFAULT_DEPTH_MIP_SAMPLING_OFFSET       (3.30f)  // main trade-off between performance (memory bandwidth) and quality (temporal stability is the first affected, thin objects next)

#define XE_GTAO_OCCLUSION_TERM_SCALE                    (1.5f)      // for packing in UNORM (because raw, pre-denoised occlusion term can overshoot 1 but will later average out to 1)

struct GTAOConstants {
	glm::ivec2 ViewportSize;
	glm::vec2 ViewportPixelSize;	// .zw == 1.0 / ViewportSize.xy

	glm::vec2 DepthUnpackConsts;
	glm::vec2 CameraTanHalfFOV;

	glm::vec2 NDCToViewMul;
	glm::vec2 NDCToViewAdd;

	glm::vec2 NDCToViewMul_x_PixelSize;
	float EffectRadius = 0.5f;	 // world (viewspace) maximum size of the shadow
	float EffectFalloffRange = XE_GTAO_DEFAULT_FALLOFF_RANGE;

	float RadiusMultiplier = XE_GTAO_DEFAULT_RADIUS_MULTIPLIER;
	float Padding0;
	float FinalValuePower = XE_GTAO_DEFAULT_FINAL_VALUE_POWER;
	float DenoiseBlurBeta = 1.2f;

	float SampleDistributionPower = XE_GTAO_DEFAULT_SAMPLE_DISTRIBUTION_POWER;
	float ThinOccluderCompensation = XE_GTAO_DEFAULT_THIN_OCCLUDER_COMPENSATION;
	float DepthMIPSamplingOffset = XE_GTAO_DEFAULT_DEPTH_MIP_SAMPLING_OFFSET;
	int NoiseIndex = 0;	 // frameIndex % 64 if using TAA or 0 otherwise
	glm::mat4 viewMatrix;
};

Grindstone::Renderer::ImageDescription gtaoPrefilteredDepthImageDesc{
	.name = "GTAO Prefiltered Depth Image",
	.size = MetaSize2D::Viewport(),
	.mipLevels = XE_GTAO_DEPTH_MIP_LEVELS,
	.format = Grindstone::GraphicsAPI::Format::R32_SFLOAT,
	.imageUsage =
		Grindstone::GraphicsAPI::ImageUsageFlags::Sampled |
		Grindstone::GraphicsAPI::ImageUsageFlags::Storage
};

Grindstone::Renderer::ImageDescription gtaoAmbientImageDesc{
	.name = "GTAO Ambient Occlusion Image",
	.size = MetaSize2D::Viewport(),
	.format = Grindstone::GraphicsAPI::Format::R32_UINT ,
	.imageUsage =
		Grindstone::GraphicsAPI::ImageUsageFlags::Sampled |
		Grindstone::GraphicsAPI::ImageUsageFlags::Storage
};

Grindstone::Renderer::ImageDescription gtaoEdgesImageDesc{
	.name = "GTAO Edges Image",
	.size = MetaSize2D::Viewport(),
	.format = Grindstone::GraphicsAPI::Format::R8_UNORM,
	.imageUsage =
		Grindstone::GraphicsAPI::ImageUsageFlags::Sampled |
		Grindstone::GraphicsAPI::ImageUsageFlags::Storage
};

Grindstone::Renderer::ImageDescription gtaodDenoisedImageDesc{
	.name = "GTAO Denoised Image",
	.size = MetaSize2D::Viewport(),
	.format = Grindstone::GraphicsAPI::Format::R32_UINT,
	.imageUsage =
		Grindstone::GraphicsAPI::ImageUsageFlags::Sampled |
		Grindstone::GraphicsAPI::ImageUsageFlags::Storage
};

void Grindstone::Renderer::GroundTruthAmbientOcclusion::Initialize() {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

	prefilterPipelineSet = engineCore.assetManager->GetAssetReferenceByAddress<ComputePipelineAsset>("@CORESHADERS/postProcessing/gtaoPrefilterDepth");
	mainPipelineSet = engineCore.assetManager->GetAssetReferenceByAddress<ComputePipelineAsset>("@CORESHADERS/postProcessing/gtaoUltra");
	denoisePipelineSet = engineCore.assetManager->GetAssetReferenceByAddress<ComputePipelineAsset>("@CORESHADERS/postProcessing/gtaoDenoisePass");

	Grindstone::GraphicsAPI::Sampler::CreateInfo screenSamplerCreateInfo{
		.debugName = "GTAO Screen Sampler",
		.options = {
			.wrapModeU = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.wrapModeV = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.wrapModeW = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.minFilter = GraphicsAPI::TextureFilter::Nearest,
			.magFilter = GraphicsAPI::TextureFilter::Nearest,
			.anistropy = 0
		}
	};
	screenSampler = engineCore.GetGraphicsCore()->GetOrCreateSampler(screenSamplerCreateInfo);

	
	GraphicsAPI::Buffer::CreateInfo gtaoStageBufferCreateInfo{
		.debugName = "GTAO Configuration Staging Buffer",
		.bufferSize = sizeof(GTAOConstants),
		.bufferUsage =
			GraphicsAPI::BufferUsage::TransferDst |
			GraphicsAPI::BufferUsage::TransferSrc |
			GraphicsAPI::BufferUsage::Uniform,
		.memoryUsage = GraphicsAPI::MemoryUsage::CPUToGPU
	};
	
	GraphicsAPI::Buffer::CreateInfo gtaoBufferCreateInfo{
		.bufferSize = sizeof(GTAOConstants),
		.bufferUsage =
			GraphicsAPI::BufferUsage::TransferDst |
			GraphicsAPI::BufferUsage::TransferSrc |
			GraphicsAPI::BufferUsage::Uniform,
		.memoryUsage = GraphicsAPI::MemoryUsage::GPUOnly
	};

	GraphicsAPI::DescriptorSetLayout::Binding descriptorLayoutBindings{
		.bindingId = 0u,
		.count = 1u,
		.type = GraphicsAPI::BindingType::UniformBuffer,
		.stages = GraphicsAPI::ShaderStageBit::Compute
	};
	GraphicsAPI::DescriptorSetLayout::CreateInfo gtaoDescriptorSetLayoutCreateInfo{
		.debugName = "GTAO Data Descriptor Set Layout",
		.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, &descriptorLayoutBindings, 1u }
	};
	descriptorSetLayout = graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(gtaoDescriptorSetLayoutCreateInfo);

	GraphicsAPI::DescriptorSet::Binding descriptorBindings(nullptr, GraphicsAPI::BindingType::UniformBuffer, 1u);

	GraphicsAPI::DescriptorSet::CreateInfo gtaoDescriptorSetCreateInfo{
		.layout = descriptorSetLayout.Get(),
		.bindings = &descriptorBindings,
		.bindingCount = 1u
	};

	gtaoDescriptorSetCreateInfo.debugName = "GTAO Staging Descriptor Set";
	descriptorBindings.itemPtr = configurationStagingBuffer;
	configurationStagingBuffer = graphicsCore->CreateBuffer(gtaoStageBufferCreateInfo);
	stagingDescriptorSet = graphicsCore->CreateDescriptorSet(gtaoDescriptorSetCreateInfo);

	for (size_t imageSetIndex = 0; imageSetIndex < imageSets.size(); ++imageSetIndex) {
		ImageSet& imageSet = imageSets[imageSetIndex];

		std::string dataBufferName = std::format("GTAO Configuration Buffer [{}]", imageSetIndex);
		std::string descriptorSetName = std::format("GTAO Descriptor Set [{}]", imageSetIndex);
		gtaoBufferCreateInfo.debugName = dataBufferName.c_str();
		gtaoDescriptorSetCreateInfo.debugName = descriptorSetName.c_str();

		imageSet.configurationBuffer = graphicsCore->CreateBuffer(gtaoBufferCreateInfo);
		descriptorBindings.itemPtr = imageSet.configurationBuffer;
		imageSet.descriptorSet = graphicsCore->CreateDescriptorSet(gtaoDescriptorSetCreateInfo);
	}
}

void Grindstone::Renderer::GroundTruthAmbientOcclusion::Bind(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	Grindstone::Renderer::RenderFrameContext& context
) {
	uint32_t imageIndex = context.imageIndex;
	Grindstone::Math::Uint2 size = context.imageSize;
	
	auto gbufferDataResponse = context.blackboard.GetValue<Grindstone::Renderer::GbufferData>();
	if (gbufferDataResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "ScreenSpaceReflections: Unable to get Gbuffer: {}", gbufferDataResponse.GetError());
		return;
	}
	Grindstone::Renderer::GbufferData gbufferData = gbufferDataResponse.GetValue();

	Grindstone::ComputePipelineAsset* prefilterPipelineAsset = prefilterPipelineSet.Get();
	Grindstone::ComputePipelineAsset* mainPipelineAsset = mainPipelineSet.Get();
	Grindstone::ComputePipelineAsset* denoisePipelineAsset = denoisePipelineSet.Get();
	if (prefilterPipelineAsset == nullptr ||
		mainPipelineAsset == nullptr ||
		denoisePipelineAsset == nullptr) {
		return;
	}

	Grindstone::GraphicsAPI::ComputePipeline* prefilterPipeline = prefilterPipelineAsset->GetPipeline();
	Grindstone::GraphicsAPI::ComputePipeline* mainPipeline = mainPipelineAsset->GetPipeline();
	Grindstone::GraphicsAPI::ComputePipeline* denoisePipeline = denoisePipelineAsset->GetPipeline();
	if (prefilterPipeline == nullptr || mainPipeline == nullptr ||
		denoisePipeline == nullptr) {
		return;
	}

	Grindstone::GraphicsAPI::PipelineLayout* prefilterPipelineLayout = prefilterPipelineAsset->GetPipelineLayout();
	Grindstone::GraphicsAPI::PipelineLayout* mainPipelineLayout = mainPipelineAsset->GetPipelineLayout();
	Grindstone::GraphicsAPI::PipelineLayout* denoisePipelineLayout = denoisePipelineAsset->GetPipelineLayout();
	if (prefilterPipelineLayout == nullptr || mainPipelineLayout == nullptr ||
		denoisePipelineLayout == nullptr) {
		return;
	}

	GraphicsAPI::Sampler* sampler = this->screenSampler.Get();
	auto depthRef = gbufferData.depthRef;
	auto normalRef = gbufferData.normalRef;
	auto configUbo = imageSets[context.imageIndex].configurationBuffer;
	auto configDset = imageSets[context.imageIndex].descriptorSet;
	const glm::mat4& proj = context.views[0].projectionMatrix;

	const glm::vec2 tanHalfFov(1.0f / std::abs(proj[0][0]), 1.0f / std::abs(proj[1][1]));
	const glm::vec2 viewportPixelSize(1.0f / context.imageSize.x, 1.0f / context.imageSize.y);
	const glm::vec2 ndcToViewMul(tanHalfFov.x * 2.0f, tanHalfFov.y * -2.0f);
	
	GTAOConstants constants {
		.ViewportSize = glm::ivec2(context.imageSize.x, context.imageSize.y),
		.ViewportPixelSize = viewportPixelSize,
		.DepthUnpackConsts = glm::vec2(-proj[3][2], -proj[2][2]),
		.CameraTanHalfFOV = tanHalfFov,
		.NDCToViewMul = ndcToViewMul,
		.NDCToViewAdd = glm::vec2(-tanHalfFov.x, tanHalfFov.y),
		.NDCToViewMul_x_PixelSize = ndcToViewMul * viewportPixelSize,
		.viewMatrix = context.views[0].viewMatrix
	};
	configurationStagingBuffer->UploadData(&constants);
	
	auto prefilteredDepthChainRef  = renderGraphBuilder.CreateComputePass<RenderGraphBuilderResourceRef>(
		"GTAO - Prefilter",
		[depthRef, sampler, size](ComputeRenderGraphBuilderPass<RenderGraphBuilderResourceRef>& pass) -> RenderGraphBuilderResourceRef {
			pass.ReadExternalSampler(sampler);
			pass.ReadSampledImage(depthRef);
			auto outputRef = pass.WriteStorageImage(gtaoPrefilteredDepthImageDesc, {.baseMip = 0, .mipCount = 1});
			pass.ReadWriteStorageImage(outputRef, {.baseMip = 1, .mipCount = 1});
			pass.ReadWriteStorageImage(outputRef, {.baseMip = 2, .mipCount = 1});
			pass.ReadWriteStorageImage(outputRef, {.baseMip = 3, .mipCount = 1});
			pass.ReadWriteStorageImage(outputRef, {.baseMip = 4, .mipCount = 1});

			return outputRef;
		},
		[size, configurationStagingBuffer=this->configurationStagingBuffer, configUbo, configDset, prefilterPipeline, prefilterPipelineLayout](
			RenderGraphContext& cxt,
			const RenderGraphFrameResources& frameResources,
			RenderGraphBuilderResourceRef& ref
		) {
			Grindstone::GraphicsAPI::CommandBuffer* cmd = cxt.commandBuffer;
			cmd->CopyBufferRegion(configurationStagingBuffer, configUbo);

			auto img = frameResources.images.find(ref.GetResourceIndex());
			GS_ASSERT(img != frameResources.images.end());

			uint32_t groupCountX = (size.x + 15) / 16;
			uint32_t groupCountY = (size.y + 15) / 16;

			cmd->BindComputePipeline(prefilterPipeline);
			cmd->BindComputeDescriptorSet(prefilterPipelineLayout, &configDset, 0u, 1u);
			cmd->DispatchCompute(groupCountX, groupCountY, 1u);
		}
	);

	struct MainOutputs {
		RenderGraphBuilderResourceRef aoMainOutRef;
		RenderGraphBuilderResourceRef edgesRef;
	};
	
	auto mainOutputs = renderGraphBuilder.CreateComputePass<MainOutputs>(
		"GTAO - Main Pass",
		[prefilteredDepthChainRef, normalRef, size, sampler](ComputeRenderGraphBuilderPass<MainOutputs>& pass) -> MainOutputs {
			pass.ReadExternalSampler(sampler);
			pass.ReadSampledImage(prefilteredDepthChainRef);
			pass.ReadSampledImage(normalRef);
			auto aoRef = pass.WriteStorageImage(gtaoAmbientImageDesc);
			auto edgeRef = pass.WriteStorageImage(gtaoEdgesImageDesc);

			return MainOutputs{
				.aoMainOutRef = aoRef,
				.edgesRef = edgeRef
			};
		},
		[size, configDset, mainPipeline, mainPipelineLayout](
			RenderGraphContext& cxt,
			const RenderGraphFrameResources& frameResources,
			MainOutputs& outputs
		) {
			Grindstone::GraphicsAPI::CommandBuffer* cmd = cxt.commandBuffer;

			uint32_t groupCountX = (size.x + 7) / 8;
			uint32_t groupCountY = (size.y + 7) / 8;

			cmd->BindComputePipeline(mainPipeline);
			cmd->BindComputeDescriptorSet(mainPipelineLayout, &configDset, 0u, 1u);
			cmd->DispatchCompute(groupCountX, groupCountY, 1u);
		}
	);
	
	auto finalRef = renderGraphBuilder.CreateComputePass<RenderGraphBuilderResourceRef>(
		"GTAO - Denoise",
		[mainOutputs, sampler, size](ComputeRenderGraphBuilderPass<RenderGraphBuilderResourceRef>& pass) -> RenderGraphBuilderResourceRef {
			pass.ReadExternalSampler(sampler);
			pass.ReadSampledImage(mainOutputs.aoMainOutRef);
			pass.ReadSampledImage(mainOutputs.edgesRef);
			auto outputRef = pass.WriteStorageImage(gtaodDenoisedImageDesc);

			return outputRef;
		},
			[size, configDset, denoisePipeline, denoisePipelineLayout](
			RenderGraphContext& cxt,
			const RenderGraphFrameResources& frameResources,
			RenderGraphBuilderResourceRef& ref
		) {
			Grindstone::GraphicsAPI::CommandBuffer* cmd = cxt.commandBuffer;

			uint32_t groupCountX = (size.x + 15) / 16;
			uint32_t groupCountY = (size.y + 7) / 8;

			cmd->BindComputePipeline(denoisePipeline);
			cmd->BindComputeDescriptorSet(denoisePipelineLayout, &configDset, 0u, 1u);
			cmd->DispatchCompute(groupCountX, groupCountY, 1u);
		}
	);

	context.blackboard.SetValue<RenderGraphBuilderResourceRef>("AmbientOcclusionBlurred", finalRef);
}

Grindstone::Renderer::GroundTruthAmbientOcclusion::~GroundTruthAmbientOcclusion() {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

	graphicsCore->DeleteBuffer(configurationStagingBuffer);
	graphicsCore->DeleteDescriptorSet(stagingDescriptorSet);

	for (ImageSet& imageSet : imageSets) {
		graphicsCore->DeleteDescriptorSet(imageSet.descriptorSet);
		graphicsCore->DeleteBuffer(imageSet.configurationBuffer);
	}
}
