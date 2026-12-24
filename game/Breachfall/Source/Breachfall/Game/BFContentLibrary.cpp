#include "Game/BFContentLibrary.h"

#include "Audio/BFSoundLibrary.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsSettings.h"

bool UBFContentLibrary::SetSurfaceTypeByName(UPhysicalMaterial* Material, FName Surface)
{
	if (!Material)
	{
		return false;
	}
	for (const FPhysicalSurfaceName& Entry : UPhysicsSettings::Get()->PhysicalSurfaces)
	{
		if (Entry.Name == Surface)
		{
			Material->SurfaceType = Entry.Type;
			Material->MarkPackageDirty();
			return true;
		}
	}
	return false;
}

FName UBFContentLibrary::GetSurfaceName(const UPhysicalMaterial* Material)
{
	return UBFSoundLibrary::SurfaceNameOf(Material);
}
