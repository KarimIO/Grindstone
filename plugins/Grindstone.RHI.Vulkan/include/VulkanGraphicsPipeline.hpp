#pragma once

#include <Common/Graphics/GraphicsPipeline.hpp>
#include <string>
#include <vector>
#include <iostream>
#include <vulkan/vulkan.h>

namespace Grindstone::GraphicsAPI::Vulkan {
	class GraphicsPipeline : public Grindstone::GraphicsAPI::GraphicsPipeline {
	public:
		GraphicsPipeline(const CreateInfo& createInfo);
		virtual ~GraphicsPipeline() override;
		VkPipeline GetGraphicsPipeline() const;
	public:
		virtual void Bind() {};
	private:
		VkPipeline graphicsPipeline = nullptr;
	};
}
