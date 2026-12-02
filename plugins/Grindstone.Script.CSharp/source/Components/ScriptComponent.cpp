#include <Common/Math.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include <Grindstone.Script.CSharp/include/CSharpManager.hpp>
#include <Grindstone.Script.CSharp/include/Components/ScriptComponent.hpp>

using namespace Grindstone::Scripting::CSharp;

REFLECT_STRUCT_BEGIN(ScriptComponent)
	REFLECT_STRUCT_MEMBER(assembly)
	REFLECT_STRUCT_MEMBER(scriptNamespace)
	REFLECT_STRUCT_MEMBER(scriptClassName)
	REFLECT_NO_SUBCAT()
REFLECT_STRUCT_END()

void Grindstone::Scripting::CSharp::ScriptComponent::Construct(
	Grindstone::WorldContextSet& cxtSet,
	entt::entity entity
) {
	CSharpManager& csManager = CSharpManager::GetInstance();
	ScriptComponent& component = cxtSet.GetEntityRegistry().get<ScriptComponent>(entity);
	if (component.csharpObject != nullptr) {
		return;
	}
	csManager.SetupComponent(cxtSet, entity, component);
}

void Grindstone::Scripting::CSharp::ScriptComponent::Destroy(Grindstone::WorldContextSet& cxtSet, entt::entity entity) {
	CSharpManager& csManager = CSharpManager::GetInstance();
	ScriptComponent& component = cxtSet.GetEntityRegistry().get<ScriptComponent>(entity);
	csManager.DestroyComponent(cxtSet, entity, component);
}

ScriptComponent ScriptComponent::Clone(Grindstone::WorldContextSet& cxt, entt::entity newEntityId) const {
	ScriptComponent newScriptComp;

	newScriptComp.assembly = assembly;
	newScriptComp.scriptClassName = scriptClassName;
	newScriptComp.scriptNamespace = scriptNamespace;

	CSharpManager& csManager = CSharpManager::GetInstance();
	csManager.CloneComponent(*this, newScriptComp, cxt, newEntityId);

	return newScriptComp;
}
