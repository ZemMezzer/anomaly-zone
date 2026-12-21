#include "pch_script.h"
#include "CustomOutfit.h"
#include "ActorHelmet.h"

#include "inventory_space.h"
#include "Inventory.h"
#include "Actor.h"

// Only the owner changes the integrated helmet. Remote avatars follow PLAYER_EQUIPPED.
static bool SetExoHelmetDetached(CCustomOutfit* outfit, bool detached)
{
    if (!pSettings->line_exist("az_detachable", outfit->cNameSect().c_str()))
        return false;
    CActor* actor = smart_cast<CActor*>(outfit->H_Parent());
    const bool worn = actor && actor->GetOutfit() == outfit;
    if (!detached && worn && actor->inventory().ItemFromSlot(HELMET_SLOT))
        return false;
    if (outfit->bIsHelmetAvaliable != detached)
    {
        outfit->bIsHelmetAvaliable = detached;
        if (worn && !detached)
            outfit->ApplySkinModel(actor, true, false);
    }
    return true;
}

using namespace luabind;

float GetDefHitTypeProtection_CurrentOutfit(CCustomOutfit* outfit, int hit_type)
{
	return outfit->GetDefHitTypeProtection(ALife::EHitType(hit_type));
}

float GetHitTypeProtection_CurrentOutfit(CCustomOutfit* outfit, int hit_type, LPCSTR element)
{
	return outfit->GetHitTypeProtection(ALife::EHitType(hit_type), s16(element));
}

float GetDefHitTypeProtection_CurrentHelmet(CHelmet* helm, int hit_type)
{
	return helm->GetDefHitTypeProtection(ALife::EHitType(hit_type));
}

float GetHitTypeProtection_CurrentHelmet(CHelmet* helm, int hit_type, LPCSTR element)
{
	return helm->GetHitTypeProtection(ALife::EHitType(hit_type), s16(element));
}

#pragma optimize("s",on)
void CCustomOutfit::script_register(lua_State *L)
{
	module(L)
		[
			class_<CCustomOutfit, CGameObject>("CCustomOutfit")
			.def(constructor<>())
			.def_readwrite("m_fPowerLoss", &CCustomOutfit::m_fPowerLoss)
			.def_readonly("sprint_cost_factor", &CCustomOutfit::m_sprintCostFactor)
			.def_readwrite("m_additional_weight", &CCustomOutfit::m_additional_weight)
			.def_readwrite("m_additional_weight2", &CCustomOutfit::m_additional_weight2)
			.def_readwrite("m_fHealthRestoreSpeed", &CCustomOutfit::m_fHealthRestoreSpeed)
			.def_readwrite("m_fRadiationRestoreSpeed", &CCustomOutfit::m_fRadiationRestoreSpeed)
			.def_readwrite("m_fSatietyRestoreSpeed", &CCustomOutfit::m_fSatietyRestoreSpeed)
			.def_readwrite("m_fPowerRestoreSpeed", &CCustomOutfit::m_fPowerRestoreSpeed)
			.def_readwrite("m_fBleedingRestoreSpeed", &CCustomOutfit::m_fBleedingRestoreSpeed)
			.def_readonly("bIsHelmetAvaliable", &CCustomOutfit::bIsHelmetAvaliable)
			.def_readonly("bIsBackpackAvaliable", &CCustomOutfit::bIsBackpackAvaliable)
			.def("BonePassBullet", &CCustomOutfit::BonePassBullet)
			.def("get_HitFracActor", &CCustomOutfit::get_HitFracActor)
			.def("get_artefact_count", &CCustomOutfit::get_artefact_count)
			.def("GetDefHitTypeProtection", &GetDefHitTypeProtection_CurrentOutfit)
			.def("SetInsulation", &CCustomOutfit::SetInsulation)
			.def("InsulationChanged", &CCustomOutfit::InsulationChanged)
			.def("InsulationLeft", &CCustomOutfit::InsulationLeft)
			.def("GetHitTypeProtection", &GetHitTypeProtection_CurrentOutfit)
			.def("GetBoneArmor", &CCustomOutfit::GetBoneArmor)
			.def("SetExoHelmetDetached", &SetExoHelmetDetached)
			.def("SetExoHelmetCondition", &CCustomOutfit::SetExoHelmetCondition)
			.def("SetHelmetUpgrades", &CCustomOutfit::SetHelmetUpgrades)
			.def("SetPlateState", &CCustomOutfit::SetPlateState)
			.def("SetLayerProtection", &CCustomOutfit::SetLayerProtection)
		];
}

void CHelmet::script_register(lua_State *L)
{
	module(L)
		[
			class_<CHelmet, CGameObject>("CHelmet")
			.def(constructor<>())
			.def_readwrite("m_fPowerLoss", &CHelmet::m_fPowerLoss)
			.def_readwrite("m_fHealthRestoreSpeed", &CHelmet::m_fHealthRestoreSpeed)
			.def_readwrite("m_fRadiationRestoreSpeed", &CHelmet::m_fRadiationRestoreSpeed)
			.def_readwrite("m_fSatietyRestoreSpeed", &CHelmet::m_fSatietyRestoreSpeed)
			.def_readwrite("m_fPowerRestoreSpeed", &CHelmet::m_fPowerRestoreSpeed)
			.def_readwrite("m_fBleedingRestoreSpeed", &CHelmet::m_fBleedingRestoreSpeed)
			.def("get_HitFracActor", &CHelmet::get_HitFracActor)
			.def("GetDefHitTypeProtection", &GetDefHitTypeProtection_CurrentHelmet)
			.def("SetInsulation", &CHelmet::SetInsulation)
			.def("InsulationChanged", &CHelmet::InsulationChanged)
			.def("InsulationLeft", &CHelmet::InsulationLeft)
			.def("GetHitTypeProtection", &GetHitTypeProtection_CurrentHelmet)
			.def("GetBoneArmor", &CHelmet::GetBoneArmor)
		];
}
