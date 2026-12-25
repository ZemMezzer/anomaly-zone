#include "stdafx.h"
#pragma hdrstop

#include "../xrRender/uber_deffer.h"
#include "../xrRender/dxRenderDeviceRender.h"
#include "Blender_deffer_model.h"

CBlender_deffer_model::CBlender_deffer_model()
{
	description.CLS = B_MODEL;
	description.version = 2;
	oTessellation.Count = 4;
	oTessellation.IDselected = 0;
	oAREF.value = 32;
	oAREF.min = 0;
	oAREF.max = 255;
	oBlend.value = FALSE;
}

CBlender_deffer_model::~CBlender_deffer_model()
{
}

void CBlender_deffer_model::Save(IWriter& fs)
{
	IBlender::Save(fs);
	xrPWRITE_PROP(fs, "Use alpha-channel", xrPID_BOOL, oBlend);
	xrPWRITE_PROP(fs, "Alpha ref", xrPID_INTEGER, oAREF);
	xrP_TOKEN::Item I;
	xrPWRITE_PROP(fs, "Tessellation", xrPID_TOKEN, oTessellation);
	I.ID = 0;
	xr_strcpy(I.str, "NO_TESS");
	fs.w(&I, sizeof(I));
	I.ID = 1;
	xr_strcpy(I.str, "TESS_PN");
	fs.w(&I, sizeof(I));
	I.ID = 2;
	xr_strcpy(I.str, "TESS_HM");
	fs.w(&I, sizeof(I));
	I.ID = 3;
	xr_strcpy(I.str, "TESS_PN+HM");
	fs.w(&I, sizeof(I));
}

void CBlender_deffer_model::Load(IReader& fs, u16 version)
{
	IBlender::Load(fs, version);

	switch (version)
	{
	case 0:
		oAREF.value = 32;
		oAREF.min = 0;
		oAREF.max = 255;
		oBlend.value = FALSE;
		break;
	case 1:
	default:
		xrPREAD_PROP(fs, xrPID_BOOL, oBlend);
		xrPREAD_PROP(fs, xrPID_INTEGER, oAREF);
		break;
	}
	if (version > 1)
	{
		xrPREAD_PROP(fs, xrPID_TOKEN, oTessellation);
	}
}

void CBlender_deffer_model::Compile(CBlender_Compile& C)
{
	IBlender::Compile(C);

	BOOL bForward = FALSE;
	if (oBlend.value && oAREF.value < 16) bForward = TRUE;
	if (oStrictSorting.value) bForward = TRUE;

	if (bForward)
	{
		// forward rendering
		LPCSTR vsname, psname;
		switch (C.iElement)
		{
		case 0: //
		case 1: //
			vsname = psname = "model_def_lq";
			C.r_Pass(vsname, psname,TRUE,TRUE,FALSE,TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, TRUE, oAREF.value);
			//C.r_Sampler			("s_base",	C.L_textures[0]);
			C.r_dx10Texture("s_base", C.L_textures[0]);
			C.r_dx10Sampler("smp_base");
			C.r_End();
			break;
		default:
			break;
		}
	}
	else
	{
		BOOL bAref = oBlend.value;
		// deferred rendering
		// codepath is the same, only the shaders differ

		bool bUseATOC = (bAref && (RImplementation.o.dx10_msaa_alphatest == CRender::MSAA_ATEST_DX10_0_ATOC));

		C.TessMethod = oTessellation.IDselected;
		switch (C.iElement)
		{
		case SE_R2_NORMAL_HQ: // deffer
		{
			if (bUseATOC)
			{
				uber_deffer(C, true, "model", "base_atoc", bAref, 0, true);
				C.r_Stencil(TRUE, D3DCMP_ALWAYS, 0xff, 0x7f, D3DSTENCILOP_KEEP, D3DSTENCILOP_REPLACE,
				            D3DSTENCILOP_KEEP);
				C.r_StencilRef(0x01);
				C.r_ColorWriteEnable(false, false, false, false);
				//	Alpha to coverage.
				C.RS.SetRS(XRDX10RS_ALPHATOCOVERAGE, TRUE);
				C.r_End();
			}

			// Opt in only for opaque, non-tessellated models with a masked micro-normal pair.
			string_path micro, mask, path;
			const bool microCandidate = !C.HudElement && !bAref && !C.TessMethod &&
				!C.bDetail_Diffuse && !C.bDetail_Bump && !C.bUseSteepParallax &&
				ps_r2_ls_flags.test(R2FLAG_DETAIL_BUMP) && !C.L_textures.empty() &&
				_strnicmp(*C.L_textures[0], "act\\act_arm_", 12) == 0 &&
				DEV->m_textures_description.GetBumpName(C.L_textures[0]).size();
			if (microCandidate)
			{
				strconcat(sizeof(micro), micro, *C.L_textures[0], "_micro");
				strconcat(sizeof(mask), mask, micro, "_mask");
			}
			if (microCandidate && FS.exist(path, "$game_textures$", micro, ".dds") &&
				FS.exist(path, "$game_textures$", mask, ".dds") &&
				FS.exist(path, "$game_shaders$", "r3\\deffer_micro_bump-hq.ps"))
			{
				uber_deffer(C, true, "model", "micro", FALSE, 0, true);
				C.r_dx10Texture("s_micro", micro);
				C.r_dx10Texture("s_micro_mask", mask);
			}
			else if (C.HudElement)
			{
				uber_deffer(C, true, "model_hud", "base_hud", bAref, 0, true);
				C.r_dx10Texture("s_hud_rain", "fx\\hud_rain");
			}
			else
				uber_deffer(C, true, "model", "base", bAref, 0, true);

			C.r_Stencil(TRUE, D3DCMP_ALWAYS, 0xff, 0x7f, D3DSTENCILOP_KEEP, D3DSTENCILOP_REPLACE, D3DSTENCILOP_KEEP);
			C.r_StencilRef(0x01);
			if (bUseATOC) C.RS.SetRS(D3DRS_ZFUNC, D3DCMP_EQUAL);
			C.r_End();
			break;
		}
		case SE_R2_NORMAL_LQ: // deffer
			if (bUseATOC)
			{
				uber_deffer(C, false, "model", "base_atoc", bAref, 0, true);
				C.r_Stencil(TRUE, D3DCMP_ALWAYS, 0xff, 0x7f, D3DSTENCILOP_KEEP, D3DSTENCILOP_REPLACE,
				            D3DSTENCILOP_KEEP);
				C.r_StencilRef(0x01);
				C.r_ColorWriteEnable(false, false, false, false);
				//	Alpha to coverage.
				C.RS.SetRS(XRDX10RS_ALPHATOCOVERAGE, TRUE);
				C.r_End();
			}

			uber_deffer(C, false, "model", "base", bAref, 0, true);
			C.r_Stencil(TRUE, D3DCMP_ALWAYS, 0xff, 0x7f, D3DSTENCILOP_KEEP, D3DSTENCILOP_REPLACE, D3DSTENCILOP_KEEP);
			C.r_StencilRef(0x01);
			if (bUseATOC) C.RS.SetRS(D3DRS_ZFUNC, D3DCMP_EQUAL);
			C.r_End();
			break;
		case SE_R2_SHADOW: // smap
			if (bAref)
			{
				//if (RImplementation.o.HW_smap)	C.r_Pass	("shadow_direct_model_aref","shadow_direct_base_aref",	FALSE,TRUE,TRUE,FALSE,D3DBLEND_ZERO,D3DBLEND_ONE,TRUE,220);
				//else							C.r_Pass	("shadow_direct_model_aref","shadow_direct_base_aref",	FALSE);
				//C.r_Sampler		("s_base",C.L_textures[0]);
				C.r_Pass("shadow_direct_model_aref", "shadow_direct_base_aref", FALSE,TRUE,TRUE,FALSE, D3DBLEND_ZERO,
				         D3DBLEND_ONE,TRUE, 220);
				C.r_dx10Texture("s_base", C.L_textures[0]);
				C.r_dx10Sampler("smp_base");
				C.r_dx10Sampler("smp_linear");
				C.r_ColorWriteEnable(false, false, false, false);
				C.r_End();
				break;
			}
			else
			{
				//if (RImplementation.o.HW_smap)	C.r_Pass	("shadow_direct_model","dumb",	FALSE,TRUE,TRUE,FALSE);
				//else							C.r_Pass	("shadow_direct_model","shadow_direct_base",FALSE);
				C.r_Pass("shadow_direct_model", "dumb", FALSE,TRUE,TRUE,FALSE);
				//C.r_Sampler		("s_base",C.L_textures[0]);
				C.r_dx10Texture("s_base", C.L_textures[0]);
				C.r_dx10Sampler("smp_base");
				C.r_dx10Sampler("smp_linear");
				C.r_ColorWriteEnable(false, false, false, false);
				C.r_End();
				break;
			}
		}
	}
}
