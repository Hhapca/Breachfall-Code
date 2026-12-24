#include "UI/BFHUD.h"

#include "Camera/PlayerCameraManager.h"
#include "Characters/BFFirstPersonView.h"
#include "Comms/BFWatchTool.h"
#include "Engine/Canvas.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFWeaponComponent.h"

void ABFHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner)
	{
		return;
	}
	const ABFCharacter* Operator = Cast<ABFCharacter>(PlayerOwner->GetPawn());
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(PlayerOwner); Player && IsValid(Player->GetWatchTool()->GetWatched()))
	{
		Operator = Player->GetWatchTool()->GetWatched(); // the crosshair of the comrade whose eyes these are
	}
	if (!Operator || Operator->IsDown() || PlayerOwner->GetViewTarget() != Operator)
	{
		return; // nothing over cinematic cameras (screenshots), drones, or when the operator is out
	}
	if (const ABFPlayerController* PC = Cast<ABFPlayerController>(PlayerOwner); PC && PC->IsPauseMenuOpen())
	{
		return;
	}

	const float Scale = FMath::Max(Canvas->ClipY / 1080.f, 0.5f);
	DrawCrosshair(Operator, Scale);
	DrawHitMarker(Operator, Scale);
	DrawWoundSide(Operator, Scale);
}

void ABFHUD::DrawOutlinedRect(const FLinearColor& Color, float X, float Y, float W, float H, float Outline)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f * Color.A), X - Outline, Y - Outline, W + 2.f * Outline, H + 2.f * Outline);
	DrawRect(Color, X, Y, W, H);
}

void ABFHUD::DrawCrosshair(const ABFCharacter* Operator, float Scale)
{
	const UBFWeaponComponent* Weapon = Operator->Weapon;
	float Alpha = 0.9f;
	float Target = 6.f;
	if (Weapon->IsArmed())
	{
		// from the cone of the bullets to pixels
		const float View = PlayerOwner->PlayerCameraManager ? PlayerOwner->PlayerCameraManager->GetFOVAngle() : 82.f;
		Target = 2.f + 0.5f * Canvas->ClipX / Scale * FMath::Tan(FMath::DegreesToRadians(Weapon->GetSpread())) / FMath::Tan(FMath::DegreesToRadians(0.5f * View));
		Alpha *= 1.f - FMath::SmoothStep(0.f, 0.5f, Operator->FirstPerson->GetAimAlpha());
		Alpha *= Weapon->IsReloading() ? 0.4f : 1.f;
	}
	Spread = FMath::FInterpTo(Spread, FMath::Min(Target, 90.f), RenderDelta, 14.f);
	if (Alpha <= 0.01f)
	{
		return;
	}

	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float Thick = FMath::Max(1.f, FMath::RoundToFloat(2.f * Scale));
	const float Outline = FMath::Max(1.f, FMath::RoundToFloat(Scale));
	const FLinearColor Color(1.f, 1.f, 1.f, Alpha);

	DrawOutlinedRect(Color, CX - Thick * 0.5f, CY - Thick * 0.5f, Thick, Thick, Outline);
	if (Operator->IsAiming() && !Weapon->IsArmed())
	{
		return;
	}
	const float Len = 7.f * Scale;
	const float Gap = Spread * Scale;
	DrawOutlinedRect(Color, CX - Gap - Len, CY - Thick * 0.5f, Len, Thick, Outline);
	DrawOutlinedRect(Color, CX + Gap, CY - Thick * 0.5f, Len, Thick, Outline);
	DrawOutlinedRect(Color, CX - Thick * 0.5f, CY - Gap - Len, Thick, Len, Outline);
	DrawOutlinedRect(Color, CX - Thick * 0.5f, CY + Gap, Thick, Len, Outline);
}

void ABFHUD::DrawWoundSide(const ABFCharacter* Operator, float Scale)
{
	const float Alpha = 1.f - Operator->GetWoundAge() / 1.4f;
	const FVector From = -Operator->GetLastHitDirection();
	if (Alpha <= 0.f || !Operator->IsLocalPlayer() || From.IsNearlyZero() || !PlayerOwner->PlayerCameraManager)
	{
		return;
	}
	const float Side = FMath::DegreesToRadians(FRotator::NormalizeAxis(From.Rotation().Yaw - PlayerOwner->PlayerCameraManager->GetCameraRotation().Yaw));
	const FLinearColor Color(1.f, 0.2f, 0.13f, FMath::Min(1.f, Alpha * 1.4f) * 0.9f);
	const float Radius = 118.f * Scale;
	constexpr int32 Pieces = 8;
	constexpr float Half = 0.38f;
	const auto At = [&](int32 Index)
	{
		const float Angle = Side + FMath::Lerp(-Half, Half, static_cast<float>(Index) / Pieces);
		return FVector2f(Canvas->ClipX * 0.5f + FMath::Sin(Angle) * Radius, Canvas->ClipY * 0.5f - FMath::Cos(Angle) * Radius);
	};
	for (int32 Index = 0; Index < Pieces; ++Index)
	{
		const FVector2f A = At(Index);
		const FVector2f B = At(Index + 1);
		DrawLine(A.X, A.Y, B.X, B.Y, Color, 4.f * Scale);
	}
}

void ABFHUD::DrawHitMarker(const ABFCharacter* Operator, float Scale)
{
	const float Alpha = Operator->GetHitMarkerAlpha();
	if (Alpha <= 0.f)
	{
		return;
	}
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const bool bLast = Operator->WasLastHit();
	const float Inner = 9.f * Scale;
	const float Outer = (bLast ? 22.f : 17.f) * Scale;
	const FLinearColor Color = bLast ? FLinearColor(1.f, 0.2f, 0.13f, FMath::Min(1.f, Alpha * 1.6f)) : FLinearColor(1.f, 1.f, 1.f, Alpha);
	const float Diagonal = UE_INV_SQRT_2;
	for (const FVector2f Dir : { FVector2f(1.f, 1.f), FVector2f(1.f, -1.f), FVector2f(-1.f, 1.f), FVector2f(-1.f, -1.f) })
	{
		const FVector2f D = Dir * Diagonal;
		DrawLine(CX + D.X * Inner, CY + D.Y * Inner, CX + D.X * Outer, CY + D.Y * Outer, Color, (bLast ? 3.f : 2.f) * Scale);
	}
}
