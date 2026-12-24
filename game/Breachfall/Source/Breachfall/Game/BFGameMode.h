#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/GameModeBase.h"
#include "BFGameMode.generated.h"

class ABFBomb;
class ABFBotController;
class ABFCharacter;
class ABFDefuser;
class ABFHostage;
class ABFPlayerState;
struct FCollisionShape;

/**
 * The match. Two teams of operators (FBFRules::TeamSize, up to five): team 0 is the player's, filled up with bots, team 1
 * is all bots; when a team has more members than its side has operators, the others play recruits. The player's first
 * side arrives as an option of the map ("?Side=Attack", "?Side=Defense", "?Side=Random"), the rules too ("?Mode=Ranked",
 * "?Mode=Custom?Goal=Area?Team=3", see FBFRules), and whether the round starts with the choices ("?Pick=1", from the menu).
 *
 * Every round:
 *   0. Choice (with ?Pick=1): operator; the defenders choose the site (two bombs in two rooms side by side), the
 *      attackers the way in and who carries the defuser.
 *   1. Droning, exactly one minute: the defenders are in the house, put up reinforcements; the attackers are not there
 *      yet, only the first drone of each of them, launched where they will come in.
 *   2. Action, three minutes: the attackers arrive with the second drone in their hands.
 *   3. Planted: the defuser is on a bomb and works for 45 seconds; the defenders can switch it off.
 *   The round goes to the attack when the defenders are all out or the defuser finishes its work; to the defence when
 *   the attackers are all out before planting, when the time is over without the defuser on a bomb, or when the
 *   defenders switch it off.
 *
 * Quick match: one round. Ranked and unranked: the first team to four wins with two of lead, or to five (at most nine
 * rounds); the teams change side after three rounds and, in overtime, every round. Training: rounds without an end on the
 * same side. Deathmatch: one long round without objective, whoever is taken out comes back after a few seconds, the
 * first team to the kills wins. Between rounds the house goes back as it was.
 *
 * Without a side the map is simply open: an operator alone, no clock, no bots (tools, pictures, tests).
 */
UCLASS()
class BREACHFALL_API ABFGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABFGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	/** More operators than starts: those after the first go beside the start, where there is room. */
	virtual void RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot) override;
	/** The engine remembers the start found when the player logs in, before they have a side: never use it. */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

	/** The side of the player's team in this round. */
	EBFSide GetPlayerSide() const;
	EBFMode GetMode() const { return Rules.Mode; }
	const FBFRules& GetRules() const { return Rules; }

	/** The operators of a side, in their order. */
	static TArray<FName> GetOperators(EBFSide Side);
	/** Where the attackers can come in: "STRADA", "VIALETTO", "GIARDINO". */
	static TArray<FText> GetEntries();

	/** An operator is out: the round may be over. Killer: who did it (null: nobody). */
	void NoteOperatorDown(ABFCharacter* Operator, AController* Killer, bool bHead);
	/** Writes in the log how a fight ended. */
	void NoteHowItWent(const ABFCharacter* Operator, const AController* By) const;
	/** An operator on the floor, still in the game: the team hears it. */
	void NoteOperatorDowned(ABFCharacter* Operator, AController* By);
	/** Back on their feet, helped by a comrade (or a medic from afar: By may be anybody). */
	void NoteOperatorRevived(ABFCharacter* Operator, ABFCharacter* By);

	/** Loads the map again with the same options. */
	void PlayAgain();

	/** Tools and tests: leaves this many seconds to the phase. */
	void SetTimeLeft(float Seconds);

	/** Tools and tests: the bots stand still and do not shoot. */
	bool bFreezeBots = false;

	// ---- the choices before the round (from the players and from the bots) ----
	void Choose(AController* Who, FName Callsign);
	void ChooseWeapon(AController* Who, int32 Weapon);
	void ChooseSite(AController* Who, int32 Site);
	void ChooseEntry(AController* Who, int32 Entry);
	void ChooseDefuserCarrier(AController* Who);
	void LockIn(AController* Who);
	/** The ban phase: the vote of the team of Who (None: no ban); bLock confirms it. */
	void ChooseBan(AController* Who, FName Callsign, bool bLock);

	// ---- the objective ----
	/** Server: the defuser has been put on a bomb by an attacker. */
	void NotePlanted(ABFBomb* Bomb, ABFCharacter* Planter);
	/** Server: a defender switched the defuser off. */
	void NoteDefuserStopped(ABFCharacter* Who);
	/** Server: takes one reinforcement from the defenders' stock (false: there are none left). */
	bool TakeReinforcement();
	/** Server: an attacker took the hostage along; the hostage was killed (whoever shot loses the round). */
	void NoteHostageTaken(ABFHostage* Taken, ABFCharacter* By);
	void NoteHostageKilled(ABFHostage* Killed, AController* Killer);
	/** Area: seconds of attackers alone in the room to take it. */
	static constexpr float AreaSeconds = 10.f;

	/** Ends the round now. Public for the tests. */
	void EndRound(EBFSide Winner, EBFRoundEnd Why);

	/** The members of a side in this round. */
	const TArray<TObjectPtr<AController>>& GetSideMembers(EBFSide Side) const { return Side == EBFSide::Attack ? Attackers : Defenders; }

private:
	void BeginRound();
	/** The house as it was at the start: doors, windows, cameras, walls; no operators, drones, defuser. */
	void ResetWorld();
	void FinishPicks();
	/** The choices of the round, or straight to the drones without them (tools, tests). */
	void StartPicking();
	/** The votes become the bans of the match; then the choices of the first round. */
	void FinishBans();
	void BeginDronePhase();
	void BeginAction();
	void CheckTheEnd();
	/** The attackers see a bomb, an attacker walks over the dropped defuser. */
	void UpdateObjective();
	void UpdateBotChoices(float DeltaSeconds);
	/** Shows a short message to the players of a side (None: everybody). */
	void Tell(EBFSide Side, const FText& Text, EBFNotice Tone) const;

	/** Side and operator of a player or a bot for the round. */
	void Enlist(AController* Who, EBFSide Side, int32 Number);
	/** Puts the operator into the world, at a start of their side. */
	void SendIn(AController* Who);
	/** Puts the first drone outside the house and opens it. */
	void LaunchFirstDrone(AController* Who, int32 Number);
	/** The n-th start of the map with a tag ("Attack", "Defense", "Drone") whose name has Part in it. */
	AActor* FindStart(FName Tag, int32 Number, const FString& Part = FString()) const;
	/** Where an attacker starts: the way in they chose, side by side with whoever chose it too. */
	AActor* FindEntryStart(FName Tag, AController* Who) const;
	/** The operators' bodies are big: loaded with the map, not when the attackers arrive. */
	void PreloadOperators();
	ABFPlayerState* StateOf(const AController* Who) const;
	bool IsLive(EBFPhase Phase) const { return Phase == EBFPhase::Droning || Phase == EBFPhase::Action || Phase == EBFPhase::Planted; }

	FBFRules Rules;
	/** The side of team 0 in the first round; None: no mission. */
	EBFSide FirstSide = EBFSide::None;
	/** The side was drawn ("?Side=Random"): the next match draws it again. */
	bool bRandomSide = false;
	/** Deathmatch at the end of the time with the kills even: the next kill wins. */
	bool bSuddenDeath = false;
	bool bPicking = false;
	bool bWithBots = true;
	/** The bots' map has been drawn, or tried. */
	bool bMapDrawn = false;
	/** The site of the rounds without choices (tools, tests): "?Site=2". */
	int32 FirstSite = 0;
	/** The way in of the first attacker this round, where the map has its own: the others take the next ones. */
	int32 EntryTurn = 0;
	float ObjectiveClock = 0.f;
	/** Deathmatch: who comes back into the fight, and when (server time). */
	TMap<TWeakObjectPtr<AController>, double> Returns;
	/** Deathmatch: whoever is due back gets a body again at a start of their side. */
	void UpdateReturns();
	/** Deathmatch: a kill for a team; the match may be over. */
	void CountKill(int32 Team);
	/** After a round: the enemies a little better or a little worse, by how it went for the player. */
	void FollowPlayer(bool bWon);
	int32 KillsNoted = 0;
	int32 DeathsNoted = 0;
	/** The operator a member of a team plays by default: the Number-th free one of the side, then the recruits. */
	FName DefaultOperator(EBFSide Side, int32 Team, int32 Number) const;
	/** Hostage: the civilian of the round, crouched where the bomb of the room would be. */
	void SpawnHostage();
	/** What the attackers must see to find the objective: its bombs, the hostage, the middle of the room. */
	TArray<FVector> GetObjectiveSights() const;
	/** Area: the operators of each side in the room, standing (0 attack, 1 defence). */
	void CountInArea(int32& OutAttackers, int32& OutDefenders) const;
	UPROPERTY(Transient) TObjectPtr<ABFHostage> Hostage;
	/** Area: the defence has been told that the room is being taken; the time is over with attackers in the room. */
	bool bAreaTold = false;
	bool bAreaOvertime = false;
	/** The bans have been voted: only before the first round. */
	bool bBansDone = false;
	/** When a team of bots votes its ban (seconds into the phase; below 0: a player votes for it). */
	float BanBotTime[2] = { -1.f, -1.f };
	/** A free place for a shape near Origin (lifted by Lift off the ground), in rings Step apart; Origin if there is none. */
	FVector FindRoom(const FVector& Origin, float Yaw, const FCollisionShape& Shape, float Lift, float Step, const TArray<FVector>& Taken = TArray<FVector>(), float Apart = 0.f) const;

	UPROPERTY()
	TArray<TObjectPtr<AController>> Team0;
	UPROPERTY()
	TArray<TObjectPtr<AController>> Team1;
	/** This round's sides, from the two teams. */
	UPROPERTY()
	TArray<TObjectPtr<AController>> Attackers;
	UPROPERTY()
	TArray<TObjectPtr<AController>> Defenders;
	UPROPERTY()
	TArray<TObjectPtr<UObject>> Preloaded;

	/** When each bot makes its choice, in seconds of the choice phase. */
	TMap<TWeakObjectPtr<AController>, float> BotChoiceTime;
};
