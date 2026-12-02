//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "PopcornFXSDK.h"
#include "RenderTypesPolicies.h"
#include "Render/PopcornFXBuffer.h"
#include "Render/RendererSubView.h"
#include "Render/MaterialDesc.h"
#include "Render/PopcornFXRenderUtils.h"

#include "GPUSim/PopcornFXGPUSorter.h"

#include <pk_particles/include/Renderers/ps_renderer_base.h>
#include <pk_render_helpers/include/batch_jobs/rh_batch_jobs_ribbon_gpu.h>

class	FPopcornFXGPURibbonVertexFactory;
class	FPopcornFXUniforms;
class	FPopcornFXGPURibbonVSUniforms;

//----------------------------------------------------------------------------
//
//	FPopcornFXGPURibbonParticlesIndexBuffer
//
//----------------------------------------------------------------------------

class	FPopcornFXGPURibbonParticlesIndexBuffer : public FIndexBuffer
{
public:
	void	FillIndexBuffer(u32 particleQuadCount, bool tubesDC, bool multiplanesDC);

private:
	bool m_Initialized = false;
};

//----------------------------------------------------------------------------
//
//	FPopcornFXGPURibbonParticlesTexCoordVertexBuffer
//
//----------------------------------------------------------------------------

class	FPopcornFXGPURibbonParticlesTexCoordVertexBuffer : public FVertexBuffer
{
public:
	void	FillVertexBuffer(u32 particleQuadCount, bool tubesDC, bool multiplanesDC);

private:
	bool m_Initialized = false;
};

//----------------------------------------------------------------------------
// 
//	Drawer
// 
//----------------------------------------------------------------------------

class CBatchDrawer_Ribbon_GPUBB : public PopcornFX::CRendererBatchJobs_Ribbon_GPUBB
{
	typedef PopcornFX::CRendererBatchJobs_Ribbon_GPUBB	Super;
public:
	enum	EPopcornFXStreamOffsets
	{
		StreamOffset_Positions = 0,
		StreamOffset_Enabled,
		StreamOffset_Width,
		StreamOffset_ParentId,
		StreamOffset_SelfId,
		StreamOffset_Axis,
		StreamOffset_CustomTextureU,
		__SupportedStreamCount
	};

	enum	EPopcornFXAdditionalStreamOffsets
	{
		StreamOffset_Colors = 0,
		StreamOffset_EmissiveColors3,
		StreamOffset_EmissiveColors4,
		StreamOffset_Velocity,
		StreamOffset_TextureIDs,
		StreamOffset_AlphaCursors,
		StreamOffset_DynParam1s,
		StreamOffset_DynParam2s,
		StreamOffset_DynParam3s,
		__SupportedAdditionalStreamCount
	};

public:
	CBatchDrawer_Ribbon_GPUBB();
	~CBatchDrawer_Ribbon_GPUBB();

	virtual bool		Setup(const PopcornFX::CRendererDataBase *renderer, const PopcornFX::CParticleRenderMedium *owner, const PopcornFX::CFrameCollector *fc, const PopcornFX::CStringId &storageClass) override;
	virtual bool		AreRenderersCompatible(const PopcornFX::CRendererDataBase* rendererA, const PopcornFX::CRendererDataBase* rendererB) const override;
	virtual void		BeginFrame(PopcornFX::SRenderContext& ctx) override;
	virtual bool		AllocBuffers(PopcornFX::SRenderContext& ctx) override;
	virtual bool		LaunchCustomTasks(PopcornFX::SRenderContext& ctx) override;

	virtual bool		EmitDrawCall(PopcornFX::SRenderContext& ctx, const PopcornFX::SDrawCallDesc& toEmit) override;

private:
	void		_IssueDrawCall_Ribbon(const SUERenderContext& renderContext, const PopcornFX::SDrawCallDesc& desc);
	void		_ClearStreamOffsets();
	void		_Clear();
	void		_CleanRWBuffers();
	bool		_IsAdditionalInputSupported(const PopcornFX::CStringId& fieldName, PopcornFX::EBaseTypeID type, EPopcornFXAdditionalStreamOffsets& outStreamOffsetType);
	bool		_FillDrawCallUniforms_GPU(	u32									drId,
											const SUERenderContext&				renderContext,
											FPopcornFXGPURibbonVertexFactory*	vertexFactory,
											FPopcornFXUniforms&					vsUniforms,
											FPopcornFXGPURibbonVSUniforms&		vsUniformsGPURibbon,
											const PopcornFX::SDrawCallDesc&		desc);

private:
	u32			m_TotalParticleCount = 0;
	u32			m_TotalGPUBufferSize = 0;
	u32			m_ViewIndependentInputs = 0;
	u32			m_RealViewCount = 0;
	u32			m_DrawIndirectArgsCapacity = 0;
	u32			m_ParticleQuadCount = 1;

	bool							m_HasAtlasBlending = false;
	bool							m_RotateUVs = false;
	bool							m_FlipU = false;
	bool							m_FlipV = false;
	bool							m_MultiPlanesDC = false;
	bool							m_TubesDC = false;
	ERHIFeatureLevel::Type			m_FeatureLevel = ERHIFeatureLevel::Num;

	FPopcornFXGPURibbonParticlesIndexBuffer				m_IndexBuffer;
	FPopcornFXGPURibbonParticlesTexCoordVertexBuffer	m_TexCoordVertexBuffer;

	// Random value between 0 and 1 used as a seed to generate random values per particle in the shader
	float							m_Random;

	// GPU Sim data
	FShaderResourceViewRHIRef		m_SimDataSRVRef;

	FPopcornFXAtlasRectsVertexBuffer	m_AtlasRects;

	CPooledVertexBuffer						m_DrawIndirectBuffer;
	TArray<CPooledVertexBuffer>	m_SortKeysBuffer;
	TArray<CPooledVertexBuffer>	m_SortedIndicesBuffer;

#if (PK_HAS_GPU != 0)
	TArray<FPopcornFXGPUSorter>	m_Sorter;
#endif // (PK_HAS_GPU != 0)

	TStaticArray<PopcornFX::CGuid, __SupportedStreamCount>				m_StreamOffsets;
	TStaticArray<PopcornFX::CGuid, __SupportedAdditionalStreamCount>	m_AdditionalStreamOffsets;
	TStaticArray<PopcornFX::CGuid, __SupportedAdditionalStreamCount>	m_AdditionalStreamIndices;
};
