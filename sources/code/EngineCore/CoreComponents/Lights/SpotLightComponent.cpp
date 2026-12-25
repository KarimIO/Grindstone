#include <EngineCore/Reflection/ComponentReflection.hpp>
#include <EngineCore/EngineCore.hpp>
#include <Common/Graphics/Core.hpp>
#include <Common/Graphics/Buffer.hpp>
#include <Common/Graphics/DescriptorSet.hpp>
#include <Common/Graphics/DescriptorSetLayout.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include "SpotLightComponent.hpp"

using namespace Grindstone;

REFLECT_STRUCT_BEGIN(SpotLightComponent)
	REFLECT_STRUCT_MEMBER(color)
	REFLECT_STRUCT_MEMBER(attenuationRadius)
	REFLECT_STRUCT_MEMBER(intensity)
	REFLECT_STRUCT_MEMBER(innerAngle)
	REFLECT_STRUCT_MEMBER(outerAngle)
	REFLECT_NO_SUBCAT()
REFLECT_STRUCT_END()

void Grindstone::SpotLightComponent::Construct(Grindstone::WorldContextSet& cxtSet, entt::entity entity) {
	auto& engineCore = EngineCore::GetInstance();
	auto graphicsCore = engineCore.GetGraphicsCore();
	auto eventDispatcher = engineCore.GetEventDispatcher();

	SpotLightComponent& spotLightComponent = cxtSet.GetEntityRegistry().get<SpotLightComponent>(entity);

	{
		SpotLightComponent::UniformStruct lightStruct{};
		GraphicsAPI::Buffer::CreateInfo lightUniformBufferObjectCi{};
		lightUniformBufferObjectCi.content = &lightStruct;
		lightUniformBufferObjectCi.debugName = "LightUbo";
		lightUniformBufferObjectCi.bufferUsage = GraphicsAPI::BufferUsage::Uniform;
		lightUniformBufferObjectCi.memoryUsage = GraphicsAPI::MemoryUsage::CPUToGPU;
		lightUniformBufferObjectCi.bufferSize = sizeof(SpotLightComponent::UniformStruct);

		std::array<GraphicsAPI::DescriptorSetLayout::Binding, 1> lightLayoutBindings{};
		lightLayoutBindings[0].bindingId = 0;
		lightLayoutBindings[0].count = 1;
		lightLayoutBindings[0].type = GraphicsAPI::BindingType::UniformBuffer;
		lightLayoutBindings[0].stages = GraphicsAPI::ShaderStageBit::Fragment;

		GraphicsAPI::DescriptorSetLayout::CreateInfo descriptorSetLayoutCreateInfo{};
		descriptorSetLayoutCreateInfo.debugName = "Spotlight Descriptor Set Layout";
		descriptorSetLayoutCreateInfo.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, lightLayoutBindings.data(), lightLayoutBindings.size() };
		spotLightComponent.descriptorSetLayout = graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(descriptorSetLayoutCreateInfo);

		GraphicsAPI::DescriptorSet::CreateInfo descriptorSetCreateInfo{
			.debugName = "Spotlight Descriptor Set",
			.layout = spotLightComponent.descriptorSetLayout.Get(),
			.bindingCount = 1u
		};

		for (size_t i = 0; i < 3; ++i) {
			spotLightComponent.uniformBufferObject[i] =
				graphicsCore->CreateBuffer(lightUniformBufferObjectCi);
			GraphicsAPI::DescriptorSet::Binding lightBinding = 
				GraphicsAPI::DescriptorSet::Binding::UniformBuffer( spotLightComponent.uniformBufferObject[i] );

			descriptorSetCreateInfo.bindings = &lightBinding;
			spotLightComponent.descriptorSet[i] = graphicsCore->CreateDescriptorSet(descriptorSetCreateInfo);
		}
	}

	{
		GraphicsAPI::Buffer::CreateInfo lightUniformBufferObjectCi{};
		lightUniformBufferObjectCi.debugName = "Spot Shadow Map";
		lightUniformBufferObjectCi.bufferUsage = GraphicsAPI::BufferUsage::Uniform;
		lightUniformBufferObjectCi.memoryUsage = GraphicsAPI::MemoryUsage::CPUToGPU;
		lightUniformBufferObjectCi.bufferSize = sizeof(glm::mat4);

		GraphicsAPI::DescriptorSetLayout::Binding lightUboBindingLayout{};
		lightUboBindingLayout.bindingId = 0;
		lightUboBindingLayout.count = 1;
		lightUboBindingLayout.type = GraphicsAPI::BindingType::UniformBuffer;
		lightUboBindingLayout.stages = GraphicsAPI::ShaderStageBit::Vertex;

		GraphicsAPI::DescriptorSetLayout::CreateInfo descriptorSetLayoutCreateInfo{};
		descriptorSetLayoutCreateInfo.debugName = "Spotlight Shadow Descriptor Set Layout";
		descriptorSetLayoutCreateInfo.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, &lightUboBindingLayout, 1u };
		spotLightComponent.shadowMapDescriptorSetLayout = graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(descriptorSetLayoutCreateInfo);


		GraphicsAPI::DescriptorSet::CreateInfo descriptorSetCreateInfo{};
		descriptorSetCreateInfo.debugName = "Spotlight Shadow Descriptor Set";
		descriptorSetCreateInfo.layout = spotLightComponent.shadowMapDescriptorSetLayout.Get();
		descriptorSetCreateInfo.bindingCount = 1;

		for (size_t i = 0; i < 3; ++i) {
			spotLightComponent.shadowMapUniformBufferObject[i] = graphicsCore->CreateBuffer(lightUniformBufferObjectCi);
			GraphicsAPI::DescriptorSet::Binding lightUboBinding = GraphicsAPI::DescriptorSet::Binding::UniformBuffer( spotLightComponent.shadowMapUniformBufferObject[i] );
			descriptorSetCreateInfo.bindings = &lightUboBinding;
			spotLightComponent.shadowMapDescriptorSet[i] = graphicsCore->CreateDescriptorSet(descriptorSetCreateInfo);
		}
	}
}

void Grindstone::SpotLightComponent::Destroy(Grindstone::WorldContextSet& cxtSet, entt::entity entity) {
	SpotLightComponent& spotLightComponent = cxtSet.GetEntityRegistry().get<SpotLightComponent>(entity);

	EngineCore::GetInstance().PushDeletion(
		[spotLightComponent]() {
			EngineCore& engineCore = EngineCore::GetInstance();
			GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

			for (size_t i = 0; i < 3; ++i) {
				graphicsCore->DeleteDescriptorSet(spotLightComponent.shadowMapDescriptorSet[i]);
				graphicsCore->DeleteDescriptorSet(spotLightComponent.descriptorSet[i]);
				graphicsCore->DeleteBuffer(spotLightComponent.shadowMapUniformBufferObject[i]);
				graphicsCore->DeleteBuffer(spotLightComponent.uniformBufferObject[i]);
			}
		}
	);

	spotLightComponent.shadowMapDescriptorSetLayout = nullptr;
	spotLightComponent.descriptorSetLayout = nullptr;

	for (size_t i = 0; i < 3; ++i) {
		spotLightComponent.shadowMapDescriptorSet[i] = nullptr;
		spotLightComponent.descriptorSet[i] = nullptr;
		spotLightComponent.shadowMapUniformBufferObject[i] = nullptr;
		spotLightComponent.uniformBufferObject[i] = nullptr;
	}
}
