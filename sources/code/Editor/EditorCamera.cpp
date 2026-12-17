#include <Common/Display/DisplayManager.hpp>
#include <Common/Graphics/Framebuffer.hpp>
#include <Common/Graphics/Core.hpp>
#include <Common/Console/Cvars.hpp>
#include <Common/Window/WindowManager.hpp>
#include <EngineCore/Rendering/RenderingPipeline.hpp>
#include <EngineCore/AssetRenderer/AssetRendererManager.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/CoreComponents/Camera/CameraComponent.hpp>
#include <EngineCore/CoreComponents/Transform/TransformComponent.hpp>
#include <EngineCore/Rendering/RenderGraphContextSet.hpp>
#include <EngineCore/Rendering/RenderPassRegistry.hpp>
#include <EngineCore/Scenes/Manager.hpp>
#include <EngineCore/EngineCore.hpp>
#include <Common/Logger.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanDescriptorSet.hpp>

#include "EditorCamera.hpp"
#include "EditorManager.hpp"

using namespace Grindstone::Memory;
using namespace Grindstone::Editor;
using namespace Grindstone;

EditorCamera::EditorCamera() {
	EngineCore& engineCore = Editor::Manager::GetEngineCore();
	Grindstone::RenderPassRegistry* renderPassRegistry = engineCore.GetRenderPassRegistry();
	GraphicsAPI::Core* core = engineCore.GetGraphicsCore();

	Display display = engineCore.displayManager->GetMainDisplay();
	uint32_t framebufferWidth = display.width;
	uint32_t framebufferHeight = display.height;

	GraphicsAPI::Image::CreateInfo renderTargetCreateInfo{};
	renderTargetCreateInfo.width = framebufferWidth;
	renderTargetCreateInfo.height = framebufferHeight;
	renderTargetCreateInfo.format = GraphicsAPI::Format::R8G8B8A8_UNORM;
	renderTargetCreateInfo.imageUsage =
		GraphicsAPI::ImageUsageFlags::TransferDst |
		GraphicsAPI::ImageUsageFlags::Sampled |
		GraphicsAPI::ImageUsageFlags::RenderTarget;

	GraphicsAPI::Image::CreateInfo depthTargetCreateInfo{};
	depthTargetCreateInfo.width = framebufferWidth;
	depthTargetCreateInfo.height = framebufferHeight;
	depthTargetCreateInfo.format = GraphicsAPI::Format::D32_SFLOAT;
	depthTargetCreateInfo.imageUsage =
		GraphicsAPI::ImageUsageFlags::TransferDst |
		GraphicsAPI::ImageUsageFlags::Sampled |
		GraphicsAPI::ImageUsageFlags::DepthStencil;

	Grindstone::GraphicsAPI::Sampler::CreateInfo samplerCreateInfo{
		.debugName = "Editor Sampler",
		.options{
			.wrapModeU = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.wrapModeV = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.wrapModeW = GraphicsAPI::TextureWrapMode::ClampToEdge,
			.mipFilter = GraphicsAPI::TextureFilter::Linear,
			.minFilter = GraphicsAPI::TextureFilter::Linear,
			.magFilter = GraphicsAPI::TextureFilter::Linear,
			.anistropy = 16.0f,
			.mipMin = -1000.0f,
			.mipMax = 1000.0f,
		}
	};
	sampler = core->GetOrCreateSampler(samplerCreateInfo);

	GraphicsAPI::DescriptorSetLayout::Binding descriptorSetLayoutBinding{
		.bindingId = 0,
		.count = 1,
		.type = GraphicsAPI::BindingType::CombinedImageSampler,
		.stages = GraphicsAPI::ShaderStageBit::Fragment,
	};

	GraphicsAPI::DescriptorSetLayout::CreateInfo descriptorSetLayoutCreateInfo{
		.debugName = "Editor Viewport Descriptor Set Layout",
		.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, &descriptorSetLayoutBinding, 1u }
	};
	descriptorSetLayout = core->GetOrCreateDescriptorSetLayoutFromCache(descriptorSetLayoutCreateInfo);

	GraphicsAPI::DescriptorSet::CreateInfo descriptorSetCreateInfo{};
	descriptorSetCreateInfo.bindingCount = 1;
	descriptorSetCreateInfo.layout = descriptorSetLayout.Get();

	for (size_t i = 0; i < 3; ++i) {
		std::string numAsStr = std::to_string(i);
		std::string rtName = "Editor Viewport Color Image [" + numAsStr + "]";
		std::string dtName = "Editor Viewport Depth Image [" + numAsStr + "]";
		std::string descriptorSetName = "Editor Viewport Descriptor Set [" + numAsStr + "]";
		renderTargetCreateInfo.debugName = rtName.c_str();
		depthTargetCreateInfo.debugName = dtName.c_str();
		descriptorSetCreateInfo.debugName = descriptorSetName.c_str();
		renderTarget[i] = core->CreateImage(renderTargetCreateInfo);
		depthTarget[i] = core->CreateImage(depthTargetCreateInfo);
		renderTargetView[i] = core->CreateImageView(renderTarget[i]);
		depthTargetView[i] = core->CreateImageView(depthTarget[i]);
		std::pair<GraphicsAPI::ImageView*, GraphicsAPI::Sampler*> combinedSamplerPair = { renderTargetView[i], sampler.Get() };
		GraphicsAPI::DescriptorSet::Binding descriptorSetBinding = GraphicsAPI::DescriptorSet::Binding::CombinedImageSampler(&combinedSamplerPair);
		descriptorSetCreateInfo.bindings = &descriptorSetBinding;
		descriptorSet[i] = core->CreateDescriptorSet(descriptorSetCreateInfo);
	}

	gizmoRenderer.Initialize();

	GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();
	auto wgb = engineCore.windowManager->GetWindowByIndex(0)->GetWindowGraphicsBinding();
	uint32_t maxFramesInFlight = wgb->GetMaxFramesInFlight();

	GraphicsAPI::Buffer::CreateInfo globalUboCreateInfo{
		.content = nullptr,
		.bufferSize = sizeof(EngineUboStruct),
		.bufferUsage =
			GraphicsAPI::BufferUsage::TransferDst |
			GraphicsAPI::BufferUsage::TransferSrc |
			GraphicsAPI::BufferUsage::Uniform,
		.memoryUsage = GraphicsAPI::MemoryUsage::CPUToGPU,
	};

	GraphicsAPI::DescriptorSetLayout::Binding globalDescriptorSetLayoutBinding{
		.bindingId = 0,
		.count = 1,
		.type = Grindstone::GraphicsAPI::BindingType::UniformBuffer,
		.stages = GraphicsAPI::ShaderStageBit::All,
	};

	GraphicsAPI::DescriptorSetLayout::CreateInfo globalDescriptorSetLayoutCreateInfo{
		.debugName = "Global UBO Descriptor Set Layout",
		.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, &globalDescriptorSetLayoutBinding, 1u }
	};

	globalDescriptorSetLayout = graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(globalDescriptorSetLayoutCreateInfo);

	GraphicsAPI::DescriptorSet::CreateInfo globalDescriptorSetsCreateInfo{
		.layout = globalDescriptorSetLayout.Get(),
		.bindingCount = 1u
	};

	globalUboCreateInfo.debugName = "Global Staging UBO";
	globalStagingUniformBufferObject = graphicsCore->CreateBuffer(globalUboCreateInfo);

	for (size_t i = 0; i < 3; ++i) {
		std::string uboDebugName = std::vformat("Global UBO [{}]", std::make_format_args(i));
		globalUboCreateInfo.debugName = uboDebugName.c_str();
		globalUniformBufferObject[i] = graphicsCore->CreateBuffer(globalUboCreateInfo);

		std::string descriptorSetDebugName = std::vformat("Global UBO [{}]", std::make_format_args(i));
		GraphicsAPI::DescriptorSet::Binding binding = GraphicsAPI::DescriptorSet::Binding::UniformBuffer(globalUniformBufferObject[i]);
		globalDescriptorSetsCreateInfo.bindings = &binding;
		globalDescriptorSetsCreateInfo.debugName = descriptorSetDebugName.c_str();
		globalDescriptorSet[i] = graphicsCore->CreateDescriptorSet(globalDescriptorSetsCreateInfo);
	}

	// Static so that we only create one CVAR, not one per camera/RenderPass.
	static bool isCsmIndexCvarCreated = false;
	if (!isCsmIndexCvarCreated) {
		isCsmIndexCvarCreated = true;
		Grindstone::CvarSystem* cvarSystem = Grindstone::CvarSystem::GetInstance();
		cvarSystem->CreateIntCvar("render.lights.csmInspectIndex", "When selecting a DirectionalLight in the Editor, what cascade should we show (0 = all).", 0, 0);
	}

	UpdateViewMatrix();
}

static std::array<Grindstone::Renderer::TransientResourceManager*, 3> transientResourceManagers{};

EditorCamera::~EditorCamera() {
	EngineCore& engineCore = EngineCore::GetInstance();
	GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

	graphicsCore->DeleteBuffer(gpuGlobalUniformBufferObject);
	graphicsCore->DeleteBuffer(globalStagingUniformBufferObject);
	for (auto i : globalUniformBufferObject) {
		graphicsCore->DeleteBuffer(i);
	}

	for (auto i : globalDescriptorSet) {
		graphicsCore->DeleteDescriptorSet(i);
	}

	for (auto i : renderTarget) {
		graphicsCore->DeleteImage(i);
	}

	for (auto i : depthTarget) {
		graphicsCore->DeleteImage(i);
	}

	for (auto i : renderTargetView) {
		graphicsCore->DeleteImageView(i);
	}

	for (auto i : depthTargetView) {
		graphicsCore->DeleteImageView(i);
	}

	for (auto i : descriptorSet) {
		graphicsCore->DeleteDescriptorSet(i);
	}

	for (auto trm : transientResourceManagers) {
		Grindstone::Memory::AllocatorCore::Free(trm);
	}
}

uint64_t EditorCamera::GetRenderOutput() {
	EngineCore& engineCore = EngineCore::GetInstance();
	auto window = engineCore.windowManager->GetWindowByIndex(0);
	auto wgb = window->GetWindowGraphicsBinding();
	uint32_t imageIndex = wgb->GetCurrentImageIndex();

	return (uint64_t)(static_cast<GraphicsAPI::Vulkan::DescriptorSet*>(descriptorSet[imageIndex])->GetDescriptorSet());
}

void EditorCamera::Render(GraphicsAPI::CommandBuffer* commandBuffer) {
	Editor::Manager& editorManager = Editor::Manager::GetInstance();
	EngineCore& engineCore = editorManager.GetEngineCore();
	GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();
	SceneManagement::SceneManager* sceneManager = engineCore.GetSceneManager();

	if (sceneManager == nullptr || sceneManager->scenes.size() == 0) {
		return;
	}

	SceneManagement::Scene* scene = sceneManager->scenes.begin()->second;

	if (scene == nullptr) {
		return;
	}

	auto window = engineCore.windowManager->GetWindowByIndex(0);
	auto wgb = window->GetWindowGraphicsBinding();
	uint32_t imageIndex = wgb->GetCurrentImageIndex();
	Grindstone::GraphicsAPI::Image* image = renderTarget[imageIndex];
	Grindstone::GraphicsAPI::Image* depthImage = depthTarget[imageIndex];
	Grindstone::GraphicsAPI::ImageView* imageView = renderTargetView[imageIndex];
	Grindstone::GraphicsAPI::ImageView* depthImageView = depthTargetView[imageIndex];

	Grindstone::WorldContextSet* cxtSet = engineCore.GetWorldContextManager()->GetActiveWorldContextSet();
	GS_ASSERT(cxtSet != nullptr);

	Grindstone::Rendering::RenderGraphWorldContext* renderingContext = static_cast<Grindstone::Rendering::RenderGraphWorldContext*>(
		cxtSet->GetContext(Grindstone::Rendering::renderGraphWorldContextName)
	);

	GS_ASSERT(renderingContext != nullptr);

	glm::mat4 adjustedPerspectiveMatrix = projection;
	graphicsCore->AdjustPerspective(&adjustedPerspectiveMatrix[0][0]);

	glm::vec2 renderResolution = glm::vec2(width, height);

	EngineUboStruct engineUboStruct{
		.projectionMatrix = adjustedPerspectiveMatrix,
		.viewMatrix = view,
		.inverseProjectionMatrix = glm::inverse(adjustedPerspectiveMatrix),
		.inverseViewMatrix = glm::inverse(view),
		.eyePos = position,
		.framebufferResolution = renderResolution,
		.renderResolution = renderResolution,
		.renderScale = glm::vec2(1.0f, 1.0f),
		.time = static_cast<float>(engineCore.GetTimeSinceLaunch())
	};

	globalStagingUniformBufferObject->UploadData(&engineUboStruct);
	commandBuffer->CopyBufferRegion(globalStagingUniformBufferObject, globalUniformBufferObject[imageIndex]);

	Grindstone::Renderer::TransientResourceManager*& transientResourceManager = transientResourceManagers[imageIndex];
	if (transientResourceManager == nullptr) {
		transientResourceManager = Grindstone::Memory::AllocatorCore::Allocate<Grindstone::Renderer::TransientResourceManager>();
	}

	Grindstone::Renderer::RenderGraphContext context{
		.graphicsCore = graphicsCore,
		.cameraViewData = Grindstone::Rendering::RenderViewData {
			.projectionMatrix = projection,
			.viewMatrix = view,
			.renderArea = Math::IntRect2D(width, height),
		},
		.transientResourceManager = transientResourceManager,
		.globalDescriptorSetLayout = globalDescriptorSetLayout,
		.globalDescriptorSet = globalDescriptorSet[imageIndex],
		.swapchainSize = Math::Extent2D(width, height),
		.commandBuffer = commandBuffer,
		.worldContextSet = cxtSet,
		.swapchainIndex = imageIndex
	};

	Grindstone::Renderer::RenderGraphBuilder renderGraphBuilder;

	Renderer::RenderGraphBuilderResourceRef colorImageRef = renderGraphBuilder.AddImage(
		Grindstone::Renderer::ImageDescription{
			.name = "Camera Output Image (Tonemapped)",
			.size = Grindstone::Renderer::MetaSize2D::Viewport(),
			.samples = 1,
			.mipLevels = 1,
			.depth = 1,
			.arrayLayers = 1,
			.format = Grindstone::GraphicsAPI::Format::R8G8B8A8_SNORM,
			.imageDimensions = GraphicsAPI::ImageDimension::Dimension2D,
			.memoryUsage = GraphicsAPI::MemoryUsage::GPUOnly,
			.imageUsage = GraphicsAPI::ImageUsageFlags::RenderTarget | GraphicsAPI::ImageUsageFlags::Sampled,
			.externalInitialLayout = GraphicsAPI::ImageLayout::Undefined,
			.externalInitialAccessFlags = GraphicsAPI::AccessFlags::None,
			.externalInitialPipelineStage = GraphicsAPI::PipelineStageBit::TopOfPipe,
			.externalFinalLayout = GraphicsAPI::ImageLayout::ShaderRead,
			.externalFinalAccessFlags = GraphicsAPI::AccessFlags::ShaderRead,
			.externalFinalPipelineStage = GraphicsAPI::PipelineStageBit::FragmentShader,
			.externalGetterCallback = [image, imageView]() { return std::pair{ image, imageView }; }
		}
	);

	Renderer::RenderGraphBuilderResourceRef depthImageRef = renderGraphBuilder.AddImage(
		Grindstone::Renderer::ImageDescription{
			.name = "Depth Image",
			.size = Grindstone::Renderer::MetaSize2D::Viewport(),
			.samples = 1,
			.mipLevels = 1,
			.depth = 1,
			.arrayLayers = 1,
			.format = Grindstone::GraphicsAPI::Format::D32_SFLOAT,
			.imageDimensions = GraphicsAPI::ImageDimension::Dimension2D,
			.memoryUsage = GraphicsAPI::MemoryUsage::GPUOnly,
			.imageUsage = GraphicsAPI::ImageUsageFlags::DepthStencil | GraphicsAPI::ImageUsageFlags::Sampled,
			.externalInitialLayout = GraphicsAPI::ImageLayout::Undefined,
			.externalInitialAccessFlags = GraphicsAPI::AccessFlags::None,
			.externalInitialPipelineStage = GraphicsAPI::PipelineStageBit::TopOfPipe,
			.externalFinalLayout = GraphicsAPI::ImageLayout::ShaderRead,
			.externalFinalAccessFlags = GraphicsAPI::AccessFlags::ShaderRead,
			.externalFinalPipelineStage = GraphicsAPI::PipelineStageBit::FragmentShader,
			.externalGetterCallback = [depthImage, depthImageView]() { return std::pair{ depthImage, depthImageView }; }
		}
	);

	glm::mat4 projView = adjustedPerspectiveMatrix * view;

	Grindstone::Renderer::RenderFrameContext frameCxt(*cxtSet);
	frameCxt.imageIndex = imageIndex;
	frameCxt.imageSize = renderResolution;
	frameCxt.colorRef = colorImageRef;
	frameCxt.depthRef = depthImageRef;
	frameCxt.views.emplace_back(
		Renderer::RenderFrameViewContext{
			.projectionMatrix = projection,
			.viewMatrix = view,
			.projectionViewMatrix = projView,
			.inverseProjectionMatrix = glm::inverse(adjustedPerspectiveMatrix),
			.inverseViewMatrix = glm::inverse(view),
			.inverseProjectionViewMatrix = glm::inverse(projView),
			.eyePos = position,
			.nearDistance = nearPlaneDistance,
			.farDistance = farPlaneDistance
		}
	);

	if (mousePickedThisFrame) {
		frameCxt.blackboard.SetValue("MousePickCoords", mousePickCoordinates);
	}

	uint32_t gizmoRenderingFlags = 0;
	if (isGridEnabled) {
		gizmoRenderingFlags |= 1;
	}

	if (isBoundingSphereGizmoEnabled) {
		gizmoRenderingFlags |= 2;
	}

	if (isBoundingBoxGizmoEnabled) {
		gizmoRenderingFlags |= 4;
	}

	if (isColliderGizmoEnabled) {
		gizmoRenderingFlags |= 8;
	}

	commandBuffer->ResetTimestamps();

	statsForFrame.clear();
	timestampEntries[imageIndex].clear();
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> geometryStatsCallback = [this](const auto& stats) { this->GeometryRenderingStatsCallback(stats); };

	frameCxt.blackboard.SetValue<uint32_t>("GizmoRenderingFlags", gizmoRenderingFlags);
	frameCxt.blackboard.SetValue("RenderMode", renderMode);
	frameCxt.blackboard.SetValue("PushGeometryRenderingStatsCallback", geometryStatsCallback);
	Grindstone::Renderer::RenderingPipeline* renderPipeline = engineCore.GetRenderingPipeline();
	renderPipeline->Render(renderGraphBuilder, frameCxt);

	auto renderGraph = renderGraphBuilder.Compile();
	renderGraph.ExecuteGraph(context);
	timestampEntries[imageIndex] = renderGraph.GetTimestampNames();
}

void EditorCamera::GeometryRenderingStatsCallback(const Grindstone::Rendering::GeometryRenderStats& stats) {
	statsForFrame.emplace_back(stats);
}

const std::vector<std::pair<std::string, float>>& EditorCamera::GetRenderPassTimestampStats(size_t i) const {
	return timestampEntries[i];
}

const std::vector<Grindstone::Rendering::GeometryRenderStats>& EditorCamera::GetRenderingStats() const {
	return statsForFrame;
}

void EditorCamera::RenderPlayModeCamera(GraphicsAPI::CommandBuffer* commandBuffer) {
	EngineCore& engineCore = Editor::Manager::GetInstance().GetEngineCore();
	GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();
	
	Grindstone::WorldContextSet* cxtSet = engineCore.GetWorldContextManager()->GetActiveWorldContextSet();
	GS_ASSERT(cxtSet != nullptr);

	entt::registry& registry = cxtSet->GetEntityRegistry();
	entt::entity entity = entt::null;
	const TransformComponent* transformComponent = nullptr;
	CameraComponent* cameraComponent = nullptr;
	auto view = registry.view<entt::entity, const TransformComponent, CameraComponent>();
	view.each(
		[&](
			entt::entity currentEntity,
			const TransformComponent& currentTransform,
			CameraComponent& currentCamera
		) {
			entity = currentEntity;
			transformComponent = &currentTransform;
			cameraComponent = &currentCamera;
		}
	);

	if (entity == entt::null || cameraComponent == nullptr) {
		return;
	}

	cameraComponent->aspectRatio = static_cast<float>(width) / height;

	const glm::mat4 transformMatrix = TransformComponent::GetWorldTransformMatrix(entity, registry);

	const glm::vec3 upVector = glm::normalize(glm::vec3(transformMatrix[1]));
	const glm::vec3 forwardVector = glm::normalize(glm::vec3(transformMatrix[2]));
	const glm::vec3 pos = glm::vec3(transformMatrix[3]);

	const glm::mat4 viewMatrix = glm::lookAt(
		pos,
		pos + forwardVector,
		upVector
	);
	
	const glm::mat4 projectionMatrix = glm::perspective(
		cameraComponent->fieldOfView,
		cameraComponent->aspectRatio,
		cameraComponent->nearPlaneDistance,
		cameraComponent->farPlaneDistance
	);

	auto window = engineCore.windowManager->GetWindowByIndex(0);
	auto wgb = window->GetWindowGraphicsBinding();
	uint32_t imageIndex = wgb->GetCurrentImageIndex();
	Grindstone::GraphicsAPI::Image* image = renderTarget[imageIndex];
	Grindstone::GraphicsAPI::Image* depthImage = depthTarget[imageIndex];
	Grindstone::GraphicsAPI::ImageView* imageView = renderTargetView[imageIndex];
	Grindstone::GraphicsAPI::ImageView* depthImageView = depthTargetView[imageIndex];

	GS_ASSERT(cxtSet != nullptr);
	Grindstone::Renderer::TransientResourceManager*& transientResourceManager = transientResourceManagers[imageIndex];
	if (transientResourceManager == nullptr) {
		transientResourceManager = Grindstone::Memory::AllocatorCore::Allocate<Grindstone::Renderer::TransientResourceManager>();
	}

	glm::mat4 adjustedPerspectiveMatrix = projectionMatrix;
	graphicsCore->AdjustPerspective(&adjustedPerspectiveMatrix[0][0]);

	glm::vec2 renderResolution = glm::vec2(width, height);

	EngineUboStruct engineUboStruct{
		.projectionMatrix = adjustedPerspectiveMatrix,
		.viewMatrix = viewMatrix,
		.inverseProjectionMatrix = glm::inverse(adjustedPerspectiveMatrix),
		.inverseViewMatrix = glm::inverse(viewMatrix),
		.eyePos = pos,
		.framebufferResolution = renderResolution,
		.renderResolution = renderResolution,
		.renderScale = glm::vec2(1.0f, 1.0f),
		.time = static_cast<float>(engineCore.GetTimeSinceLaunch())
	};

	globalStagingUniformBufferObject->UploadData(&engineUboStruct);
	commandBuffer->CopyBufferRegion(globalStagingUniformBufferObject, globalUniformBufferObject[imageIndex]);

	Grindstone::Renderer::RenderGraphContext context{
		.graphicsCore = graphicsCore,
		.cameraViewData = Grindstone::Rendering::RenderViewData {
			.projectionMatrix = projection,
			.viewMatrix = viewMatrix,
			.renderArea = Math::IntRect2D(width, height),
		},
		.transientResourceManager = transientResourceManager,
		.globalDescriptorSetLayout = globalDescriptorSetLayout,
		.globalDescriptorSet = globalDescriptorSet[imageIndex],
		.swapchainSize = Math::Extent2D(width, height),
		.commandBuffer = commandBuffer,
		.worldContextSet = cxtSet,
		.swapchainIndex = imageIndex
	};

	Grindstone::Renderer::RenderGraphBuilder renderGraphBuilder;

	Renderer::RenderGraphBuilderResourceRef colorImageRef = renderGraphBuilder.AddImage(
		Grindstone::Renderer::ImageDescription{
			.name = "Camera Output Image (Tonemapped)",
			.size = Grindstone::Renderer::MetaSize2D::Viewport(),
			.samples = 1,
			.mipLevels = 1,
			.depth = 1,
			.arrayLayers = 1,
			.format = Grindstone::GraphicsAPI::Format::R8G8B8A8_SNORM,
			.imageDimensions = GraphicsAPI::ImageDimension::Dimension2D,
			.memoryUsage = GraphicsAPI::MemoryUsage::GPUOnly,
			.imageUsage = GraphicsAPI::ImageUsageFlags::RenderTarget | GraphicsAPI::ImageUsageFlags::Sampled,
			.externalInitialLayout = GraphicsAPI::ImageLayout::Undefined,
			.externalInitialAccessFlags = GraphicsAPI::AccessFlags::None,
			.externalInitialPipelineStage = GraphicsAPI::PipelineStageBit::TopOfPipe,
			.externalFinalLayout = GraphicsAPI::ImageLayout::ShaderRead,
			.externalFinalAccessFlags = GraphicsAPI::AccessFlags::ShaderRead,
			.externalFinalPipelineStage = GraphicsAPI::PipelineStageBit::FragmentShader,
			.externalGetterCallback = [image, imageView]() { return std::pair{ image, imageView }; }
		}
	);

	Renderer::RenderGraphBuilderResourceRef depthImageRef = renderGraphBuilder.AddImage(
		Grindstone::Renderer::ImageDescription{
			.name = "Depth Image",
			.size = Grindstone::Renderer::MetaSize2D::Viewport(),
			.samples = 1,
			.mipLevels = 1,
			.depth = 1,
			.arrayLayers = 1,
			.format = Grindstone::GraphicsAPI::Format::D32_SFLOAT,
			.imageDimensions = GraphicsAPI::ImageDimension::Dimension2D,
			.memoryUsage = GraphicsAPI::MemoryUsage::GPUOnly,
			.imageUsage = GraphicsAPI::ImageUsageFlags::DepthStencil | GraphicsAPI::ImageUsageFlags::Sampled,
			.externalInitialLayout = GraphicsAPI::ImageLayout::Undefined,
			.externalInitialAccessFlags = GraphicsAPI::AccessFlags::None,
			.externalInitialPipelineStage = GraphicsAPI::PipelineStageBit::TopOfPipe,
			.externalFinalLayout = GraphicsAPI::ImageLayout::ShaderRead,
			.externalFinalAccessFlags = GraphicsAPI::AccessFlags::ShaderRead,
			.externalFinalPipelineStage = GraphicsAPI::PipelineStageBit::FragmentShader,
			.externalGetterCallback = [depthImage, depthImageView]() { return std::pair{ depthImage, depthImageView }; }
		}
	);

	glm::mat4 projView = adjustedPerspectiveMatrix * viewMatrix;
	Grindstone::Renderer::RenderFrameContext frameCxt(*cxtSet);
	frameCxt.imageIndex = imageIndex;
	frameCxt.imageSize = renderResolution;
	frameCxt.colorRef = colorImageRef;
	frameCxt.depthRef = depthImageRef;
	frameCxt.views.emplace_back(
		Renderer::RenderFrameViewContext{
			.projectionMatrix = projectionMatrix,
			.viewMatrix = viewMatrix,
			.projectionViewMatrix = projView,
			.inverseProjectionMatrix = glm::inverse(projectionMatrix),
			.inverseViewMatrix = glm::inverse(viewMatrix),
			.inverseProjectionViewMatrix = glm::inverse(projView),
			.eyePos = position,
			.nearDistance = nearPlaneDistance,
			.farDistance = farPlaneDistance
		}
	);

	if (mousePickedThisFrame) {
		frameCxt.blackboard.SetValue("MousePickCoords", mousePickCoordinates);
	}
	
	std::function<void(const Grindstone::Rendering::GeometryRenderStats&)> geometryStatsCallback = [this](const auto& stats) { this->GeometryRenderingStatsCallback(stats); };

	uint32_t gizmoRenderingFlags = 0;
	if (isGridEnabled) {
		gizmoRenderingFlags |= 1;
	}

	if (isBoundingSphereGizmoEnabled) {
		gizmoRenderingFlags |= 2;
	}

	if (isBoundingBoxGizmoEnabled) {
		gizmoRenderingFlags |= 4;
	}

	if (isColliderGizmoEnabled) {
		gizmoRenderingFlags |= 8;
	}

	frameCxt.blackboard.SetValue<uint32_t>("GizmoRenderingFlags", gizmoRenderingFlags);
	frameCxt.blackboard.SetValue("RenderMode", renderMode);
	frameCxt.blackboard.SetValue("PushGeometryRenderingStatsCallback", geometryStatsCallback);
	Grindstone::Renderer::RenderingPipeline* renderPipeline = engineCore.GetRenderingPipeline();
	renderPipeline->Render(renderGraphBuilder, frameCxt);

	auto renderGraph = renderGraphBuilder.Compile();
	renderGraph.ExecuteGraph(context);
}

void EditorCamera::CaptureMousePick(Grindstone::Math::Int2 coordinates) {
	mousePickCoordinates = coordinates;
	mousePickedThisFrame = true;
}

const float maxAngle = 1.55f;
void EditorCamera::OffsetRotation(float xOffset, float yOffset) {
	float deltaTime = (float)Editor::Manager::GetEngineCore().GetDeltaTime();

	const float mouseSensitivity = 30.0f;
	eulerAngles.x += yOffset * mouseSensitivity * deltaTime / width;
	eulerAngles.y -= xOffset * mouseSensitivity * deltaTime / height;

	if (eulerAngles.x < -maxAngle) {
		eulerAngles.x = -maxAngle;
	}
	else if (eulerAngles.x > maxAngle) {
		eulerAngles.x = maxAngle;
	}

	rotation = glm::quat(eulerAngles);
	UpdateViewMatrix();
}

void EditorCamera::OffsetPosition(glm::vec3 offset) {
	float deltaTime = (float)Editor::Manager::GetEngineCore().GetDeltaTime();

	const float speed = 20.f;
	position += (
		GetForward() * offset.z +
		GetRight() * offset.x +
		GetUp() * offset.y
	) * deltaTime * speed;

	UpdateViewMatrix();
}

void EditorCamera::SetPosition(glm::vec3 newPosition) {
	position = newPosition;

	UpdateViewMatrix();
}

glm::vec3 EditorCamera::GetPosition() const {
	return position;
}

glm::vec3 EditorCamera::GetForward() const {
	return rotation * glm::vec3(0.0f, 0.0f, 1.0f);
}

glm::vec3 EditorCamera::GetRight() const {
	return rotation * glm::vec3(1.0f, 0.0f, 0.0f);
}

glm::vec3 EditorCamera::GetUp() const {
	return rotation * glm::vec3(0.0f, 1.0f, 0.0f);
}

void EditorCamera::ResizeViewport(uint32_t width, uint32_t height) {
	if (this->width == width && this->height == height) {
		return;
	}

	this->width = width;
	this->height = height;

	if (width == 0 || height == 0)
	{
		return;
	}

	GraphicsAPI::Core* core = Editor::Manager::GetEngineCore().GetGraphicsCore();
	core->WaitUntilIdle();

	for (size_t i = 0; i < 3; ++i) {
		renderTarget[i]->Resize(width, height);
		depthTarget[i]->Resize(width, height);

		renderTargetView[i]->UpdateImageView();
		depthTargetView[i]->UpdateImageView();

		std::pair<GraphicsAPI::ImageView*, GraphicsAPI::Sampler*> combinedSamplerPair = { renderTargetView[i], sampler.Get() };
		GraphicsAPI::DescriptorSet::Binding descriptorSetBinding = GraphicsAPI::DescriptorSet::Binding::CombinedImageSampler(&combinedSamplerPair);

		descriptorSet[i]->ChangeBindings(&descriptorSetBinding, 1u);
	}

	UpdateProjectionMatrix();
}

void EditorCamera::UpdateProjectionMatrix() {
	float aspectRatio = (float)width / (float)height;
	projection = glm::perspective(fieldOfView, aspectRatio, nearPlaneDistance, farPlaneDistance);
}

void EditorCamera::UpdateViewMatrix() {
	glm::vec3 up = glm::vec3(0, 1, 0);
	glm::vec3 target = position + GetForward();
	view = glm::lookAt(position, target, up);
}

glm::mat4& EditorCamera::GetProjectionMatrix() {
	return projection;
}

glm::mat4& EditorCamera::GetViewMatrix() {
	return view;
}
