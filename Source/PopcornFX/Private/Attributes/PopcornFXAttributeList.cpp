//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------

#include "PopcornFXAttributeList.h"

#include "PopcornFXPlugin.h"
#include "Internal/ParticleScene.h"
#include "Assets/PopcornFXEffect.h"
#include "Internal/EditorHelpers.h"
#include "PopcornFXEmitterComponent.h"
#include "PopcornFXAttributeSamplerShape.h"
#include "PopcornFXCustomVersion.h"
#include "Assets/PopcornFXEffectPriv.h"

#include "UObject/ObjectSaveContext.h"

#include "PopcornFXSDK.h"
#include <pk_particles/include/ps_descriptor.h>
#include <pk_particles/include/ps_samplers_classes.h>
#include <pk_particles/include/ps_attributes.h>

//----------------------------------------------------------------------------

DEFINE_LOG_CATEGORY_STATIC(LogPopcornFXAttributeList, Log, All);

//#define DBG_HERE()	UE_LOG(LogPopcornFXAttributeList, Log, TEXT("--- %20s --- %p --- %s"), ANSI_TO_TCHAR(__FUNCTION__), this, *GetFullName());
#define DBG_HERE()

//----------------------------------------------------------------------------
#if WITH_EDITOR
template POPCORNFX_API float	UPopcornFXAttributeList::GetAttributeDim<float>(uint32, uint32);
template POPCORNFX_API int32	UPopcornFXAttributeList::GetAttributeDim<int32>(uint32, uint32);
template POPCORNFX_API void		UPopcornFXAttributeList::SetAttributeDim<float>(uint32, uint32, float, bool);
template POPCORNFX_API void		UPopcornFXAttributeList::SetAttributeDim<int32>(uint32, uint32, int32, bool);
#endif // WITH_EDITOR

//----------------------------------------------------------------------------
//
//
//
//----------------------------------------------------------------------------

enum {
	kAttributeSize = sizeof(PopcornFX::SAttributesContainer_SAttrib)
};

//----------------------------------------------------------------------------
//
//
//
//----------------------------------------------------------------------------

// static
EPopcornFXAttributeSamplerType::Type	ResolveAttribSamplerType(const PopcornFX::CParticleAttributeSamplerDeclaration *attrSampler)
{
	if (PK_VERIFY(attrSampler != null))
	{
		switch (attrSampler->ExportedType())
		{
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Animtrack:
			return EPopcornFXAttributeSamplerType::AnimTrack;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Curve:
			return EPopcornFXAttributeSamplerType::Curve;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Geometry:
			return EPopcornFXAttributeSamplerType::Shape;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Image:
			return EPopcornFXAttributeSamplerType::Image;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Grid:
			return EPopcornFXAttributeSamplerType::Grid;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_Text:
			return EPopcornFXAttributeSamplerType::Text;
		case	PopcornFX::SParticleDeclaration::SSampler::Sampler_VectorField:
			return EPopcornFXAttributeSamplerType::Turbulence;
		default:
			break;
		}
	}
	PK_ASSERT_NOT_REACHED();
	return EPopcornFXAttributeSamplerType::None;
}

//----------------------------------------------------------------------------
//
//
//
//----------------------------------------------------------------------------

// Not a member of FPopcornFXAttributeDesc so PopcornFXAttributeList.h can be a public header
void	ResetAttribute(FPopcornFXAttributeDesc &attrib, const PopcornFX::CParticleAttributeDeclaration *decl)
{
	if (decl != null)
	{
		attrib.m_AttributeName = *ToUE(decl->ExportedName());
		attrib.m_AttributeType = decl->ExportedType();

#if WITH_EDITOR
		PK_STATIC_ASSERT(EPopcornFXAttributeSemantic::AttributeSemantic_None			== (u32)PopcornFX::DataSemantic_None);
		PK_STATIC_ASSERT(EPopcornFXAttributeSemantic::AttributeSemantic_3DCoordinate	== (u32)PopcornFX::DataSemantic_3DCoordinate);
		PK_STATIC_ASSERT(EPopcornFXAttributeSemantic::AttributeSemantic_3DScale			== (u32)PopcornFX::DataSemantic_3DScale);
		PK_STATIC_ASSERT(EPopcornFXAttributeSemantic::AttributeSemantic_Color			== (u32)PopcornFX::DataSemantic_Color);
		attrib.m_AttributeSemantic = static_cast<EPopcornFXAttributeSemantic::Type>(decl->GetEffectiveDataSemantic());

		PK_STATIC_ASSERT(EPopcornFXAttributeDropDownMode::AttributeDropDownMode_None			== (u32)PopcornFX::EnumDropDown_None);
		PK_STATIC_ASSERT(EPopcornFXAttributeDropDownMode::AttributeDropDownMode_SingleSelect	== (u32)PopcornFX::EnumDropDown_SingleSelect);
		PK_STATIC_ASSERT(EPopcornFXAttributeDropDownMode::AttributeDropDownMode_MultiSelect		== (u32)PopcornFX::EnumDropDown_MultiSelect);
		attrib.m_DropDownMode = static_cast<EPopcornFXAttributeDropDownMode::Type>(decl->DropDownMode());

		attrib.m_EnumList.SetNum(decl->EnumList().Count());
		for (u32 i = 0; i < decl->EnumList().Count(); ++i)
			attrib.m_EnumList[i] = ToUE(decl->EnumList()[i]);

		if ((PopcornFX::EBaseTypeID)attrib.m_AttributeType == PopcornFX::BaseType_Quaternion)
		{
			const PopcornFX::SAttributesContainer_SAttrib		attribValue = decl->GetDefaultValue();
			const FRotator										rotator = FQuat(attribValue.m_Data32f[0], attribValue.m_Data32f[1], attribValue.m_Data32f[2], attribValue.m_Data32f[3]).Rotator();
			attrib.m_AttributeEulerAngles = FVector(rotator.Roll, rotator.Pitch, rotator.Yaw);
		}
#endif // WITH_EDITOR
		attrib.m_AttributeCategoryName = *ToUE(decl->CategoryName().MapDefault());
		if (attrib.m_AttributeCategoryName.IsEmpty())
			attrib.m_AttributeCategoryName = "General";
	}
	else
		attrib.Reset();
}

//----------------------------------------------------------------------------

// Not a member of FPopcornFXSamplerDesc so PopcornFXAttributeList.h can be a public header
void	ResetAttributeSampler(FPopcornFXSamplerDesc &attribSampler, const PopcornFX::CParticleAttributeSamplerDeclaration *decl)
{
	if (decl != null)
	{
		attribSampler.m_SamplerName = *ToUE(decl->ExportedName());
		attribSampler.m_SamplerType = ResolveAttribSamplerType(decl);

		attribSampler.m_AttributeCategoryName = *ToUE(decl->CategoryName().MapDefault());
		if (attribSampler.m_AttributeCategoryName.IsEmpty())
			attribSampler.m_AttributeCategoryName = "General";
	}
	else
		attribSampler.Reset();
}

//----------------------------------------------------------------------------

// Not a member of UPopcornFXAttributeList so PopcornFXAttributeList.h can be a public header
inline PopcornFX::TMemoryView<PopcornFX::SAttributesContainer_SAttrib>	AttributeRawDataAttributes(UPopcornFXAttributeList *attrList)
{
	PK_ASSERT(attrList != null);
	PK_ASSERT(attrList->CheckDataIntegrity());
	return PopcornFX::TMemoryView<PopcornFX::SAttributesContainer_SAttrib>(reinterpret_cast<PopcornFX::SAttributesContainer_SAttrib*>(attrList->m_AttributesRawData.GetData()), attrList->AttributeCount());
}

//----------------------------------------------------------------------------

// Not a member of UPopcornFXAttributeList so PopcornFXAttributeList.h can be a public header
inline const PopcornFX::TMemoryView<const PopcornFX::SAttributesContainer_SAttrib>	AttributeRawDataAttributesConst(const UPopcornFXAttributeList *attrList)
{
	PK_ASSERT(attrList != null);
	PK_ASSERT(attrList->CheckDataIntegrity());
	return PopcornFX::TMemoryView<const PopcornFX::SAttributesContainer_SAttrib>(reinterpret_cast<const PopcornFX::SAttributesContainer_SAttrib*>(attrList->m_AttributesRawData.GetData()), attrList->AttributeCount());
}

//----------------------------------------------------------------------------

static const PopcornFX::CParticleAttributeList	*EffectAttributeList(UPopcornFXEffect *effect)
{
	if (effect == null || effect->Effect() == null)
		return null;
	return effect->Effect()->AttributeList().Get();
}

//----------------------------------------------------------------------------

template <typename _Decl>
static int32	PublicDeclCount(const PopcornFX::TMemoryView<const _Decl * const> &decls)
{
	int32	count = 0;
	for (uint32 i = 0; i < decls.Count(); ++i)
		count += decls[i]->IsPrivate() ? 0 : 1;
	return count;
}

//----------------------------------------------------------------------------

template <typename _Decl>
static int32	PublicDeclIndex(const PopcornFX::TMemoryView<const _Decl * const> &decls, int32 publicIndex, int32 publicCount)
{
	if (publicIndex < 0 || publicIndex >= publicCount)
		return -1;
	if (publicCount == int32(decls.Count()))
		return publicIndex;
	for (uint32 i = 0; i < decls.Count(); ++i)
	{
		if (decls[i]->IsPrivate())
			continue;
		if (publicIndex-- == 0)
			return int32(i);
	}
	return -1;
}

//----------------------------------------------------------------------------

int32	UPopcornFXAttributeList::_ResolveAttributeDeclIndex(int32 attributeId) const
{
	const PopcornFX::CParticleAttributeList	*attrList = EffectAttributeList(m_Effect);
	if (attrList == null)
		return -1;
	return PublicDeclIndex(attrList->UniqueAttributeList(), attributeId, m_Attributes.Num());
}

//----------------------------------------------------------------------------

int32	UPopcornFXAttributeList::_ResolveSamplerDeclIndex(int32 samplerId) const
{
	const PopcornFX::CParticleAttributeList	*attrList = EffectAttributeList(m_Effect);
	if (attrList == null)
		return -1;
	return PublicDeclIndex(attrList->UniqueSamplerList(), samplerId, m_Samplers.Num());
}

//----------------------------------------------------------------------------

UPopcornFXAttributeSampler		*FPopcornFXSamplerDesc::ResolveAttributeSampler(UPopcornFXEmitterComponent *emitter, const UObject *enableLogForOwner) const
{
	PK_ASSERT(emitter != null);

	if (!m_UseExternalSampler)
	{
		const UPopcornFXAttributeList *attr = emitter->AttributeList;
		int32 sampleri = attr->FindSamplerIndex(m_SamplerName);
		PK_VERIFY(sampleri >= 0 && sampleri < emitter->Samplers.Num());
		UPopcornFXAttributeSampler *sampler = sampleri >= 0 && sampleri < emitter->Samplers.Num() ? emitter->Samplers[sampleri] : null;
		PK_VERIFY(sampler != null);
		if (sampler != null)
		{
			return sampler;
		}
	}

	return ResolveExternalAttributeSampler(emitter, enableLogForOwner);
}

//----------------------------------------------------------------------------

UPopcornFXAttributeSampler		*FPopcornFXSamplerDesc::ResolveExternalAttributeSampler(UPopcornFXEmitterComponent *emitter, const UObject *enableLogForOwner) const
{
	PK_ASSERT(emitter != null);

	AActor	*fallbackActor = emitter->GetOwner();
	if (fallbackActor == null)
	{
		// No owner ? Anim notify ? Try finding an attach parent
		USceneComponent	*attachParent = emitter->GetAttachParent();
		if (attachParent != null)
			fallbackActor = attachParent->GetOwner();
	}

	const bool		validCompProperty = !m_AttributeSamplerComponentName.IsEmpty();
	AActor			*parentActor = m_AttributeSamplerActor == null ? fallbackActor : m_AttributeSamplerActor;
	if (parentActor == null && !validCompProperty)
		return null;
	if (!PK_VERIFY_MESSAGE(parentActor != null, "AttributeSampler is set but no parent Actor: should not happen"))
		return null;

	UPopcornFXAttributeSampler		*attrib = null;
	if (validCompProperty)
	{
		// FindFProperty will transform the FString into a FName anyway (thus case is ignored)
		FObjectPropertyBase		*prop = FindFProperty<FObjectPropertyBase>(parentActor->GetClass(), FName(m_AttributeSamplerComponentName));
		if (prop != null)
			attrib = Cast<UPopcornFXAttributeSampler>(prop->GetObjectPropertyValue_InContainer(parentActor));
		else
		{
			// If we can't find it in the properties, try and find it in the actor components.
			TArray<UActorComponent *>	components;
			parentActor->GetComponents(UPopcornFXAttributeSampler::StaticClass(), components, false);
			for (UActorComponent	*component : components)
			{
				if (component->GetName() == m_AttributeSamplerComponentName)
				{
					attrib = Cast<UPopcornFXAttributeSampler>(component);
					break;
				}
			}
		}
	}
	else
	{
		attrib = Cast<UPopcornFXAttributeSampler>(parentActor->GetRootComponent());
	}
	if (attrib == null)
	{
		const bool		userSpecifedSomething = (m_AttributeSamplerActor != null || validCompProperty);
		if (enableLogForOwner != null && userSpecifedSomething) // do not log for default attrib sampler
		{
			UE_LOG(LogPopcornFXAttributeList, Warning,
				TEXT("Could not find component 'UPopcornFXAttributeSampler %s.%s' for attribute sampler '%s' in '%s'"),
				*parentActor->GetName(), (!m_AttributeSamplerComponentName.IsEmpty() ? *m_AttributeSamplerComponentName : TEXT("RootComponent")),
				*m_SamplerName, *enableLogForOwner->GetFullName());
		}
		if (m_IsSamplerComponentValid)
		{
#if WITH_EDITOR
			emitter->SetWarningSprite();
#endif
			// Set it before refreshing the UI
			m_IsSamplerComponentValid = false;
			emitter->OnRequestUIRefresh.Broadcast();
		}
		return null;
	}
	if (!m_IsSamplerComponentValid)
	{
#if WITH_EDITOR
		emitter->SetNormalSprite();
#endif
		// Set it before refreshing the UI
		m_IsSamplerComponentValid = true;
		emitter->OnRequestUIRefresh.Broadcast();
	}
	return attrib;
}

//----------------------------------------------------------------------------
//
//
//
//----------------------------------------------------------------------------

UPopcornFXAttributeList::UPopcornFXAttributeList(const FObjectInitializer &PCIP)
:	Super(PCIP)
,	m_FileVersionId(0)
,	m_Owner(null)
{
	SetFlags(RF_Transactional);
}

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::CheckDataIntegrity() const
{
	bool	ok = true;

	ok &= PK_VERIFY(m_AttributesRawData.Num() == m_Attributes.Num() * kAttributeSize);
	if (m_Owner.IsValid() && m_Owner->IsEmitterStarted())
	{
		PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();

		if (effectInstance->GetAllAttributes() == null)
			effectInstance->ResetAllAttributes();

		const PopcornFX::CParticleAttributeList	*attrList = EffectAttributeList(m_Effect);
		if (PK_VERIFY(effectInstance != null) && effectInstance->GetAllAttributes() != null && attrList != null)
		{
			const PopcornFX::SAttributesContainer	*instanceContainer = effectInstance->GetAllAttributes();

			ok &= PK_VERIFY(instanceContainer->AttributeCount() == attrList->UniqueAttributeList().Count());
			ok &= PK_VERIFY(instanceContainer->SamplerCount() == attrList->UniqueSamplerList().Count());
			ok &= PK_VERIFY(PublicDeclCount(attrList->UniqueAttributeList()) == m_Attributes.Num());
			ok &= PK_VERIFY(PublicDeclCount(attrList->UniqueSamplerList()) == m_Samplers.Num());
		}
	}
	return ok;
}

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::Valid() const
{
	return m_Effect != null;
}

//----------------------------------------------------------------------------
typedef PopcornFX::TMemoryView<PopcornFX::CParticleAttributeDeclaration const *const> CMVAttributes;
typedef PopcornFX::TMemoryView<PopcornFX::CParticleAttributeSamplerDeclaration const *const> CMVSamplers;

bool	UPopcornFXAttributeList::IsUpToDate(UPopcornFXEffect *effect) const
{
	if (effect == null)
	{
		PK_ASSERT(AttributeCount() == 0);
		PK_ASSERT(SamplerCount() == 0);
		PK_ASSERT(m_AttributesRawData.Num() == 0);
		PK_ASSERT(CheckDataIntegrity());
		return m_Effect == null && m_FileVersionId == 0;
	}
	if (effect != m_Effect)
		return false;
	if (effect->FileVersionId() != m_FileVersionId)
		return false;
	const PopcornFX::PCParticleAttributeList &attrListPtr = effect->Effect()->AttributeList();
	if (attrListPtr == null || *(attrListPtr->DefaultAttributes()) == null)
	{
		return false;
	}
	const PopcornFX::CParticleAttributeList &attrList = *(attrListPtr.Get());

	const CMVAttributes		attrs = attrList.UniqueAttributeList();
	const CMVSamplers		samplers = attrList.UniqueSamplerList();
	const int32				publicAttrCount = PublicDeclCount(attrs);
	const int32				publicSamplerCount = PublicDeclCount(samplers);

	if (m_Attributes.Num() != publicAttrCount || m_Samplers.Num() != publicSamplerCount)
		return false;
	if (effect->IsTheDefaultAttributeList(this))
	{
		PK_ASSERT(CheckDataIntegrity());
		return true;
	}
	PK_ONLY_IF_ASSERTS(const UPopcornFXAttributeList		*defAttribs = effect->GetDefaultAttributeList());
	PK_ASSERT(this != defAttribs); // checked with IsTheDefaultAttributeList
	PK_ASSERT(defAttribs->IsUpToDate(effect));
	PK_ASSERT(defAttribs->AttributeCount() == AttributeCount());
	PK_ASSERT(defAttribs->SamplerCount() == SamplerCount());
	PK_ASSERT(CheckDataIntegrity());
	// @TOD may other cases
	return true;
}

//----------------------------------------------------------------------------

UPopcornFXAttributeList::~UPopcornFXAttributeList()
{
}

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::IsEmpty() const
{
	return m_Attributes.Num() == 0 && m_Samplers.Num() == 0;
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::Clean()
{
	DBG_HERE();
#if WITH_EDITOR
	Modify();
#endif

	m_Effect = null;
	m_FileVersionId = 0;
	m_Attributes.Empty(m_Attributes.Num());
	m_Samplers.Empty(m_Samplers.Num());
	m_AttributesRawData.Empty(m_AttributesRawData.Num());
	PK_ASSERT(CheckDataIntegrity());

#if WITH_EDITOR
	m_Categories.Empty();
#endif // WITH_EDITOR
}

//----------------------------------------------------------------------------

int32	UPopcornFXAttributeList::FindAttributeIndex(const FString &name) const
{
	PK_ASSERT(CheckDataIntegrity());
	for (int32 attri = 0; attri < m_Attributes.Num(); ++attri)
	{
		if (m_Attributes[attri].m_AttributeName == name)
			return attri;
	}
	return -1;
}

//----------------------------------------------------------------------------

int32	UPopcornFXAttributeList::FindSamplerIndex(const FString &name) const
{
	PK_ASSERT(CheckDataIntegrity());
	for (int32 sampleri = 0; sampleri < m_Samplers.Num(); ++sampleri)
	{
		if (m_Samplers[sampleri].m_SamplerName == name)
			return sampleri;
	}
	return -1;
}

//----------------------------------------------------------------------------

const UPopcornFXAttributeList		*UPopcornFXAttributeList::GetDefaultAttributeList(UPopcornFXEffect *effect) const
{
	if (!PK_VERIFY(IsUpToDate(effect)))
		return null;
	if (effect == null)
		return null;
	PK_ASSERT(CheckDataIntegrity());
	const UPopcornFXAttributeList	*defAttribs = effect->GetDefaultAttributeList();
	if (!PK_VERIFY(defAttribs != null))
		return null;
	return defAttribs;
}

//----------------------------------------------------------------------------

const FPopcornFXAttributeDesc	*UPopcornFXAttributeList::GetAttributeDesc(uint32 attributeId) const
{
	PK_ASSERT(CheckDataIntegrity());
	if (!PK_VERIFY(int32(attributeId) < m_Attributes.Num()))
		return null;
	return &(m_Attributes[attributeId]);
}

//----------------------------------------------------------------------------

const void	*UPopcornFXAttributeList::GetAttributeDeclaration(UPopcornFXEffect *effect, uint32 attributeId) const
{
	if (!PK_VERIFY(int32(attributeId) < m_Attributes.Num()))
		return null;
	const UPopcornFXAttributeList				*defAttribs = GetDefaultAttributeList(effect);
	if (defAttribs == null)
		return null;
	const PopcornFX::CParticleAttributeList		*attrList = effect->Effect()->AttributeList().Get();
	if (!PK_VERIFY(attrList != null))
		return null;
	const int32	declIndex = PublicDeclIndex(attrList->UniqueAttributeList(), attributeId, m_Attributes.Num());
	if (!PK_VERIFY(declIndex >= 0))
		return null;
	return attrList->UniqueAttributeList()[declIndex];
}

//----------------------------------------------------------------------------

const FPopcornFXSamplerDesc	*UPopcornFXAttributeList::GetSamplerDesc(uint32 samplerId) const
{
	PK_ASSERT(CheckDataIntegrity());
	if (!PK_VERIFY(int32(samplerId) < m_Samplers.Num()))
		return null;
	return &(m_Samplers[samplerId]);
}

//----------------------------------------------------------------------------

#if WITH_EDITOR
const void	*UPopcornFXAttributeList::GetParticleSampler(UPopcornFXEffect *effect, uint32 samplerId) const
{
	PK_ASSERT(CheckDataIntegrity());
	if (!PK_VERIFY(int32(samplerId) < m_Samplers.Num()))
		return null;
	const UPopcornFXAttributeList			*defAttribs = GetDefaultAttributeList(effect);
	if (defAttribs == null)
		return null;
	const PopcornFX::CParticleAttributeList		*attrList = effect->Effect()->AttributeList().Get();
	if (!PK_VERIFY(attrList != null))
		return null;
	const int32	declIndex = PublicDeclIndex(attrList->UniqueSamplerList(), samplerId, m_Samplers.Num());
	if (!PK_VERIFY(declIndex >= 0))
		return null;
	return attrList->UniqueSamplerList()[declIndex];
}
#endif // WITH_EDITOR

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::SetupDefault(UPopcornFXEffect *effect, bool force)
{
	DBG_HERE();


	if (!force && IsUpToDate(effect))
	{
		return;
	}

	const uint32 oldAttributesCount = m_Attributes.Num();

#if WITH_EDITOR
	Modify();
#endif

	if (effect == null)
	{
		Clean();
		return;
	}

	m_Effect = effect;
	m_FileVersionId = effect->FileVersionId();

#if WITH_EDITOR
	m_Categories.Empty();
#endif // WITH_EDITOR

	const PopcornFX::PCParticleAttributeList	&attrListPtr = effect->Effect()->AttributeList();
	if (attrListPtr == null || *(attrListPtr->DefaultAttributes()) == null)
	{
		Clean();
		m_Effect = effect;
		m_FileVersionId = effect->FileVersionId();
		return;
	}

	const PopcornFX::CParticleAttributeList		&attrList = *(attrListPtr.Get());

	const CMVAttributes		attrs = attrList.UniqueAttributeList();
	const CMVSamplers		samplers = attrList.UniqueSamplerList();
	const int32				attrCount = attrs.Count();
	const int32				samplerCount = samplers.Count();

	m_Attributes.SetNum(PublicDeclCount(attrs));
	for (int32 attri = 0, publicAttri = 0; attri < attrCount; ++attri)
	{
		if (attrs[attri]->IsPrivate())
			continue;
		ResetAttribute(m_Attributes[publicAttri], attrs[attri]);
#if WITH_EDITOR
		if (!m_Attributes[publicAttri].m_AttributeCategoryName.IsEmpty())
		{
			m_Categories.AddUnique(m_Attributes[publicAttri].m_AttributeCategoryName);
		}
#endif // WITH_EDITOR
		++publicAttri;
	}

	m_Samplers.SetNum(PublicDeclCount(samplers));
	for (int32 sampleri = 0, publicSampleri = 0; sampleri < samplerCount; ++sampleri)
	{
		if (samplers[sampleri]->IsPrivate())
			continue;
		ResetAttributeSampler(m_Samplers[publicSampleri], samplers[sampleri]);

#if WITH_EDITOR
		if (!m_Samplers[publicSampleri].m_AttributeCategoryName.IsEmpty())
		{
			m_Categories.AddUnique(m_Samplers[publicSampleri].m_AttributeCategoryName);
		}
#endif // WITH_EDITOR
		++publicSampleri;
	}

#if WITH_EDITOR
	if (attrCount > 0 || samplerCount > 0)
	{
		// Make "General" the first category if not already
		const int32	generalCategoryIndex = m_Categories.Find("General");
		if (generalCategoryIndex > 0)
			m_Categories.Swap(generalCategoryIndex, 0);
	}

#endif // WITH_EDITOR

	const PopcornFX::SAttributesContainer		*defContainer = *(attrList.DefaultAttributes());
	PK_ASSERT(defContainer != null);

	m_AttributesRawData.SetNumUninitialized(m_Attributes.Num() * kAttributeSize);

	if (m_Attributes.Num() > 0 && oldAttributesCount != (uint32)m_Attributes.Num())
	{
		const PopcornFX::TMemoryView<const PopcornFX::SAttributesContainer_SAttrib>	defValues = defContainer->Attributes();
		PopcornFX::SAttributesContainer_SAttrib										*dstValues = reinterpret_cast<PopcornFX::SAttributesContainer_SAttrib*>(m_AttributesRawData.GetData());

		for (int32 attri = 0, publicAttri = 0; attri < attrCount; ++attri)
		{
			if (attrs[attri]->IsPrivate())
				continue;
			dstValues[publicAttri++] = defValues[attri];
		}
	}

	PK_ASSERT(CheckDataIntegrity());
}

//----------------------------------------------------------------------------

namespace
{
	void	CopyAttributeRawData(TArray<uint8> &dst, uint32 dstAttribIndex, const TArray<uint8> &src, uint32 srcAttribIndex)
	{
		reinterpret_cast<PopcornFX::SAttributesContainer_SAttrib&>(dst[dstAttribIndex * kAttributeSize]) = reinterpret_cast<const PopcornFX::SAttributesContainer_SAttrib&>(src[srcAttribIndex * kAttributeSize]);
	}

	void	SwapAttributeRawData(TArray<uint8> &dst, uint32 dstAttribIndex, TArray<uint8> &src, uint32 srcAttribIndex)
	{
		FMemory::Memswap(&dst[dstAttribIndex * kAttributeSize], &src[srcAttribIndex * kAttributeSize], kAttributeSize);
	}
} // namespace

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::PrepareAttributes(TArray<FPopcornFXAttributeDesc> *attrs, const TArray<FPopcornFXAttributeDesc> *refAttrs, TArray<uint8> *rawData, const TArray<uint8> *refRawData)
{
	bool attrsChanged = false;
	if (attrs->Num() == 0)
	{
		attrsChanged = true;
		*attrs = *refAttrs;
		*rawData = *refRawData;
	}
	else
	{
		attrs->Reserve(refAttrs->Num());
		rawData->Reserve(refRawData->Num());

		int32		attri = 0;
		for (; attri < refAttrs->Num() && attri < attrs->Num(); ++attri)
		{
			const FPopcornFXAttributeDesc	&refAttr = (*refAttrs)[attri];
			FPopcornFXAttributeDesc			*attr = &((*attrs)[attri]);

			PK_ASSERT(refAttr.Valid());
			if (attr->m_AttributeName != refAttr.m_AttributeName ||
				attr->m_AttributeCategoryName != refAttr.m_AttributeCategoryName)
			{
				attrsChanged = true;
				PopcornFX::CGuid		found;
				for (int32 findAttri = attri + 1; findAttri < attrs->Num(); ++findAttri)
				{
					FPopcornFXAttributeDesc		&findAttr = (*attrs)[findAttri];
					if (findAttr.m_AttributeName == refAttr.m_AttributeName &&
						findAttr.m_AttributeCategoryName == refAttr.m_AttributeCategoryName)
					{
						found = findAttri;
						break;
					}
				}
				if (!found.Valid())
				{
					// (Can result to superfluous copies, but, here, dont care, and prefer simpler code)

					// Copy the refAttr/default to the back
					// and make it the found one...
					found = attrs->Add(refAttr);
					attr = &((*attrs)[attri]); // minds Add() realloc
					PK_ASSERT(rawData->Num() == found * kAttributeSize); // CheckDataIntegrity() should have asserted ? no ?
					rawData->SetNumUninitialized(rawData->Num() + 1 * kAttributeSize); // Push
					CopyAttributeRawData(*rawData, found, *refRawData, attri);
				}
				attrs->SwapMemory(attri, found);
				SwapAttributeRawData(*rawData, attri, *rawData, found);
				PK_ASSERT(attr->Valid());
				PK_ASSERT(attr->m_AttributeName == refAttr.m_AttributeName);
				PK_ASSERT(attr->m_AttributeCategoryName == refAttr.m_AttributeCategoryName);
			}

			if (attr->AttributeBaseTypeID() != refAttr.AttributeBaseTypeID())
			{
				attrsChanged = true;
				const PopcornFX::CBaseTypeTraits	&refTraits = PopcornFX::CBaseTypeTraits::Traits((PopcornFX::EBaseTypeID)refAttr.AttributeBaseTypeID());
				const PopcornFX::CBaseTypeTraits	&traits = PopcornFX::CBaseTypeTraits::Traits((PopcornFX::EBaseTypeID)attr->AttributeBaseTypeID());
				// If attribute changed float <-> int, reset value to default
				if (refTraits.ScalarType != traits.ScalarType)
				{
					CopyAttributeRawData(*rawData, attri, *refRawData, attri);
				}
				attr->m_AttributeType = refAttr.m_AttributeType;

#if	WITH_EDITOR
				if ((PopcornFX::EBaseTypeID)attr->m_AttributeType == PopcornFX::BaseType_Quaternion)
				{
					const PopcornFX::SAttributesContainer_SAttrib		attrib = AttributeRawDataAttributes(this)[attri];
					const FRotator										rotator = FQuat(attrib.m_Data32f[0], attrib.m_Data32f[1], attrib.m_Data32f[2], attrib.m_Data32f[3]).Rotator();
					attr->m_AttributeEulerAngles = FVector(rotator.Roll, rotator.Pitch, rotator.Yaw);
				}
#endif
			}
#if WITH_EDITOR
			if (attr->m_EnumList != refAttr.m_EnumList)
			{
				attr->m_EnumList = refAttr.m_EnumList;
			}
#endif

			PK_ASSERT(attr->ExactMatch(refAttr)); // Name, Category and Type must match now
		}

		// Removes removed attributes OR Sets new one to default
		attrs->SetNum(refAttrs->Num());
		rawData->SetNumUninitialized(refRawData->Num());
		for (; attri < refAttrs->Num(); ++attri)
		{
			const FPopcornFXAttributeDesc	&refAttr = (*refAttrs)[attri];
			FPopcornFXAttributeDesc			&attr = (*attrs)[attri];
			attr = refAttr;
			CopyAttributeRawData(*rawData, attri, *refRawData, attri);
		}
	}
	return attrsChanged;
}

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::PrepareSamplers(TArray<FPopcornFXSamplerDesc> *samplers, const TArray<FPopcornFXSamplerDesc> *refSamplers)
{
	bool	samplersChanged = false;

	// Re-match Samplers
	if (refSamplers->Num() == 0)
	{
		samplersChanged |= !(samplers->Num() == 0);
		samplers->Empty();
	}
	else if (samplers->Num() == 0)
	{
		samplersChanged = true;
		*samplers = *refSamplers;
	}
	else
	{
		samplers->Reserve(refSamplers->Num());

		int32	sampleri = 0;
		for (; sampleri < refSamplers->Num() && sampleri < samplers->Num(); ++sampleri)
		{
			const FPopcornFXSamplerDesc	&refSampler = (*refSamplers)[sampleri];
			FPopcornFXSamplerDesc		*sampler = &((*samplers)[sampleri]);

			PK_ASSERT(refSampler.ValueIsEmpty());

			if (sampler->m_SamplerName != refSampler.m_SamplerName ||
				sampler->m_AttributeCategoryName != refSampler.m_AttributeCategoryName)
			{
				samplersChanged = true;
				PopcornFX::CGuid		found;
				for (int32 foundSampleri = sampleri + 1; foundSampleri < samplers->Num(); ++foundSampleri)
				{
					FPopcornFXSamplerDesc	&foundSampler = (*samplers)[foundSampleri];
					if (foundSampler.m_SamplerName == refSampler.m_SamplerName &&
						foundSampler.m_AttributeCategoryName == refSampler.m_AttributeCategoryName)
					{
						found = foundSampleri;
						break;
					}
				}
				if (!found.Valid())
				{
					// (Can result to superfluous copies, but, here, dont care, and prefer simpler code)
					found = samplers->Add(refSampler);
					sampler = &((*samplers)[sampleri]); // minds Add() realloc
				}
				samplers->SwapMemory(sampleri, found);
				PK_ASSERT(sampler->Valid());
				PK_ASSERT(sampler->m_SamplerName == refSampler.m_SamplerName);
				PK_ASSERT(sampler->m_AttributeCategoryName == refSampler.m_AttributeCategoryName);
			}

			// If type missmatch, just set to default (ResetValue())
			if (sampler->SamplerType() != refSampler.SamplerType())
			{
				samplersChanged = true;
				*sampler = refSampler;
			}

			PK_ASSERT(sampler->ExactMatch(refSampler)); // Name, Category and Type must match now
		}

		samplers->SetNum(refSamplers->Num());
		for (; sampleri < refSamplers->Num(); ++sampleri)
		{
			const FPopcornFXSamplerDesc	&refSampler = (*refSamplers)[sampleri];
			FPopcornFXSamplerDesc		&sampler = (*samplers)[sampleri];
			PK_ASSERT(refSampler.ValueIsEmpty());
			sampler = refSampler;
		}
	}
	return samplersChanged;
}

//----------------------------------------------------------------------------


bool	UPopcornFXAttributeList::Prepare(UPopcornFXEffect *effect, bool force)
{
	PK_NAMEDSCOPEDPROFILE_C("UPopcornFXAttributeList::Prepare", POPCORNFX_UE_PROFILER_COLOR);

	DBG_HERE();

	PK_ASSERT(CheckDataIntegrity());

	if (!force && IsUpToDate(effect))
	{
		return true;
	}

#if WITH_EDITOR
	Modify();
#endif

	if (effect == null)
	{
		Clean();
		return false;
	}

	const UPopcornFXAttributeList		*refAttrList = effect->GetDefaultAttributeList();
	if (!PK_VERIFY(refAttrList != null)) // should not happen ?
	{
		Clean();
		m_Effect = effect;
		m_FileVersionId = 0; // try next time to reload
		return false;
	}

	if (m_Effect != effect && IsEmpty())
	{
		CopyFrom(refAttrList);
		return true;
	}

	PK_ASSERT(FPopcornFXPlugin::IsMainThread());

	m_Effect = effect;
	m_FileVersionId = effect->FileVersionId();

	TArray<FPopcornFXAttributeDesc>			*attrs = &m_Attributes;
	TArray<uint8>							*rawData = &m_AttributesRawData;
	const TArray<uint8>						*refRawData = &refAttrList->m_AttributesRawData;

	bool	attrsChanged = false;

	// Re-match Attributes
	if (refRawData->Num() == 0)
	{
		attrsChanged |= !(attrs->Num() == 0);
		attrs->Empty();
		rawData->Empty();
	}
	else
	{
		attrsChanged |= PrepareAttributes(&m_Attributes, &refAttrList->m_Attributes, &m_AttributesRawData, &refAttrList->m_AttributesRawData);
	}

	bool	samplersChanged = false;
	samplersChanged |= PrepareSamplers(&m_Samplers, &refAttrList->m_Samplers);

	PK_ASSERT(CheckDataIntegrity());

#if WITH_EDITOR
	if (attrsChanged || samplersChanged)
	{
		ForceSetPackageDirty(this);
	}
#endif

	return true;
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::CopyFrom(const UPopcornFXAttributeList *other, AActor *patchParentActor)
{
	DBG_HERE();

#if WITH_EDITOR
	Modify();
#endif

	if (!PK_VERIFY(other != null))
	{
		Clean();
		return;
	}

	PK_ASSERT(other->CheckDataIntegrity());

	m_Effect = other->m_Effect;
	m_FileVersionId = other->m_FileVersionId;
	m_Attributes = other->m_Attributes;
	m_Samplers = other->m_Samplers;
	m_AttributesRawData = other->m_AttributesRawData;

	if (patchParentActor != null)
	{
		for (int32 sampleri = 0; sampleri < m_Samplers.Num(); ++sampleri)
		{
			FPopcornFXSamplerDesc	&desc = m_Samplers[sampleri];
			if (desc.m_AttributeSamplerActor == null && !desc.m_AttributeSamplerComponentName.IsEmpty())
			{
				desc.m_AttributeSamplerActor = patchParentActor;
			}
		}
	}
	PK_ASSERT(CheckDataIntegrity());
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::RestoreAttributesFromCachedRawData(const TArray<uint8> &rawData)
{
	const u32	coveredBytes = rawData.Num();
	if (!PK_VERIFY(CheckDataIntegrity()) &&
		!PK_VERIFY(m_AttributesRawData.Num() == coveredBytes))
		return;
	PopcornFX::Mem::Copy(m_AttributesRawData.GetData(), rawData.GetData(), coveredBytes);

	if (m_Owner != null)
		_RefreshAttributes(m_Owner.Get());
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::ResetAllToDefaultValues(UPopcornFXEmitterComponent *emitter, UPopcornFXEffect *effect)
{
	DBG_HERE();

	if (!PK_VERIFY(Valid()))
		return;

#if WITH_EDITOR
	Modify();
#endif

	PK_ASSERT(CheckDataIntegrity());

	const UPopcornFXAttributeList		*defAttribs = GetDefaultAttributeList(effect);
	if (defAttribs == null)
		return;

	const TArray<uint8>			&defRawData = defAttribs->m_AttributesRawData;
	PK_ASSERT(m_AttributesRawData.Num() == defRawData.Num());
	m_AttributesRawData = defRawData;

	for (int32 i = 0; i < m_Samplers.Num(); ++i)
		m_Samplers[i].CopyValuesFrom(*defAttribs->GetSamplerDesc(i));

	if (emitter)
	{
		_RefreshAttributes(emitter);
		_RefreshAttributeSamplers(emitter, false);
	}
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::ResetAttributesToDefaultValues(UPopcornFXEmitterComponent *emitter, UPopcornFXEffect *effect)
{
	DBG_HERE();

	if (!PK_VERIFY(Valid()))
		return;

#if WITH_EDITOR
	Modify();
#endif

	PK_ASSERT(CheckDataIntegrity());

	const UPopcornFXAttributeList *defAttribs = GetDefaultAttributeList(effect);
	if (defAttribs == null)
		return;

	const TArray<uint8> &defRawData = defAttribs->m_AttributesRawData;
	PK_ASSERT(m_AttributesRawData.Num() == defRawData.Num());
	m_AttributesRawData = defRawData;

	if (emitter)
	{
		_RefreshAttributes(emitter);
	}
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::ResetSamplersToDefaultValues(UPopcornFXEmitterComponent *emitter, UPopcornFXEffect *effect)
{
	DBG_HERE();

	if (!PK_VERIFY(Valid()))
		return;

#if WITH_EDITOR
	Modify();
#endif

	PK_ASSERT(CheckDataIntegrity());

	const UPopcornFXAttributeList *defAttribs = GetDefaultAttributeList(effect);
	if (defAttribs == null)
		return;

	for (int32 i = 0; i < m_Samplers.Num(); ++i)
		m_Samplers[i].CopyValuesFrom(*defAttribs->GetSamplerDesc(i));

	if (emitter)
	{
		_RefreshAttributeSamplers(emitter, false);
	}
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::PostLoad()
{
	DBG_HERE();
	m_Owner = null;
	Super::PostLoad();
	PK_ASSERT(CheckDataIntegrity());
}

void	UPopcornFXAttributeList::PostInitProperties()
{
	DBG_HERE();
	m_Owner = null;
	Super::PostInitProperties();
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::PreSave(FObjectPreSaveContext SaveContext)
{
	DBG_HERE();
	PK_ASSERT(CheckDataIntegrity());
	// make sure m_AttributesContainer up to date
	PK_ASSERT(CheckDataIntegrity());

	Super::PreSave(SaveContext);
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::Serialize(FArchive &Ar)
{
	DBG_HERE();

	// Attributes loading/saving: we don't want delta on properties like m_Effect, m_Attributes, ..
	// They don't differ between this and what seem to be the container (parent blueprint)
	// At load time, this leads to corrupt attributes
	const bool	arNoDeltaPrev = Ar.ArNoDelta;
	Ar.ArNoDelta = true;

	Super::Serialize(Ar);

	// Restore old state
	Ar.ArNoDelta = arNoDeltaPrev;

	Ar.UsingCustomVersion(FPopcornFXCustomVersion::GUID);

	//UE_LOG(LogPopcornFXAttributeList, Log, TEXT("--- ATTRLIST Serizalie save %p %s --- %s"), this, (Ar.IsSaving() ? "saving" : "restoring"), *GetFullName());

	const int32 version = Ar.CustomVer(FPopcornFXCustomVersion::GUID);
	//UE_LOG(LogPopcornFXAttributeList, Log, TEXT("--- Serialize load:%d %d --- %3d %3d %3d --- %s"), Ar.IsLoading() == 1, version, m_AttributesRawData.Num(), m_Attributes.Num(), m_Samplers.Num(), *GetFullName());

	// version will be -1 if UsingCustomVersion was not called with the current GUID
	if (version < FPopcornFXCustomVersion::BeforeCustomVersionWasAdded)
	{
		TArray<uint8>	attribs;
		int32			attribCount = 0;
		int32			samplerCount = 0;

		Ar << attribs;
		Ar << samplerCount;
		Ar << attribCount;

		//UE_LOG(LogPopcornFXAttributeList, Log, TEXT("--- Serialize %d data     --- %3d %3d %3d --- %s"), Ar.IsLoading() == 1, attribs.Num(), attribCount, samplerCount, *GetFullName());
		//UE_LOG(LogPopcornFXAttributeList, Log, TEXT("--- Serialize %d OLD     --- %3d %3d %3d --- %s"), Ar.IsLoading() == 1, attribs.Num(), attribCount, samplerCount, *GetFullName());
		if (Ar.IsLoading())
		{
			if (attribs.Num() > 0)
				m_AttributesRawData = attribs;
			if (!PK_VERIFY(m_AttributesRawData.Num() == m_Attributes.Num() * kAttributeSize))
			{
				//UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("Attribute values seems corrupted, attribute will be reset for '%s'"), *GetFullName());
				m_Effect = null;
				m_FileVersionId = 0;
				m_Attributes.Empty(m_Attributes.Num());
				m_Samplers.Empty(m_Samplers.Num());
				m_AttributesRawData.Empty(m_AttributesRawData.Num());
			}
		}
	}
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::BeginDestroy()
{
	DBG_HERE();
	Super::BeginDestroy();
}

//----------------------------------------------------------------------------
#if WITH_EDITOR

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::PostEditUndo()
{
	if (m_Owner != null)
		_RefreshAttributes(m_Owner.Get());
	Super::PostEditUndo();
}

//----------------------------------------------------------------------------
#endif // WITH_EDITOR
//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::Scene_PreUpdate(UPopcornFXEmitterComponent *emitter, float deltaTime)
{
	PK_NAMEDSCOPEDPROFILE_C("UPopcornFXAttributeList::Scene_PreUpdate", POPCORNFX_UE_PROFILER_COLOR);

	PK_ASSERT(emitter != null);
	PK_ASSERT(!m_Owner.IsValid() || emitter == m_Owner);
	m_Owner = emitter;

	for (int32 sampleri = 0; sampleri < m_Samplers.Num(); ++sampleri)
	{
		FPopcornFXSamplerDesc			&desc = m_Samplers[sampleri];
		if (desc.m_NeedUpdate)
		{
			UPopcornFXAttributeSampler		*attribSampler = desc.ResolveAttributeSampler(emitter, null/*dont log each frame*/);
			if (attribSampler != null)
			{
				attribSampler->_AttribSampler_PreUpdate(deltaTime);
			}
		}
	}
}

//----------------------------------------------------------------------------

#if WITH_EDITOR
void	UPopcornFXAttributeList::AttributeSamplers_IndirectSelectedThisTick(UPopcornFXEmitterComponent *emitter) const
{
	for (int32 sampleri = 0; sampleri < m_Samplers.Num(); ++sampleri)
	{
		const FPopcornFXSamplerDesc		&desc = m_Samplers[sampleri];
		UPopcornFXAttributeSampler		*attribSampler = desc.ResolveAttributeSampler(emitter, null/*dont log at each frame*/);
		if (attribSampler != null)
			attribSampler->_AttribSampler_IndirectSelectedThisTick();
	}
}
#endif // WITH_EDITOR

//----------------------------------------------------------------------------

bool	UPopcornFXAttributeList::SetAttributeSampler(const FString &samplerName, AActor *actor, const FString &propertyName)
{
	// The actual UPopcornFXAttributeSampler will be resolved later
	if (m_Owner.IsValid() && m_Owner->IsEmitterStarted())
	{
		UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("SetAttributeSampler cannot be called on started emitters."));
		return false;
	}
	for (int32 iSampler = 0; iSampler < m_Samplers.Num(); ++iSampler)
	{
		if (m_Samplers[iSampler].m_SamplerName == samplerName)
		{
			m_Samplers[iSampler].m_UseExternalSampler = true;
			m_Samplers[iSampler].m_AttributeSamplerActor = actor;
			m_Samplers[iSampler].m_AttributeSamplerComponentName = propertyName;
			return true;
		}
	}
	UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("SetAttributeSampler couldn't find sampler name %s"), *samplerName);
	return false;
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::GetAttribute(uint32 attributeId, FPopcornFXAttributeValue &outAttribute) const
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif
	PopcornFX::SAttributesContainer_SAttrib	&_outAttribute = *reinterpret_cast<PopcornFX::SAttributesContainer_SAttrib*>(&outAttribute);

	const PopcornFX::EBaseTypeID	typeID = (PopcornFX::EBaseTypeID)m_Attributes[attributeId].AttributeBaseTypeID();
	if (m_Owner.IsValid() && m_Owner->IsEmitterStarted())
	{
		PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();

		const int32	declIndex = _ResolveAttributeDeclIndex(attributeId);
		if (PK_VERIFY(effectInstance != null) && PK_VERIFY(declIndex >= 0))
		{
			if (PK_VERIFY(effectInstance->GetRawAttribute(declIndex, typeID, &_outAttribute, true)))
				return;
			UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("Couldn't get attribute %s on effect instance %p"), *m_Attributes[attributeId].m_AttributeName, effectInstance);
		}
	}
	_outAttribute = AttributeRawDataAttributesConst(this)[attributeId];
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::SetAttribute(uint32 attributeId, const FPopcornFXAttributeValue &value, bool fromUI/* = false*/)
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return;
	m_RestartEmitter |= fromUI && FPopcornFXPlugin::Get().SettingsEditor()->bRestartEmitterWhenAttributesChanged;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif
	const PopcornFX::SAttributesContainer_SAttrib	&_value = *reinterpret_cast<const PopcornFX::SAttributesContainer_SAttrib*>(&value);

	const PopcornFX::EBaseTypeID	typeID = (PopcornFX::EBaseTypeID)m_Attributes[attributeId].AttributeBaseTypeID();
	if (m_Owner.IsValid() && m_Owner->IsEmitterStarted())
	{
		PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();

		const int32	declIndex = _ResolveAttributeDeclIndex(attributeId);
		if (PK_VERIFY(effectInstance != null) && PK_VERIFY(declIndex >= 0))
		{
			if (!PK_VERIFY(effectInstance->SetRawAttribute(declIndex, typeID, &_value, true)))
			{
				UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("Couldn't set attribute %s on effect instance %p"), *m_Attributes[attributeId].m_AttributeName, effectInstance);
			}
		}
	}
	AttributeRawDataAttributes(this)[attributeId] = _value;
}

//----------------------------------------------------------------------------

#if WITH_EDITOR

template<typename _Scalar>
_Scalar	UPopcornFXAttributeList::GetAttributeDim(uint32 attributeId, uint32 dim)
{
	PopcornFX::SAttributesContainer_SAttrib	value;
	GetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&value)); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day

	return value.Get<_Scalar>()[dim];
}

//----------------------------------------------------------------------------

template<>
POPCORNFX_API bool	UPopcornFXAttributeList::GetAttributeDim<bool>(uint32 attributeId, uint32 dim)
{
	PopcornFX::SAttributesContainer_SAttrib	value;
	GetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&value)); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day

	return reinterpret_cast<bool*>(value.Get<uint32>())[dim];
}

//----------------------------------------------------------------------------

float UPopcornFXAttributeList::GetAttributeQuaternionDim(uint32 attributeId, uint32 dim)
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return 0.0f;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif

	PopcornFX::SAttributesContainer_SAttrib	value;
	GetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&value)); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day

	const float	*scalarValue = value.Get<float>();
	const FQuat	quat = FQuat(scalarValue[0], scalarValue[1], scalarValue[2], scalarValue[3]);

	const FQuat storedQuat = FQuat(FRotator(m_Attributes[attributeId].m_AttributeEulerAngles[1], m_Attributes[attributeId].m_AttributeEulerAngles[2], m_Attributes[attributeId].m_AttributeEulerAngles[0]));

	if (storedQuat != quat)
	{
		const FRotator	rotator = quat.Rotator();
		m_Attributes[attributeId].m_AttributeEulerAngles = FVector(rotator.Roll, rotator.Pitch, rotator.Yaw);
	}

	return m_Attributes[attributeId].m_AttributeEulerAngles[dim];
}

//----------------------------------------------------------------------------

void UPopcornFXAttributeList::SetAttributeQuaternionDim(uint32 attributeId, uint32 dim, float value, bool fromUI/* = false*/)
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif

	FPopcornFXAttributeDesc *attributeDesc = &m_Attributes[attributeId];
	attributeDesc->m_AttributeEulerAngles[dim] = value;

	const FVector			&eulerAngles = attributeDesc->m_AttributeEulerAngles;

	const FQuat				quaternion = FRotator(eulerAngles[1], eulerAngles[2], eulerAngles[0]).Quaternion();

	PopcornFX::SAttributesContainer_SAttrib	newValue = AttributeRawDataAttributes(this)[attributeId];
	newValue.m_Data32f[0] = quaternion.X;
	newValue.m_Data32f[1] = quaternion.Y;
	newValue.m_Data32f[2] = quaternion.Z;
	newValue.m_Data32f[3] = quaternion.W;

	SetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&newValue), fromUI); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day
}

//----------------------------------------------------------------------------

template<typename _Scalar>
void	UPopcornFXAttributeList::SetAttributeDim(uint32 attributeId, uint32 dim, _Scalar value, bool fromUI/* = false*/)
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif

	PopcornFX::SAttributesContainer_SAttrib	newValue = AttributeRawDataAttributes(this)[attributeId];
	newValue.Get<_Scalar>()[dim] = value;

	SetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&newValue), fromUI); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day
}

//----------------------------------------------------------------------------

template <>
POPCORNFX_API void	UPopcornFXAttributeList::SetAttributeDim<bool>(uint32 attributeId, uint32 dim, bool value, bool fromUI/* = false*/)
{
#if WITH_EDITOR
	if (!PK_VERIFY(attributeId < (u32)m_Attributes.Num()))
		return;
#else
	check(attributeId < (u32)m_Attributes.Num());
#endif

	PopcornFX::SAttributesContainer_SAttrib	newValue = AttributeRawDataAttributes(this)[attributeId];
	reinterpret_cast<bool*>(newValue.Get<uint32>())[dim] = value;

	SetAttribute(attributeId, *reinterpret_cast<FPopcornFXAttributeValue*>(&newValue), fromUI); // Ugly cast, so PopcornFXAttributeList.h is a public header to satisfy UE nativization bugs. To refactor some day
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::PulseBoolAttributeDim(uint32 attributeId, uint32 dim, bool fromUI/* = false*/)
{
	SetAttributeDim<bool>(attributeId, dim, true, fromUI);
	m_HasPendingOneShotReset = true;
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::ResetPulsedBoolAttributesIFN()
{
	if (!m_HasPendingOneShotReset)	// Early-out most of the time
		return;
	m_HasPendingOneShotReset = false;

	if (!m_Owner.IsValid() /*&& m_Owner->IsEmitterStarted()*/)	// don't check if the emitter is started, even if stopped as long as particles are still here we want this logic to run
		return;
	PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();
	if (effectInstance == null)
		return;

	const PopcornFX::CParticleAttributeList	*attrList = EffectAttributeList(m_Effect);
	if (attrList == null)
		return;

	const CMVAttributes	attrs = attrList->UniqueAttributeList();
	for (int32 attri = 0, publicAttri = 0; attri < int32(attrs.Count()); ++attri)
	{
		const PopcornFX::CParticleAttributeDeclaration	*decl = attrs[attri];
		if (decl == null || decl->IsPrivate())
			continue;
		const int32	i = publicAttri++;
		if (decl->OneShotTrigger())
		{
			const PopcornFX::EBaseTypeID	typeID = PopcornFX::EBaseTypeID(decl->ExportedType());
			if (PK_VERIFY(PopcornFX::CBaseTypeTraits::Traits(typeID).ScalarType == PopcornFX::BaseType_Bool))	// OneShotTrigger but not a 'bool' type ?
			{
				// Do not call 'UPopcornFXAttributeList::SetAttribute()', we don't want the 'RestartEmitter' logic at all here !
				FPopcornFXAttributeValue						newValue = { 0, 0, 0, 0 };
				const PopcornFX::SAttributesContainer_SAttrib	&_value = *reinterpret_cast<const PopcornFX::SAttributesContainer_SAttrib*>(&newValue);	// FIXME: We don't actually care about FPopcornFXAttributeValue, add a way to ctor a new SAttrib in one line
				PK_VERIFY(effectInstance->SetRawAttribute(attri, typeID, &_value, true));
				AttributeRawDataAttributes(this)[i] = _value;
			}
		}
	}
}

#endif // WITH_EDITOR

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::_RefreshAttributes(const UPopcornFXEmitterComponent *emitter)
{
	PK_NAMEDSCOPEDPROFILE_C("UPopcornFXAttributeList::_RefreshAttributes", POPCORNFX_UE_PROFILER_COLOR);

	DBG_HERE();

	PK_ASSERT(emitter != null);
	PK_ASSERT(!m_Owner.IsValid() || emitter == m_Owner);
	m_Owner = emitter;

	// If the emitter is running, set its attributes from serialized attributes
	if (!PK_VERIFY(m_Owner.IsValid()))
		return;
	PK_ASSERT(CheckDataIntegrity());

	if (!m_Owner->IsEmitterStarted())
		return;
	PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();
	if (!PK_VERIFY(effectInstance != null))
		return;

	const PopcornFX::CParticleAttributeList									*attrList = EffectAttributeList(m_Effect);
	if (attrList == null)
		return;

	const CMVAttributes														attrs = attrList->UniqueAttributeList();
	const PopcornFX::TMemoryView<PopcornFX::SAttributesContainer_SAttrib>	attrValues = AttributeRawDataAttributes(this);

	PK_ASSERT((u32)m_Attributes.Num() == attrValues.Count());
	for (int32 iAttr = 0, publicAttr = 0; iAttr < int32(attrs.Count()); ++iAttr)
	{
		if (attrs[iAttr]->IsPrivate())
			continue;
		const FPopcornFXAttributeDesc					&attrDesc = m_Attributes[publicAttr];
		const PopcornFX::SAttributesContainer_SAttrib	&value = attrValues[publicAttr];
		++publicAttr;

		// First call to effectInstance->SetAttribute will lazy create the SAttributesContainer
		if (!PK_VERIFY(effectInstance->SetRawAttribute(iAttr, (PopcornFX::EBaseTypeID)attrDesc.AttributeBaseTypeID(), &value, true)))
		{
			UE_LOG(LogPopcornFXAttributeList, Warning, TEXT("Couldn't set attribute %s on effect instance %p"), *attrDesc.m_AttributeName, effectInstance);
		}
	}
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::_RefreshAttributeSamplers(UPopcornFXEmitterComponent *emitter, bool reload)
{
	PK_NAMEDSCOPEDPROFILE_C("UPopcornFXAttributeList::_RefreshAttributeSamplers", POPCORNFX_UE_PROFILER_COLOR);

	PK_ASSERT(emitter != null);
	PK_ASSERT(!m_Owner.IsValid() || emitter == m_Owner);
	m_Owner = emitter;

	if (!PK_VERIFY(emitter != null))
		return;
	UPopcornFXEffect	*effect = emitter->Effect;
	Prepare(effect);

	PK_ASSERT(IsUpToDate(effect));
	if (!PK_VERIFY(effect != null))
		return;

	if (m_Samplers.Num() == 0)
		return;

	if (!m_Owner.IsValid() || !m_Owner->IsEmitterStarted())
		return;
	PopcornFX::CParticleEffectInstance	*effectInstance = m_Owner->_GetEffectInstance();
	if (!PK_VERIFY(effectInstance != null))
		return;

	PK_ASSERT(CheckDataIntegrity());

	const PopcornFX::PCParticleAttributeList	&attrListPtr = effect->Effect()->AttributeList();
	if (attrListPtr == null || *(attrListPtr->DefaultAttributes()) == null)
		return;
	const CMVSamplers	samplers = attrListPtr->UniqueSamplerList();

	// The containers hold one entry per declaration, our array only holds the public ones
	if (effectInstance->GetAllAttributes() != null &&
		!PK_VERIFY(effectInstance->GetAllAttributes()->Samplers().Count() == samplers.Count()))
		return;
	const PopcornFX::SAttributesContainer *defCont = *(attrListPtr->DefaultAttributes());
	if (!PK_VERIFY(defCont != null && defCont->Samplers().Count() == samplers.Count()))
		return;
	if (!PK_VERIFY(PublicDeclCount(samplers) == m_Samplers.Num()))
		return;

	bool atLeastOneInvalidSampler = false;
	for (int32 declIndex = 0, sampleri = -1; declIndex < int32(samplers.Count()); ++declIndex)
	{
		PK_ASSERT(samplers[declIndex] != null);
		if (samplers[declIndex]->IsPrivate())
			continue;
		++sampleri;

		const PopcornFX::PResourceDescriptor	defaultSampler = samplers[declIndex]->AttribSamplerDefaultValue();
		if (!PK_VERIFY(defaultSampler != null))
			continue;

		FPopcornFXSamplerDesc &desc = m_Samplers[sampleri];
		desc.m_NeedUpdate = false;

		if (desc.SamplerType() == EPopcornFXAttributeSamplerType::None)
		{
			effectInstance->SetAttributeSampler(TCHAR_TO_UTF8(*desc.m_SamplerName), null);
			continue;
		}

		PK_ASSERT(desc.SamplerType() == ResolveAttribSamplerType(samplers[declIndex]));
		UPopcornFXAttributeSampler	*attribSampler = desc.ResolveAttributeSampler(emitter, emitter);
		if (attribSampler == null ||
			!PK_VERIFY(desc.SamplerType() == attribSampler->SamplerType()))
		{
			effectInstance->SetAttributeSampler(TCHAR_TO_UTF8(*desc.m_SamplerName), null);
			continue;
		}
#if WITH_EDITOR
		if (desc.m_UseExternalSampler)
			attribSampler->m_EmittersUsingThis.AddUnique(emitter);
		else
		{
			UPopcornFXAttributeSampler *oldExternalAttribSampler = desc.ResolveExternalAttributeSampler(emitter, emitter);
			if (oldExternalAttribSampler)
			{
				oldExternalAttribSampler->m_EmittersUsingThis.Remove(emitter);
				if (oldExternalAttribSampler->m_IncompatibleProperties.Contains(emitter))
					oldExternalAttribSampler->m_IncompatibleProperties.Remove(emitter);
			}
		}
#endif

		PopcornFX::CParticleSamplerDescriptor	*samplerDescriptor = null;

		// Dont setup samplers when cooking
		if (!IsRunningCommandlet() && attribSampler != null)
			samplerDescriptor = attribSampler->_AttribSampler_SetupSampler(emitter, desc, defaultSampler.Get());

		if (samplerDescriptor == null)
		{
			atLeastOneInvalidSampler = true;
		}
		effectInstance->SetAttributeSampler(TCHAR_TO_UTF8(*desc.m_SamplerName), samplerDescriptor != null ? samplerDescriptor : null);
	}

#if WITH_EDITOR
	if (atLeastOneInvalidSampler)
	{
		emitter->SetWarningSprite();
	}
	else
	{
		emitter->SetNormalSprite();
	}
#endif
}

//----------------------------------------------------------------------------

void	UPopcornFXAttributeList::CheckEmitter(const UPopcornFXEmitterComponent *emitter)
{
	check(emitter != null);
	//check(!m_Owner.IsValid() || m_Owner == emitter);
	m_Owner = emitter;
}

//----------------------------------------------------------------------------
