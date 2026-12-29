////////////////////////////////////////////////////////////////////////////
//	Modified by Axel DominatoR
//	Last updated: 13/08/2015
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"

#include "customoutfit.h"
#include "../xrphysics/PhysicsShell.h"
#include "inventory_space.h"
#include "Inventory.h"
#include "Actor.h"
#include "ActorCondition.h"
#include "game_cl_base.h"
#include "Level.h"
#include "BoneProtections.h"
#include "../Include/xrRender/Kinematics.h"
#include "player_hud.h"
#include "ActorHelmet.h"
#include "xrRazom/bridge/xrr_bridge_core.h"  // xrRazom
#include "xrRazom/bridge/xrr_bridge_player.h"  // xrRazom


struct CCustomOutfit::ExoHelmet
{
	SBoneProtections bones;
	float condition = 0.f;
	bool integrated = false;
	std::optional<float> param1, param2;

	ExoHelmet()
	{
		LPCSTR sec = "helm_exo";
		bones.m_fHitFracActor = pSettings->r_float(sec, "hit_fraction_actor");
		if (pSettings->line_exist(sec, "fire_wound_param_1")) param1 = pSettings->r_float(sec, "fire_wound_param_1");
		if (pSettings->line_exist(sec, "fire_wound_param_2")) param2 = pSettings->r_float(sec, "fire_wound_param_2");
	}
};

CCustomOutfit::CCustomOutfit()
{
	m_flags.set(FUsingCondition, TRUE);

	m_HitTypeProtection.resize(ALife::eHitTypeMax);
	for (int i = 0; i < ALife::eHitTypeMax; i++)
		m_HitTypeProtection[i] = 1.0f;

	m_boneProtection = xr_new<SBoneProtections>();
	m_artefact_count = 0;
	m_BonesProtectionSect = NULL;
}

CCustomOutfit::~CCustomOutfit()
{
	xr_delete(m_boneProtection);
	xr_delete(m_exoHelmet);
}

BOOL CCustomOutfit::net_Spawn(CSE_Abstract* DC)
{
	if (IsGameTypeSingle())
		ReloadBonesProtection();

	BOOL res = inherited::net_Spawn(DC);
	return (res);
}

void CCustomOutfit::net_Export(NET_Packet& P)
{
	inherited::net_Export(P);
	P.w_float_q8(GetCondition(), 0.0f, 1.0f);
}

void CCustomOutfit::net_Import(NET_Packet& P)
{
	inherited::net_Import(P);
	float _cond;
	P.r_float_q8(_cond, 0.0f, 1.0f);
	SetCondition(_cond);
}

void CCustomOutfit::OnH_A_Chield()
{
	inherited::OnH_A_Chield();
	if (!IsGameTypeSingle())
		ReloadBonesProtection();
}


void CCustomOutfit::Load(LPCSTR section)
{
	inherited::Load(section);

	m_HitTypeProtection[ALife::eHitTypeBurn] = pSettings->r_float(section, "burn_protection");
	m_HitTypeProtection[ALife::eHitTypeStrike] = pSettings->r_float(section, "strike_protection");
	m_HitTypeProtection[ALife::eHitTypeShock] = pSettings->r_float(section, "shock_protection");
	m_HitTypeProtection[ALife::eHitTypeWound] = pSettings->r_float(section, "wound_protection");
	m_HitTypeProtection[ALife::eHitTypeRadiation] = pSettings->r_float(section, "radiation_protection");
	m_HitTypeProtection[ALife::eHitTypeTelepatic] = pSettings->r_float(section, "telepatic_protection");
	m_HitTypeProtection[ALife::eHitTypeChemicalBurn] = pSettings->r_float(section, "chemical_burn_protection");
	m_HitTypeProtection[ALife::eHitTypeExplosion] = pSettings->r_float(section, "explosion_protection");
	m_stockWound = m_HitTypeProtection[ALife::eHitTypeWound];
	m_stockExplosion = m_HitTypeProtection[ALife::eHitTypeExplosion];
	m_fragmentProtection = 0.f;
	m_HitTypeProtection[ALife::eHitTypeFireWound] = 0.f; //pSettings->r_float(section,"fire_wound_protection");
	//	m_HitTypeProtection[ALife::eHitTypePhysicStrike]= pSettings->r_float(section,"physic_strike_protection");
	m_HitTypeProtection[ALife::eHitTypeLightBurn] = m_HitTypeProtection[ALife::eHitTypeBurn];

	m_boneProtection->m_fHitFracActor = pSettings->r_float(section, "hit_fraction_actor");
	if (pSettings->line_exist(section, "fire_wound_param_1")) m_fireWoundParam1 = pSettings->r_float(section, "fire_wound_param_1");
	if (pSettings->line_exist(section, "fire_wound_param_2")) m_fireWoundParam2 = pSettings->r_float(section, "fire_wound_param_2");

	if (pSettings->line_exist(section, "nightvision_sect"))
		m_NightVisionSect = pSettings->r_string(section, "nightvision_sect");
	else
		m_NightVisionSect = "";

	if (pSettings->line_exist(section, "actor_visual"))
		m_ActorVisual = pSettings->r_string(section, "actor_visual");
	else
		m_ActorVisual = NULL;

	m_ef_equipment_type = pSettings->r_u32(section, "ef_equipment_type");
	m_fPowerLoss = READ_IF_EXISTS(pSettings, r_float, section, "power_loss", 1.0f);
	clamp(m_fPowerLoss, EPS, 1.0f);
	m_sprintCostFactor = READ_IF_EXISTS(pSettings, r_float, section, "sprint_cost_factor", 1.f);
	m_restRecoveryFactor = READ_IF_EXISTS(pSettings, r_float, section, "rest_recovery_factor", 1.f);
	m_aimSwayFactor = READ_IF_EXISTS(pSettings, r_float, section, "aim_sway_factor", 1.f);
	m_suppressWeaponRecoil = READ_IF_EXISTS(pSettings, r_bool, section, "suppress_weapon_recoil", false);

	m_additional_weight = pSettings->r_float(section, "additional_inventory_weight");
	m_additional_weight2 = pSettings->r_float(section, "additional_inventory_weight2");

	m_fHealthRestoreSpeed = READ_IF_EXISTS(pSettings, r_float, section, "health_restore_speed", 0.0f);
	m_fRadiationRestoreSpeed = READ_IF_EXISTS(pSettings, r_float, section, "radiation_restore_speed", 0.0f);
	m_fSatietyRestoreSpeed = READ_IF_EXISTS(pSettings, r_float, section, "satiety_restore_speed", 0.0f);
	m_fPowerRestoreSpeed = READ_IF_EXISTS(pSettings, r_float, section, "power_restore_speed", 0.0f);
	m_fBleedingRestoreSpeed = READ_IF_EXISTS(pSettings, r_float, section, "bleeding_restore_speed", 0.0f);
	m_fControlInertionFactor = READ_IF_EXISTS(pSettings, r_float, section, "control_inertion_factor", 1.0f);

	m_full_icon_name = pSettings->r_string(section, "full_icon_name");
	m_artefact_count = READ_IF_EXISTS(pSettings, r_u32, section, "artefact_count", 0);
	//clamp(m_artefact_count, (u32)0, (u32)5);
	m_artefact_count = _max(m_artefact_count, (u32)0);

	const bool integrated = READ_IF_EXISTS(pSettings, r_bool, section, "integrated_exo_helmet", false);
	if (!m_exoHelmet && (integrated || (pSettings->section_exist("az_detachable") && pSettings->line_exist("az_detachable", section))))
	{
		m_exoHelmet = xr_new<ExoHelmet>();
		m_exoHelmet->integrated = integrated;
	}
	m_BonesProtectionSect = READ_IF_EXISTS(pSettings, r_string, section, "bones_koeff_protection", "");
	bIsHelmetAvaliable = !!READ_IF_EXISTS(pSettings, r_bool, section, "helmet_avaliable", true);
	bIsBackpackAvaliable = !!READ_IF_EXISTS(pSettings, r_bool, section, "backpack_avaliable", true);

	// Added by Axel, to enable optional condition use on any item
	m_flags.set(FUsingCondition, READ_IF_EXISTS(pSettings, r_bool, section, "use_condition", TRUE));
}

void CCustomOutfit::ReloadBonesProtection()
{
	CObject* parent = H_Parent();
	if (IsGameTypeSingle())
		parent = smart_cast<CObject*>(Level().CurrentViewEntity());

	if (parent && parent->Visual() && m_BonesProtectionSect.size())
	{
		auto* skeleton = smart_cast<IKinematics*>(parent->Visual());
		if (!skeleton) return;
		m_boneProtection->reload(m_BonesProtectionSect, skeleton);
		if (m_exoHelmet)
			m_exoHelmet->bones.reload(pSettings->r_string("helm_exo", "bones_koeff_protection"), skeleton);
		m_plateBones[0] = skeleton->LL_BoneID("bip01_pelvis");
		m_plateBones[1] = skeleton->LL_BoneID("bip01_spine");
		m_plateBones[2] = skeleton->LL_BoneID("bip01_spine1");
		m_plateBones[3] = skeleton->LL_BoneID("bip01_spine2");
	}
}

void CCustomOutfit::Hit(float hit_power, ALife::EHitType hit_type)
{
	float immunity = GetHitImmunity(hit_type);
	if (auto* actor = smart_cast<CActor*>(H_Parent()))
	{
		if (hit_type == ALife::eHitTypeRadiation)
			return;
		const float wear = hit_type == ALife::eHitTypeChemicalBurn ? m_helmetBonus.chemicalWear :
			(hit_type == ALife::eHitTypeBurn || hit_type == ALife::eHitTypeLightBurn) ? m_helmetBonus.burnWear : 0.f;
		if (wear != 0.f)
			immunity = _max(EPS, (immunity > 0.f ? immunity : 0.01f) + wear);
		immunity = m_insulation.Wear(hit_type, hit_power, immunity, actor->conditions().TraitWear(false));
	}
	hit_power *= immunity;
	ChangeCondition(-hit_power);
}

// Helmet upgrades are temporary. Never add them to the outfit's upgrade tree.
void CCustomOutfit::SetHelmetUpgrades(LPCSTR upgrades)
{
	HelmetBonus next;
	for (int i = 0, count = _GetItemCount(upgrades); i < count; ++i)
	{
		string256 id;
		_GetItem(upgrades, i, id, sizeof(id));
		if (!pSettings->line_exist(id, "section"))
			continue;
		LPCSTR section = pSettings->r_string(id, "section");
		next.burn += READ_IF_EXISTS(pSettings, r_float, section, "burn_protection", 0.f);
		next.chemical += READ_IF_EXISTS(pSettings, r_float, section, "chemical_burn_protection", 0.f);
		next.radiation += READ_IF_EXISTS(pSettings, r_float, section, "radiation_protection", 0.f);
		next.psi += READ_IF_EXISTS(pSettings, r_float, section, "telepatic_protection", 0.f);
		next.recovery += READ_IF_EXISTS(pSettings, r_float, section, "power_restore_speed", 0.f);
		next.powerLoss += READ_IF_EXISTS(pSettings, r_float, section, "power_loss", 0.f);
		next.weight += READ_IF_EXISTS(pSettings, r_float, section, "inv_weight", 0.f);
		if (pSettings->line_exist(section, "immunities_sect_add"))
		{
			LPCSTR wear = pSettings->r_string(section, "immunities_sect_add");
			next.burnWear += READ_IF_EXISTS(pSettings, r_float, wear, "burn_immunity", 0.f);
			next.chemicalWear += READ_IF_EXISTS(pSettings, r_float, wear, "chemical_burn_immunity", 0.f);
		}
	}

	m_fPowerRestoreSpeed += next.recovery - m_helmetBonus.recovery;
	m_fPowerLoss += next.powerLoss - m_helmetBonus.powerLoss;
	const bool changed = next.weight != m_helmetBonus.weight;
	m_helmetBonus = next;
	if (changed && m_pInventory)
		m_pInventory->CalcTotalWeight();
}

void CCustomOutfit::SetLayerProtection(float wound, float explosion)
{
	m_layerWound = wound;
	m_layerExplosion = explosion;
}

float CCustomOutfit::GetDefHitTypeProtection(ALife::EHitType hit_type)
{
	// Layers already account for wear. Only the upgrade delta scales with suit condition.
	if (hit_type == ALife::eHitTypeWound && m_layerWound >= 0.f)
		return _max(0.f, m_layerWound + (m_HitTypeProtection[hit_type] - m_stockWound) * GetCondition());
	if (hit_type == ALife::eHitTypeExplosion && m_layerExplosion >= 0.f)
		return _max(0.f, m_layerExplosion + (m_HitTypeProtection[hit_type] - m_stockExplosion) * GetCondition());
	float protection = m_HitTypeProtection[hit_type];
	switch (hit_type)
	{
	case ALife::eHitTypeBurn:
	case ALife::eHitTypeLightBurn: protection += m_helmetBonus.burn; break;
	case ALife::eHitTypeChemicalBurn: protection += m_helmetBonus.chemical; break;
	case ALife::eHitTypeRadiation: protection += m_helmetBonus.radiation; break;
	case ALife::eHitTypeTelepatic: protection += m_helmetBonus.psi; break;
	default: break;
	}
	return protection * m_insulation.Factor(hit_type, GetCondition());
}

float CCustomOutfit::GetHitTypeProtection(ALife::EHitType hit_type, s16 element)
{
	float fBase = GetDefHitTypeProtection(hit_type);
	float bone = m_boneProtection->getBoneProtection(element);
	return fBase * bone;
}

void CCustomOutfit::SetPlateState(float armor, float weightDelta)
{
	clamp(armor, 0.f, 0.72f);
	m_plateArmor = armor;
	if (m_plateWeightDelta != weightDelta)
	{
		m_plateWeightDelta = _max(weightDelta, -inherited::Weight());
		if (m_pInventory) m_pInventory->CalcTotalWeight();
	}
}

void CCustomOutfit::SetExoHelmetCondition(float condition)
{
	if (!m_exoHelmet) return;
	clamp(condition, 0.f, 1.f);
	m_exoHelmet->condition = condition;
}

float CCustomOutfit::HelmetArmor(s16 element) const
{
	if (!m_exoHelmet || bIsHelmetAvaliable || element < 0)
		return 0.f;
	return m_exoHelmet->bones.getBoneArmor(element) * (m_exoHelmet->integrated ? GetCondition() : m_exoHelmet->condition);
}

float CCustomOutfit::EffectiveBoneArmor(s16 element)
{
	if (m_plateArmor < 0.f)
		return m_boneProtection->getBoneArmor(element) * GetCondition();
	// Only the jacket layer scales with suit wear. Plate wear is already included.
	for (u16 bone : m_plateBones)
		if (element >= 0 && bone == u16(element))
			return 0.011f * GetCondition() + m_plateArmor;
	return HelmetArmor(element);
}

float CCustomOutfit::GetBoneArmor(s16 element)
{
	if (m_plateArmor >= 0.f)
		return EffectiveBoneArmor(element);
	return m_boneProtection->getBoneArmor(element);
}
#pragma optimize( "", off )
float CCustomOutfit::HitThroughArmor(float hit_power, s16 element, float ap, bool& add_wound, ALife::EHitType hit_type, bool applyWear)
{
	if (Core.ParamsData.test(ECoreParams::dbgbullet))
		Msg("CCustomOutfit::HitThroughArmor hit_type=%d | unmodified hit_power=%f", (u32)hit_type, hit_power);

	float NewHitPower = hit_power;
	if (hit_type == ALife::eHitTypeFireWound)
	{
		// Head hits must not use the torso plates' penetration or damage floor.
		const float helmetArmor = HelmetArmor(element);
		if (helmetArmor > 0.f)
		{
			NewHitPower = CHelmet::BulletPower(hit_power, helmetArmor, ap, m_exoHelmet->bones,
				m_exoHelmet->param1, m_exoHelmet->param2);
		}
		else if (m_plateArmor < 0.f && m_fireWoundParam1.has_value() && m_fireWoundParam2.has_value())
		{
			float ba = EffectiveBoneArmor(element);
			if (ba <= 0.0f)
				return NewHitPower;

			float BoneArmor = ba;
			float var1 = m_fireWoundParam1.value();
			float var2 = m_fireWoundParam2.value();
			if (ap <= BoneArmor / var2)
			{
				float d_hit_power = get_HitFracActor();

				if (ap <= BoneArmor * var2)
				{
					d_hit_power = get_HitFracActor() * var1;
				}

				NewHitPower *= d_hit_power;

				if (Core.ParamsData.test(ECoreParams::dbgbullet))
					Msg("CHelmet::HitThroughArmor AP(%f) <= bone_armor(%f) [HitFracActor=%f] modified hit_power=%f", ap,
						BoneArmor, get_HitFracActor(), NewHitPower);
			}
			else
			{
				float d_hit_power = (ap - BoneArmor * var2) / (ap * (1.1f - BoneArmor * var1));
				if (ap / 2 > BoneArmor / var2)
				{
					d_hit_power = d_hit_power / var1;
				}

				clamp(d_hit_power, get_HitFracActor(), 1.0f);

				NewHitPower *= d_hit_power;

				if (Core.ParamsData.test(ECoreParams::dbgbullet))
					Msg("CHelmet::HitThroughArmor AP(%f) > bone_armor(%f) [HitFracActor=%f] modified hit_power=%f", ap,
						BoneArmor, get_HitFracActor(), NewHitPower);
			}
		}
		else
		{
			float ba = EffectiveBoneArmor(element);
			if (ba <= 0.0f)
				return NewHitPower;

			float BoneArmor = ba;
			if (ap <= BoneArmor)
			{
				//пуля НЕ пробила бронь
				NewHitPower *= get_HitFracActor();
				//add_wound = false; 	//раны нет

				if (Core.ParamsData.test(ECoreParams::dbgbullet))
					Msg("CCustomOutfit::HitThroughArmor AP(%f) <= bone_armor(%f) [HitFracActor=%f] modified hit_power=%f",
						ap, BoneArmor, get_HitFracActor(), NewHitPower);
			}
			else
			{
				float d_hit_power = (ap - BoneArmor) / (ap * (m_plateArmor >= 0.f ? 0.9f - 0.4f * m_plateArmor : m_boneProtection->APScale));
				clamp(d_hit_power, get_HitFracActor(), 1.0f);

				NewHitPower *= d_hit_power;

				if (Core.ParamsData.test(ECoreParams::dbgbullet))
					Msg("CCustomOutfit::HitThroughArmor AP(%f) > bone_armor(%f) [HitFracActor=%f] modified hit_power=%f",
						ap, BoneArmor, get_HitFracActor(), NewHitPower);
			}
		}
	}
	else
	{
		float one = 0.1f;
		if (hit_type == ALife::eHitTypeStrike ||
			hit_type == ALife::eHitTypeWound ||
			hit_type == ALife::eHitTypeWound_2 ||
			hit_type == ALife::eHitTypeExplosion)
		{
			one = 1.0f;
		}
		float protect = GetDefHitTypeProtection(hit_type);
		NewHitPower -= protect * one;

		if (NewHitPower < 0.f)
			NewHitPower = 0.f;

		if (Core.ParamsData.test(ECoreParams::dbgbullet))
			Msg("CCustomOutfit::HitThroughArmor hit_type=%d | After HitTypeProtection(%f) hit_power=%f", (u32)hit_type,
			    protect * one, NewHitPower);
	}
	//увеличить изношенность костюма
	if (applyWear)
		Hit(hit_power, hit_type);

	if (Core.ParamsData.test(ECoreParams::dbgbullet))
		Msg("CCustomOutfit::HitThroughArmor hit_type=%d | After Immunities hit_power=%f", (u32)hit_type, NewHitPower);

	return NewHitPower;
}
#pragma optimize( "", on )
BOOL CCustomOutfit::BonePassBullet(int boneID)
{
	return m_boneProtection->getBonePassBullet(s16(boneID));
}

#include "torch.h"

void CCustomOutfit::OnMoveToSlot(const SInvItemPlace& prev)
{
	if (m_pInventory)
	{
		CActor* pActor = smart_cast<CActor*>(H_Parent());
		if (pActor)
		{
			ApplySkinModel(pActor, true, false);
			if (prev.type == eItemPlaceSlot && !bIsHelmetAvaliable)
			{
				if (pActor->GetNightVisionStatus())
					pActor->SwitchNightVision(true, false);
			}
			PIItem pHelmet = pActor->inventory().ItemFromSlot(HELMET_SLOT);
			if (pHelmet && !bIsHelmetAvaliable)
				pActor->inventory().Ruck(pHelmet, false);

			PIItem pBackpack = pActor->inventory().ItemFromSlot(BACKPACK_SLOT);
			if (pBackpack && !bIsBackpackAvaliable)
				pActor->inventory().Ruck(pBackpack, false);

			// xrRazom: a load re-slots the outfit from its saved slot, not from the ruck.
			if (prev.type == eItemPlaceRuck)
				xrr_on_outfit_worn_changed(pActor);
		}
	}
}

void CCustomOutfit::ApplySkinModel(CActor* pActor, bool bDress, bool bHUDOnly)
{
	// xrRazom: a player avatar's model is the sender's own visual, set from
	// PLAYER_EQUIPPED; slotting its outfit must not swap it a second time.
	if (xrr_is_player_dummy(pActor->ID()))
		return;

	// Resolve both slots together after inventory transfers have settled.
	if (pActor == Level().CurrentEntity() && pSettings->line_exist("az_outfits", bDress ? *cNameSect() : "bare") && (!bDress || bIsHelmetAvaliable))
		bHUDOnly = true;

	if (bDress)
	{
		if (!bHUDOnly && m_ActorVisual.size())
		{
			shared_str NewVisual = NULL;
			char* TeamSection = Game().getTeamSection(pActor->g_Team());
			if (TeamSection)
			{
				if (pSettings->line_exist(TeamSection, *cNameSect()))
				{
					NewVisual = pSettings->r_string(TeamSection, *cNameSect());
					string256 SkinName;

					xr_strcpy(SkinName, pSettings->r_string("mp_skins_path", "skin_path"));
					xr_strcat(SkinName, *NewVisual);
					xr_strcat(SkinName, ".ogf");
					NewVisual._set(SkinName);
				}
			}
			if (!NewVisual.size())
				NewVisual = m_ActorVisual;

			pActor->ChangeVisual(NewVisual);
		}


		if (pActor == Level().CurrentViewEntity())
			g_player_hud->load(pSettings->r_string(cNameSect(), "player_hud_section"));
	}
	else
	{
		if (!bHUDOnly && m_ActorVisual.size())
		{
			shared_str DefVisual = pActor->GetDefaultVisualOutfit();
			if (DefVisual.size())
			{
				pActor->ChangeVisual(DefVisual);
			};
		}

		if (pActor == Level().CurrentViewEntity())
			g_player_hud->load_default();
	}
}

void CCustomOutfit::OnMoveToRuck(const SInvItemPlace& prev)
{
	if (m_pInventory && prev.type == eItemPlaceSlot)
	{
		CActor* pActor = smart_cast<CActor*>(H_Parent());
		if (pActor)
		{
			ApplySkinModel(pActor, false, false);
			if (!bIsHelmetAvaliable)
				pActor->SwitchNightVision(false);
			xrr_on_outfit_worn_changed(pActor); // xrRazom
		}
	}
};

u32 CCustomOutfit::ef_equipment_type() const
{
	return (m_ef_equipment_type);
}

u32 CCustomOutfit::get_artefact_count() const
{
	u32 artefact_count = m_artefact_count;
	::luabind::functor<int> funct;
		if (ai().script_engine().functor("_G.CCustomOutfit_get_artefact_count", funct))
		{
			artefact_count = funct(artefact_count);
		}
	return (artefact_count);
}

bool CCustomOutfit::install_upgrade_impl(LPCSTR section, bool test)
{
	bool result = inherited::install_upgrade_impl(section, test);

	result |= process_if_exists(section, "burn_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeBurn], test);
	result |= process_if_exists(section, "shock_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeShock], test);
	result |= process_if_exists(section, "strike_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeStrike], test);
	result |= process_if_exists(section, "wound_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeWound], test);
	result |= process_if_exists(section, "radiation_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeRadiation], test);
	result |= process_if_exists(section, "telepatic_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeTelepatic], test);
	result |= process_if_exists(section, "chemical_burn_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeChemicalBurn], test);
	result |= process_if_exists(section, "fragment_protection", &CInifile::r_float, m_fragmentProtection, test);
	result |= process_if_exists(section, "explosion_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeExplosion], test);
	result |= process_if_exists(section, "fire_wound_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypeFireWound], test);
	//	result |= process_if_exists( section, "physic_strike_protection", &CInifile::r_float, m_HitTypeProtection[ALife::eHitTypePhysicStrike], test );
	LPCSTR str;
	bool result2 = process_if_exists_set(section, "nightvision_sect", &CInifile::r_string, str, test);
	if (result2 && !test)
	{
		m_NightVisionSect._set(str);
	}
	result |= result2;

	result2 = process_if_exists_set(section, "bones_koeff_protection", &CInifile::r_string, str, test);
	if (result2 && !test)
	{
		m_BonesProtectionSect = str;
		ReloadBonesProtection();
	}
	result2 = process_if_exists_set(section, "bones_koeff_protection_add", &CInifile::r_string, str, test);
	if (result2 && !test)
		AddBonesProtection(str);

	result |= result2;
	result |= process_if_exists(section, "hit_fraction_actor", &CInifile::r_float, m_boneProtection->m_fHitFracActor, test);

	result |= process_if_exists(section, "additional_inventory_weight", &CInifile::r_float, m_additional_weight, test);
	result |= process_if_exists(section, "additional_inventory_weight2", &CInifile::r_float, m_additional_weight2, test);

	result |= process_if_exists(section, "health_restore_speed", &CInifile::r_float, m_fHealthRestoreSpeed, test);
	result |= process_if_exists(section, "radiation_restore_speed", &CInifile::r_float, m_fRadiationRestoreSpeed, test);
	result |= process_if_exists(section, "satiety_restore_speed", &CInifile::r_float, m_fSatietyRestoreSpeed, test);
	result |= process_if_exists(section, "power_restore_speed", &CInifile::r_float, m_fPowerRestoreSpeed, test);
	result |= process_if_exists(section, "bleeding_restore_speed", &CInifile::r_float, m_fBleedingRestoreSpeed, test);

	result |= process_if_exists_set(section, "sprint_cost_factor", &CInifile::r_float, m_sprintCostFactor, test);
	result |= process_if_exists(section, "power_loss", &CInifile::r_float, m_fPowerLoss, test);
	clamp(m_fPowerLoss, 0.0f, 1.0f);

	result |= process_if_exists(section, "artefact_count", &CInifile::r_u32, m_artefact_count, test);
	//clamp(m_artefact_count, (u32)0, (u32)5);
	m_artefact_count = _max(m_artefact_count, (u32)0);

	return result;
}

void CCustomOutfit::AddBonesProtection(LPCSTR bones_section)
{
	CObject* parent = H_Parent();
	if (IsGameTypeSingle())
		parent = smart_cast<CObject*>(Level().CurrentViewEntity());

	if (parent && parent->Visual() && m_BonesProtectionSect.size())
		m_boneProtection->add(bones_section, smart_cast<IKinematics*>(parent->Visual()));
}

float CCustomOutfit::get_HitFracActor() const
{
	return m_plateArmor >= 0.f ? _max(0.1f, 0.9f - 1.5f * m_plateArmor) : m_boneProtection->m_fHitFracActor;
}
