#include "stdafx.h"
#include "UIHudStatesWnd.h"

#include "../Actor.h"
#include "../ActorCondition.h"
#include "../EntityCondition.h"
#include "../CustomOutfit.h"
#include "../ActorHelmet.h"
#include "../inventory.h"
#include "../RadioactiveZone.h"

#include "UIStatic.h"
#include "UIProgressBar.h"
#include "UIProgressShape.h"
#include "UIXmlInit.h"
#include "UIHelper.h"
#include "ui_arrow.h"
#include "UIInventoryUtilities.h"
#include "CustomDetector.h"
#include "../ai/monsters/basemonster/base_monster.h"
#include "../PDA.h"
#include "WeaponMagazinedWGrenade.h"

CUIHudStatesWnd::CUIHudStatesWnd()
	: m_b_force_update(true),
	  m_timer_1sec(0),
	  m_last_health(0.0f),
	  m_radia_self(0.0f),
	  m_radia_hit(0.0f)
{
	for (int i = 0; i < ALife::infl_max_count; ++i)
	{
		m_zone_cur_power[i] = 0.0f;
		//--		m_zone_max_power[i] = 1.0f;
		m_zone_feel_radius[i] = 1.0f;
	}
	m_zone_hit_type[ALife::infl_rad] = ALife::eHitTypeRadiation;
	m_zone_hit_type[ALife::infl_fire] = ALife::eHitTypeBurn;
	m_zone_hit_type[ALife::infl_acid] = ALife::eHitTypeChemicalBurn;
	m_zone_hit_type[ALife::infl_psi] = ALife::eHitTypeTelepatic;
	m_zone_hit_type[ALife::infl_electra] = ALife::eHitTypeShock;

	m_zone_feel_radius_max = 0.0f;

	m_health_blink = pSettings->r_float("actor_condition", "hud_health_blink");
	clamp(m_health_blink, 0.0f, 1.0f);

	m_fake_indicators_update = false;
	//-	Load_section();
}

CUIHudStatesWnd::~CUIHudStatesWnd()
{
}

void CUIHudStatesWnd::reset_ui()
{
	m_surge = Clear;
	if (g_pGameLevel)
	{
		Level().hud_zones_list->clear();
	}

	for (int i = 0; i < ALife::infl_max_count; ++i)
	{
		m_zone_cur_power[i] = 0.f;
		if (i < it_max) m_indicator_color[i] = Clear;
	}
}

ALife::EInfluenceType CUIHudStatesWnd::get_indik_type(ALife::EHitType hit_type)
{
	ALife::EInfluenceType iz_type = ALife::infl_max_count;
	switch (hit_type)
	{
	case ALife::eHitTypeRadiation: iz_type = ALife::infl_rad;
		break;
	case ALife::eHitTypeLightBurn:
	case ALife::eHitTypeBurn: iz_type = ALife::infl_fire;
		break;
	case ALife::eHitTypeChemicalBurn: iz_type = ALife::infl_acid;
		break;
	case ALife::eHitTypeTelepatic: iz_type = ALife::infl_psi;
		break;
	case ALife::eHitTypeShock: iz_type = ALife::infl_electra;
		break; // it hasnt CStatic

	case ALife::eHitTypeStrike:
	case ALife::eHitTypeWound:
	case ALife::eHitTypeExplosion:
	case ALife::eHitTypeFireWound:
	case ALife::eHitTypeWound_2:
		//	case ALife::eHitTypePhysicStrike:
		return ALife::infl_max_count;
	default:
		NODEFAULT;
	}
	return iz_type;
}

void CUIHudStatesWnd::InitFromXml(CUIXml& xml, LPCSTR path)
{
	CUIXmlInit::InitWindow(xml, path, 0, this);
	XML_NODE* stored_root = xml.GetLocalRoot();

	XML_NODE* new_root = xml.NavigateToNode(path, 0);
	xml.SetLocalRoot(new_root);


	m_back = UIHelper::CreateStatic(xml, "back", this);
	m_ui_health_bar = UIHelper::CreateProgressBar(xml, "progress_bar_health", this);
	m_ui_health_bar_show = true;
	m_ui_stamina_bar = UIHelper::CreateProgressBar(xml, "progress_bar_stamina", this);
	m_ui_stamina_bar_show = true;
	m_ui_psy_bar = UIHelper::CreateProgressBar(xml, "progress_bar_psy", this);
	m_ui_psy_bar_show = true;
	//	m_back_v          = UIHelper::CreateStatic( xml, "back_v", this );
	//	m_static_armor    = UIHelper::CreateStatic( xml, "static_armor", this );

	/*
		m_resist_back[ALife::infl_rad]  = UIHelper::CreateStatic( xml, "resist_back_rad", this );
		m_resist_back[ALife::infl_fire] = UIHelper::CreateStatic( xml, "resist_back_fire", this );
		m_resist_back[ALife::infl_acid] = UIHelper::CreateStatic( xml, "resist_back_acid", this );
		m_resist_back[ALife::infl_psi]  = UIHelper::CreateStatic( xml, "resist_back_psi", this );
		// electra = no has CStatic!!
	*/
	m_indik[ALife::infl_rad] = UIHelper::CreateStatic(xml, "indik_rad", this);
	m_indik[ALife::infl_fire] = UIHelper::CreateStatic(xml, "indik_fire", this);
	m_indik[ALife::infl_acid] = UIHelper::CreateStatic(xml, "indik_acid", this);
	m_indik[ALife::infl_psi] = UIHelper::CreateStatic(xml, "indik_psi", this);
	// Keep the native warning triangle. The RF profile replaces its central glyph.
	m_rf_symbol = xr_new<CUIStatic>();
	m_rf_symbol->SetAutoDelete(true);
	m_rf_symbol->SetStretchTexture(true);
	m_rf_symbol->Show(false);
	m_indik[ALife::infl_psi]->AttachChild(m_rf_symbol);
	for (auto* icon : m_indik)
	{
		icon->SetCustomDraw(true);
		icon->Show(false);
	}

	//	m_lanim_name				= xml.ReadAttrib( "indik_rad", 0, "light_anim", "" );

	m_ui_weapon_cur_ammo = UIHelper::CreateTextWnd(xml, "static_cur_ammo", this);
	m_ui_weapon_fmj_ammo = UIHelper::CreateTextWnd(xml, "static_fmj_ammo", this);
	m_ui_weapon_ap_ammo = UIHelper::CreateTextWnd(xml, "static_ap_ammo", this);

	//Alundaio: Option to display a third ammo type
	m_ui_weapon_third_ammo = UIHelper::CreateTextWnd(xml, "static_third_ammo", this);
	//-Alundaio

	m_fire_mode = UIHelper::CreateTextWnd(xml, "static_fire_mode", this);
	m_ui_grenade = UIHelper::CreateTextWnd(xml, "static_grenade", this);

	m_ui_weapon_icon = UIHelper::CreateStatic(xml, "static_wpn_icon", this);
	m_ui_weapon_icon->SetShader(InventoryUtilities::GetEquipmentIconsShader());
	//	m_ui_weapon_icon->Enable	( false );
	m_ui_weapon_icon_rect = m_ui_weapon_icon->GetWndRect();

    // Anchor to the safe corner in 1600x900 design units.
    const float sy = 768.f / 900.f;
    const float sx = sy * UI().get_current_kx();
    ammoPanel = xr_new<CUIStatic>();
    ammoPanel->SetAutoDelete(true);
    AttachChild(ammoPanel);
    ammoPanel->SetWndPos(Fvector2().set(1024.f - 181.f*sx, 768.f - 77.f*sy));
    ammoPanel->SetWndSize(Fvector2().set(2*sx, 42*sy));
    ammoPanel->InitTexture("ui_inGame2_white_rect");
    ammoPanel->SetStretchTexture(true);
    ammoPanel->SetTextureColor(0xffefb663);
    auto label = [&](int index, float x, float y, float w, float h, CGameFont* font, u32 color, ETextAlignment align)
    {
        auto* label = ammoLabels[index] = xr_new<CUITextWnd>();
        label->SetAutoDelete(true);
        ammoPanel->AttachChild(label);
        label->SetWndPos(Fvector2().set(x*sx, y*sy));
        label->SetWndSize(Fvector2().set(w*sx, h*sy));
        label->SetFont(font);
        label->SetTextAlignment(align);
        label->SetVTextAlignment(valCenter);
        label->SetTextColor(color);
        label->SetEllipsis(true);
    };
    label(0,-282,0,267,21,UI().Font().amberBody,0xfff3ecdd,CGameFont::alRight);
    label(1,-282,21,267,20,UI().Font().amberSmall,0xffd4cbbb,CGameFont::alRight);
    label(2,8,0,54,42,UI().Font().amberHeading,0xfff3ecdd,CGameFont::alCenter);
    label(3,64,0,60,42,UI().Font().amberBody,0xffd4cbbb,CGameFont::alLeft);
    label(4,122,0,27,42,UI().Font().amberBold,0xffefb663,CGameFont::alCenter);
    ammoPanel->Show(false);

	//	m_ui_armor_bar    = UIHelper::CreateProgressBar( xml, "progress_bar_armor", this );

	//	m_progress_self = xr_new<CUIProgressShape>();
	//	m_progress_self->SetAutoDelete(true);
	//	AttachChild( m_progress_self );
	//	CUIXmlInit::InitProgressShape( xml, "progress", 0, m_progress_self );

	//	m_arrow				= xr_new<UI_Arrow>();
	//	m_arrow_shadow		= xr_new<UI_Arrow>();

	//	m_arrow->init_from_xml( xml, "arrow", this );
	//	m_arrow_shadow->init_from_xml( xml, "arrow_shadow", this );

	//	m_back_over_arrow = UIHelper::CreateStatic( xml, "back_over_arrow", this );

	/*
		m_bleeding_lev1 = UIHelper::CreateStatic( xml, "bleeding_level_1", this );
		m_bleeding_lev1->Show( false );
	
		m_bleeding_lev2 = UIHelper::CreateStatic( xml, "bleeding_level_2", this );
		m_bleeding_lev2->Show( false );
	
		m_bleeding_lev3 = UIHelper::CreateStatic( xml, "bleeding_level_3", this );
		m_bleeding_lev3->Show( false );
	
		m_radiation_lev1 = UIHelper::CreateStatic( xml, "radiation_level_1", this );
		m_radiation_lev1->Show( false );
	
		m_radiation_lev2 = UIHelper::CreateStatic( xml, "radiation_level_2", this );
		m_radiation_lev2->Show( false );
	
		m_radiation_lev3 = UIHelper::CreateStatic( xml, "radiation_level_3", this );
		m_radiation_lev3->Show( false );
	
		for ( int i = 0; i < it_max; ++i )
		{
			m_cur_state_LA[i] = true;
			SwitchLA( false, (ALife::EInfluenceType)i );
		}
	*/
	xml.SetLocalRoot(stored_root);
}

void CUIHudStatesWnd::on_connected()
{
	Load_section();
}

void CUIHudStatesWnd::Load_section()
{
	VERIFY(g_pGameLevel);
	if (!Level().hud_zones_list)
	{
		Level().create_hud_zones_list();
		VERIFY(Level().hud_zones_list);
	}

	//	m_actor_radia_factor = pSettings->r_float( "radiation_zone_detector", "actor_radia_factor" );
	Level().hud_zones_list->load("all_zone_detector", "zone");

	Load_section_type(ALife::infl_rad, "radiation_zone_detector");
	Load_section_type(ALife::infl_fire, "fire_zone_detector");
	Load_section_type(ALife::infl_acid, "acid_zone_detector");
	Load_section_type(ALife::infl_psi, "psi_zone_detector");
	Load_section_type(ALife::infl_electra, "electra_zone_detector"); //no uistatic
}

void CUIHudStatesWnd::Load_section_type(ALife::EInfluenceType type, LPCSTR section)
{
	/*m_zone_max_power[type] = pSettings->r_float( section, "max_power" );
	if ( m_zone_max_power[type] <= 0.0f )
	{
		m_zone_max_power[type] = 1.0f;
	}*/
	m_zone_feel_radius[type] = pSettings->r_float(section, "zone_radius");
	if (m_zone_feel_radius[type] <= 0.0f)
	{
		m_zone_feel_radius[type] = 1.0f;
	}
	if (m_zone_feel_radius_max < m_zone_feel_radius[type])
	{
		m_zone_feel_radius_max = m_zone_feel_radius[type];
	}
	m_zone_threshold[type] = pSettings->r_float(section, "threshold");
}

void CUIHudStatesWnd::Update()
{
	CActor* actor = smart_cast<CActor*>(Level().CurrentViewEntity());
	if (!actor)
	{
		return;
	}

	UpdateHealth(actor);
	UpdateActiveItemInfo(actor);
	UpdateIndicators(actor);

	UpdateZones();

	inherited::Update();
}

void CUIHudStatesWnd::UpdateHealth(CActor* actor)
{
	//	if ( Device.dwTimeGlobal - m_timer_1sec > 1000 ) // 1 sec
	//	{
	//		m_timer_1sec = Device.dwTimeGlobal;
	//	}

	// Health bar
	if (m_ui_health_bar_show == false)
	{
		if (m_ui_health_bar->IsShown())
			m_ui_health_bar->Show(false);
	}
	else
	{
		float cur_health = actor->GetfHealth();
		m_ui_health_bar->SetProgressPos(iCeil(cur_health * 100.0f * 35.f) / 35.f);
		if (_abs(cur_health - m_last_health) > m_health_blink)
		{
			m_last_health = cur_health;
			m_ui_health_bar->m_UIProgressItem.ResetColorAnimation();
		}
		if (!m_ui_health_bar->IsShown())
			m_ui_health_bar->Show(true);
	}

	// Stamina bar
	if (m_ui_stamina_bar_show == false)
	{
		if (m_ui_stamina_bar->IsShown())
			m_ui_stamina_bar->Show(false);
	}
	else
	{
		float cur_stamina = actor->conditions().GetPower();
		clamp(cur_stamina, 0.0f, 1.0f);
		m_ui_stamina_bar->SetProgressPos(iCeil(cur_stamina * 100.0f * 35.f) / 35.f);
		if (!actor->conditions().IsCantSprint())
		{
			m_ui_stamina_bar->m_UIProgressItem.ResetColorAnimation();
		}
		if (!m_ui_stamina_bar->IsShown())
			m_ui_stamina_bar->Show(true);
	}

	// Psy bar
	if (m_ui_psy_bar_show == false)
	{
		if (m_ui_psy_bar->IsShown())
			m_ui_psy_bar->Show(false);
	}
	else
	{
		float cur_psy = actor->conditions().GetPsyBar();
		clamp(cur_psy, 0.0f, 1.0f);
		m_ui_psy_bar->SetProgressPos(iCeil(cur_psy * 100.0f * 35.f) / 35.f);
		if (!m_ui_psy_bar->IsShown())
			m_ui_psy_bar->Show(true);
	}

	/*
		CCustomOutfit* outfit = actor->GetOutfit();
		if ( outfit )
		{
			m_static_armor->Show( true );
			m_ui_armor_bar->Show( true );
			m_ui_armor_bar->SetProgressPos( outfit->GetCondition() * 100.0f );
		}
		else
		{
			m_static_armor->Show( false );
			m_ui_armor_bar->Show( false );
		}
	*/
	/*
	float bleeding_speed = actor->conditions().BleedingSpeed();
	if(bleeding_speed > 0.01f)
		m_bleeding_lev1->Show(true);
	else
		m_bleeding_lev1->Show(false);

	if(bleeding_speed > 0.35f)
		m_bleeding_lev2->Show(true);
	else
		m_bleeding_lev2->Show(false);
	
	if(bleeding_speed > 0.7f)
		m_bleeding_lev3->Show(true);
	else
		m_bleeding_lev3->Show(false);
	
	
	if(m_radia_self > 0.01f)
		m_radiation_lev1->Show(true);
	else
		m_radiation_lev1->Show(false);

	if(m_radia_self > 0.35f)
		m_radiation_lev2->Show(true);
	else
		m_radiation_lev2->Show(false);
	
	if(m_radia_self > 0.7f)
		m_radiation_lev3->Show(true);
	else
		m_radiation_lev3->Show(false);
		*/
}

void CUIHudStatesWnd::UpdateActiveItemInfo(CActor* actor)
{
    ammoPanel->Show(false);
	PIItem item = actor->inventory().ActiveItem();
#ifdef STATIONARYMGUN_NEW
	CWeaponStatMgun *stm = smart_cast<CWeaponStatMgun *>(actor->Holder());
#endif
	if (item)
	{
		if (m_b_force_update)
		{
			if (item->cast_weapon())
				item->cast_weapon()->ForceUpdateAmmo();
			m_b_force_update = false;
		}

		item->GetBriefInfo(m_item_info);

        if (auto* gun = smart_cast<CWeaponMagazined*>(item); gun && m_item_info.cur_ammo.size())
        {
            m_ui_weapon_icon->Show(false);
            m_ui_weapon_cur_ammo->Show(false);
            m_ui_weapon_fmj_ammo->Show(false);
            m_ui_weapon_ap_ammo->Show(false);
            m_ui_weapon_third_ammo->Show(false);
            m_ui_grenade->Show(false);
            m_fire_mode->Show(false);
            ammoPanel->Show(true);
            ammoLabels[0]->SetText(m_item_info.name.size() ? *m_item_info.name : "");
            ammoLabels[1]->SetText(item->NameShort());
            ammoLabels[2]->SetText(*m_item_info.cur_ammo);
            ammoLabels[2]->SetTextColor(gun->GetAmmoElapsed() <= 3 ? 0xffff8068 : 0xfff3ecdd);
            const auto& reserve = gun->m_ammoType == 0 ? m_item_info.fmj_ammo :
                gun->m_ammoType == 1 ? m_item_info.ap_ammo : m_item_info.third_ammo;
            string64 count;
            xr_sprintf(count, "/ %s", reserve.size() ? *reserve : "--");
            ammoLabels[3]->SetText(count);
            ammoLabels[4]->SetText(m_item_info.fire_mode.size() ? *m_item_info.fire_mode : "");
            return;
        }

		//		UIWeaponBack.SetText		( str_name.c_str() );
		m_fire_mode->SetText(m_item_info.fire_mode.c_str());
		SetAmmoIcon(m_item_info.icon.c_str());

		m_ui_weapon_cur_ammo->Show(true);
		m_ui_weapon_fmj_ammo->Show(true);
		m_ui_weapon_ap_ammo->Show(true);
		m_ui_weapon_third_ammo->Show(true); //Alundaio: third_ammo
		m_fire_mode->Show(true);
		m_ui_grenade->Show(true);

		m_ui_weapon_cur_ammo->SetText(m_item_info.cur_ammo.c_str());
		m_ui_weapon_fmj_ammo->SetText(m_item_info.fmj_ammo.c_str());
		m_ui_weapon_ap_ammo->SetText(m_item_info.ap_ammo.c_str());

		//Alundaio: Third ammo type and also set text color for each ammo type
		if (m_ui_weapon_third_ammo)
			m_ui_weapon_third_ammo->SetText(m_item_info.third_ammo.c_str());

		m_ui_grenade->SetText(m_item_info.grenade.c_str());

		m_ui_weapon_fmj_ammo->SetTextColor(color_rgba(238, 155, 23, 150));
		m_ui_weapon_ap_ammo->SetTextColor(color_rgba(238, 155, 23, 150));
		m_ui_weapon_third_ammo->SetTextColor(color_rgba(238, 155, 23, 150));

		CWeaponMagazinedWGrenade* wpn = smart_cast<CWeaponMagazinedWGrenade*>(item);
		if (wpn && wpn->m_bGrenadeMode)
			m_ui_grenade->SetTextColor(color_rgba(238, 155, 23, 255));
		else
			m_ui_grenade->SetTextColor(color_rgba(238, 155, 23, 150));

		CWeaponMagazined* wpnm = smart_cast<CWeaponMagazined*>(item);
		if (wpnm)
		{
			if (wpnm->m_ammoType == 0)
				m_ui_weapon_fmj_ammo->SetTextColor(color_rgba(238, 155, 23, 255));
			else if (wpnm->m_ammoType == 1)
				m_ui_weapon_ap_ammo->SetTextColor(color_rgba(238, 155, 23, 255));
			else if (wpnm->m_ammoType == 2)
				m_ui_weapon_third_ammo->SetTextColor(color_rgba(238, 155, 23, 255));
		}
		//-Alundaio
	}
#ifdef STATIONARYMGUN_NEW
	else if (stm)
	{
		stm->GetBriefInfo(m_item_info);

		SetAmmoIcon(m_item_info.icon.c_str());
		m_fire_mode->SetText(m_item_info.fire_mode.c_str());

		m_ui_weapon_cur_ammo->SetText(m_item_info.cur_ammo.c_str());
		m_ui_weapon_fmj_ammo->SetText(m_item_info.fmj_ammo.c_str());
		m_ui_weapon_ap_ammo->SetText(m_item_info.ap_ammo.c_str());
		m_ui_weapon_third_ammo->SetText(m_item_info.third_ammo.c_str());

		if (stm->m_ammoType == 0)
			m_ui_weapon_fmj_ammo->SetTextColor(color_rgba(238, 155, 23, 255));
		else if (stm->m_ammoType == 1)
			m_ui_weapon_ap_ammo->SetTextColor(color_rgba(238, 155, 23, 255));
		else if (stm->m_ammoType == 2)
			m_ui_weapon_third_ammo->SetTextColor(color_rgba(238, 155, 23, 255));

		m_ui_weapon_cur_ammo->Show(true);
		m_ui_weapon_fmj_ammo->Show(true);
		m_ui_weapon_ap_ammo->Show(true);
		m_ui_weapon_third_ammo->Show(true);
		m_fire_mode->Show(true);
		m_ui_grenade->Show(false);
	}
#endif
	else
	{
		m_ui_weapon_icon->Show(false);

		m_ui_weapon_cur_ammo->Show(false);
		m_ui_weapon_fmj_ammo->Show(false);
		m_ui_weapon_ap_ammo->Show(false);
		m_ui_weapon_third_ammo->Show(false); //Alundaio: Third Ammo
		m_fire_mode->Show(false);
		m_ui_grenade->Show(false);
	}
}

void CUIHudStatesWnd::SetAmmoIcon(const shared_str& sect_name)
{
	if (!sect_name.size())
	{
		m_ui_weapon_icon->Show(false);
		return;
	}
	m_ui_weapon_icon->Show(true);

	Frect texture_rect;
	texture_rect.x1 = pSettings->r_float(sect_name, "inv_grid_x") * INV_GRID_WIDTH;
	texture_rect.y1 = pSettings->r_float(sect_name, "inv_grid_y") * INV_GRID_HEIGHT;
	texture_rect.x2 = pSettings->r_float(sect_name, "inv_grid_width") * INV_GRID_WIDTH;
	texture_rect.y2 = pSettings->r_float(sect_name, "inv_grid_height") * INV_GRID_HEIGHT;
	texture_rect.rb.add(texture_rect.lt);
	m_ui_weapon_icon->GetUIStaticItem().SetTextureRect(texture_rect);
	m_ui_weapon_icon->SetStretchTexture(true);

	if (pSettings->line_exist(sect_name, "icons_texture"))
	{
		LPCSTR icons_texture = pSettings->r_string(sect_name, "icons_texture");
		m_ui_weapon_icon->SetShader(InventoryUtilities::GetCustomIconTextureShader(icons_texture));
	}
	else
		m_ui_weapon_icon->SetShader(InventoryUtilities::GetEquipmentIconsShader());

	float h = texture_rect.height() * 0.8f;
	float w = texture_rect.width() * 0.8f;

	// now perform only width scale for ammo, which (W)size >2
	if (texture_rect.width() > 2.01f * INV_GRID_WIDTH)
		w = INV_GRID_WIDTH * 1.5f;

	m_ui_weapon_icon->SetWidth(w * UI().get_current_kx());
	m_ui_weapon_icon->SetHeight(h);
}

// ------------------------------------------------------------------------------------------------
#include <script_game_object.h>

static float dwLastFrame;

void CUIHudStatesWnd::UpdateZones()
{
	if (Device.dwFrame == dwLastFrame)
		return;

	dwLastFrame = Device.dwFrame;

	//float actor_radia = m_actor->conditions().GetRadiation() * m_actor_radia_factor;
	//m_radia_hit = _max( m_zone_cur_power[it_rad], actor_radia );

	CActor* actor = smart_cast<CActor*>(Level().CurrentViewEntity());
	if (!actor)
	{
		return;
	}
	CPda* const pda = actor->GetPDA();
	if (pda)
	{
		typedef xr_vector<CObject*> monsters;
		for (monsters::const_iterator it = pda->feel_touch.begin();
		     it != pda->feel_touch.end(); ++it)
		{
			CBaseMonster* const monster = smart_cast<CBaseMonster*>(*it);
			if (!monster || !monster->g_Alive())
				continue;

			monster->play_detector_sound();
		}
	}


	m_radia_self = actor->conditions().GetRadiation();

	float zone_max_power = actor->conditions().GetZoneMaxPower(ALife::infl_rad);
	float power = actor->conditions().GetInjuriousMaterialDamage();
	power = power / zone_max_power;
	clamp(power, 0.0f, 1.1f);
	if (m_zone_cur_power[ALife::infl_rad] < power)
	{
		m_zone_cur_power[ALife::infl_rad] = power;
	}
	m_radia_hit = m_zone_cur_power[ALife::infl_rad];

	/*	if ( Device.dwFrame % 20 == 0 )
		{
			Msg(" self = %.2f   hit = %.2f", m_radia_self, m_radia_hit );
		}*/

	//	m_arrow->SetNewValue( m_radia_hit );
	//	m_arrow_shadow->SetPos( m_arrow->GetPos() );
	/*
		power = actor->conditions().GetPsy();
		clamp( power, 0.0f, 1.1f );
		if ( m_zone_cur_power[ALife::infl_psi] < power )
		{
			m_zone_cur_power[ALife::infl_psi] = power;
		}
	*/
	if (!Level().hud_zones_list)
	{
		return;
	}

	for (int i = 0; i < ALife::infl_max_count; ++i)
	{
		if (Device.fTimeDelta < 1.0f)
		{
			m_zone_cur_power[i] *= 0.9f * (1.0f - Device.fTimeDelta);
		}
		if (m_zone_cur_power[i] < 0.01f)
		{
			m_zone_cur_power[i] = 0.0f;
		}
	}

	Fvector posf;
	posf.set(Level().CurrentControlEntity()->Position());
	Level().hud_zones_list->feel_touch_update(posf, m_zone_feel_radius_max);

	if (Level().hud_zones_list->m_ItemInfos.size() == 0)
	{
		return;
	}

	CZoneList::ItemsMapIt itb = Level().hud_zones_list->m_ItemInfos.begin();
	CZoneList::ItemsMapIt ite = Level().hud_zones_list->m_ItemInfos.end();
	for (; itb != ite; ++itb)
	{
		CCustomZone* pZone = itb->first;
		ITEM_INFO& zone_info = itb->second;
		ITEM_TYPE* zone_type = zone_info.curr_ref;

		ALife::EHitType hit_type = pZone->GetHitType();
		ALife::EInfluenceType z_type = get_indik_type(hit_type);
		/*		if ( z_type == indik_type_max )
				{
					continue;
				}
		*/

		Fvector P = Level().CurrentControlEntity()->Position();
		P.y -= 0.5f;
		float dist_to_zone = 0.0f;
		float rad_zone = 0.0f;
		pZone->CalcDistanceTo(P, dist_to_zone, rad_zone);
		clamp(dist_to_zone, 0.0f, flt_max * 0.5f);

		float fRelPow = (dist_to_zone / (rad_zone + (z_type == ALife::infl_max_count)
			                                 ? 5.0f
			                                 : m_zone_feel_radius[z_type] + 0.1f)) - 0.1f;

		zone_max_power = actor->conditions().GetZoneMaxPower(z_type);
		power = pZone->Power(dist_to_zone, rad_zone);
		//power = power / zone_max_power;
		clamp(power, 0.0f, 1.1f);

		if ((z_type != ALife::infl_max_count) && (m_zone_cur_power[z_type] < power)) //max
		{
			m_zone_cur_power[z_type] = power;
		}

		if (dist_to_zone < rad_zone + 0.9f * ((z_type == ALife::infl_max_count) ? 5.0f : m_zone_feel_radius[z_type]))
		{
			fRelPow *= 0.6f;
			if (dist_to_zone < rad_zone)
			{
				fRelPow *= 0.3f;
				fRelPow *= (2.5f - 2.0f * power); // звук зависит от силы зоны
			}
		}
		clamp(fRelPow, 0.0f, 1.0f);

		//определить текущую частоту срабатывания сигнала
		zone_info.cur_period = zone_type->freq.x + (zone_type->freq.y - zone_type->freq.x) * (fRelPow * fRelPow);

		//string256	buff_z;
		//xr_sprintf( buff_z, "zone %2.2f\n", zone_info.cur_period );
		//xr_strcat( buff, buff_z );
		if (zone_info.snd_time > zone_info.cur_period)
		{
			zone_info.snd_time = 0.0f;
			::luabind::functor<bool> funct;
			if (ai().script_engine().functor("_G.CZone_Touch", funct))
			{
				if (funct(pZone->lua_game_object()))
					HUD_SOUND_ITEM::PlaySound(zone_type->detect_snds, Fvector().set(0, 0, 0), NULL, true, false);
			}
		}
		else
		{
			zone_info.snd_time += Device.fTimeDelta;
		}
	} // for itb
}

// Scripted fields can outlive a suit change. Cache severity, never visibility.
void CUIHudStatesWnd::RefreshHazardIcons(CActor* actor)
{
	static LPCSTR const keys[] = {"hud_radiation", "hud_heat", "hud_chemicals", "hud_psi"};
	static_assert(sizeof(keys) / sizeof(*keys) == it_max, "Missing hazard HUD key");
	auto* outfit = actor->GetOutfit();
	LPCSTR firmware = outfit ? READ_IF_EXISTS(pSettings, r_string, outfit->cNameSect(), "exo_firmware", nullptr) : nullptr;
	string128 section;
	if (firmware)
		xr_sprintf(section, "exo_fw_%s", firmware);
	const bool enabled = firmware && pSettings->section_exist(section);
	static LPCSTR const colors[] = {"", "green", "yellow", "orange", "red"};
	const float kx = UI().get_current_kx();
	const Fvector2 size = Fvector2().set(52.f * kx, 46.f);
	float x = 14.f * kx;
	m_rf_symbol->Show(false);
	for (int i = 0; i < it_max; ++i)
	{
		const Severity severity = (i == ALife::infl_psi && m_surge > m_indicator_color[i]) ? m_surge : m_indicator_color[i];
		LPCSTR prefix = enabled && severity != Clear ?
			READ_IF_EXISTS(pSettings, r_string, section, keys[i], nullptr) : nullptr;
		auto* icon = m_indik[i];
		const bool visible = prefix && *prefix && strcmp(prefix, "off") != 0;
		icon->Show(visible);
		if (!visible) continue;

		icon->SetWndPos(Fvector2().set(x, 14.f));
		icon->SetWndSize(size);
		x += size.x + 5.f * kx;
		string256 texture;
		if (i == ALife::infl_psi && strcmp(prefix, "zone_exo_RF_") == 0)
		{
			xr_sprintf(texture, "%s%s", prefix, colors[severity]);
			m_rf_symbol->SetWndSize(size);
			m_rf_symbol->InitTexture(texture);
			m_rf_symbol->Show(true);
			prefix = "ui_inGame2_triangle_Psy_";
		}
		xr_sprintf(texture, "%s%s", prefix, colors[severity]);
		icon->InitTexture(texture);
	}
}

void CUIHudStatesWnd::SetSurgeIndicator(float power)
{
	m_surge = power >= .8f ? Critical : power >= .6f ? High : power >= .4f ? Moderate :
		power >= .1f ? Low : Clear;
}

void CUIHudStatesWnd::UpdateIndicators(CActor* actor)
{
	if (!m_fake_indicators_update)
		for (int i = 0; i < it_max; ++i)
			UpdateIndicatorType(actor, (ALife::EInfluenceType)i);
	RefreshHazardIcons(actor);
}

void CUIHudStatesWnd::UpdateIndicatorType(CActor* actor, ALife::EInfluenceType type)
{
	if (type < ALife::infl_rad || ALife::infl_psi < type)
	{
		VERIFY2(0, "Failed EIndicatorType for CStatic!");
		return;
	}

	float hit_power = m_zone_cur_power[type];
	ALife::EHitType hit_type = m_zone_hit_type[type];

	CCustomOutfit* outfit = actor->GetOutfit();
	CHelmet* helmet = smart_cast<CHelmet*>(actor->inventory().ItemFromSlot(HELMET_SLOT));
	float protect = (outfit) ? outfit->GetDefHitTypeProtection(hit_type) : 0.0f;
	protect += (helmet) ? helmet->GetDefHitTypeProtection(hit_type) : 0.0f;
	protect += actor->GetProtection_ArtefactsOnBelt(hit_type);

	CEntityCondition::BOOSTER_MAP& cur_booster_influences = actor->conditions().GetCurBoosterInfluences();
	CEntityCondition::BOOSTER_MAP::const_iterator it;
	if (hit_type == ALife::eHitTypeChemicalBurn)
	{
		it = cur_booster_influences.find(eBoostChemicalBurnProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}
	else if (hit_type == ALife::eHitTypeRadiation)
	{
		it = cur_booster_influences.find(eBoostRadiationProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}
	else if (hit_type == ALife::eHitTypeTelepatic)
	{
		it = cur_booster_influences.find(eBoostTelepaticProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}

	// Danger feeds gameplay and the damage overlays even without a display.
	const float residual = hit_power - protect;
	m_indicator_color[type] = hit_power < EPS ? Clear : hit_power <= protect ? Low :
		residual < m_zone_threshold[type] ? Moderate : Critical;
	float danger = 0.f;
	if (hit_power >= EPS && hit_power > protect && residual >= m_zone_threshold[type])
	{
		VERIFY(actor->conditions().GetZoneMaxPower(hit_type));
		danger = residual / actor->conditions().GetZoneMaxPower(hit_type);
	}
	actor->conditions().SetZoneDanger(danger, type);
}

float CUIHudStatesWnd::get_zone_cur_power(ALife::EHitType hit_type)
{
	ALife::EInfluenceType iz_type = get_indik_type(hit_type);
	if (iz_type == ALife::infl_max_count)
	{
		return 0.0f;
	}
	return m_zone_cur_power[iz_type];
}

void CUIHudStatesWnd::DrawZoneIndicators()
{
	CActor* actor = smart_cast<CActor*>(Level().CurrentViewEntity());
	if (!actor)
		return;

	UpdateIndicators(actor);
	DrawHazardIcons();
}

void CUIHudStatesWnd::DrawHazardIcons()
{
	for (auto* icon : m_indik)
		if (icon->IsShown())
			icon->Draw();
}

void CUIHudStatesWnd::FakeUpdateIndicatorType(u8 t, float power)
{
	ALife::EInfluenceType type = (ALife::EInfluenceType)t;
	if (type < ALife::infl_rad || ALife::infl_psi < type)
	{
		VERIFY2(0, "Failed EIndicatorType for CStatic!");
		return;
	}

	CActor* actor = smart_cast<CActor*>(Level().CurrentViewEntity());
	if (!actor)
		return;

	float hit_power = power;
	ALife::EHitType hit_type = m_zone_hit_type[type];

	CCustomOutfit* outfit = actor->GetOutfit();
	CHelmet* helmet = smart_cast<CHelmet*>(actor->inventory().ItemFromSlot(HELMET_SLOT));
	float protect = (outfit) ? outfit->GetDefHitTypeProtection(hit_type) : 0.0f;
	protect += (helmet) ? helmet->GetDefHitTypeProtection(hit_type) : 0.0f;
	protect += actor->GetProtection_ArtefactsOnBelt(hit_type);

	CEntityCondition::BOOSTER_MAP cur_booster_influences = actor->conditions().GetCurBoosterInfluences();
	CEntityCondition::BOOSTER_MAP::const_iterator it;
	if (hit_type == ALife::eHitTypeChemicalBurn)
	{
		it = cur_booster_influences.find(eBoostChemicalBurnProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}
	else if (hit_type == ALife::eHitTypeRadiation)
	{
		it = cur_booster_influences.find(eBoostRadiationProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}
	else if (hit_type == ALife::eHitTypeTelepatic)
	{
		it = cur_booster_influences.find(eBoostTelepaticProtection);
		if (it != cur_booster_influences.end())
			protect += it->second.fBoostValue;
	}

	float max_power = actor->conditions().GetZoneMaxPower(hit_type);
	protect = protect / max_power; // = 0..1

	const float residual = hit_power - protect;
	m_indicator_color[type] = hit_power < EPS ? Clear : hit_power < protect ? Low :
		residual < m_zone_threshold[type] ? Moderate : Critical;
	actor->conditions().SetZoneDanger(hit_power >= EPS && residual >= m_zone_threshold[type] ? residual : 0.f, type);
	RefreshHazardIcons(actor);
}

void CUIHudStatesWnd::EnableFakeIndicators(bool enable)
{
	m_fake_indicators_update = enable;
}
