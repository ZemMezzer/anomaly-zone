#pragma once

#include "inventory_item_object.h"
#include <optional>
#include "GearInsulation.h"

struct SBoneProtections;

class CHelmet : public CInventoryItemObject
{
private:
	typedef CInventoryItemObject inherited;
    GearInsulation m_insulation;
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
	CHelmet();
	virtual ~CHelmet();

	virtual void Load(LPCSTR section);

	virtual void Hit(float P, ALife::EHitType hit_type);

	shared_str m_BonesProtectionSect;
	shared_str m_NightVisionSect;

	virtual void OnMoveToSlot(const SInvItemPlace& previous_place);
	virtual void OnMoveToRuck(const SInvItemPlace& previous_place);
	virtual BOOL net_Spawn(CSE_Abstract* DC);
	virtual void net_Export(NET_Packet& P);
	virtual void net_Import(NET_Packet& P);
	virtual void OnH_A_Chield();

	float GetDefHitTypeProtection(ALife::EHitType hit_type);
	float GetHitTypeProtection(ALife::EHitType hit_type, s16 element);
	float GetBoneArmor(s16 element);

	static float BulletPower(float hit_power, float armor, float ap, const SBoneProtections& protection,
		std::optional<float> param1, std::optional<float> param2);
	float HitThroughArmor(float hit_power, s16 element, float ap, bool& add_wound, ALife::EHitType hit_type, bool applyWear);

protected:
	HitImmunity::HitTypeSVec m_HitTypeProtection;
	SBoneProtections* m_boneProtection;

	std::optional<float> m_fireWoundParam1 = std::nullopt;
	std::optional<float> m_fireWoundParam2 = std::nullopt;
	
public:
	float m_fPowerLoss;
	float m_fHealthRestoreSpeed;
	float m_fRadiationRestoreSpeed;
	float m_fSatietyRestoreSpeed;
	float m_fPowerRestoreSpeed;
	float m_fBleedingRestoreSpeed;

	float m_fShowNearestEnemiesDistance;

	float get_HitFracActor() const;
	void ReloadBonesProtection();
	void AddBonesProtection(LPCSTR bones_section);

	virtual CHelmet* cast_helmet() { return this; }

protected:
	virtual bool install_upgrade_impl(LPCSTR section, bool test);
	
	DECLARE_SCRIPT_REGISTER_FUNCTION
};
