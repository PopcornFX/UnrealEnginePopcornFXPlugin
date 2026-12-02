//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------

#include "PopcornFXGPURibbonVertexFactory.h"
#include "PopcornFXVertexFactoryCommon.h"

#include "PopcornFXVertexFactoryShaderParameters.h"

#include "Render/PopcornFXShaderUtils.h"
#include "MeshMaterialShader.h"
#include "ParticleResources.h"
#include "PipelineStateCache.h"

#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDrawShaderBindings.h"
#include "MaterialDomain.h"
#include "DataDrivenShaderPlatformInfo.h"

IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT(FPopcornFXGPURibbonVSUniforms, "PopcornFXGPURibbonVSUniforms");

//----------------------------------------------------------------------------
//	Base
//----------------------------------------------------------------------------

class	FPopcornFXGPURibbonVertexFactoryShaderParametersBase : public FVertexFactoryShaderParameters
{
public:
	void	Bind(const FShaderParameterMap& ParameterMap)
	{
	}
};

//----------------------------------------------------------------------------
//	Vertex
//----------------------------------------------------------------------------

class	FPopcornFXGPURibbonVertexFactoryShaderParametersVertex : public FPopcornFXGPURibbonVertexFactoryShaderParametersBase
{
public:
	void					GetElementShaderBindings(const FSceneInterface* scene,
		const FSceneView* view,
		const FMeshMaterialShader* shader,
		const EVertexInputStreamType inputStreamType,
		ERHIFeatureLevel::Type featureLevel,
		const FVertexFactory* vertexFactory,
		const FMeshBatchElement& batchElement,
		class FMeshDrawSingleShaderBindings& shaderBindings,
		FVertexInputStreamArray& vertexStreams) const
	{
		FPopcornFXGPURibbonVertexFactory* _vertexFactory = (FPopcornFXGPURibbonVertexFactory*)vertexFactory;
		shaderBindings.Add(shader->GetUniformBufferParameter<FPopcornFXUniforms>(), _vertexFactory->GetVSUniformBuffer());
		shaderBindings.Add(shader->GetUniformBufferParameter<FPopcornFXGPURibbonVSUniforms>(), _vertexFactory->GetGPURibbonVSUniformBuffer());
	}
};

//----------------------------------------------------------------------------
//	Fragment
//----------------------------------------------------------------------------

class	FPopcornFXGPURibbonVertexFactoryShaderParametersFragment : public FPopcornFXGPURibbonVertexFactoryShaderParametersBase
{
public:
	void					GetElementShaderBindings(const FSceneInterface* scene,
		const FSceneView* view,
		const FMeshMaterialShader* shader,
		const EVertexInputStreamType inputStreamType,
		ERHIFeatureLevel::Type featureLevel,
		const FVertexFactory* vertexFactory,
		const FMeshBatchElement& batchElement,
		class FMeshDrawSingleShaderBindings& shaderBindings,
		FVertexInputStreamArray& vertexStreams) const
	{
		FPopcornFXGPURibbonVertexFactory* _vertexFactory = (FPopcornFXGPURibbonVertexFactory*)vertexFactory;
		shaderBindings.Add(shader->GetUniformBufferParameter<FPopcornFXUniforms>(), _vertexFactory->GetVSUniformBuffer());
		shaderBindings.Add(shader->GetUniformBufferParameter<FPopcornFXGPURibbonVSUniforms>(), _vertexFactory->GetGPURibbonVSUniformBuffer());
	}
};

//----------------------------------------------------------------------------
//
// FPopcornFXGPUVertexFactory
//
//----------------------------------------------------------------------------

IMPLEMENT_VERTEX_FACTORY_TYPE(FPopcornFXGPURibbonVertexFactory, PKUE_SHADER_PATH("PopcornFXGPURibbonVertexFactory"),
	EVertexFactoryFlags::UsedWithMaterials | EVertexFactoryFlags::SupportsDynamicLighting); // TODO

IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FPopcornFXGPURibbonVertexFactory, SF_Vertex, FPopcornFXGPURibbonVertexFactoryShaderParametersVertex);
IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FPopcornFXGPURibbonVertexFactory, SF_Compute, FPopcornFXGPURibbonVertexFactoryShaderParametersVertex);
IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FPopcornFXGPURibbonVertexFactory, SF_RayHitGroup, FPopcornFXGPURibbonVertexFactoryShaderParametersVertex);
IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FPopcornFXGPURibbonVertexFactory, SF_Pixel, FPopcornFXGPURibbonVertexFactoryShaderParametersFragment);

//----------------------------------------------------------------------------

FPopcornFXGPURibbonVertexFactory::FPopcornFXGPURibbonVertexFactory(ERHIFeatureLevel::Type InFeatureLevel)
	: FVertexFactory(InFeatureLevel)
{
}

//----------------------------------------------------------------------------

FPopcornFXGPURibbonVertexFactory::~FPopcornFXGPURibbonVertexFactory()
{
}

//----------------------------------------------------------------------------

void	FPopcornFXGPURibbonVertexFactory::ModifyCompilationEnvironment(const FVertexFactoryShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
{
	FVertexFactory::ModifyCompilationEnvironment(Parameters, OutEnvironment);

	// @FIXME: it wont trigger recompilation !!
	OutEnvironment.SetDefine(TEXT("ENGINE_MINOR_VERSION"), ENGINE_MINOR_VERSION);
	OutEnvironment.SetDefine(TEXT("ENGINE_MAJOR_VERSION"), ENGINE_MAJOR_VERSION);

	// 4.9: Needed to have DynamicParameters
	OutEnvironment.SetDefine(TEXT("PARTICLE_FACTORY"), TEXT("1"));

	// Dynamic parameters..
	OutEnvironment.SetDefine(TEXT("NIAGARA_PARTICLE_FACTORY"), TEXT("1"));
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPURibbonVertexFactory::PlatformIsSupported(EShaderPlatform platform)
{
	const bool	platformSupportsByteAddressBuffers = IsFeatureLevelSupported(platform, ERHIFeatureLevel::SM5) ||
		IsFeatureLevelSupported(platform, ERHIFeatureLevel::ES3_1);

	return platformSupportsByteAddressBuffers;
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPURibbonVertexFactory::ShouldCompilePermutation(const FVertexFactoryShaderPermutationParameters& Parameters)
{
	return	PlatformIsSupported(Parameters.Platform) &&
		(Parameters.MaterialParameters.bIsUsedWithParticleSprites || Parameters.MaterialParameters.bIsUsedWithNiagaraSprites || Parameters.MaterialParameters.bIsSpecialEngineMaterial) &&
		(Parameters.MaterialParameters.MaterialDomain == EMaterialDomain::MD_Surface || Parameters.MaterialParameters.MaterialDomain == EMaterialDomain::MD_Volume);
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPURibbonVertexFactory::IsCompatible(UMaterialInterface* material)
{
	if (!material->CheckMaterialUsage_Concurrent(MATUSAGE_ParticleSprites) &&
		!material->CheckMaterialUsage_Concurrent(MATUSAGE_NiagaraSprites))
		return false;

	UMaterial* mat = material->GetMaterial();
	if (mat != null)
	{
		return PK_VERIFY(mat->MaterialDomain == MD_Surface ||
			mat->MaterialDomain == MD_Volume); // If this triggers, it's a miss earlier (Render data factory ?)
	}
	return true;
}

//----------------------------------------------------------------------------

class	FPopcornFXRibbonVertexDeclaration : public FRenderResource
{
public:
	FPopcornFXRibbonVertexDeclaration() {}
	virtual		~FPopcornFXRibbonVertexDeclaration() {}

	virtual void	InitRHI(FRHICommandListBase& RHICmdList) override
	{
		FVertexDeclarationElementList	vDecl;

		vDecl.Add(FVertexElement(0, 0, VET_Float2, 0, sizeof(CFloat2), false));
		VertexDeclarationRHI = PipelineStateCache::GetOrCreateVertexDeclaration(vDecl);
	}

	virtual void	ReleaseRHI() override
	{
		VertexDeclarationRHI.SafeRelease();
	}

	FVertexDeclarationRHIRef	VertexDeclarationRHI;
};

/** The simple element vertex declaration. */
static TGlobalResource<FPopcornFXRibbonVertexDeclaration>		GPopcornFXRibbonsParticleDeclaration;

//----------------------------------------------------------------------------

void	FPopcornFXGPURibbonVertexFactory::InitRHI(FRHICommandListBase& RHICmdList)
{
	const bool	bInstanced = true; // Supported everyone since 4.25

	Streams.Empty();
	if (bInstanced)
	{
		FVertexStream* texCoordStream = new(Streams) FVertexStream;
		texCoordStream->VertexBuffer = m_VertexBuffer;
		texCoordStream->Stride = sizeof(CFloat2);
		texCoordStream->Offset = 0;
	}
	SetDeclaration(GPopcornFXRibbonsParticleDeclaration.VertexDeclarationRHI);
}
