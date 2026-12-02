//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "ShaderParameterUtils.h"
#include "PopcornFXBillboarderCS.h"
#include "PopcornFXSDK.h"

#define	PK_GPU_SORT_THREADGROUP_SIZE		128U
#define PK_GPU_SORT_NUM_KEY_PER_THREAD		24
#define PK_GPU_SORT_NUM_KEY_PER_THREADGROUP	PK_GPU_SORT_THREADGROUP_SIZE * PK_GPU_SORT_NUM_KEY_PER_THREAD

//----------------------------------------------------------------------------

#if (PK_HAS_GPU != 0)

//----------------------------------------------------------------------------

class FPopcornFXGPUSorter
{
public:
	FPopcornFXGPUSorter() :	m_SortKeySizeInBits(0),
							m_SortKeyStrideInBytes(0),
							m_IndirectionIndexSizeInBits(32),
							m_IndirectionIndexStrideInBytes(0),
							m_AlignedElementCount(0),
							m_SortGroupCount(0),
							m_BuffersMaxElementCount(0) {};

	~FPopcornFXGPUSorter() {};

	bool		Init(u32 sortKeySizeInBits);

	bool		AllocateBuffers(CVertexBufferPool& vertexBufferPool, u32 elementCount);

	bool		SetInOutBuffers(const CPooledVertexBuffer& sortKeys, const CPooledVertexBuffer& indirection);

	bool		AppendDispatches(FRHICommandListImmediate& RHICmdList, const ERHIFeatureLevel::Type featureLevel);

public:
	u32			m_SortKeySizeInBits;
	u32			m_SortKeyStrideInBytes;
	u32			m_IndirectionIndexSizeInBits = 32u; // This is not exposed yet, but could be to handle more complex indirection (ex: combining particle ID and draw request ID)
	u32			m_IndirectionIndexStrideInBytes;

	u32			m_AlignedElementCount;
	u32			m_SortGroupCount;
	u32			m_BuffersMaxElementCount; // Keeps trace of the greatest element count buffers has been resized to, to avoid resizing buffers when not necessary.

	CPooledVertexBuffer	m_SortIndirection0;
	CPooledVertexBuffer	m_SortIndirection1;
	CPooledVertexBuffer	m_SortKeys0;
	CPooledVertexBuffer	m_SortKeys1;
	CPooledVertexBuffer	m_SortCounts;
};

//----------------------------------------------------------------------------

#endif // (PK_HAS_GPU != 0)