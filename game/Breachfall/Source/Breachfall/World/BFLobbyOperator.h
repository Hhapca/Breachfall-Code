#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFLobbyOperator.generated.h"

class UAnimationAsset;
class UChildActorComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * A squad member waiting in the lobby: a skinned body playing an idle loop (each one with its own speed
 * and starting point, so the line-up never moves in sync) plus the call sign, role and level the menu
 * shows above the head. SquadSlot 0 is the player's own operator.
 * With CharacterClass set (an assembled MetaHuman Blueprint) the character is spawned as a child actor
 * and plays IdleAnimation on its "Body" mesh and FaceAnimation on its "Face" mesh, in step; the
 * placeholder Body then stays empty.
 */
UCLASS()
class BREACHFALL_API ABFLobbyOperator : public AActor
{
	GENERATED_BODY()

public:
	ABFLobbyOperator();

	/** World point the menu's name plate hangs from: above the head bone (or above the actor without a body). */
	FVector GetNameplateLocation() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lobby")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** Holds the CharacterClass actor (empty without one). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lobby")
	TObjectPtr<UChildActorComponent> Character;

	/** Assembled character Blueprint (MetaHuman) that replaces the placeholder Body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TSubclassOf<AActor> CharacterClass;

	/** Facial idle for the character's Face mesh; it must match IdleAnimation in length to stay in step. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TObjectPtr<UAnimationAsset> FaceAnimation;

	/** One of the character's skeletal meshes by component name ("Body", "Face"), or null. */
	USkeletalMeshComponent* FindCharacterMesh(FName ComponentName) const;

	/** The operator's own uniform (skinned to the character's skeleton, tools/unreal/import_uniforms.py): worn
	 *  in place of the outfit the character was assembled with, following the pose of its "Body" mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TArray<TObjectPtr<USkeletalMesh>> UniformMeshes;

	/** The character's body without the skin the uniform covers (it would show through the cloth as the body
	 *  moves); replaces the "Body" mesh while the uniform is worn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TObjectPtr<USkeletalMesh> BodyUnderUniform;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	FText Callsign;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	FText SquadRole;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby", meta = (ClampMin = "1"))
	int32 Level = 1;

	/** Order in the squad; 0 is the player's own operator (highlighted in the menu). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby", meta = (ClampMin = "0"))
	int32 SquadSlot = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TObjectPtr<UAnimationAsset> IdleAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby", meta = (ClampMin = "0.1"))
	float IdlePlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby", meta = (ClampMin = "0"))
	float IdleStartTime = 0.f;

	/** Gap between the top of the head and the bottom of the name plate, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	float NameplateHeight = 30.f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	/** Starts the body and face idles on the spawned character (a tick after BeginPlay, once its own setup ran). */
	void StartCharacterIdle();

	/** Puts UniformMeshes on the character (hiding the outfit it was assembled with) and BodyUnderUniform
	 *  in place of its body. */
	void WearUniform();

	/** The uniform pieces WearUniform made. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> UniformPieces;

	/** Screenshot runs only (-BFCaptureDir=): logs what the character's body and face really play, the face's
	 *  expression curves before and after the face rig, and how far eyelids and lips sit from their rest pose. */
	void LogCharacterState() const;
};
