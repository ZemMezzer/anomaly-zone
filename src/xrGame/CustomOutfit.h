#pragma once

#include "inventory_item_object.h"
#include <optional>
#include "GearInsulation.h"

struct SBoneProtections;

class CCustomOutfit : public CInventoryItemObject
{
private:
	typedef CInventoryItemObject inherited;
    GearInsulation m_insulation;
    struct HelmetBonus
    {
        float burn = 0.f, chemical = 0.f, radiation = 0.f, psi = 0.f;
        float burnWear = 0.f, chemicalWear = 0.f;
        float recovery = 0.f, powerLoss = 0.f, weight = 0.f;
    } m_helmetBonus;
public:
    void SetInsulation(float chemical, float shock, float radiation)
    {
        m_insulation.remaining[0] = chemical;
        m_insulation.remaining[1] = shock;
        m_insulation.remaining[2] = radiation;
        m_insulation.dirty = false;
    }
    bool InsulationChanged() const { return m_insulation.dirty; }
    float InsulationLeft(int index) const
    {
        return index >= 0 && index < 3 ? m_insulation.remaining[index] : -1.f;
    }
	CCustomOutfit();
	virtual ~CCustomOutfit();

	virtual void Load(LPCSTR section);

	//уменьшенная версия хита, для вызова, когда костюм надет на персонажа
	virtual void Hit(float P, ALife::EHitType hit_type);

	//коэффициенты на которые домножается хит
	//при соответствующем типе воздействия
	//если на персонаже надет костюм
	float GetHitTypeProtection(ALife::EHitType hit_type, s16 element);
	float GetDefHitTypeProtection(ALife::EHitType hit_type);
	float GetBoneArmor(s16 element);
	float EffectiveBoneArmor(s16 element);
	void SetPlateState(float armor, float weightDelta);
	void SetExoHelmetCondition(float condition);
	void SetHelmetUpgrades(LPCSTR upgrades);
	void SetLayerProtection(float wound, float explosion);
	float Weight() const override { return inherited::Weight() + m_plateWeightDelta + m_helmetBonus.weight; }

	float HitThroughArmor(float hit_power, s16 element, float ap, bool& add_wound, ALife::EHitType hit_type, bool applyWear);

	virtual void OnMoveToSlot(const SInvItemPlace& prev);
	virtual void OnMoveToRuck(const SInvItemPlace& previous_place);
	virtual void OnH_A_Chield();
	virtual float GetControlInertionFactor() const { return m_fControlInertionFactor; };

	virtual CCustomOutfit* cast_outfit() { return this; }

protected:
	HitImmunity::HitTypeSVec m_HitTypeProtection;

	shared_str m_ActorVisual;
	shared_str m_full_icon_name;
	SBoneProtections* m_boneProtection;
	struct ExoHelmet;
	ExoHelmet* m_exoHelmet = nullptr;
	float HelmetArmor(s16 element) const;
	// Negative until the script supplies a loadout. Non-modular outfits keep stock values.
	float m_plateArmor = -1.f;
	float m_layerWound = -1.f, m_layerExplosion = -1.f;
	float m_stockWound = 0.f, m_stockExplosion = 0.f;
	float m_plateWeightDelta = 0.f;
	u16 m_plateBones[4] = { 0xffff, 0xffff, 0xffff, 0xffff };

	std::optional<float> m_fireWoundParam1 = std::nullopt;
	std::optional<float> m_fireWoundParam2 = std::nullopt;

protected:
	u32 m_ef_equipment_type;
	u32 m_artefact_count;

public:
	float m_fPowerLoss;
	float m_fragmentProtection = 0.f;
	float m_sprintCostFactor = 1.f;
	float m_restRecoveryFactor = 1.f;
	float m_aimSwayFactor = 1.f;
	bool m_suppressWeaponRecoil = false;
	float m_additional_weight;
	float m_additional_weight2;

	float m_fHealthRestoreSpeed;
	float m_fRadiationRestoreSpeed;
	float m_fSatietyRestoreSpeed;
	float m_fPowerRestoreSpeed;
	float m_fBleedingRestoreSpeed;

	shared_str m_BonesProtectionSect;
	shared_str m_NightVisionSect;

	bool bIsHelmetAvaliable;
	bool bIsBackpackAvaliable;

	virtual u32 ef_equipment_type() const;
	virtual BOOL BonePassBullet(int boneID);
	float get_HitFracActor() const;
	const shared_str& GetFullIconName() const { return m_full_icon_name; }
	u32 get_artefact_count() const;

	virtual BOOL net_Spawn(CSE_Abstract* DC);
	virtual void net_Export(NET_Packet& P);
	virtual void net_Import(NET_Packet& P);
	void ApplySkinModel(CActor* pActor, bool bDress, bool bHUDOnly);
	void ReloadBonesProtection();
	void AddBonesProtection(LPCSTR bones_section);

protected:
	virtual bool install_upgrade_impl(LPCSTR section, bool test);

	DECLARE_SCRIPT_REGISTER_FUNCTION
};
