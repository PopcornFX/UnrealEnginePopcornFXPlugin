//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------

#include "BatchDrawer_Ribbon_GPU.h"

#include "RenderBatchManager.h"
#include "SceneManagement.h"
#include "MaterialDesc.h"
#include "ParticleResources.h"

#include "World/PopcornFXSceneProxy.h"
#include "Assets/PopcornFXRendererMaterial.h"
#include "Render/PopcornFXGPURibbonVertexFactory.h"
#include "Render/PopcornFXVertexFactoryCommon.h"
#include "Render/PopcornFXShaderUtils.h"
#include "Render/PopcornFXRendererProperties.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "PopcornFXStats.h"

#include <pk_render_helpers/include/render_features/rh_features_basic.h>

DEFINE_LOG_CATEGORY_STATIC(LogVertexBillboardingPolicy, Log, All);
DECLARE_GPU_STAT_NAMED(PopcornFXRibbonCopySizeBuffer, TEXT("BatchDrawerRibbonGPU::LaunchCustomTasks"));
DECLARE_GPU_STAT_NAMED(PopcornFXRibbonSortKeys, TEXT("BatchDrawerRibbonGPU::IssueDrawCall"));
DECLARE_GPU_STAT_NAMED(PopcornFXRibbonRadixSort, TEXT("BatchDrawerRibbonGPU::IssueDrawCall"));

//----------------------------------------------------------------------------
//
//	FPopcornFXGPURibbonCollector
//
//----------------------------------------------------------------------------

class FPopcornFXGPURibbonCollector : public FOneFrameResource
{
public:
	FPopcornFXGPURibbonVertexFactory* m_VertexFactory = null;

	FPopcornFXGPURibbonCollector() {}
	~FPopcornFXGPURibbonCollector()
	{
		if (PK_VERIFY(m_VertexFactory != null))
		{
			m_VertexFactory->ReleaseResource();
			delete m_VertexFactory;
			m_VertexFactory = null;
		}
	}
};

//----------------------------------------------------------------------------
//
//	FPopcornFXGPURibbonParticlesIndexBuffer
//
//----------------------------------------------------------------------------

void	FPopcornFXGPURibbonParticlesIndexBuffer::FillIndexBuffer(u32 particleQuadCount, bool tubesDC, bool multiplanesDC)
{
	if (m_Initialized)
		IndexBufferRHI.SafeRelease();

	FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();

	const uint32			sizeInBytes = sizeof(u16) * 6 * particleQuadCount;
	const uint32			stride = sizeof(u16);

	void* data = null;

#if (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 6)
	FRHIBufferCreateDesc CreateDesc =
		FRHIBufferCreateDesc::Create(TEXT("PopcornFXGPURibbonParticlesIndexBuffer"), sizeInBytes, stride, BUF_Static | BUF_IndexBuffer)
		.SetGPUMask(FRHIGPUMask::All())
		.SetInitialState(ERHIAccess::VertexOrIndexBuffer)
		.SetClassName(NAME_None)
		.SetOwnerName(NAME_None);
#else
	FRHIResourceCreateInfo	info(TEXT("PopcornFXGPURibbonParticlesIndexBuffer"));
#endif // (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 6)

	IndexBufferRHI = RHICmdList.CreateBuffer(CreateDesc);
	data = RHICmdList.LockBuffer(IndexBufferRHI, 0, sizeInBytes, RLM_WriteOnly);

	u16* indices = (u16*)data;

	if (tubesDC)
	{
		// Filling tube indices.
		const u16	segmentCount = particleQuadCount;
		// This is the index pattern of a tube single quad.
		const u16	pattern[6] = { 0, 1, (u16)(segmentCount+1), (u16)(segmentCount+1), 1, (u16)(segmentCount+2) };

		for (u16 i = 0; i < segmentCount; ++i)
		{
			indices[0] = pattern[0] + i;
			indices[1] = pattern[1] + i;
			indices[2] = pattern[2] + i;
			indices[3] = pattern[3] + i;
			indices[4] = pattern[4] + i;
			indices[5] = pattern[5] + i;
			indices += 6;
		}
	}
	else if (multiplanesDC)
	{
		// Filling multi-plane indices.
		const u16	planeCount = particleQuadCount;
		// This is the index pattern of a plane quad.
		const u16	pattern[6] = { 1 , (u16)(planeCount*2+1), 0, (u16)(planeCount*2), (u16)(planeCount*2+1), 1 };

		for (u16 i = 0; i < planeCount * 2; i += 2)
		{
			indices[0] = pattern[0] + i;
			indices[1] = pattern[1] + i;
			indices[2] = pattern[2] + i;
			indices[3] = pattern[3] + i;
			indices[4] = pattern[4] + i;
			indices[5] = pattern[5] + i;
			indices += 6;
		}
	}
	else
	{
		indices[0] = 1;
		indices[1] = 3;
		indices[2] = 0;
		indices[3] = 2;
		indices[4] = 3;
		indices[5] = 1;
	}

	RHICmdList.UnlockBuffer(IndexBufferRHI);

	m_Initialized = true;
}

//----------------------------------------------------------------------------
//
//	FPopcornFXGPURibbonParticlesTexCoordVertexBuffer
//
//----------------------------------------------------------------------------

void	FPopcornFXGPURibbonParticlesTexCoordVertexBuffer::FillVertexBuffer(u32 particleQuadCount, bool tubesDC, bool multiplanesDC)
{
	if (m_Initialized)
		VertexBufferRHI.SafeRelease();

	FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();

	u32 uvCount = 4;
	if (tubesDC) // Tube vertex count
		uvCount = (particleQuadCount + 1) * 2;
	else if (multiplanesDC) // Multi-Plane vertex count
		uvCount = particleQuadCount * 4;

	const u32				sizeInBytes = sizeof(CFloat2) * uvCount;
	void* data = null;

	FRHIBufferCreateDesc	CreateDesc =
		FRHIBufferCreateDesc::Create(TEXT("PopcornFXGPURibbonParticlesTexCoordVertexBuffer"), sizeInBytes, sizeof(CFloat2), BUF_Static | BUF_VertexBuffer)
		.SetInitialState(ERHIAccess::VertexOrIndexBuffer);
	VertexBufferRHI = RHICmdList.CreateBuffer(CreateDesc);
	data = RHICmdList.LockBuffer(VertexBufferRHI, 0, sizeInBytes, RLM_WriteOnly);

	CFloat2* vertices = (CFloat2*)data;

	if (multiplanesDC)
	{
		for (u32 planeId = 1; planeId <= particleQuadCount; ++planeId)
		{
			vertices[0] = CFloat2(-1.0f * planeId, -1.0f);	// Lower left corner
			vertices[1] = CFloat2(-1.0f * planeId, 1.0f);	// Lower right corner
			vertices += 2;
		}

		for (u32 planeId = 1; planeId <= particleQuadCount; ++planeId)
		{
			vertices[0] = CFloat2(1.0f * planeId, 1.0f);	// Upper right corner
			vertices[1] = CFloat2(1.0f * planeId, -1.0f);	// Upper left corner
			vertices += 2;
		}
	}
	if (tubesDC)
	{
		float		v = -1.0f;
		const float	vStep = 2.0f / particleQuadCount;
		for (u32 segmentId = 1; segmentId <= particleQuadCount + 1; ++segmentId)
		{
			vertices[0] = CFloat2(-1.0f * segmentId, v);	// Lower corner
			vertices += 1;
			v += vStep;
		}
		v = -1.0f;
		for (u32 segmentId = 1; segmentId <= particleQuadCount + 1; ++segmentId)
		{
			vertices[0] = CFloat2(1.0f * segmentId, v);	// Upper corner
			vertices += 1;
			v += vStep;
		}
	}
	else
	{
		vertices[0] = CFloat2(-1.0f, -1.0f); // Lower left corner
		vertices[1] = CFloat2(-1.0f, 1.0f); // Upper left corner
		vertices[2] = CFloat2(1.0f, 1.0f); // Upper right corner
		vertices[3] = CFloat2(1.0f, -1.0f); // Lower right corner
	}

	RHICmdList.UnlockBuffer(VertexBufferRHI);

	m_Initialized = true;
}

//----------------------------------------------------------------------------
//
//	CBatchDrawer_Ribbon_GPUBB
//
//----------------------------------------------------------------------------

CBatchDrawer_Ribbon_GPUBB::CBatchDrawer_Ribbon_GPUBB()
{
	m_IndexBuffer.InitResource(FRHICommandListExecutor::GetImmediateCommandList());
	m_TexCoordVertexBuffer.InitResource(FRHICommandListExecutor::GetImmediateCommandList());
}

//----------------------------------------------------------------------------

CBatchDrawer_Ribbon_GPUBB::~CBatchDrawer_Ribbon_GPUBB()
{
	m_IndexBuffer.ReleaseResource();
	m_TexCoordVertexBuffer.ReleaseResource();
}

//----------------------------------------------------------------------------

void	CBatchDrawer_Ribbon_GPUBB::_CleanRWBuffers()
{
	m_DrawIndirectBuffer.Release();
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::Setup(const PopcornFX::CRendererDataBase* renderer, const PopcornFX::CParticleRenderMedium* owner, const PopcornFX::CFrameCollector* fc, const PopcornFX::CStringId& storageClass)
{
	if (!Super::Setup(renderer, owner, fc, storageClass))
		return false;

	m_HasAtlasBlending = renderer->m_RendererCache->m_Flags.m_HasAtlasBlending;
	m_RotateUVs = renderer->m_RendererCache->m_Flags.m_RotateTexture;
	m_FlipU = renderer->m_RendererCache->m_Flags.m_FlipU;
	m_FlipV = renderer->m_RendererCache->m_Flags.m_FlipV;

	uint32 Seed = FPlatformTime::Cycles();
	FRandomStream RandomStream = FRandomStream((int32)Seed);
	m_Random = RandomStream.GetFraction();

	// Billboarding mode
	{
		const PopcornFX::CRendererDataRibbon		*ribbonRenderer = static_cast<const PopcornFX::CRendererDataRibbon*>(renderer);
		const PopcornFX::SRibbonRendererDeclaration	&decl = ribbonRenderer->m_RendererDeclaration;

		// Right now, tubes & multi-plane ribbons are not batched with other billboarding modes
		const PopcornFX::ERibbonMode		bbMode = decl.GetPropertyValue_Enum<PopcornFX::ERibbonMode>(PopcornFX::BasicRendererProperties::SID_BillboardingMode(), PopcornFX::RibbonMode_ViewposAligned);

		if (bbMode == PopcornFX::RibbonMode_SideAxisAlignedTube)
		{
			m_ParticleQuadCount = decl.GetPropertyValue_I1(PopcornFX::BasicRendererProperties::SID_GeometryRibbon_SegmentCount(), 8);
			m_TubesDC = true;
		}
		else if (bbMode == PopcornFX::RibbonMode_SideAxisAlignedMultiPlane)
		{
			m_ParticleQuadCount = decl.GetPropertyValue_I1(PopcornFX::BasicRendererProperties::SID_GeometryRibbon_PlaneCount(), 2);
			m_MultiPlanesDC = true;
		}
		else
		{
			m_ParticleQuadCount = 1;
		}

		m_IndexBuffer.FillIndexBuffer(m_ParticleQuadCount, m_TubesDC, m_MultiPlanesDC);
		m_TexCoordVertexBuffer.FillVertexBuffer(m_ParticleQuadCount, m_TubesDC, m_MultiPlanesDC);
	}

	return true;
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::AreRenderersCompatible(const PopcornFX::CRendererDataBase* rendererA, const PopcornFX::CRendererDataBase* rendererB) const
{
	if (!Super::AreRenderersCompatible(rendererA, rendererB))
		return false;
	const CRendererCache* firstMatCache = static_cast<const CRendererCache*>(rendererA->m_RendererCache.Get());
	const CRendererCache* secondMatCache = static_cast<const CRendererCache*>(rendererB->m_RendererCache.Get());

	if (firstMatCache == null || secondMatCache == null)
		return false;

	const CMaterialDesc_GameThread& rDesc0 = firstMatCache->GameThread_Desc();
	const CMaterialDesc_GameThread& rDesc1 = secondMatCache->GameThread_Desc();
	if (rDesc0.m_RendererMaterial == null || rDesc1.m_RendererMaterial == null)
		return false;

	if (rDesc0.m_RendererClass != rDesc1.m_RendererClass)
		return false;
	if (rDesc0.m_CastShadows != rDesc1.m_CastShadows) // We could batch those, but it's easier for later culling if we split them
		return false;
	if (firstMatCache == secondMatCache)
		return true;
	if (rDesc0.m_RendererMaterial == rDesc1.m_RendererMaterial)
		return true;

	return false;
}

//----------------------------------------------------------------------------

void	CBatchDrawer_Ribbon_GPUBB::BeginFrame(PopcornFX::SRenderContext& ctx)
{
	PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::BeginFrame");

	Super::BeginFrame(ctx);

	INC_DWORD_STAT_BY(STAT_PopcornFX_BatchesCount, 1);

	_Clear();
}

//----------------------------------------------------------------------------

void	CBatchDrawer_Ribbon_GPUBB::_Clear()
{
	m_FeatureLevel = ERHIFeatureLevel::Num;

	m_SimDataSRVRef = null;
}

//----------------------------------------------------------------------------

void	CBatchDrawer_Ribbon_GPUBB::_ClearStreamOffsets()
{
	for (u32 iStream = 0; iStream < __SupportedStreamCount; ++iStream)
		m_StreamOffsets[iStream] = PopcornFX::CGuid::INVALID;

	for (u32 iStream = 0; iStream < __SupportedAdditionalStreamCount; ++iStream)
	{
		m_AdditionalStreamOffsets[iStream] = PopcornFX::CGuid::INVALID;
		m_AdditionalStreamIndices[iStream] = PopcornFX::CGuid::INVALID;
	}
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::_IsAdditionalInputSupported(const PopcornFX::CStringId& fieldName, PopcornFX::EBaseTypeID type, EPopcornFXAdditionalStreamOffsets& outStreamOffsetType)
{
	// TODO: PK-RenderHelpers improvement, this doesn't need to be resolved every frame
	if (type == PopcornFX::BaseType_Float4)
	{
		if (fieldName == PopcornFX::BasicRendererProperties::SID_Diffuse_Color() || // Legacy
			fieldName == PopcornFX::BasicRendererProperties::SID_Diffuse_DiffuseColor() ||
			fieldName == PopcornFX::BasicRendererProperties::SID_Distortion_Color() ||
			fieldName == UERendererProperties::SID_VolumetricFog_AlbedoColor() ||
			fieldName == UERendererProperties::SID_SixWayLightMap_Color())
			outStreamOffsetType = StreamOffset_Colors;
		else if (fieldName == PopcornFX::BasicRendererProperties::SID_ShaderInput1_Input1())
			outStreamOffsetType = StreamOffset_DynParam1s;
		else if (fieldName == PopcornFX::BasicRendererProperties::SID_ShaderInput2_Input2())
			outStreamOffsetType = StreamOffset_DynParam2s;
		else if (fieldName == PopcornFX::BasicRendererProperties::SID_ShaderInput3_Input3())
			outStreamOffsetType = StreamOffset_DynParam3s;
		else if (fieldName == PopcornFX::BasicRendererProperties::SID_Emissive_EmissiveColor())
			outStreamOffsetType = StreamOffset_EmissiveColors4;
	}
	else if (type == PopcornFX::BaseType_Float3)
	{
		if (fieldName == PopcornFX::BasicRendererProperties::SID_Emissive_EmissiveColor()) // Legacy
			outStreamOffsetType = StreamOffset_EmissiveColors3;
		if (fieldName == PopcornFX::BasicRendererProperties::SID_ComputeVelocity_MoveVector())
			outStreamOffsetType = StreamOffset_Velocity;
	}
	else if (type == PopcornFX::BaseType_Float)
	{
		if (fieldName == PopcornFX::BasicRendererProperties::SID_Atlas_TextureID())
			outStreamOffsetType = StreamOffset_TextureIDs;
		else if (fieldName == PopcornFX::BasicRendererProperties::SID_AlphaRemap_Cursor())
			outStreamOffsetType = StreamOffset_AlphaCursors;
	}
	return outStreamOffsetType != EPopcornFXAdditionalStreamOffsets::__SupportedAdditionalStreamCount;
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::AllocBuffers(PopcornFX::SRenderContext& ctx)
{
	PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::AllocBuffers");
	const PopcornFX::SRendererBatchDrawPass& drawPass = DrawPass();
	const u32	drCount = drawPass.m_DrawRequests.Count();

	const bool	resizeBuffers = m_TotalParticleCount != drawPass.m_TotalParticleCount;
	m_TotalParticleCount = drawPass.m_TotalParticleCount;

	if (drawPass.m_RendererType != PopcornFX::Renderer_Ribbon)
	{
		PK_ASSERT_NOT_REACHED();
		return false;
	}

	const SUERenderContext& renderContext = static_cast<SUERenderContext&>(ctx);
	m_FeatureLevel = renderContext.m_RendererSubView->ViewFamily()->GetFeatureLevel();
	m_RealViewCount = renderContext.m_Views.Count();

	// View independent
	const PopcornFX::SGeneratedInputs& toGenerate = drawPass.m_ToGenerate;

#if (PK_HAS_GPU == 1)
	if (drawPass.m_GPUStorage)
	{
		const bool drCountHasChanged = drawPass.m_DrawRequests.Count() > m_DrawIndirectArgsCapacity;
		const u32 alignedParticleCount = PopcornFX::Mem::Align<PK_GPU_SORT_NUM_KEY_PER_THREADGROUP>(m_TotalParticleCount);

		if (drCountHasChanged)
			m_DrawIndirectArgsCapacity = drawPass.m_DrawRequests.Count();

		CRenderBatchManager* rbManager = renderContext.m_RenderBatchManager;

		PK_ASSERT(rbManager != null);

		CVertexBufferPool* VBPoolDrawIndirect = &rbManager->VBPool_DrawIndirect();
		CVertexBufferPool* VBPoolRW = &rbManager->VBPool_GPU();

		PK_ASSERT(VBPoolDrawIndirect != null && VBPoolRW != null);

		if (!VBPoolDrawIndirect->AllocateIf(!m_DrawIndirectBuffer.Valid() || drCountHasChanged, m_DrawIndirectBuffer, m_DrawIndirectArgsCapacity, sizeof(u32) * FDrawIndexedIndirectArgs::kCount))
			return false;

		if (drCountHasChanged || resizeBuffers)
		{
			m_SortKeysBuffer.Empty();
			m_SortedIndicesBuffer.Empty();
			m_Sorter.Empty();

			for (u32 i = 0; i < drCount; i++)
			{
				CPooledVertexBuffer sortKeysBuffer;
				CPooledVertexBuffer sortedIndicesBuffer;
				FPopcornFXGPUSorter gpuSorter;

				if (!VBPoolRW->Allocate(sortKeysBuffer, alignedParticleCount, 2 * sizeof(u32)) ||
					!VBPoolRW->Allocate(sortedIndicesBuffer, alignedParticleCount, sizeof(u32)))
					return false;

				gpuSorter.Init(44);
				gpuSorter.AllocateBuffers(*VBPoolRW, m_TotalParticleCount);

				m_SortKeysBuffer.Push(sortKeysBuffer);
				m_SortedIndicesBuffer.Push(sortedIndicesBuffer);
				m_Sorter.Push(gpuSorter);
			}
		}

		if (drawPass.m_IsNewFrame ||
			resizeBuffers) // m_TotalParticleCount can differ between passes, realloc buffers if that's the case
		{
			m_ViewIndependentInputs = toGenerate.m_GeneratedInputs;

			_ClearStreamOffsets();

			// Additional inputs sent to shaders (AlphaRemapCursor, Colors, ..)
			// We know additional input must match for all draw requests (Drawers::SBillboard_BillboardingRequest::IsGeomCompatibleWith)
			// So we'll just flag here the additional inputs that'll need to be filled per draw request
			const u32	aFieldCount = m_AdditionalInputs.Count();
			for (u32 iField = 0; iField < aFieldCount; ++iField)
			{
				const PopcornFX::SRendererFeatureFieldDefinition& additionalInput = m_AdditionalInputs[iField];

				const PopcornFX::CStringId& fieldName = additionalInput.m_Name;
				EPopcornFXAdditionalStreamOffsets	streamOffsetType = EPopcornFXAdditionalStreamOffsets::__SupportedAdditionalStreamCount;

				if (_IsAdditionalInputSupported(fieldName, additionalInput.m_Type, streamOffsetType))
				{
					PK_ASSERT(streamOffsetType < EPopcornFXAdditionalStreamOffsets::__SupportedAdditionalStreamCount);
					m_AdditionalStreamIndices[streamOffsetType] = iField; // Flag that stream offset to be filled
				}
			}
		}
	}
#endif // (PK_HAS_GPU == 1)

	return true;
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::LaunchCustomTasks(PopcornFX::SRenderContext& ctx)
{
	const SUERenderContext& renderContext = static_cast<SUERenderContext&>(ctx);
	const PopcornFX::SRendererBatchDrawPass& drawPass = DrawPass();
	PopcornFX::TMemoryView<const PopcornFX::Drawers::SRibbon_DrawRequest* const>	drawRequests = drawPass.DrawRequests<PopcornFX::Drawers::SRibbon_DrawRequest>();

#if (PK_HAS_GPU != 0)
	if (drawPass.m_GPUStorage) // GPU storage
	{
		using namespace	PopcornFXBillboarder;

		FRHICommandListImmediate& RHICmdList =	FRHICommandListExecutor::GetImmediateCommandList();
		const ERHIFeatureLevel::Type			featureLevel = m_FeatureLevel;
		TShaderMapRef<FCopySizeBufferCS>		copySizeBufferCS(GetGlobalShaderMap(featureLevel));

		// stream size buf is already in read state
		SCOPED_DRAW_EVENT(RHICmdList, PopcornFXBillboarder_Ribbon_CopySizeBuffer);
#if (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)
		RHI_BREADCRUMB_EVENT_STAT(RHICmdList, PopcornFXRibbonCopySizeBuffer, "PopcornFXRibbonCopySizeBuffer");
#else
		SCOPED_GPU_STAT(RHICmdList, PopcornFXRibbonCopySizeBuffer);
#endif // (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)

		RHICmdList.Transition(FRHITransitionInfo(m_DrawIndirectBuffer->UAV(), ERHIAccess::IndirectArgs, ERHIAccess::UAVCompute));

		for (u32 iDr = 0; iDr < drawRequests.Count(); ++iDr)
		{
			const PopcornFX::Drawers::SRibbon_DrawRequest& dr = *drawRequests[iDr];
			const PopcornFX::Drawers::SRibbon_BillboardingRequest& br = dr.m_BB;
			PK_ASSERT(dr.Valid());

			FCSCopySizeBuffer_Params	copyParams;
#if (PK_GPU_D3D11 == 1)
			if (renderContext.m_API == SUERenderContext::D3D11)
			{
				const PopcornFX::CParticleStreamToRender_D3D11& stream_D3D11 = static_cast<const PopcornFX::CParticleStreamToRender_D3D11&>(dr.StreamToRender());
				copyParams.m_LiveParticleCount = StreamBufferSRVToRHI(&stream_D3D11.StreamSizeBuf(), sizeof(u32), PF_R32_UINT /* debug layer errors if not specified correctly */);
			}
#endif
#if (PK_GPU_D3D12 == 1)
			if (renderContext.m_API == SUERenderContext::D3D12)
			{
				const PopcornFX::CParticleStreamToRender_D3D12& stream_D3D12 = static_cast<const PopcornFX::CParticleStreamToRender_D3D12&>(dr.StreamToRender());
				copyParams.m_LiveParticleCount = StreamBufferSRVToRHI(&stream_D3D12.StreamSizeBuf(), sizeof(u32));
			}
#endif
			copyParams.m_DrawIndirectArgsBuffer = m_DrawIndirectBuffer->UAV();
			copyParams.m_IndexCountPerInstance = m_ParticleQuadCount * 6;
			copyParams.m_DrawIndirectArgsOffset = iDr * FDrawIndexedIndirectArgs::kCount;

			SetComputePipelineState(RHICmdList, copySizeBufferCS.GetComputeShader());
			copySizeBufferCS->Dispatch(RHICmdList, copyParams);
		}

		RHICmdList.Transition(FRHITransitionInfo(m_DrawIndirectBuffer->UAV(), ERHIAccess::UAVCompute, ERHIAccess::IndirectArgs));
	}
#endif // (PK_HAS_GPU != 0)
	{
		PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::LaunchCustomTasks (map atlas data)");

		// CPU particles, only map atlas data
		// TODO: move that in the renderer cache instead of doing that each frame
		PK_ASSERT(!drawRequests.Empty());
		PK_ASSERT(drawRequests.First() != null);
		const PopcornFX::Drawers::SRibbon_BillboardingRequest& compatBr = drawRequests.First()->m_BB;

		if (compatBr.m_Atlas != null)
		{
			if (!PK_VERIFY(m_AtlasRects.LoadRects(compatBr.m_Atlas->m_RectsFp32)))
			{
				UE_LOG(LogVertexBillboardingPolicy, Error, TEXT("GPUBB: Couldn't load atlas rects"));
				return false;
			}
			PK_ASSERT(m_AtlasRects.Loaded());
		}
	}

	return true;
}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::_FillDrawCallUniforms_GPU(	u32									drId,
																const SUERenderContext&				renderContext,
																FPopcornFXGPURibbonVertexFactory*	vertexFactory,
																FPopcornFXUniforms&					vsUniforms,
																FPopcornFXGPURibbonVSUniforms&		vsUniformsGPURibbon,
																const PopcornFX::SDrawCallDesc&		desc)
{
#if (PK_HAS_GPU == 1)
	PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::_FillDrawCallUniforms_GPU");

	PK_ASSERT(drId < desc.m_DrawRequests.Count());
	PK_ASSERT(desc.m_DrawRequests[drId] != null);
	const PopcornFX::Drawers::SRibbon_DrawRequest*			dr = static_cast<const PopcornFX::Drawers::SRibbon_DrawRequest*>(desc.m_DrawRequests[drId]);
	const PopcornFX::Drawers::SRibbon_BillboardingRequest&	br = dr->m_BB;
	const PopcornFX::CParticleStreamToRender_GPU*			stream = dr->StreamToRender_GPU();

	if (!PK_VERIFY(stream != null))
		return false;

	// Mandatory streams
	m_StreamOffsets[StreamOffset_Positions] = stream->StreamOffset(br.m_PositionStreamId);
	m_StreamOffsets[StreamOffset_Enabled] = stream->StreamOffset(br.m_EnabledStreamId);
	m_StreamOffsets[StreamOffset_Width] = stream->StreamOffset(br.m_WidthStreamId);
	m_StreamOffsets[StreamOffset_ParentId] = stream->StreamOffset(br.m_ParentIDStreamId);
	m_StreamOffsets[StreamOffset_SelfId] = stream->StreamOffset(br.m_SelfIDStreamId);
	m_StreamOffsets[StreamOffset_Axis] = stream->StreamOffset(br.m_AxisStreamId);
	m_StreamOffsets[StreamOffset_CustomTextureU] = stream->StreamOffset(br.m_TextureUStreamId);

	for (u32 iStream = 0; iStream < __SupportedAdditionalStreamCount; ++iStream)
	{
		if (!m_AdditionalStreamIndices[iStream].Valid())
			continue;

		PK_ASSERT(m_AdditionalStreamIndices[iStream] < br.m_AdditionalInputs.Count());
		const u32	streamId = br.m_AdditionalInputs[m_AdditionalStreamIndices[iStream]].m_StreamId;

		m_AdditionalStreamOffsets[iStream] = stream->StreamOffset(streamId);
	}

#if (PK_GPU_D3D11 == 1)
	if (renderContext.m_API == SUERenderContext::D3D11)
	{
		const PopcornFX::CParticleStreamToRender_D3D11	&stream_D3D11 = static_cast<const PopcornFX::CParticleStreamToRender_D3D11&>(dr->StreamToRender());
		m_SimDataSRVRef = StreamBufferSRVToRHI(&stream_D3D11.StreamBuffer(), sizeof(float), PF_R32_UINT /* debug layer errors if not specified correctly */);
	}
#endif
#if (PK_GPU_D3D12 == 1)
	if (renderContext.m_API == SUERenderContext::D3D12)
	{
		const PopcornFX::CParticleStreamToRender_D3D12	&stream_D3D12 = static_cast<const PopcornFX::CParticleStreamToRender_D3D12&>(dr->StreamToRender());
		m_SimDataSRVRef = StreamBufferSRVToRHI(&stream_D3D12.StreamBuffer(), sizeof(float));
	}
#endif
	PK_ASSERT(m_SimDataSRVRef.IsValid());
	vsUniforms.InSimData = m_SimDataSRVRef.GetReference();

	// GPU particles draw requests are not currently batched
	PopcornFX::Drawers::SRibbonDrawRequest	drDesc;
	drDesc.Setup(br);
	vsUniformsGPURibbon.DrawRequest = *reinterpret_cast<FVector4f*>(&drDesc);
	vsUniformsGPURibbon.DrawRequestID = drId;
	vsUniformsGPURibbon.InSortedIndices = m_SortedIndicesBuffer[drId]->SRV().GetReference();
#endif // (PK_HAS_GPU == 1)
	return true;
}

//----------------------------------------------------------------------------

void	CBatchDrawer_Ribbon_GPUBB::_IssueDrawCall_Ribbon(const SUERenderContext& renderContext, const PopcornFX::SDrawCallDesc& desc)
{
	PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::IssueDrawCall_Ribbon");

	CRendererSubView* view = renderContext.m_RendererSubView;
	PK_ASSERT(view != null);

	PK_ASSERT(desc.m_IndexOffset + desc.m_TotalParticleCount <= m_TotalParticleCount);

	CRendererCache* matCache = static_cast<CRendererCache*>(desc.m_RendererCaches.First().Get());
	if (!PK_VERIFY(matCache != null))
		return;
	CMaterialDesc_RenderThread& matDesc = matCache->RenderThread_Desc();
	PK_ASSERT(matDesc.ValidForRendering());

	const bool	gpuStorage = desc.m_DrawRequests.First()->GPUStorage();
	FMeshElementCollector* collector = view->Collector();
	const u32					viewCount = m_RealViewCount;

	const FPopcornFXSceneProxy* sceneProxy = view->SceneProxy();
	PK_ASSERT(collector != null);
	PK_ASSERT(sceneProxy != null);

	PK_ASSERT(desc.m_ViewIndex < m_RealViewCount);
	PK_ASSERT(renderContext.m_RendererSubView->BBViews().Count() == m_RealViewCount);
	PK_ASSERT(renderContext.m_RendererSubView->BBViews().Count() <= renderContext.m_RendererSubView->SceneViews().Count());
	for (u32 iView = 0; iView < viewCount; ++iView)
	{
		if (desc.m_ViewIndex != iView)
			continue;

		const u32	realViewIndex = renderContext.m_RendererSubView->BBViews()[iView].m_ViewIndex;
		const u32	drCount = gpuStorage ? desc.m_DrawRequests.Count() : 1;
		for (u32 iDr = 0; iDr < drCount; ++iDr)
		{
			FPopcornFXGPURibbonVertexFactory* vertexFactory = new FPopcornFXGPURibbonVertexFactory(m_FeatureLevel);
			FPopcornFXGPURibbonCollector* collectorRes = &(collector->AllocateOneFrameResource<FPopcornFXGPURibbonCollector>());
			PK_ASSERT(collectorRes->m_VertexFactory == null);
			collectorRes->m_VertexFactory = vertexFactory;

			vertexFactory->m_VertexBuffer = &m_TexCoordVertexBuffer;

			FPopcornFXUniforms					vsUniforms;
			FPopcornFXGPURibbonVSUniforms	vsUniformsGPURibbon;

			FRHICommandListImmediate &RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();

#if (PK_HAS_GPU == 1)
			if (gpuStorage)
			{
				if (!_FillDrawCallUniforms_GPU(iDr, renderContext, vertexFactory, vsUniforms, vsUniformsGPURibbon, desc))
					return;
			}

			using namespace	PopcornFXBillboarder;

			const ERHIFeatureLevel::Type		featureLevel = m_FeatureLevel;
			TShaderMapRef<FRibbonSortKeysCS>	ribbonSortKeysCS(GetGlobalShaderMap(featureLevel));
			const PopcornFX::Drawers::SRibbon_DrawRequest* dr = static_cast<const PopcornFX::Drawers::SRibbon_DrawRequest*>(desc.m_DrawRequests[iDr]);

			// Ribbon sort
			{
				const u32	sortGroupCount = (dr->RenderedParticleCount() + PK_GPU_SORT_NUM_KEY_PER_THREADGROUP - 1) / (PK_GPU_SORT_NUM_KEY_PER_THREADGROUP);

				FRibbonSortKeysCS::FParameters params;
				params.SelfIDOffset = static_cast<s32>(m_StreamOffsets[StreamOffset_SelfId] / sizeof(float));
				params.ParentIDOffset = static_cast<s32>(m_StreamOffsets[StreamOffset_ParentId] / sizeof(float));
				params.EnabledOffset = static_cast<s32>(m_StreamOffsets[StreamOffset_Enabled] / sizeof(float));
				params.ParticleCount = dr->RenderedParticleCount();
				params.SimDataBuffer = m_SimDataSRVRef;
				params.SortedIndicesBuffer = m_SortedIndicesBuffer[iDr]->UAV();
				params.SortKeysBuffer = m_SortKeysBuffer[iDr]->UAV();

				SCOPED_DRAW_EVENT(RHICmdList, PopcornFXBillboarder_Ribbon_SortKeys);
#if (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)
				RHI_BREADCRUMB_EVENT_STAT(RHICmdList, PopcornFXRibbonSortKeys, "PopcornFXRibbonSortKeys");
#else
				SCOPED_GPU_STAT(RHICmdList, PopcornFXRibbonSortKeys);
#endif // (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)

				ribbonSortKeysCS->Dispatch(RHICmdList, ribbonSortKeysCS, params, sortGroupCount);
			}
			{
				SCOPED_DRAW_EVENT(RHICmdList, PopcornFXBillboarder_Ribbon_RadixSort);
#if (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)
				RHI_BREADCRUMB_EVENT_STAT(RHICmdList, PopcornFXRibbonRadixSort, "PopcornFXRibbonRadixSort");
#else
				SCOPED_GPU_STAT(RHICmdList, PopcornFXRibbonRadixSort);
#endif // (ENGINE_MAJOR_VERSION == 5) && (ENGINE_MINOR_VERSION >= 8)

				m_Sorter[iDr].SetInOutBuffers(m_SortKeysBuffer[iDr], m_SortedIndicesBuffer[iDr]);
				m_Sorter[iDr].AppendDispatches(RHICmdList, featureLevel);
			}
#endif // (PK_HAS_GPU == 1)

			// Common
			{
				vsUniforms.DynamicParameterMask = matDesc.m_DynamicParameterMask;

				vsUniformsGPURibbon.ParticleCount = m_TotalParticleCount;
				vsUniformsGPURibbon.HasSecondUVSet = m_HasAtlasBlending ? 1 : 0;
				vsUniformsGPURibbon.InPositionsOffset = m_StreamOffsets[StreamOffset_Positions].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_Positions] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InEnabledOffset = m_StreamOffsets[StreamOffset_Enabled].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_Enabled] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InWidthOffset = m_StreamOffsets[StreamOffset_Width].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_Width] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InParentIDsOffset = m_StreamOffsets[StreamOffset_ParentId].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_ParentId] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InSelfIDsOffset = m_StreamOffsets[StreamOffset_SelfId].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_SelfId] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InAxis0sOffset = m_StreamOffsets[StreamOffset_Axis].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_Axis] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InCustomTextureUOffset = m_StreamOffsets[StreamOffset_CustomTextureU].Valid() ? static_cast<s32>(m_StreamOffsets[StreamOffset_CustomTextureU] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InTextureIDsOffset = m_AdditionalStreamOffsets[StreamOffset_TextureIDs].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_TextureIDs] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InColorsOffset = m_AdditionalStreamOffsets[StreamOffset_Colors].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_Colors] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InEmissiveColorsOffset3 = m_AdditionalStreamOffsets[StreamOffset_EmissiveColors3].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_EmissiveColors3] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InEmissiveColorsOffset4 = m_AdditionalStreamOffsets[StreamOffset_EmissiveColors4].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_EmissiveColors4] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InVelocityOffset = m_AdditionalStreamOffsets[StreamOffset_Velocity].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_Velocity] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InAlphaCursorsOffset = m_AdditionalStreamOffsets[StreamOffset_AlphaCursors].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_AlphaCursors] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InDynamicParameter1sOffset = m_AdditionalStreamOffsets[StreamOffset_DynParam1s].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_DynParam1s] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InDynamicParameter2sOffset = m_AdditionalStreamOffsets[StreamOffset_DynParam2s].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_DynParam2s] / sizeof(float)) : -1;
				vsUniformsGPURibbon.InDynamicParameter3sOffset = m_AdditionalStreamOffsets[StreamOffset_DynParam3s].Valid() ? static_cast<s32>(m_AdditionalStreamOffsets[StreamOffset_DynParam3s] / sizeof(float)) : -1;
				vsUniformsGPURibbon.AtlasRectCount = m_AtlasRects.m_AtlasRectsCount;

				vsUniformsGPURibbon.BasicTransforms = 0;
				vsUniformsGPURibbon.BasicTransforms |= m_RotateUVs ? 1u : 0u;
				vsUniformsGPURibbon.BasicTransforms |= m_FlipU ? 2u : 0u;
				vsUniformsGPURibbon.BasicTransforms |= m_FlipV ? 4u : 0u;

				vsUniformsGPURibbon.AtlasBuffer = m_AtlasRects.m_AtlasBufferSRV == null ? GPopcornFXNullFloat4Buffer.SRV : m_AtlasRects.m_AtlasBufferSRV;

				vsUniformsGPURibbon.InstRandom = m_Random;

				vertexFactory->m_VSUniformBuffer = FPopcornFXUniformsRef::CreateUniformBufferImmediate(vsUniforms, UniformBuffer_SingleFrame);
				vertexFactory->m_GPURibbonVSUniformBuffer = FPopcornFXGPURibbonVSUniformsRef::CreateUniformBufferImmediate(vsUniformsGPURibbon, UniformBuffer_SingleFrame);

				PK_ASSERT(!vertexFactory->IsInitialized());
				vertexFactory->InitResource(RHICmdList);
			}

			if (!PK_VERIFY(vertexFactory->IsInitialized()))
				return;

			FMeshBatch& meshBatch = collector->AllocateMesh();

			meshBatch.VertexFactory = vertexFactory;
			meshBatch.CastShadow = matDesc.m_CastShadows;
			meshBatch.bUseAsOccluder = false;
			meshBatch.ReverseCulling = sceneProxy->IsLocalToWorldDeterminantNegative();
			meshBatch.Type = PT_TriangleList;
			meshBatch.DepthPriorityGroup = sceneProxy->GetDepthPriorityGroup(renderContext.m_RendererSubView->SceneViews()[realViewIndex].m_SceneView);
			meshBatch.bUseWireframeSelectionColoring = sceneProxy->IsSelected();
			meshBatch.bCanApplyViewModeOverrides = true;
			meshBatch.MaterialRenderProxy = matDesc.RenderProxy()[0];

			FMeshBatchElement& meshElement = meshBatch.Elements[0];

			meshElement.IndexBuffer = &m_IndexBuffer;
			meshElement.PrimitiveUniformBuffer = sceneProxy->GetUniformBuffer();
			meshElement.FirstIndex = 0;
			meshElement.MinVertexIndex = 0;
			meshElement.MaxVertexIndex = 0;

#if (PK_HAS_GPU == 1)
			if (gpuStorage)
			{
				meshElement.IndirectArgsBuffer = m_DrawIndirectBuffer->GetRHI();
				meshElement.IndirectArgsOffset = iDr * FDrawIndexedIndirectArgs::kCount * sizeof(u32);
				meshElement.NumPrimitives = 0; // indirect draw
			}
			else
#endif // (PK_HAS_GPU == 1)
			{
				meshElement.NumInstances = desc.m_TotalParticleCount;
				meshElement.NumPrimitives = 2;
			}

			PK_ASSERT(meshElement.NumPrimitives > 0 || gpuStorage);

			{
				INC_DWORD_STAT_BY(STAT_PopcornFX_DrawCallsCount, 1);
				INC_DWORD_STAT_BY(STAT_PopcornFX_DrawCallsMeshCount, 1);

				collector->AddMesh(realViewIndex, meshBatch);
			}
		}
	}

}

//----------------------------------------------------------------------------

bool	CBatchDrawer_Ribbon_GPUBB::EmitDrawCall(PopcornFX::SRenderContext& ctx, const PopcornFX::SDrawCallDesc& toEmit)
{
	PK_NAMEDSCOPEDPROFILE("CBatchDrawer_Ribbon_GPUBB::EmitDrawCall");
	PK_ASSERT(toEmit.m_TotalParticleCount <= m_TotalParticleCount); // <= if slicing is enabled
	PK_ASSERT(m_DrawPass->m_RendererType == toEmit.m_Renderer);
	PK_ASSERT(toEmit.m_DrawRequests.First() != null);

	const SUERenderContext& renderContext = static_cast<SUERenderContext&>(ctx);

	// !Resolve material proxy and interface for first compatible material
	CRendererCache* matCache = static_cast<CRendererCache*>(DrawPass().m_RendererCaches.First().Get());
	if (!PK_VERIFY(matCache != null))
		return true;

	CMaterialDesc_RenderThread& matDesc = matCache->RenderThread_Desc();

	if (!matDesc.ResolveMaterial(PopcornFX::Drawers::BillboardingLocation_VertexShader))
		return true;
	if (!matDesc.ValidForRendering())
		return true;

#if WITH_EDITOR
	// Can happen in editor if a material is destroyed (Hot reload / auto reimport) between a frame collect and render
	// Will trigger for a single frame until pickup up next update
	CRenderBatchManager* rbManager = renderContext.m_RenderBatchManager;
	PK_ASSERT(rbManager != null);
	if (!rbManager->RenderThread_CollectedForRendering(matDesc.MaterialInterface()))
		return true;
#endif // WITH_EDITOR

	switch (m_DrawPass->m_RendererType)
	{
	case	PopcornFX::ERendererClass::Renderer_Ribbon:
		_IssueDrawCall_Ribbon(renderContext, toEmit);
		break;
	default:
		PK_ASSERT_NOT_REACHED();
		return false;
	}
	return true;
}

//----------------------------------------------------------------------------
