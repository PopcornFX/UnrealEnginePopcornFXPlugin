//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------

#include "PopcornFXGPUSorter.h"

//----------------------------------------------------------------------------

#if (PK_HAS_GPU != 0)

//----------------------------------------------------------------------------
bool	FPopcornFXGPUSorter::Init(u32 sortKeySizeInBits)
{
	if (m_SortKeySizeInBits == sortKeySizeInBits)
		return true;

	m_SortKeySizeInBits = sortKeySizeInBits;
	m_SortKeyStrideInBytes = PopcornFX::Mem::Align(m_SortKeySizeInBits, 32u) / 8u;
	m_IndirectionIndexStrideInBytes = PopcornFX::Mem::Align(m_IndirectionIndexSizeInBits, 32u) / 8u;

	if (!PK_VERIFY_MESSAGE(m_IndirectionIndexSizeInBits == 32, "Sort only supports 32 bit indirection indices."))
		return false;
	if (!PK_VERIFY_MESSAGE(m_SortKeyStrideInBytes == sizeof(u32) || m_SortKeyStrideInBytes == (2 * sizeof(u32)), "Sort keys must be 32 of 64 bit aligned."))
		return false;

	return true;
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPUSorter::AllocateBuffers(CVertexBufferPool& vertexBufferPool, u32 elementCount)
{
	// A radix sort thread handles PK_GPU_SORT_NUM_KEY_PER_THREAD key, so a dispatch computes PK_GPU_SORT_NUM_KEY_PER_THREAD * PK_GPU_SORT_THREADGROUP_SIZE elements.
	m_AlignedElementCount = PopcornFX::Mem::Align<PK_GPU_SORT_NUM_KEY_PER_THREADGROUP>(elementCount);
	m_SortGroupCount = m_AlignedElementCount / (PK_GPU_SORT_NUM_KEY_PER_THREADGROUP);

	if (m_AlignedElementCount > m_BuffersMaxElementCount)
	{
		FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();

		const u32	alignedSortGroupCount = PopcornFX::Mem::Align<PK_GPU_SORT_THREADGROUP_SIZE>(m_SortGroupCount);

		if (!vertexBufferPool.Allocate(m_SortIndirection1, m_AlignedElementCount, m_IndirectionIndexStrideInBytes) ||
			!vertexBufferPool.Allocate(m_SortKeys1, m_AlignedElementCount, m_SortKeyStrideInBytes) ||
			!vertexBufferPool.Allocate(m_SortCounts, alignedSortGroupCount * 4, sizeof(CUint4)))
			return false;

		if (!PK_VERIFY(m_SortIndirection1.Valid()) ||
			!PK_VERIFY(m_SortKeys1.Valid()) ||
			!PK_VERIFY(m_SortCounts.Valid()))
			return false;

		m_BuffersMaxElementCount = m_AlignedElementCount;
	}

	return true;
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPUSorter::SetInOutBuffers(const CPooledVertexBuffer& sortKeys, const CPooledVertexBuffer& indirection)
{
	if (!PK_VERIFY(sortKeys.Valid() && indirection.Valid()))
		return false;

	if (m_SortIndirection0.Buffer() != indirection.Buffer())
		m_SortIndirection0 = indirection;

	if (m_SortKeys0.Buffer() != sortKeys.Buffer())
		m_SortKeys0 = sortKeys;

	return true;
}

//----------------------------------------------------------------------------

bool	FPopcornFXGPUSorter::AppendDispatches(FRHICommandListImmediate& RHICmdList, const ERHIFeatureLevel::Type featureLevel)
{
	if (!PK_VERIFY(m_SortIndirection0.Buffer()->CapacityInBytes() >= (m_AlignedElementCount * m_IndirectionIndexStrideInBytes)) ||
		!PK_VERIFY(m_SortIndirection1.Buffer()->CapacityInBytes() >= (m_AlignedElementCount * m_IndirectionIndexStrideInBytes)) ||
		!PK_VERIFY(m_SortKeys0.Buffer()->CapacityInBytes() >= (m_AlignedElementCount * m_SortKeyStrideInBytes)) ||
		!PK_VERIFY(m_SortKeys1.Buffer()->CapacityInBytes() >= (m_AlignedElementCount * m_SortKeyStrideInBytes)))
		return false;

	const u32 kBitCount = (m_SortKeySizeInBits + 3) / 4;

	for (u32 bit = 0; bit < kBitCount; bit++)
	{
		// Compute: Up sweep
		{
			const auto& sortKeys = (bit % 2) == 0 ? m_SortKeys0 : m_SortKeys1;

			PopcornFXBillboarder::FUpSweepCS::FParameters params;
			params.InKeys = sortKeys->SRV();
			params.OutCounts = m_SortCounts->UAV();
			params.CurrentBit = bit;

			TShaderMapRef<PopcornFXBillboarder::FUpSweepCS> upSweep(GetGlobalShaderMap(featureLevel));

			RHICmdList.Transition(FRHITransitionInfo(sortKeys->UAV(), ERHIAccess::UAVMask, ERHIAccess::UAVMask));

			upSweep->Dispatch(RHICmdList, upSweep, params, m_SortGroupCount);
		}

		// Compute: Prefix sum on group counts
		{
			PopcornFXBillboarder::FPrefixSumCS::FParameters params;
			params.InOutCounts = m_SortCounts->UAV();
			params.CurrentBit = bit;
			params.GroupCount = m_SortGroupCount;

			TShaderMapRef<PopcornFXBillboarder::FPrefixSumCS> prefixSum(GetGlobalShaderMap(featureLevel));

			// Adds an explicit barrier: we want to wait for up sweep write
			// before reading and writing the prefix sum in SortCounts
			RHICmdList.Transition(FRHITransitionInfo(m_SortCounts->UAV(), ERHIAccess::UAVMask, ERHIAccess::UAVMask));

			prefixSum->Dispatch(RHICmdList, prefixSum, params);
		}

		// Compute: Down sweep
		{
			const bool isBitEven = bit % 2 == 0;
			const auto& inKeys =			isBitEven ? m_SortKeys0 : m_SortKeys1;
			const auto& inIndirection =		isBitEven ? m_SortIndirection0 : m_SortIndirection1;
			const auto& outKeys =			!isBitEven ? m_SortKeys0 : m_SortKeys1;
			const auto& outIndirection =	!isBitEven ? m_SortIndirection0 : m_SortIndirection1;

			PopcornFXBillboarder::FDownSweepCS::FParameters params;
			params.InKeys = inKeys->SRV();
			params.InCounts = m_SortCounts->SRV();
			params.InIndirection = inIndirection->SRV();
			params.OutKeys = outKeys->UAV();
			params.OutIndirection = outIndirection->UAV();
			params.CurrentBit = bit;

			TShaderMapRef<PopcornFXBillboarder::FDownSweepCS> downSweep(GetGlobalShaderMap(featureLevel));

			RHICmdList.Transition(FRHITransitionInfo(m_SortCounts->UAV(), ERHIAccess::UAVMask, ERHIAccess::UAVMask));

			downSweep->Dispatch(RHICmdList, downSweep, params, m_SortGroupCount);
		}
	}

	return true;
}

//----------------------------------------------------------------------------

#endif // (PK_HAS_GPU != 0)