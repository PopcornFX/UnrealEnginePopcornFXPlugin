//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------

#if WITH_EDITOR
#include "Internal/EditorHelpers.h"

#include "PopcornFXSDK.h"

#include "AssetToolsModule.h"
#include "UObject/NameTypes.h"
#include "FileHelpers.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "IAssetTools.h"
#include "Factories/Factory.h"
#include "Editor.h"

//----------------------------------------------------------------------------

#define LOCTEXT_NAMESPACE "PopcornFXEditorHelpers"
DEFINE_LOG_CATEGORY_STATIC(LogPopcornFXEditorHelpers, Log, All);

//----------------------------------------------------------------------------

// Source/Editor/UnrealEd/Private/ObjectTools.cpp 2682
FString				SanitizeObjectPath(const FString &path)
{
	FString SanitizedName;
	FString InvalidChars = INVALID_OBJECTNAME_CHARACTERS;

	// See if the name contains invalid characters.
	FString Char;
	for (int32 CharIdx = 0; CharIdx < path.Len(); ++CharIdx)
	{
		Char = path.Mid(CharIdx, 1);

		if (Char == TEXT("\\"))
		{
			SanitizedName += TEXT("/");
		}
		else if (Char != TEXT("/") && InvalidChars.Contains(*Char))
		{
			SanitizedName += TEXT("_");
		}
		else
		{
			SanitizedName += Char;
		}
	}

	FPaths::RemoveDuplicateSlashes(SanitizedName);

	return SanitizedName;
}

//----------------------------------------------------------------------------

bool			HelperImportFile(const FString &src, const FString& dst, UClass *uclass)
{
	FString			dstDir, dstName, dstExt;
	FPaths::Split(dst, dstDir, dstName, dstExt);

	UObject	*importedObject = null;

	// If the src & dst have the same name, no conflict
	FString	tmp, srcName;
	FPaths::Split(src, tmp, srcName, tmp);
	if (dstName == srcName)
	{
		TArray<FString>	srcFiles;
		srcFiles.Add(src);

		FAssetToolsModule	&assetToolsModule = FModuleManager::Get().LoadModuleChecked<FAssetToolsModule>("AssetTools");
		TArray<UObject*>	importedObjects = assetToolsModule.Get().ImportAssets(srcFiles, dstDir);

		// Interchange also returns the other assets it created (ie. FBX materials): pick the requested one
		for (UObject *object : importedObjects)
		{
			if (object == null)
				continue;
			if (importedObject == null || object->GetName() == dstName)
				importedObject = object;
			if (object->GetName() == dstName)
				break;
		}
		if (importedObject == null)
		{
			UE_LOG(LogPopcornFXEditorHelpers, Error, TEXT("Could not import '%s' to '%s' in '%s'"), *src, *dstName, *dstDir);
			return false;
		}
	}
	else
	{
		FString			dstPkg = dstDir / dstName;
		PK_ASSERT(SanitizeObjectPath(dstPkg) == dstPkg);

		UPackage		*pkg = CreatePackage(*dstPkg);
		if (!PK_VERIFY(pkg != null))
		{
			UE_LOG(LogPopcornFXEditorHelpers, Error, TEXT("Could not import '%s': could not create package '%s'"), *src, *dstDir);
			return false;
		}
		pkg->FullyLoad();

		bool	bImportWasCancelled = false;

		importedObject = UFactory::StaticImportObject(uclass, pkg, FName(*dstName), RF_Public | RF_Standalone, bImportWasCancelled, *src);
		if (bImportWasCancelled || !PK_VERIFY(importedObject != null))
		{
			UE_LOG(LogPopcornFXEditorHelpers, Error, TEXT("Could not import '%s' to '%s' in '%s'"), *src, *dstName, *dstDir);
			return false;
		}
		FAssetRegistryModule::AssetCreated(importedObject);
		GEditor->BroadcastObjectReimported(importedObject);
	}

	PK_ASSERT(importedObject != null);
	importedObject->ConditionalPostLoad();

	UE_LOG(LogPopcornFXEditorHelpers, Log, TEXT("Import succeeded: '%s' as '%s'"), *src, *(importedObject->GetPathName()));
	return true;
}

//----------------------------------------------------------------------------

void	ForceSetPackageDirty(UObject *object)
{
	if (object == null || !object->IsValidLowLevel())
		return;
	UPackage		*package = object->GetOutermost();
	if (package == null)
		return;
	if (package->IsDirty())
		return;
	package->SetDirtyFlag(true);
}

//----------------------------------------------------------------------------
#undef LOCTEXT_NAMESPACE

//----------------------------------------------------------------------------
#endif // WITH_EDITOR
