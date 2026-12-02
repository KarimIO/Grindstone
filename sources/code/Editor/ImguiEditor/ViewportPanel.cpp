#include <imgui.h>
#include <ImGuizmo.h>

#include <glm/gtc/type_ptr.hpp>

#include <Common/Input/InputInterface.hpp>
#include <Common/Window/WindowManager.hpp>
#include <Common/Logger.hpp>
#include <Common/Profiling.hpp>
#include <EngineCore/Events/Dispatcher.hpp>
#include <EngineCore/CoreComponents/Camera/CameraComponent.hpp>
#include <EngineCore/CoreComponents/Transform/TransformComponent.hpp>
#include <EngineCore/Scenes/Manager.hpp>
#include <EngineCore/EngineCore.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/Rendering/RenderingPipeline.hpp>
#include <Editor/RendererFeatures/MousePick.hpp>
#include <Editor/EditorCamera.hpp>
#include <Editor/EditorManager.hpp>

#include "ViewportPanel.hpp"

using namespace Grindstone::Memory;
using namespace Grindstone::Editor::ImguiEditor;

bool isHovering = false;
bool shouldMousePickClick = false;
bool isHoveringLastFrame = false;
bool shouldMousePickClickLastFrame = false;
int hoverX, hoverY;

static ImGuizmo::OPERATION ConvertManipulationModeToImGuizmoOperation(Editor::ManipulationMode mode) {
	switch (mode) {
	case Editor::ManipulationMode::Rotate:
		return ImGuizmo::ROTATE;
	case Editor::ManipulationMode::Scale:
		return ImGuizmo::SCALE;
	default:
		return ImGuizmo::TRANSLATE;
	}
}

ViewportPanel::ViewportPanel() {
	camera = AllocatorCore::Allocate<EditorCamera>();

	Grindstone::EngineCore& engineCore = Editor::Manager::GetEngineCore();
	auto dispatcher = engineCore.GetEventDispatcher();
	dispatcher->AddEventListener(Grindstone::Events::EventType::MouseButton, std::bind(&ViewportPanel::OnMouseButtonEvent, this, std::placeholders::_1));
	dispatcher->AddEventListener(Grindstone::Events::EventType::MouseMoved, std::bind(&ViewportPanel::OnMouseMovedEvent, this, std::placeholders::_1));
}

ViewportPanel::~ViewportPanel() {
	AllocatorCore::Free(camera);
	camera = nullptr;
}

bool ViewportPanel::OnMouseButtonEvent(Grindstone::Events::BaseEvent* baseEvent) {
	Grindstone::Events::MousePressEvent* ev = static_cast<Grindstone::Events::MousePressEvent*>(baseEvent);

	// On release right mouse button
	if (isMovingCamera && ev != nullptr && ev->code == Grindstone::Events::MouseButtonCode::Right && !ev->isPressed) {
		isMovingCamera = false;

		Grindstone::EngineCore& engineCore = Editor::Manager::GetEngineCore();
		Grindstone::Input::Interface* input = engineCore.GetInputManager();

		input->SetCursorIsRawMotion(false);
		input->SetCursorMode(Grindstone::Input::CursorMode::Normal);

		return true;
	}

	return false;
}

bool ViewportPanel::OnMouseMovedEvent(Grindstone::Events::BaseEvent* baseEvent) {
	Grindstone::Events::MouseMovedEvent* ev = static_cast<Grindstone::Events::MouseMovedEvent*>(baseEvent);

	// On release right mouse button
	if (isMovingCamera && ev != nullptr) {
		float deltaX = static_cast<float>(ev->mouseX - startDragX);
		float deltaY = static_cast<float>(ev->mouseY - startDragY);
		camera->OffsetRotation(deltaX, deltaY);

		Grindstone::EngineCore& engineCore = Editor::Manager::GetEngineCore();
		Grindstone::Input::Interface* input = engineCore.GetInputManager();
		input->SetMousePosition(startDragX, startDragY);

		return true;
	}

	return false;
}

void ViewportPanel::HandleInput() {
	isHoveringLastFrame = isHovering;
	shouldMousePickClickLastFrame = shouldMousePickClick;
	if (!ImGui::IsWindowHovered()) {
		isHovering = false;
		shouldMousePickClick = false;
		return;
	}

	isHovering = true;

	ImGuiIO& io = ImGui::GetIO();
	Grindstone::EngineCore& engineCore = Editor::Manager::GetEngineCore();
	Grindstone::Input::Interface* input = engineCore.GetInputManager();

	if (input == nullptr) {
		return;
	}

	ImVec2 imguiPanelScreenSpacePos = ImGui::GetWindowPos();			// Offset of the specific viewport panel from the screen
	ImVec2 windowScreenSpacePos = ImGui::GetMainViewport()->Pos;		// Offset of the entire engine window from the screen
	ImVec2 viewportPanelOffset = ImGui::GetWindowContentRegionMin();	// Offset of the image (the offset due to the toolbar)

	input->GetMousePosition(hoverX, hoverY);

	hoverX -= static_cast<int>(imguiPanelScreenSpacePos.x + viewportPanelOffset.x - windowScreenSpacePos.x);
	hoverY -= static_cast<int>(imguiPanelScreenSpacePos.y + viewportPanelOffset.y - windowScreenSpacePos.y);

	if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		shouldMousePickClick = true;
	}

	if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
		input->GetMousePosition(startDragX, startDragY);

		input->SetCursorIsRawMotion(true);
		input->SetCursorMode(Grindstone::Input::CursorMode::Disabled);
		isMovingCamera = true;
	}

	if (isMovingCamera) {
		bool isWPressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::W);
		bool isSPressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::S);

		bool isDPressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::D);
		bool isAPressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::A);

		bool isSpacePressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::Space);
		bool isCtrlPressed = input->IsKeyPressed(Grindstone::Events::KeyPressCode::LeftControl);

		float xOffset = (isAPressed ? 1.f : 0.f) + (isDPressed ? -1.f : 0.f);
		float zOffset = (isWPressed ? 1.f : 0.f) + (isSPressed ? -1.f : 0.f);
		float yOffset = (isSpacePressed ? 1.f : 0.f) + (isCtrlPressed ? -1.f : 0.f);

		camera->OffsetPosition(glm::vec3(xOffset, yOffset, zOffset));
	}
}

bool ViewportPanel::HandleSelection() {
	auto& editorManager = Editor::Manager::GetInstance();
	Selection& selection = editorManager.GetSelection();
	if (selection.GetSelectedEntityCount() == 1 && selection.GetSelectedFileCount() == 0) {
		ImGuizmo::SetOrthographic(false);
		ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());

		auto pos = ImGui::GetWindowPos();
		ImGuizmo::SetRect(pos.x, pos.y, ImGui::GetWindowWidth(), ImGui::GetWindowHeight());

		ECS::Entity selectedEntity = selection.GetSingleSelectedEntity();
		TransformComponent* transformComponent = nullptr;
		if (!selectedEntity.TryGetComponent<TransformComponent>(transformComponent)) {
			return false;
		}

		glm::mat4 transformMatrix = TransformComponent::GetWorldTransformMatrix(selectedEntity);
		glm::mat4& viewMatrix = camera->GetViewMatrix();
		glm::mat4& projectionMatrix = camera->GetProjectionMatrix();

		ImGuizmo::Manipulate(
			glm::value_ptr(viewMatrix),
			glm::value_ptr(projectionMatrix),
			ConvertManipulationModeToImGuizmoOperation(editorManager.manipulationMode),
			editorManager.isManipulatingInWorldSpace ? ImGuizmo::WORLD : ImGuizmo::LOCAL,
			glm::value_ptr(transformMatrix),
			nullptr,
			nullptr
		);

		if (ImGuizmo::IsUsing()) {
			ECS::Entity parentEntity = selectedEntity.GetParent();
			glm::mat4 localMatrix;

			if (parentEntity) {
				glm::mat4 parentMatrix = TransformComponent::GetWorldTransformMatrix(parentEntity);
				localMatrix = glm::inverse(parentMatrix) * transformMatrix;
			}
			else {
				localMatrix = transformMatrix;
			}

			glm::vec3 translation, rotation, scale;
			ImGuizmo::DecomposeMatrixToComponents(
				glm::value_ptr(localMatrix),
				glm::value_ptr(translation),
				glm::value_ptr(rotation),
				glm::value_ptr(scale)
			);

			rotation *= glm::pi<float>() / 180.0f;
			glm::vec3 originalEuler = glm::eulerAngles(transformComponent->rotation);
			glm::vec3 deltaRotation = rotation - originalEuler;
			transformComponent->position = translation;
			transformComponent->rotation = glm::quat(rotation);
			transformComponent->scale = scale;

			return true;
		}
	}

	return false;
}

void ViewportPanel::RenderCamera(GraphicsAPI::CommandBuffer* commandBuffer) {
	GRIND_PROFILE_FUNC();
	if (!isShowingPanel || width < 4 || height < 4) {
		hasRenderedThisFrame = false;
		return;
	}

	camera->ResizeViewport(width, height);

	Grindstone::EngineCore& engineCore = Editor::Manager::GetEngineCore();
	Grindstone::WorldContextSet* worldContextSet = engineCore.GetWorldContextManager()->GetActiveWorldContextSet();
	Editor::Manager& editorManager = Editor::Manager::GetInstance();
	PlayMode playMode = editorManager.GetPlayMode();
	if (playMode == PlayMode::Editor) {
		camera->Render(commandBuffer);
	}
	else {
		camera->RenderPlayModeCamera(commandBuffer);
	}

	hasRenderedThisFrame = true;

	if (ImGui::GetIO().WantCaptureMouse && isHoveringLastFrame) {
		entt::entity entityId = static_cast<entt::entity>(Grindstone::Editor::RendererFeatures::MousePick::GetMousePickedEntity(commandBuffer));
		if (shouldMousePickClickLastFrame) {
			shouldMousePickClickLastFrame = false;
			shouldMousePickClick = false;

			if (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift) {
				if (entityId != entt::null) {
					ECS::Entity entity(entityId, worldContextSet);
					editorManager.GetSelection().AddEntity(entity);
				}
			}
			else {
				if (entityId != entt::null) {
					ECS::Entity entity(entityId, worldContextSet);
					editorManager.GetSelection().SetSelectedEntity(entity);
				}
				else {
					editorManager.GetSelection().Clear();
				}
			}
		}
	}

	if (isHovering) {
		camera->CaptureMousePick(Grindstone::Math::Int2(hoverX, hoverY));
	}
}

Grindstone::Editor::EditorCamera* ViewportPanel::GetCamera() const {
	return camera;
}

void ViewportPanel::DisplayCameraToPanel() {
	uint64_t textureID = camera->GetRenderOutput();

	ImTextureID texturePtr = (ImTextureID)textureID;
	ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
	ImVec2 uv0 = ImVec2{ 0, 0 };
	ImVec2 uv1 = ImVec2{ 1, 1 };
	ImGui::Image(texturePtr, viewportPanelSize, uv0, uv1);
}

void ViewportPanel::DisplayOptions() {
	EngineCore& engineCore = EngineCore::GetInstance();
	Renderer::RenderingPipeline* renderingPipeline = engineCore.GetRenderingPipeline();
	const std::vector<Renderer::RenderMode>& modes = renderingPipeline->GetDebugModes();

	ImVec2 position = ImVec2(0.0f, 24.0f);
	ImGui::SetCursorPos(position);
	const Renderer::RenderMode& currentMode = modes[camera->renderMode];
	if (ImGui::BeginCombo("##DisplayMode", currentMode.name, ImGuiComboFlags_WidthFitPreview)) {
		if (ImGui::Selectable("Show Grid", camera->isGridEnabled)) {
			camera->isGridEnabled = !camera->isGridEnabled;
		}

		if (ImGui::Selectable("Show Collider Gizmos", camera->isColliderGizmoEnabled)) {
			camera->isColliderGizmoEnabled = !camera->isColliderGizmoEnabled;
		}

		if (ImGui::Selectable("Show Bounding Spheres Gizmos", camera->isBoundingSphereGizmoEnabled)) {
			camera->isBoundingSphereGizmoEnabled = !camera->isBoundingSphereGizmoEnabled;
		}

		if (ImGui::Selectable("Show Bounding Boxes Gizmos", camera->isBoundingBoxGizmoEnabled)) {
			camera->isBoundingBoxGizmoEnabled = !camera->isBoundingBoxGizmoEnabled;
		}

		for (uint16_t i = 0; i < modes.size(); ++i) {
			bool isSelected = camera->renderMode == i;
			if (ImGui::Selectable(modes[i].name, isSelected)) {
				camera->renderMode = i;
			}
		}
		ImGui::EndCombo();
	}
}

void ViewportPanel::Render() {
	if (isShowingPanel) {
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0, 0 });
		ImGui::Begin("Viewport", &isShowingPanel);

		ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
		width = std::max((int)viewportPanelSize.x, 1);
		height = std::max((int)viewportPanelSize.y, 1);

		PlayMode playMode = Editor::Manager::GetInstance().GetPlayMode();
		bool isEditorMode = playMode == PlayMode::Editor;
		if (hasRenderedThisFrame) {
			DisplayCameraToPanel();
		}

		DisplayOptions();

		if (isEditorMode) {
			if (!HandleSelection()) {
				HandleInput();
			}
		}

		ImGui::End();
		ImGui::PopStyleVar();
	}
}
