#pragma once

#include <Common/Containers/ResourceCache.hpp>

#include "Buffer.hpp"
#include "CommandBuffer.hpp"
#include "ComputePipeline.hpp"
#include "DescriptorSet.hpp"
#include "DescriptorSetLayout.hpp"
#include "Framebuffer.hpp"
#include "GraphicsPipeline.hpp"
#include "Image.hpp"
#include "PipelineLayout.hpp"
#include "RenderPass.hpp"
#include "Sampler.hpp"
#include "VertexArrayObject.hpp"

namespace Grindstone {
	class Window;
}

namespace Grindstone::GraphicsAPI {
	enum class API {
		OpenGL = 0,
		Vulkan,
		DirectX11,
		DirectX12
	};

	enum class VendorType {
		Unset,
		Unknown,
		AMD,
		Imagination,
		Nvidia,
		Arm,
		Qualcomm,
		Intel
	};
	
	class Core {
	public:
		struct CreateInfo {
			Window* window;
			bool debug;
		};

		virtual ~Core() {}
		virtual bool Initialize(const CreateInfo& createInfo) = 0;
		virtual void RegisterWindow(Window* window) = 0;
		API GetAPI() const {
			return apiType;
		}
	public:
		virtual const char* GetVendorName() const = 0;
		virtual const char* GetAdapterName() const = 0;
		virtual const char* GetAPIName() const = 0;
		virtual const char* GetAPIVersion() const = 0;
		virtual const char* GetDefaultShaderExtension() const = 0;

		virtual void Clear(ClearMode mask, float clearColor[4] = nullptr, float clearDepth = 0, uint32_t clearStencil = 0) = 0;

		virtual void AdjustPerspective(float *perspective) = 0;

		virtual void DeleteImage(Image* ptr) = 0;
		virtual void DeleteImageView(ImageView* ptr) = 0;
		virtual void DeleteSampler(Sampler* ptr) = 0;
		virtual void DeleteFramebuffer(Framebuffer* ptr) = 0;
		virtual void DeleteBuffer(Buffer* ptr) = 0;
		virtual void DeleteGraphicsPipeline(GraphicsPipeline* ptr) = 0;
		virtual void DeleteComputePipeline(ComputePipeline* ptr) = 0;
		virtual void DeletePipelineLayout(PipelineLayout* ptr) = 0;
		virtual void DeleteRenderPass(RenderPass* ptr) = 0;
		virtual void DeleteDescriptorSet(DescriptorSet* ptr) = 0;
		virtual void DeleteDescriptorSetLayout(DescriptorSetLayout* ptr) = 0;
		virtual void DeleteCommandBuffer(CommandBuffer* ptr) = 0;
		virtual void DeleteVertexArrayObject(VertexArrayObject* ptr) = 0;

		virtual GraphicsAPI::Framebuffer* CreateFramebuffer(const Framebuffer::CreateInfo& ci) = 0;
		virtual GraphicsAPI::RenderPass* CreateRenderPass(const RenderPass::CreateInfo& ci) = 0;
		virtual GraphicsAPI::GraphicsPipeline* CreateGraphicsPipeline(const GraphicsPipeline::CreateInfo& ci) = 0;
		virtual GraphicsAPI::ComputePipeline* CreateComputePipeline(const ComputePipeline::CreateInfo& ci) = 0;
		virtual GraphicsAPI::PipelineLayout* CreatePipelineLayout(const PipelineLayout::CreateInfo& ci) = 0;
		virtual GraphicsAPI::CommandBuffer* CreateCommandBuffer(const CommandBuffer::CreateInfo& ci) = 0;
		virtual GraphicsAPI::VertexArrayObject* CreateVertexArrayObject(const VertexArrayObject::CreateInfo& ci) = 0;
		virtual GraphicsAPI::Buffer* CreateBuffer(const Buffer::CreateInfo& ci) = 0;
		virtual GraphicsAPI::Sampler* CreateSampler(const Sampler::CreateInfo& createInfo) = 0;
		virtual GraphicsAPI::Image* CreateImage(const Image::CreateInfo& createInfo) = 0;
		virtual GraphicsAPI::ImageView* CreateImageView(GraphicsAPI::Image* image) = 0;
		virtual GraphicsAPI::ImageView* CreateImageView(const GraphicsAPI::ImageView::CreateInfo& createInfo) = 0;
		virtual GraphicsAPI::DescriptorSet* CreateDescriptorSet(const DescriptorSet::CreateInfo& ci) = 0;
		virtual GraphicsAPI::DescriptorSetLayout* CreateDescriptorSetLayout(const DescriptorSetLayout::CreateInfo& ci) = 0;

		virtual DescriptorSetLayoutRef GetOrCreateDescriptorSetLayoutFromCache(const Grindstone::GraphicsAPI::DescriptorSetLayout::CreateInfo& createInfo) = 0;
		virtual GraphicsPipelineRef GetOrCreateGraphicsPipelineFromCache(
			GraphicsAPI::PipelineLayout* pipelineLayout,
			const GraphicsAPI::GraphicsPipeline::PipelineData& pipelineData,
			const GraphicsAPI::VertexInputLayout* vertexInputLayout
		) = 0;
		virtual GraphicsAPI::GraphicsPipeline* GetOrCreateGraphicsPipelineFromCacheNoRef(
			GraphicsAPI::PipelineLayout* pipelineLayout,
			const GraphicsAPI::GraphicsPipeline::PipelineData& pipelineData,
			const GraphicsAPI::VertexInputLayout* vertexInputLayout
		) = 0;
		virtual PipelineLayoutRef GetOrCreatePipelineLayoutFromCache(const Grindstone::GraphicsAPI::PipelineLayout::CreateInfo& createInfo) = 0;
		virtual SamplerRef GetOrCreateSampler(const Grindstone::GraphicsAPI::Sampler::CreateInfo& createInfo) = 0;

		virtual void CopyDepthBufferFromReadToWrite(uint32_t srcWidth, uint32_t srcHeight, uint32_t dstWidth, uint32_t dstHeight) = 0;

		virtual bool ShouldUseImmediateMode() const = 0;
		virtual bool SupportsCommandBuffers() const = 0;
		virtual bool SupportsTesselation() const = 0;
		virtual bool SupportsGeometryShader() const = 0;
		virtual bool SupportsComputeShader() const = 0;
		virtual bool SupportsMultiDrawIndirect() const = 0;

		virtual void BindDefaultFramebuffer() = 0;
		virtual void BindDefaultFramebufferWrite() = 0;
		virtual void BindDefaultFramebufferRead() = 0;

		virtual void WaitUntilIdle() = 0;

		virtual void GetTimestamps(uint64_t* dataPtr, size_t count) = 0;
		virtual void BindGraphicsPipeline(GraphicsPipeline* pipeline) = 0;
		virtual void BindVertexArrayObject(VertexArrayObject*) = 0;
		virtual	void DrawImmediateIndexed(GeometryType geom_type, bool largeBuffer, int32_t baseVertex, uint32_t indexOffsetPtr, uint32_t indexCount) = 0;
		virtual void DrawImmediateVertices(GeometryType geom_type, uint32_t base, uint32_t count) = 0;
		virtual void SetImmediateBlending(
			BlendOperation colorOp, BlendFactor colorSrc, BlendFactor colorDst,
			BlendOperation alphaOp, BlendFactor alphaSrc, BlendFactor alphaDst
		) = 0;
		virtual void EnableDepthWrite(bool isDepthEnabled) = 0;
		virtual void SetColorMask(ColorMask mask) = 0;
		virtual void ResizeViewport(uint32_t w, uint32_t h) = 0;

	protected:
		bool debug;
		API apiType;
		VendorType vendorType;
	};
}
