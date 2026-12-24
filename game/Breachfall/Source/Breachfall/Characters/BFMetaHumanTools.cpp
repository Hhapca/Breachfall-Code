#include "Characters/BFMetaHumanTools.h"

#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#endif

#if WITH_EDITOR
namespace
{
	/** The parts of a MetaHuman face in the order of its DNA, which is also each section's own material index. */
	enum class EFacePart : uint8
	{
		Head,
		Teeth,
		Saliva,
		EyeLeft,
		EyeRight,
		EyeShell,
		Eyelashes,
		EyeEdge,
		Cartilage,
		Count
	};

	const TCHAR* PartName(EFacePart Part)
	{
		static const TCHAR* Names[] = {TEXT("head"), TEXT("teeth"), TEXT("saliva"), TEXT("eyeLeft"), TEXT("eyeRight"),
			TEXT("eyeshell"), TEXT("eyelashes"), TEXT("eyeEdge"), TEXT("cartilage")};
		return Names[static_cast<int32>(Part)];
	}

	bool AnyBone(const TArray<FString>& Bones, const TCHAR* Text)
	{
		return Bones.ContainsByPredicate([Text](const FString& Bone) { return Bone.Contains(Text); });
	}

	/** Do the bones a section follows fit the part its order says it is? Guards against a mesh with another part order. */
	bool BonesFit(EFacePart Part, const TArray<FString>& Bones)
	{
		switch (Part)
		{
		case EFacePart::Teeth:
		case EFacePart::Saliva:
			return AnyBone(Bones, TEXT("Teeth")) && !AnyBone(Bones, TEXT("Eye"));
		case EFacePart::EyeLeft:
			return AnyBone(Bones, TEXT("FACIAL_L_Eye")) && !AnyBone(Bones, TEXT("FACIAL_R_"));
		case EFacePart::EyeRight:
			return AnyBone(Bones, TEXT("FACIAL_R_Eye")) && !AnyBone(Bones, TEXT("FACIAL_L_"));
		case EFacePart::EyeShell:
		case EFacePart::Eyelashes:
		case EFacePart::EyeEdge:
		case EFacePart::Cartilage:
			return AnyBone(Bones, TEXT("Eye")) && !AnyBone(Bones, TEXT("Teeth"));
		default:
			return true;
		}
	}

	int32 FindSlot(const TArray<FSkeletalMaterial>& Materials, const TCHAR* Prefix)
	{
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			if (Materials[Index].MaterialSlotName.ToString().StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** The slot the assembly uses to hide a part (M_Hide, on the cartilage). */
	int32 FindHiddenSlot(const TArray<FSkeletalMaterial>& Materials)
	{
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			if (Materials[Index].MaterialInterface && Materials[Index].MaterialInterface->GetName() == TEXT("M_Hide"))
			{
				return Index;
			}
		}
		return FindSlot(Materials, TEXT("cartilage"));
	}

	FString SlotName(const TArray<FSkeletalMaterial>& Materials, int32 Index)
	{
		return Materials.IsValidIndex(Index) ? Materials[Index].MaterialSlotName.ToString() : FString::Printf(TEXT("#%d"), Index);
	}
}
#endif

TArray<FString> UBFMetaHumanTools::FixFaceMaterialMap(USkeletalMesh* FaceMesh, bool bApply)
{
	TArray<FString> Report;
#if WITH_EDITOR
	FSkeletalMeshModel* Model = FaceMesh ? FaceMesh->GetImportedModel() : nullptr;
	if (!Model)
	{
		Report.Add(TEXT("no face mesh"));
		return Report;
	}
	const TArray<FSkeletalMaterial>& Materials = FaceMesh->GetMaterials();
	const FReferenceSkeleton& RefSkeleton = FaceMesh->GetRefSkeleton();

	int32 PartSlots[static_cast<int32>(EFacePart::Count)];
	PartSlots[static_cast<int32>(EFacePart::Head)] = INDEX_NONE; // keeps the skin material of its LOD group
	PartSlots[static_cast<int32>(EFacePart::Teeth)] = FindSlot(Materials, TEXT("teeth"));
	PartSlots[static_cast<int32>(EFacePart::Saliva)] = FindSlot(Materials, TEXT("saliva")) != INDEX_NONE
		? FindSlot(Materials, TEXT("saliva")) : FindHiddenSlot(Materials);
	PartSlots[static_cast<int32>(EFacePart::EyeLeft)] = FindSlot(Materials, TEXT("eyeLeft"));
	PartSlots[static_cast<int32>(EFacePart::EyeRight)] = FindSlot(Materials, TEXT("eyeRight"));
	PartSlots[static_cast<int32>(EFacePart::EyeShell)] = FindSlot(Materials, TEXT("eyeshell"));
	PartSlots[static_cast<int32>(EFacePart::Eyelashes)] = FindSlot(Materials, TEXT("eyelashes"));
	PartSlots[static_cast<int32>(EFacePart::EyeEdge)] = FindSlot(Materials, TEXT("eyeEdge"));
	PartSlots[static_cast<int32>(EFacePart::Cartilage)] = FindSlot(Materials, TEXT("cartilage"));

	bool bModified = false;
	for (int32 Lod = 0; Lod < FaceMesh->GetLODNum() && Model->LODModels.IsValidIndex(Lod); ++Lod)
	{
		FSkeletalMeshLODInfo* Info = FaceMesh->GetLODInfo(Lod);
		if (!Info)
		{
			continue;
		}
		const TArray<FSkelMeshSection>& Sections = Model->LODModels[Lod].Sections;
		TArray<int32> Map = Info->LODMaterialMap;
		while (Map.Num() < Sections.Num())
		{
			Map.Add(INDEX_NONE);
		}
		TArray<TArray<FString>> SectionBones;
		TSet<int32> OwnParts;
		for (const FSkelMeshSection& Section : Sections)
		{
			TArray<FString>& Bones = SectionBones.AddDefaulted_GetRef();
			for (const FBoneIndexType Bone : Section.BoneMap)
			{
				Bones.Add(RefSkeleton.GetBoneName(Bone).ToString());
			}
			if (Section.MaterialIndex != static_cast<int32>(EFacePart::Head))
			{
				OwnParts.Add(Section.MaterialIndex);
			}
		}
		TArray<FString> Changes;
		TArray<FString> Problems;
		FString Kept;
		// Only a LOD with every part (LOD 0) numbers its sections in the full part order; the lower LODs drop
		// parts and number what is left, and the assembly maps those right: there only the eyes are checked.
		const bool bEveryPart = OwnParts.Num() == static_cast<int32>(EFacePart::Count) - 1;
		for (int32 SectionIndex = 0; SectionIndex < Sections.Num(); ++SectionIndex)
		{
			const FSkelMeshSection& Section = Sections[SectionIndex];
			const TArray<FString>& Bones = SectionBones[SectionIndex];
			const int32 Current = Map[SectionIndex] != INDEX_NONE ? Map[SectionIndex] : Section.MaterialIndex;
			if (!bEveryPart)
			{
				Kept += (Kept.IsEmpty() ? TEXT("") : TEXT(", ")) + SlotName(Materials, Current);
				for (const EFacePart Eye : {EFacePart::EyeLeft, EFacePart::EyeRight})
				{
					const bool bFollowsEye = Bones.Num() <= 4 && BonesFit(Eye, Bones);
					if (bFollowsEye && Current != PartSlots[static_cast<int32>(Eye)])
					{
						Problems.Add(FString::Printf(TEXT("section %d follows the %s bones but uses %s"), SectionIndex, PartName(Eye),
							*SlotName(Materials, Current)));
					}
				}
				continue;
			}
			if (Section.MaterialIndex >= static_cast<int32>(EFacePart::Count))
			{
				Problems.Add(FString::Printf(TEXT("section %d has own index %d"), SectionIndex, Section.MaterialIndex));
				continue;
			}
			const EFacePart Part = static_cast<EFacePart>(Section.MaterialIndex);
			if (Part == EFacePart::Head)
			{
				continue;
			}
			if (!BonesFit(Part, Bones))
			{
				Problems.Add(FString::Printf(TEXT("section %d (%s by order) follows %s"), SectionIndex, PartName(Part),
					Bones.Num() ? *Bones[0] : TEXT("no bones")));
				continue;
			}
			const int32 Slot = PartSlots[static_cast<int32>(Part)];
			if (Slot == INDEX_NONE)
			{
				Problems.Add(FString::Printf(TEXT("section %d (%s) has no slot"), SectionIndex, PartName(Part)));
				continue;
			}
			if (Current != Slot)
			{
				Changes.Add(FString::Printf(TEXT("%s %s -> %s"), PartName(Part), *SlotName(Materials, Current), *SlotName(Materials, Slot)));
				Map[SectionIndex] = Slot;
			}
		}
		FString Line = FString::Printf(TEXT("LOD %d, %d sections: "), Lod, Sections.Num());
		if (!bEveryPart)
		{
			Line += TEXT("kept (") + Kept + TEXT(")");
		}
		else
		{
			Line += Changes.Num() ? FString::Join(Changes, TEXT(", ")) : FString(TEXT("already right"));
		}
		if (Problems.Num())
		{
			Line += TEXT("; left alone: ") + FString::Join(Problems, TEXT(", "));
		}
		Report.Add(Line);
		if (bApply && Changes.Num() && !Problems.Num())
		{
			if (!bModified)
			{
				FaceMesh->Modify();
				bModified = true;
			}
			Info->LODMaterialMap = Map;
		}
	}
	if (bModified)
	{
		FaceMesh->MarkPackageDirty();
	}
#else
	Report.Add(TEXT("editor only"));
#endif
	return Report;
}
