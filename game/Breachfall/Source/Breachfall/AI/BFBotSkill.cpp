#include "AI/BFBotSkill.h"

FBFBotSkill FBFBotSkill::Of(float Skill)
{
	const float S = FMath::Clamp(Skill, 0.f, 1.f);
	FBFBotSkill Out;
	Out.NoticeSeconds = FMath::Lerp(0.5f, 0.2f, S);
	Out.ReactionSeconds = FMath::Lerp(0.6f, 0.3f, S);
	Out.DroneSeconds = FMath::Lerp(3.1f, 1.4f, S);
	Out.FirstError = FMath::Lerp(4.2f, 2.f, S);
	Out.LastError = FMath::Lerp(1.6f, 0.5f, S);
	Out.SettleSeconds = FMath::Lerp(1.4f, 0.6f, S);
	Out.FooledSeconds = FMath::Lerp(0.22f, 0.16f, S);
	Out.TurnSpeed = FMath::Lerp(200.f, 430.f, S);
	Out.PauseSeconds = FMath::Lerp(0.9f, 0.4f, S);
	Out.BulletDamage = FMath::Lerp(17.f, 27.f, S);
	Out.HeadDamage = FMath::Lerp(40.f, 85.f, S);
	Out.MostShooters = S < 0.3f ? 1 : S < 0.6f ? 2 : S < 0.9f ? 3 : 5;
	Out.Footwork = FMath::Lerp(0.3f, 0.95f, S);
	Out.NoiseError = FMath::Lerp(320.f, 80.f, S);
	return Out;
}

float FBFBotSkill::NoticeFactor(float OffCentre, float Distance, float Speed, bool bLow, bool bAlert)
{
	float Factor = FMath::Lerp(1.f, 2.4f, FMath::Square(FMath::Clamp(OffCentre, 0.f, 1.f)));
	Factor *= FMath::GetMappedRangeValueClamped(FVector2D(300.f, 2500.f), FVector2D(0.6f, 2.1f), Distance);
	Factor *= Speed > 380.f ? 0.7f : Speed < 40.f ? 1.25f : 1.f;
	Factor *= bLow ? 1.35f : 1.f;
	return Factor * (bAlert ? 0.5f : 1.f);
}
