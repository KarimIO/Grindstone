#pragma once

#include <Windows.h>
#include <Common/Window/Window.hpp>
#include <Common/Graphics/WindowGraphicsBinding.hpp>

#include "VulkanCore.hpp"
#include "VulkanImage.hpp"
#include <vector>

namespace Grindstone::GraphicsAPI::Vulkan {
	class Framebuffer;
	class RenderPass;

	struct ImageSet {
		Framebuffer* framebuffer;
		Image* swapChainTarget;
		Vulkan::ImageView* swapChainTargetView;
		VkFence fence;
	};

	struct ImageSetNative {
		VkImage             image;
		VkImageView         imageView;
		VkFramebuffer       framebuffer;
	};

	struct WindowBindingDataNative {
		VkSwapchainKHR swapChain;
		VkRenderPass renderPass;
		uint32_t width;
		uint32_t height;
		uint32_t imageSetCount;
		VkSurfaceFormatKHR surfaceFormat;
		ImageSetNative* imageSets;
	};

	class WindowGraphicsBinding : public Grindstone::GraphicsAPI::WindowGraphicsBinding {
	public:
		virtual ~WindowGraphicsBinding() override;

		void CreateSwapChain();
		virtual VkSurfaceKHR GetSurface();
		virtual VkSwapchainKHR GetSwapchain();
		virtual void SubmitWindowObjects(WindowBindingDataNative& windowBindingData);
		SwapChainSupportDetails QuerySwapChainSupport(VkPhysicalDevice device);
		void CreateSyncObjects();

		// Inherited via WindowGraphicsBinding
		virtual bool Initialize(Window *window) override;
		virtual void WaitForRenderingFence() override;
		virtual bool AcquireNextImage() override;
		virtual void SubmitCommandBufferNoSynchronization(GraphicsAPI::CommandBuffer* buffer) override;
		virtual void SubmitCommandBufferForCurrentFrame(GraphicsAPI::CommandBuffer* buffer) override;
		virtual bool PresentSwapchain() override;
		virtual Grindstone::GraphicsAPI::RenderPass* GetRenderPass() const override;
		virtual Grindstone::GraphicsAPI::Framebuffer* GetCurrentFramebuffer() const override;
		virtual uint32_t GetCurrentSwapchainIndex() const override;
		virtual uint32_t GetCurrentImageIndex() const override;
		virtual uint32_t GetCurrentFrame() const override;
		virtual uint32_t GetMaxFramesInFlight() const override;
		virtual void ImmediateSetContext() override;
		virtual void ImmediateSwapBuffers() override;
		virtual void Resize(uint32_t width, uint32_t height) override;
		virtual GraphicsAPI::Image* GetCurrentSwapchainImage() const override { return imageSets[currentSwapchainImageIndex].swapChainTarget; }
		virtual GraphicsAPI::ImageView* GetCurrentSwapchainImageView() const override { return imageSets[currentSwapchainImageIndex].swapChainTargetView; }
		virtual GraphicsAPI::Image* GetSwapchainImage(uint32_t index) const override { return imageSets[index].swapChainTarget; }
		virtual GraphicsAPI::Format GetSwapchainFormat() const override { return swapchainFormat; }
		VkFormat GetSwapchainVulkanFormat() const { return swapchainVulkanFormat; }
	private:
		VkSurfaceFormatKHR ChooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);
		VkPresentModeKHR ChooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes);
		VkExtent2D ChooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);
		void CreateImageSets();
		void CreateRenderPass();
		void RecreateSwapchain();
	private:
		bool isSwapchainDirty = false;
		Window* window = nullptr;
		RenderPass* renderPass = nullptr;
		std::vector<ImageSet> imageSets;
			
		Format swapchainFormat = Format::Invalid;
		VkFormat swapchainVulkanFormat;

		VkSurfaceKHR surface = nullptr;
		VkSwapchainKHR swapChain = nullptr;

		VkExtent2D swapExtent;
		std::vector<VkSemaphore> imageAvailableSemaphores;
		std::vector<VkSemaphore> renderFinishedSemaphores;
		std::vector<VkFence> inFlightFences;
		uint32_t currentFrame = 0;
		uint32_t currentFrameIndex = 0;
		uint32_t maxFramesInFlight = 0;
		uint32_t currentSwapchainImageIndex = 0;
	};
}
