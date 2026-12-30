// Reiv pet movement and settings preview.
#include "pet.h"

#include <base/time.h>
#include <engine/client.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/animstate.h>
#include <game/client/gameclient.h>
#include <game/client/reiv_style.h>
#include <game/localization.h>
#include <game/collision.h>

#include <cmath>
#include <limits>

namespace
{
constexpr float PET_ACTION_CROSSFADE = 0.25f;

float PetActionSeconds(int Action)
{
	return Action == CPet::ACTION_DANCE ? 10.0f : Action == CPet::ACTION_CHEER ? 2.7f : 1.8f;
}

float PetActionBlend(float Seconds)
{
	const float T = std::clamp(Seconds / PET_ACTION_CROSSFADE, 0.0f, 1.0f);
	return T * T * (3.0f - 2.0f * T);
}
}

const char *CPet::ActionName(int Action)
{
	switch(Action)
	{
	case ACTION_DANCE: return Localize("Moonwalk");
	case ACTION_SPIN: return Localize("Pirouette");
	case ACTION_SPARKLES: return Localize("Sparkles");
	case ACTION_HEARTS: return Localize("Hearts");
	case ACTION_CHEER: return Localize("Magic bow");
	case ACTION_CONSTELLATION: return Localize("Constellation");
	default: return "";
	}
}

const char *CPet::ActionIcon(int Action)
{
	static constexpr const char *apIcons[] = {"♪", "↻", "✦", "♥", "✶", "✧"};
	return apIcons[Action];
}

bool CPet::CanPlayAction() const
{
	const int Id = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	return Client()->State() == IClient::STATE_ONLINE && g_Config.m_ClReivPetShow &&
		!(g_Config.m_ClReivFocus && g_Config.m_ClReivFocusPet) &&
		Id >= 0 && GameClient()->m_Snap.m_aCharacters[Id].m_Active &&
		GameClient()->m_aClients[Id].m_Team != TEAM_SPECTATORS;
}

int CPet::ActionRequiredLevel(int Action)
{
	static constexpr int aRequiredLevels[NUM_ACTIONS] = {1, 1, 2, 3, 1, 4};
	return aRequiredLevels[Action];
}

bool CPet::ActionUnlocked(int Action) const
{
	if(Action < 0 || Action >= NUM_ACTIONS)
		return false;
	const int Level = GameClient()->m_LocalProfile.Sync().PetProfile().m_Level;
	return std::max(1, Level) >= ActionRequiredLevel(Action);
}

void CPet::PlayAction(int Action)
{
	const auto Now = time_get();
	if(!ActionUnlocked(Action) || !CanPlayAction() ||
		(m_ActionAt && Now - m_ActionAt < time_freq() / 3))
		return;
	m_PreviousAction = m_Action;
	m_PreviousActionAt = m_ActionAt;
	m_Action = Action;
	m_ActionAt = Now;
	GameClient()->m_LocalProfile.Sync().SetPetAction(Action, Client()->GameTick(g_Config.m_ClDummy));
}

static vec2 PetOffset(float Scale, float Side, float Distance)
{
	return vec2(Side * (Distance + 32.0f * Scale), -100.0f - 32.0f * Scale - (Distance - 64.0f) * 0.60f);
}

static vec2 AdvancePet(vec2 From, vec2 To, float Delta, float Speed = 260.0f)
{
	const vec2 Step = To - From;
	const float Distance = length(Step);
	return Distance > Speed * Delta && Distance > 0.0f ? From + Step * (Speed * Delta / Distance) : To;
}

static bool PetFree(const CCollision *pCollision, vec2 Position)
{
	constexpr float Clearance = 8.0f;
	return !pCollision->CheckPoint(Position) &&
		!pCollision->CheckPoint(Position + vec2(Clearance, 0)) && !pCollision->CheckPoint(Position - vec2(Clearance, 0)) &&
		!pCollision->CheckPoint(Position + vec2(0, Clearance)) && !pCollision->CheckPoint(Position - vec2(0, Clearance));
}

static bool PetPathFree(const CCollision *pCollision, vec2 From, vec2 To, float Clearance = 8.0f)
{
	const vec2 Offsets[] = {vec2(0, 0), vec2(Clearance, 0), vec2(-Clearance, 0), vec2(0, Clearance), vec2(0, -Clearance)};
	for(const vec2 Offset : Offsets)
		if(pCollision->IntersectLine(From + Offset, To + Offset, nullptr, nullptr))
			return false;
	return PetFree(pCollision, To);
}

static bool PetAnchorFree(const CCollision *pCollision, vec2 Owner, vec2 Anchor)
{
	return PetFree(pCollision, Anchor) && !pCollision->IntersectLine(Owner, Anchor, nullptr, nullptr);
}

static vec2 PetOwnerTarget(const CCollision *pCollision, vec2 Owner, float Radius, vec2 PetPosition, float Scale)
{
	const float MinRadius = std::max(24.0f, 20.0f + 15.0f * Scale);
	// All sixteen slots on a ring participate. Move inward only if the current ring is blocked.
	const float aScales[] = {1.0f, 0.82f, 0.62f, 0.43f, 0.25f, 0.0f};
	for(float Fraction : aScales)
	{
		const float Distance = std::max(MinRadius, Radius * Fraction);
		vec2 Best = Owner;
		float BestScore = std::numeric_limits<float>::infinity();
		for(int Step = 0; Step < 16; ++Step)
		{
			const vec2 Candidate = Owner + direction(-pi * 0.5f + Step * (2.0f * pi / 16.0f)) * Distance;
			if(PetAnchorFree(pCollision, Owner, Candidate))
			{
				const float Score = dot(Candidate - PetPosition, Candidate - PetPosition);
				if(Score < BestScore)
				{
					Best = Candidate;
					BestScore = Score;
				}
			}
		}
		if(BestScore < std::numeric_limits<float>::infinity())
			return Best;
	}
	return Owner;
}

static float PetFollowSpeed(vec2 Pet, vec2 Goal, vec2 Owner, float Radius, bool Routing)
{
	const float AnchorError = distance(Pet, Goal);
	const float Separation = std::max(0.0f, distance(Pet, Owner) - Radius);
	const float CatchUp = std::max(AnchorError, Separation);
	const float Far = std::clamp((CatchUp - 240.0f) / 480.0f, 0.0f, 1.0f);
	const float TopSpeed = mix(850.0f, 1850.0f, Far * Far * (3.0f - 2.0f * Far));
	return std::clamp((CatchUp - 9.0f) * 3.4f, Routing ? 125.0f : 0.0f, TopSpeed);
}

static vec2 PetStopAtCollision(const CCollision *pCollision, vec2 From, vec2 Desired)
{
	if(PetPathFree(pCollision, From, Desired))
		return Desired;
	float Low = 0.0f, High = 1.0f;
	for(int Iteration = 0; Iteration < 10; ++Iteration)
	{
		const float Mid = (Low + High) * 0.5f;
		if(PetPathFree(pCollision, From, mix(From, Desired, Mid)))
			Low = Mid;
		else
			High = Mid;
	}
	return mix(From, Desired, Low);
}

static vec2 PetRouteStep(const CCollision *pCollision, vec2 Position, vec2 Goal, vec2 Owner, float FollowRadius,
	std::array<vec2, 64> &aRoute, int &RouteLength, int &RouteIndex, int64_t &RouteNextRebuild, int &SearchLevel,
	bool AllowSearch, bool *pDidSearch = nullptr)
{
	if(pDidSearch)
		*pDidSearch = false;
	const float GoalDistance = distance(Position, Goal);
	const bool HasRoute = RouteIndex < RouteLength;
	const vec2 Direct = AdvancePet(Position, Goal, 1.0f, 288.0f);
	if((!HasRoute || GoalDistance <= 288.0f) && PetPathFree(pCollision, Position, Direct, HasRoute ? 13.0f : 8.0f))
	{
		RouteLength = RouteIndex = 0;
		SearchLevel = 0;
		return Direct;
	}
	constexpr int CellSize = 32;
	constexpr int MaxWidth = 145;
	constexpr int MaxNodes = MaxWidth * MaxWidth;
	const int aMaxSpan[] = {40, 56, 80};
	const int aMargin[] = {18, 26, 32};
	const int MaxSpan = aMaxSpan[SearchLevel];
	const int Margin = aMargin[SearchLevel];
	const auto Cell = [=](float Position) { return static_cast<int>(std::floor(Position / CellSize)); };
	const int StartX = Cell(Position.x), StartY = Cell(Position.y);
	int GoalX = Cell(Goal.x), GoalY = Cell(Goal.y);
	int Dx = GoalX - StartX, Dy = GoalY - StartY;
	const float Span = std::max(std::abs(Dx), std::abs(Dy));
	if(Span > MaxSpan)
	{
		const float Scale = MaxSpan / Span;
		GoalX = StartX + static_cast<int>(std::round(Dx * Scale));
		GoalY = StartY + static_cast<int>(std::round(Dy * Scale));
	}
	const int64_t Now = time_get();
	const bool BlockedCurrentRoute = RouteIndex < RouteLength && !PetPathFree(pCollision, Position, aRoute[RouteIndex]);
	if(AllowSearch && Now >= RouteNextRebuild &&
		(BlockedCurrentRoute || RouteIndex >= RouteLength))
	{
		if(pDidSearch)
			*pDidSearch = true;
		const int MinX = std::min(StartX, GoalX) - Margin, MinY = std::min(StartY, GoalY) - Margin;
		const int Width = std::max(StartX, GoalX) - MinX + Margin + 1;
		const int Height = std::max(StartY, GoalY) - MinY + Margin + 1;
		std::array<int, MaxNodes> aParent{};
		std::array<int, MaxNodes> aQueue{};
		std::array<uint8_t, MaxNodes> aTileState{};
		std::fill_n(aParent.begin(), Width * Height, -2);
		const auto Index = [&](int X, int Y) { return (Y - MinY) * Width + (X - MinX); };
		const auto Center = [&](int X, int Y) { return vec2((X + 0.5f) * CellSize, (Y + 0.5f) * CellSize); };
		const auto Open = [&](int X, int Y) {
			uint8_t &State = aTileState[Index(X, Y)];
			if(!State)
				State = pCollision->CheckPoint(Center(X, Y)) ? 2 : 1;
			return State == 1;
		};
		const int Start = Index(StartX, StartY);
		const vec2 StartCenter = Center(StartX, StartY);
		const bool Recenter = distance(Position, StartCenter) > 3.0f && PetPathFree(pCollision, Position, StartCenter);
		int Head = 0, Tail = 0;
		if(Start >= 0 && Start < MaxNodes && StartX >= MinX && StartX < MinX + Width && StartY >= MinY && StartY < MinY + Height)
		{
			aParent[Start] = -1;
			aQueue[Tail++] = Start;
		}
		const int aDx[] = {0, 1, 0, -1, 1, 1, -1, -1};
		const int aDy[] = {-1, 0, 1, 0, -1, 1, 1, -1};
		while(Head < Tail)
		{
			const int At = aQueue[Head++];
			const int X = MinX + At % Width, Y = MinY + At / Width;
			if(X == GoalX && Y == GoalY)
				break;
			for(size_t Direction = 0; Direction < std::size(aDx); ++Direction)
			{
				const int NextX = X + aDx[Direction], NextY = Y + aDy[Direction];
				if(NextX < MinX || NextX >= MinX + Width || NextY < MinY || NextY >= MinY + Height)
					continue;
				const int Next = Index(NextX, NextY);
				if(aParent[Next] != -2 || !Open(NextX, NextY))
					continue;
				if(At == Start && !Recenter ? !PetPathFree(pCollision, Position, Center(NextX, NextY)) :
					(Direction >= 4 && (!Open(NextX, Y) || !Open(X, NextY))))
					continue;
				aParent[Next] = At;
				aQueue[Tail++] = Next;
			}
		}
		int End = -1;
		const auto ScorePoint = [&](vec2 Point) {
			const float OwnerDistance = distance(Point, Owner);
			return distance(Point, Goal) + std::max(0.0f, FollowRadius - OwnerDistance) * 1.5f;
		};
		float BestScore = ScorePoint(Position) - 24.0f;
		const int GoalIndex = Index(GoalX, GoalY);
		const bool ReachedGoal = aParent[GoalIndex] != -2;
		if(ReachedGoal)
			End = GoalIndex;
		for(int QueueIndex = 1; !ReachedGoal && QueueIndex < Tail; ++QueueIndex)
		{
			const int At = aQueue[QueueIndex];
			const int X = MinX + At % Width, Y = MinY + At / Width;
			const vec2 Point((X + 0.5f) * CellSize, (Y + 0.5f) * CellSize);
			const float Score = ScorePoint(Point);
			if(Score < BestScore)
			{
				BestScore = Score;
				End = At;
			}
		}
		// Keep a valid corridor until consumed; moving owners can shift the final
		// goal every frame, but rebuilding for that noise makes the pet oscillate.
		const bool KeepRoute = !BlockedCurrentRoute && RouteIndex < RouteLength;
		if(!KeepRoute)
			RouteLength = RouteIndex = 0;
		if(End >= 0 && !KeepRoute)
		{
			std::array<int, MaxNodes> aReverse{};
			int Count = 0;
			for(int At = End; At != Start && At >= 0 && Count < static_cast<int>(aReverse.size()); At = aParent[At])
				aReverse[Count++] = At;
			if(Recenter && Count > 0)
				aRoute[RouteLength++] = StartCenter;
			while(Count > 0 && RouteLength < static_cast<int>(aRoute.size()))
			{
				const int At = aReverse[--Count];
				aRoute[RouteLength++] = Center(MinX + At % Width, MinY + At / Width);
			}
		}
		SearchLevel = ReachedGoal ? 0 : std::min(SearchLevel + 1, 2);
		RouteNextRebuild = Now + (End >= 0 ? time_freq() / 8 : time_freq() / 3);
	}
	while(RouteIndex + 1 < RouteLength && distance(Position, aRoute[RouteIndex]) < 5.0f &&
		PetPathFree(pCollision, Position, aRoute[RouteIndex + 1]))
		++RouteIndex;
	if(RouteIndex < RouteLength && distance(Position, aRoute[RouteIndex]) < 1.0f)
		++RouteIndex;
	for(int Index = std::min(RouteLength - 1, RouteIndex + 5); Index > RouteIndex; --Index)
		if(PetPathFree(pCollision, Position, aRoute[Index], 15.0f))
		{
			RouteIndex = Index;
			break;
		}
	if(RouteIndex < RouteLength)
	{
		return aRoute[RouteIndex];
	}
	return Position;
}

vec2 CPet::MoveTowards(vec2 Goal)
{
	bool DidSearch = false;
	const vec2 Result = PetRouteStep(Collision(), m_Position, Goal, m_LastOwnerPosition,
		length(Offset(std::clamp(g_Config.m_ClReivPetSize, 10, 200) / 100.0f, m_Side)),
		m_aRoute, m_RouteLength, m_RouteIndex, m_RouteNextRebuild, m_RouteSearchLevel,
		true, &DidSearch);
	m_RouteSearchUsedThisRender |= DidSearch;

	return Result;
}

vec2 CPet::Offset(float Scale, float Side)
{
	return PetOffset(Scale, Side, g_Config.m_ClReivPetDistance);
}

vec2 CPet::Hover(double Seconds)
{
	return vec2(0.0f, 8.0f * std::sin(Seconds * 0.5));
}

vec2 CPet::LookAt(vec2 RelativeCursor)
{
	const float Distance = length(RelativeCursor);
	return RelativeCursor / std::max(1.0f, Distance);
}

void CPet::NotifyOwnerActivity()
{
	m_IdleSince = time_get();
}

void CPet::Celebrate()
{
	m_CelebratedAt = time_get();
	if(Client()->State() == IClient::STATE_ONLINE && g_Config.m_ClReivPetShow)
		GameClient()->m_LocalProfile.Sync().SetPetFinishTick(Client()->GameTick(g_Config.m_ClDummy));
}

void CPet::Startle(vec2 Position)
{
	if(m_Alpha > 0.0f && distance(m_Position, Position) < 150.0f)
		m_StartledAt = time_get();
	if(m_NextRemoteRefresh)
		for(auto &Other : m_aRemotePets)
			if(Other.m_HavePosition && distance(Other.m_Position, Position) < 150.0f)
				Other.m_StartleTick = Client()->GameTick(g_Config.m_ClDummy);
}

void CPet::OnRender()
{
	const int State = Client()->State();
	m_RouteSearchUsedThisRender = false;
	RenderOtherPets();
	const int CurrentId = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	const bool SpectatingWithoutTee = GameClient()->m_Snap.m_SpecInfo.m_Active &&
		(CurrentId < 0 || GameClient()->m_aClients[CurrentId].m_Team == TEAM_SPECTATORS ||
			!GameClient()->m_Snap.m_aCharacters[CurrentId].m_Active);
	if((State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK) ||
		SpectatingWithoutTee || !g_Config.m_ClReivPetShow ||
		(g_Config.m_ClReivFocus && g_Config.m_ClReivFocusPet))
	{
		ResetLocal();
		return;
	}

	const int PlayerId = CurrentId >= 0 ? CurrentId : m_PlayerId;
	if(PlayerId < 0)
	{
		ResetLocal();
		return;
	}

	const auto &Player = GameClient()->m_aClients[PlayerId];
	const float Delta = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f);
	const float Scale = std::clamp(g_Config.m_ClReivPetSize, 10, 200) / 100.0f;
	const bool Visible = CurrentId >= 0 && GameClient()->m_Snap.m_aCharacters[PlayerId].m_Active && Player.m_Team != TEAM_SPECTATORS;

	const int Dummy = g_Config.m_ClDummy;
	const double Seconds = (Client()->GameTick(Dummy) + Client()->IntraGameTick(Dummy)) / Client()->GameTickSpeed();
	const int64_t Now = time_get();
	if(!m_IdleSince || distance(m_LastOwnerPosition, Player.m_RenderPos) > 3.0f || !Visible)
	{
		m_IdleSince = Now;
		m_LastOwnerPosition = Player.m_RenderPos;
	}
	if(Visible && Player.m_RenderCur.m_AttackTick != m_LastAttackTick)
	{
		if(m_HadCharacter && Player.m_RenderCur.m_Weapon == WEAPON_GUN)
			m_StartledAt = Now;
		m_LastAttackTick = Player.m_RenderCur.m_AttackTick;
		m_IdleSince = Now;
	}
	const bool Frozen = Visible && (Player.m_DeepFrozen || Player.m_LiveFrozen || Player.m_FreezeEnd > Client()->GameTick(Dummy));
	if(Frozen && !m_WasFrozen)
		m_StartledAt = Now;
	m_WasFrozen = Frozen;
	const bool Sleeping = Visible && Now - m_IdleSince > 20 * time_freq();
	const float Startle = m_StartledAt ? std::clamp((Now - m_StartledAt) / (0.4f * time_freq()), 0.0f, 1.0f) : 1.0f;
	const float Cheer = m_CelebratedAt ? std::clamp((Now - m_CelebratedAt) / (1.4f * time_freq()), 0.0f, 1.0f) : 1.0f;
	const float IdleTrick = std::max(0.0, std::sin(Seconds * 0.55 + PlayerId) - 0.91);
	vec2 HoverOffset = Hover(Seconds) * (Sleeping ? 0.25f : 1.0f);
	HoverOffset.y -= 17.0f * std::sin(pi * Startle) + 15.0f * std::abs(std::sin(3.0f * pi * Cheer)) * (1.0f - Cheer);
	HoverOffset.x += Frozen ? std::sin(Seconds * 27.0) * 2.2f : IdleTrick * 38.0f;
	if(Visible)
	{
		const bool Spawn = m_PlayerId != PlayerId;
		if(Spawn || !m_HadCharacter)
		{
			m_HaveAnchor = false;
			m_RouteLength = m_RouteIndex = m_RouteSearchLevel = 0;
			m_RouteNextRebuild = 0;
			m_OwnerPathEnd = m_OwnerPathFollowed = 0;
		}
		if(!Spawn && !m_HadCharacter)
		{
			m_FlyingToRespawn = true;
			m_RespawnProgress = 0.0f;
			m_RespawnDuration = std::clamp(0.5f + distance(m_Position, Player.m_RenderPos) / 140.0f, 0.65f, 4.0f);
		}
		const vec2 Owner = Player.m_RenderPos;
		constexpr int OwnerPathSize = std::tuple_size_v<decltype(m_aOwnerPath)>;
		const float OwnerStep = m_OwnerPathEnd > 0 ? distance(Owner, m_aOwnerPath[(m_OwnerPathEnd - 1) % OwnerPathSize]) : 0.0f;
		if(OwnerStep > 200.0f)
			m_OwnerPathEnd = m_OwnerPathFollowed = 0;
		if(!m_OwnerPathEnd || OwnerStep > 28.0f)
			m_aOwnerPath[m_OwnerPathEnd++ % OwnerPathSize] = Owner;
		const float Radius = length(Offset(Scale, m_Side));
		const vec2 CurrentAnchor = Owner + m_AnchorOffset;
		const bool HaveAnchor = !Spawn && m_HaveAnchor && PetAnchorFree(Collision(), Owner, CurrentAnchor);
		const bool RadiusChanged = std::abs(m_AnchorRadius - Radius) > 1.0f;
		if(Spawn || RadiusChanged || Now >= m_NextAnchorChange)
		{
			if(!HaveAnchor || RadiusChanged || m_RouteIndex >= m_RouteLength)
			{
				const vec2 Reference = Spawn ? Owner + vec2(0.0f, -Radius) : m_Position;
				const vec2 Alternative = PetOwnerTarget(Collision(), Owner, Radius, Reference, Scale);
				const float CandidateRadius = distance(Alternative, Owner);
				if(CandidateRadius > 1.0f &&
					(!HaveAnchor || RadiusChanged || CandidateRadius > length(m_AnchorOffset) + 12.0f ||
						distance(Reference, Alternative) + 18.0f < distance(Reference, CurrentAnchor)))
				{
					m_AnchorOffset = Alternative - Owner;
					m_HaveAnchor = true;
				}
			}
			m_AnchorRadius = Radius;
			m_NextAnchorChange = Now + time_freq() / 6;
		}
		const vec2 Anchor = Owner + m_AnchorOffset;
		if(m_HaveAnchor && PetAnchorFree(Collision(), Owner, Anchor))
			m_LastFreeAnchor = Anchor;
		else if(Spawn)
			m_LastFreeAnchor = m_HaveAnchor ? Anchor : Owner;
		const vec2 DesiredTarget = m_LastFreeAnchor;
		vec2 Target = Spawn ? DesiredTarget : MoveTowards(DesiredTarget);
		if(!Spawn && m_RouteSearchLevel > 0 && distance(Target, m_Position) < 0.1f && distance(m_Position, DesiredTarget) > 24.0f)
		{
			// In long passages the player has already flown a route around the
			// bend. When a local search cannot see past it, follow newer points
			// of that route instead of repeatedly taking the same dead end.
			int Checks = 0;
			for(int Index = m_OwnerPathEnd - 1; Index >= std::max(m_OwnerPathFollowed, m_OwnerPathEnd - OwnerPathSize); --Index)
			{
				const vec2 Waypoint = m_aOwnerPath[Index % OwnerPathSize];
				const float Distance = distance(m_Position, Waypoint);
				if(Distance < 12.0f || Distance > 260.0f)
					continue;
				if(PetPathFree(Collision(), m_Position, Waypoint))
				{
					Target = Waypoint;
					m_OwnerPathFollowed = Index;
					break;
				}
				if(++Checks >= 12)
					break;
			}
		}
		if(Spawn)
		{
			m_FlyingToRespawn = false;
			m_Position = Target;
			m_Velocity = vec2(0.0f, 0.0f);
			m_Eyes = random_direction();
			m_PlayerId = PlayerId;
			m_Alpha = 0.0f;
		}
		else
		{
			const vec2 Previous = m_Position;
			const float GoalDistance = distance(m_Position, DesiredTarget);
			const bool Routing = m_RouteIndex < m_RouteLength;
			float Speed = PetFollowSpeed(m_Position, DesiredTarget, Owner, Radius, Routing);
			if(m_FlyingToRespawn)
			{
				m_RespawnProgress = std::min(1.0f, m_RespawnProgress + Delta / m_RespawnDuration);
				const float T = m_RespawnProgress;
				Speed *= mix(0.38f, 1.0f, T * T * (3.0f - 2.0f * T));
				m_FlyingToRespawn = T < 1.0f;
			}
			const vec2 Segment = Target - m_Position;
			const float SegmentDistance = length(Segment);
			const vec2 Steer = SegmentDistance > 0.1f ? Segment * (Speed / SegmentDistance) : vec2(0, 0);
			m_Velocity = mix(m_Velocity, Steer, -std::expm1(-10.0f * Delta));
			if(dot(m_Velocity, Steer) <= 0.0f)
				m_Velocity = Steer * 0.35f;
			vec2 Step = m_Velocity * Delta;
			if(length(Step) > SegmentDistance)
				Step = Segment;
			const vec2 Next = m_Position + Step;
			if(PetPathFree(Collision(), m_Position, Next))
				m_Position = Next;
			else if(SegmentDistance > 0.1f && PetPathFree(Collision(), m_Position, Target))
				m_Position = AdvancePet(m_Position, Target, Delta, Speed);
			else if(SegmentDistance > 0.1f)
				m_Velocity = vec2(0.0f, 0.0f);
			if(Delta > 0.0f)
				m_Velocity = (m_Position - Previous) / Delta;
			if(GoalDistance <= 34.0f)
			{
				m_BlockedSince = 0;
				m_RetriedStalledRoute = false;
			}
			else if(!m_BlockedSince || distance(m_StallPosition, m_Position) > 9.0f)
			{
				m_BlockedSince = Now;
				m_StallPosition = m_Position;
				m_RetriedStalledRoute = false;
			}
			else if(Now - m_BlockedSince >= time_freq() * 3 / 2)
			{
				if(!m_RetriedStalledRoute)
				{
					m_RetriedStalledRoute = true;
					m_RouteLength = m_RouteIndex = 0;
					m_RouteNextRebuild = 0;
					m_RouteSearchLevel = 2;
				}
				else if(Now - m_BlockedSince >= time_freq() * 7 / 2 &&
					PetAnchorFree(Collision(), Owner, DesiredTarget))
				{
					m_Position = DesiredTarget;
					m_Velocity = vec2(0, 0);
					m_FlyingToRespawn = false;
					m_RespawnProgress = 0.0f;
					m_RouteLength = m_RouteIndex = m_RouteSearchLevel = 0;
					m_RouteNextRebuild = m_BlockedSince = 0;
					m_RetriedStalledRoute = false;
				}
			}
		}
		const vec2 Hovered = m_Position + HoverOffset * 0.38f;
		if(PetFree(Collision(), Hovered))
			m_DrawOffset = Hovered - m_Position;
		else
			m_DrawOffset = vec2(0, 0);
	}
	m_HadCharacter = Visible;
	if(Visible)
		m_Alpha = std::min(1.0f, m_Alpha + Delta * 2.5f);
	else if(m_PlayerId >= 0)
		m_Alpha = 1.0f;
	if(m_Alpha <= 0.0f)
		return;

	const bool Spectating = GameClient()->m_Snap.m_SpecInfo.m_Active;
	vec2 Gaze = LookAt(GameClient()->m_Camera.m_Center - m_Position);
	if(!Spectating)
	{
		const vec2 Aim = LookAt(GameClient()->m_Controls.m_aMousePos[Dummy]);
		Gaze = mix(Aim, LookAt(m_Velocity), std::clamp(length(m_Velocity) / 32.0f, 0.0f, 1.0f));
	}
	bool Greeting = false;
	if(Visible && m_NextRemoteRefresh)
	{
		for(const auto &Other : m_aRemotePets)
		{
			if(Other.m_HavePosition && distance(Other.m_Position, m_Position) < 132.0f)
			{
				Gaze = LookAt(Other.m_Position - m_Position);
				Greeting = std::sin(Seconds * 2.0) > 0.72;
				break;
			}
		}
	}
	m_Eyes = mix(m_Eyes, Gaze, 1.0f - std::exp(-40.0f * Delta));
	CTeeRenderInfo Tee;
	Tee.Apply(GameClient()->m_Skins.Find(g_Config.m_ClReivPetSkin));
	Tee.ApplyColors(g_Config.m_ClReivPetCustomColor, g_Config.m_ClReivPetBodyColor, g_Config.m_ClReivPetFeetColor);
	Tee.m_Size = 64.0f * Scale;
	Tee.m_GotAirJump = m_Velocity.y > -10.0f;
	int Emote = !Visible ? EMOTE_PAIN : Cheer < 1.0f ? EMOTE_HAPPY :
		Startle < 1.0f || Frozen ? EMOTE_SURPRISE : Sleeping ? EMOTE_BLINK :
		Greeting ? EMOTE_HAPPY : EMOTE_NORMAL;
	vec2 DrawPosition = m_Position + m_DrawOffset;
	vec2 DrawEyes = m_Eyes;
	const float Alpha = m_Alpha * g_Config.m_ClReivPetAlpha / 100.0f;
	if(Visible && m_ActionAt)
	{
		const float Age = (Now - m_ActionAt) / static_cast<float>(time_freq());
		const float Blend = PetActionBlend(Age);
		if(m_PreviousActionAt && Blend < 1.0f)
			RenderAction(m_PreviousAction, (Now - m_PreviousActionAt) / (PetActionSeconds(m_PreviousAction) * time_freq()),
				1.0f - Blend, Tee, Emote, DrawEyes, DrawPosition, Alpha);
		RenderAction(m_Action, Age / PetActionSeconds(m_Action), Blend, Tee, Emote, DrawEyes, DrawPosition, Alpha);
	}
	DrawPosition = PetStopAtCollision(Collision(), m_Position, DrawPosition);
	RenderTools()->RenderTee(CAnimState::GetIdle(), &Tee, Emote, DrawEyes, DrawPosition, Alpha);
	if(Sleeping)
	{
		const float Phase = static_cast<float>(std::fmod(Seconds, 1.45));
		const int Letters = 3;
		for(int Index = 0; Index < Letters; ++Index)
		{
			const float Age = std::fmod(Phase + Index * 0.48f, 1.45f) / 1.45f;
			const float Fade = std::min(Age / 0.18f, (1.0f - Age) / 0.22f);
			const float Size = 8.0f + Index * 1.7f;
			TextRender()->TextColor(ColorRGBA(0.72f, 0.84f, 1.0f, Alpha * 0.9f * std::clamp(Fade, 0.0f, 1.0f)));
			TextRender()->Text(DrawPosition.x + Tee.m_Size * 0.24f + Index * 7.0f * Scale,
				DrawPosition.y - Tee.m_Size * 0.72f - Age * 24.0f * Scale, Size * Scale, Index == 1 ? "z" : "Z", -1.0f);
		}
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
	if(GameClient()->m_LocalProfile.Sync().PetProfile().m_Level >= 5)
	{
		TextRender()->TextColor(ColorRGBA(1.0f, 0.82f, 0.35f, Alpha));
		TextRender()->Text(DrawPosition.x - 5.0f, DrawPosition.y - Tee.m_Size * 0.48f, 10.0f, "✦", -1.0f);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
}

void CPet::RenderOtherPets()
{
	if(Client()->State() != IClient::STATE_ONLINE || !g_Config.m_ClReivPetShowOthers ||
		(g_Config.m_ClReivFocus && g_Config.m_ClReivFocusPet) || GameClient()->m_LocalProfile.Sync().ServerPeers().empty())
	{
		if(m_NextRemoteRefresh)
		{
			m_aRemotePets = {};
			m_NextRemoteRefresh = 0;
		}
		return;
	}

	const auto Now = time_get();
	const int Dummy = g_Config.m_ClDummy;
	const int Tick = Client()->GameTick(Dummy);
	const float TickSpeed = Client()->GameTickSpeed();
	const double Seconds = (Tick + Client()->IntraGameTick(Dummy)) / TickSpeed;
	const float Delta = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f);
	if(Now >= m_NextRemoteRefresh)
	{
		m_NextRemoteRefresh = Now + time_freq() / 5;
		for(int Id = 0; Id < MAX_CLIENTS; ++Id)
		{
			auto &Other = m_aRemotePets[Id];
			const auto *pPeer = GameClient()->ReivServerPeer(Id);
			if(!pPeer || !pPeer->m_PetVisible || pPeer->m_Id.empty() || pPeer->m_GameName != GameClient()->m_aClients[Id].m_aName ||
				Id == GameClient()->m_aLocalIds[0] || Id == GameClient()->m_aLocalIds[1])
			{
				if(Other.m_Peer.m_PetVisible)
					Other = {};
				continue;
			}
			if(Other.m_Peer.m_Id != pPeer->m_Id)
				Other = {};
			// Presence arrives through polling. Play recent events even if their original animation has ended.
			const auto PlaybackTick = [&](int EventTick, float Duration) {
				const auto Age = static_cast<int64_t>(Tick) - EventTick;
				if(EventTick <= 0 || Age > std::max(6.0f, Duration) * TickSpeed)
					return 0;
				return Age >= Duration * TickSpeed ? Tick : EventTick;
			};
			if(Other.m_Peer.m_PetActionTick != pPeer->m_PetActionTick || Other.m_Peer.m_PetAction != pPeer->m_PetAction)
			{
				Other.m_PreviousAction = Other.m_Peer.m_PetAction;
				Other.m_PreviousActionTick = Other.m_ActionPlaybackTick;
				const int Start = PlaybackTick(pPeer->m_PetActionTick, PetActionSeconds(pPeer->m_PetAction));
				// An in-progress trick should not jump forward when it arrives in a presence update.
				Other.m_ActionPlaybackTick = Start && Other.m_PreviousActionTick &&
					Tick - Other.m_PreviousActionTick < PetActionSeconds(Other.m_PreviousAction) * TickSpeed ? Tick : Start;
				Other.m_ActionChangedTick = Tick;
			}
			if(Other.m_Peer.m_PetFinishTick != pPeer->m_PetFinishTick)
				Other.m_FinishPlaybackTick = PlaybackTick(pPeer->m_PetFinishTick, 1.4f);
			Other.m_Peer = *pPeer;
		}
		for(int Id = 0; Id < MAX_CLIENTS; ++Id)
		{
			auto &Other = m_aRemotePets[Id];
			if(!Other.m_HavePosition)
				continue;
			float Nearest = 132.0f;
			Other.m_Companion = -1;
			for(int Next = 0; Next < MAX_CLIENTS; ++Next)
			{
				const auto &Candidate = m_aRemotePets[Next];
				if(Next == Id || !Candidate.m_HavePosition)
					continue;
				const float Separation = distance(Other.m_Position, Candidate.m_Position);
				if(Separation < Nearest)
				{
					Nearest = Separation;
					Other.m_Companion = Next;
				}
			}
		}
	}

	const auto Screen = Graphics()->GetScreen();
	const auto NearCamera = [&](vec2 Pos) {
		return Pos.x >= Screen.m_TopLeft.x - 320.0f && Pos.x <= Screen.m_BottomRight.x + 320.0f &&
			Pos.y >= Screen.m_TopLeft.y - 320.0f && Pos.y <= Screen.m_BottomRight.y + 320.0f;
	};
	for(int Offset = 0; Offset < MAX_CLIENTS; ++Offset)
	{
		const int Id = (m_RouteSearchCursor + Offset) % MAX_CLIENTS;
		auto &Other = m_aRemotePets[Id];
		const auto &Peer = Other.m_Peer;
		const auto &Owner = GameClient()->m_aClients[Id];
		if(!Peer.m_PetVisible || !Owner.m_Active || Owner.m_Team == TEAM_SPECTATORS || Peer.m_GameName != Owner.m_aName)
			continue;
		const bool Alive = GameClient()->m_Snap.m_aCharacters[Id].m_Active;
		const int EffectiveSize = g_Config.m_ClReivPetPreserveOthersSize && Peer.m_PetSize > 0 ? Peer.m_PetSize : g_Config.m_ClReivPetSize;
		const float Scale = std::clamp(EffectiveSize, 10, 200) / 100.0f;
		const int AttackTick = Alive ? Owner.m_RenderCur.m_AttackTick : 0;
		const int GunAttackTick = Owner.m_RenderCur.m_Weapon == WEAPON_GUN ? AttackTick : 0;
		const int StartleTick = std::max(GunAttackTick, Other.m_StartleTick);
		const auto Phase = [&](int EventTick, float Duration) {
			return EventTick > 0 && EventTick <= Tick ?
				std::min(1.0f, (static_cast<int64_t>(Tick) - EventTick + Client()->IntraGameTick(Dummy)) / (Duration * TickSpeed)) : 1.0f;
		};
		const float Startle = Phase(StartleTick, 0.4f);
		const float Cheer = Phase(Other.m_FinishPlaybackTick, 1.4f);
		if(!Alive || !Other.m_IdleSince || distance(Owner.m_RenderPos, Other.m_LastOwnerPosition) > 3.0f)
		{
			Other.m_IdleSince = Tick;
			Other.m_LastOwnerPosition = Owner.m_RenderPos;
		}
		if(AttackTick > Other.m_IdleSince && AttackTick <= Tick && Owner.m_RenderCur.m_Weapon == WEAPON_GUN)
			Other.m_IdleSince = AttackTick;
		const bool Frozen = Alive && (Owner.m_DeepFrozen || Owner.m_LiveFrozen || Owner.m_FreezeEnd > Tick);
		if(Frozen && !Other.m_WasFrozen)
			Other.m_StartleTick = Tick;
		Other.m_WasFrozen = Frozen;
		const bool Sleeping = Alive && Tick - Other.m_IdleSince >= 20 * TickSpeed;
		if(Alive)
		{
			vec2 HoverOffset = Hover(Seconds) * (Sleeping ? 0.25f : 1.0f);
			HoverOffset.y -= 17.0f * std::sin(pi * Startle) + 15.0f * std::abs(std::sin(3.0f * pi * Cheer)) * (1.0f - Cheer);
			HoverOffset.x += Frozen ? std::sin(Seconds * 27.0) * 2.2f : std::max(0.0, std::sin(Seconds * 0.55 + Id) - 0.91) * 38.0f;
			const float Radius = length(PetOffset(Scale, 1.0f, Peer.m_PetDistance));
			if(!Other.m_HavePosition || Tick >= Other.m_NextAnchorTick)
			{
				const vec2 Current = Owner.m_RenderPos + Other.m_AnchorOffset;
				if(!Other.m_HavePosition || !PetAnchorFree(Collision(), Owner.m_RenderPos, Current) || Other.m_RouteIndex >= Other.m_RouteLength)
				{
					const vec2 Reference = Other.m_HavePosition ? Other.m_Position : Owner.m_RenderPos + vec2(0.0f, -Radius);
					const vec2 Selected = PetOwnerTarget(Collision(), Owner.m_RenderPos, Radius, Reference, Scale);
					if(distance(Selected, Owner.m_RenderPos) > 1.0f &&
						(!Other.m_HavePosition || !PetAnchorFree(Collision(), Owner.m_RenderPos, Current) ||
							distance(Reference, Selected) + 18.0f < distance(Reference, Current) ||
							length(Other.m_AnchorOffset) + 12.0f < distance(Selected, Owner.m_RenderPos)))
						Other.m_AnchorOffset = Selected - Owner.m_RenderPos;
				}
				Other.m_NextAnchorTick = Tick + std::max(1, static_cast<int>(TickSpeed) / 8);
			}
			const vec2 Candidate = Owner.m_RenderPos + Other.m_AnchorOffset;
			if(PetAnchorFree(Collision(), Owner.m_RenderPos, Candidate) || !Other.m_HavePosition)
				Other.m_LastFreeAnchor = Candidate;
			const vec2 Target = Other.m_LastFreeAnchor;
			if(Other.m_HavePosition && !Other.m_HadCharacter)
			{
				Other.m_RespawnTick = Tick;
			}
			const float Return = Phase(Other.m_RespawnTick, 0.35f);
			if(Other.m_HavePosition)
			{
				bool DidSearch = false;
				const bool AllowSearch = !m_RouteSearchUsedThisRender && (NearCamera(Owner.m_RenderPos) || NearCamera(Other.m_Position));
				const vec2 RouteTarget = PetRouteStep(Collision(), Other.m_Position, Target, Owner.m_RenderPos,
					Radius, Other.m_aRoute, Other.m_RouteLength,
					Other.m_RouteIndex, Other.m_RouteNextRebuild, Other.m_RouteSearchLevel, AllowSearch, &DidSearch);
				m_RouteSearchUsedThisRender |= DidSearch;
				if(DidSearch)
					m_RouteSearchCursor = (Id + 1) % MAX_CLIENTS;
				const float Speed = PetFollowSpeed(Other.m_Position, Target, Owner.m_RenderPos, Radius, Other.m_RouteIndex < Other.m_RouteLength);
				const float Ease = Return * Return * (3.0f - 2.0f * Return);
				const vec2 NextPosition = AdvancePet(Other.m_Position, RouteTarget, Delta, Speed * mix(0.38f, 1.0f, Ease));
				Other.m_Position = PetStopAtCollision(Collision(), Other.m_Position, NextPosition);
			}
			else
				Other.m_Position = Target;
			Other.m_HavePosition = true;
			Other.m_DrawOffset = HoverOffset * 0.38f;
		}
		Other.m_HadCharacter = Alive;
		if(!Other.m_HavePosition)
			continue;
		vec2 At = Other.m_Position + Other.m_DrawOffset;
		const float Margin = 96.0f + 100.0f * Scale;
		if(At.x + Margin < Screen.m_TopLeft.x || At.x - Margin > Screen.m_BottomRight.x ||
			At.y + Margin < Screen.m_TopLeft.y || At.y - Margin > Screen.m_BottomRight.y)
			continue;
		vec2 Eyes = LookAt(Owner.m_RenderPos - At);
		int Emote = !Alive ? EMOTE_PAIN : Cheer < 1.0f ? EMOTE_HAPPY :
			Startle < 1.0f || Frozen ? EMOTE_SURPRISE : Sleeping ? EMOTE_BLINK : EMOTE_NORMAL;
		const vec2 *pCompanion = nullptr;
		if(Other.m_Companion >= 0 && m_aRemotePets[Other.m_Companion].m_HavePosition)
			pCompanion = &m_aRemotePets[Other.m_Companion].m_Position;
		if(g_Config.m_ClReivPetShow && m_HadCharacter && distance(m_Position, At) < 132.0f)
			pCompanion = &m_Position;
		if(Alive && pCompanion && distance(*pCompanion, At) < 145.0f)
		{
			Eyes = LookAt(*pCompanion - At);
			if(!Sleeping && !Frozen && Startle >= 1.0f && std::sin(Seconds * 2.0) > 0.72)
				Emote = EMOTE_HAPPY;
		}
		CTeeRenderInfo Tee;
		Tee.Apply(GameClient()->m_Skins.Find(Peer.m_PetSkin.c_str()));
		Tee.ApplyColors(Peer.m_PetCustomColors, Peer.m_PetBody, Peer.m_PetFeet);
		Tee.m_Size = 64.0f * Scale;
		const float Alpha = Peer.m_PetAlpha / 100.0f;
		if(Alive && Other.m_ActionPlaybackTick)
		{
			const double Clock = static_cast<double>(Tick) + Client()->IntraGameTick(Dummy);
			const float Blend = PetActionBlend((Clock - Other.m_ActionChangedTick) / TickSpeed);
			if(Other.m_PreviousActionTick && Blend < 1.0f)
				RenderAction(Other.m_PreviousAction, (Clock - Other.m_PreviousActionTick) / (PetActionSeconds(Other.m_PreviousAction) * TickSpeed),
					1.0f - Blend, Tee, Emote, Eyes, At, Alpha);
			RenderAction(Peer.m_PetAction, (Clock - Other.m_ActionPlaybackTick) / (PetActionSeconds(Peer.m_PetAction) * TickSpeed),
				Blend, Tee, Emote, Eyes, At, Alpha);
		}
		At = PetStopAtCollision(Collision(), Other.m_Position, At);
		RenderTools()->RenderTee(CAnimState::GetIdle(), &Tee, Emote, Eyes, At, Alpha);
		if(Sleeping)
		{
			const float Phase = static_cast<float>(std::fmod(Seconds, 1.45));
			for(int Index = 0; Index < 3; ++Index)
			{
				const float Age = std::fmod(Phase + Index * 0.48f, 1.45f) / 1.45f;
				const float Fade = std::clamp(std::min(Age / 0.18f, (1.0f - Age) / 0.22f), 0.0f, 1.0f);
				TextRender()->TextColor(ColorRGBA(0.72f, 0.84f, 1.0f, Alpha * 0.9f * Fade));
				TextRender()->Text(At.x + Tee.m_Size * 0.24f + Index * 7.0f * Scale,
					At.y - Tee.m_Size * 0.72f - Age * 24.0f * Scale, (8.0f + Index * 1.7f) * Scale,
					Index == 1 ? "z" : "Z", -1.0f);
			}
			TextRender()->TextColor(TextRender()->DefaultTextColor());
		}
	}
}

void CPet::RenderAction(int Action, float ActionTime, float Weight, CTeeRenderInfo &Tee, int &Emote, vec2 &DrawEyes, vec2 &DrawPosition, float Alpha)
{
	if(Action < 0 || ActionTime < 0.0f || ActionTime >= 1.0f || Weight <= 0.001f)
		return;
	const float Wave = std::sin(pi * ActionTime);
	const float Smooth = Wave * Wave * Weight;
	const float Phase = ActionTime * 2.0f * pi;
	const float Scale = Tee.m_Size / 64.0f;
	struct SGlint
	{
		vec2 m_Center;
		float m_Size;
		ColorRGBA m_Color;
	};
	std::array<SGlint, 6> aGlints{};
	int NumGlints = 0;
	const auto DrawMark = [&](vec2 Center, float Size, const char *pMark, ColorRGBA Color) {
		const float Font = Size * Scale;
		if(pMark[0] != '\0' && str_comp(pMark, "♥") != 0 && Graphics()->IsConfigModernAPI())
		{
			aGlints[NumGlints++] = {Center, Font * 1.5f, Color.WithMultipliedAlpha(Alpha)};
			return;
		}
		TextRender()->TextColor(Color.WithMultipliedAlpha(Alpha));
		TextRender()->Text(Center.x - TextRender()->TextWidth(Font, pMark) * 0.5f, Center.y - Font * 0.5f, Font, pMark, -1.0f);
	};
	switch(Action)
	{
	case ACTION_DANCE:
	{
		const float Ramp = std::min({1.0f, ActionTime * 9.0f, (1.0f - ActionTime) * 7.0f});
		const float Envelope = Ramp * Ramp * (3.0f - 2.0f * Ramp) * Weight;
		const float SlidePhase = Phase * (10.0f / 1.8f);
		const float Slide = std::sin(SlidePhase);
		const float Step = std::sin(3.0f * SlidePhase);
		DrawPosition += vec2(23.0f * Slide + 2.5f * Step, -6.0f + 2.5f * std::cos(3.0f * SlidePhase)) * (Envelope * Scale);
		DrawEyes = mix(DrawEyes, vec2(-0.78f * std::cos(SlidePhase), 0.10f), Envelope);
		Tee.m_Size *= 1.0f + 0.04f * Envelope * Step;
		break;
	}
	case ACTION_SPIN:
	{
		const vec2 Turn = direction(2.0f * Phase);
		DrawEyes = mix(DrawEyes, vec2(Turn.x, Turn.y * 0.22f), Smooth);
		Tee.m_Size *= 1.0f - (0.09f + 0.12f * std::abs(Turn.y)) * Smooth;
		DrawPosition.y -= 14.0f * Scale * Smooth;
		DrawMark(DrawPosition + vec2(Turn.x * 38.0f, 12.0f + 6.0f * Turn.y) * Scale, 12.0f, "✦",
			ReivStyle::BLUE.WithAlpha(Smooth * 0.80f));
		break;
	}
	case ACTION_SPARKLES:
		DrawPosition += vec2(12.0f * std::sin(Phase), -15.0f - 5.0f * std::cos(Phase * 2.0f)) * (Scale * Smooth);
		Tee.m_Size *= 1.0f + 0.095f * Smooth * std::sin(Phase * 2.0f);
		DrawEyes = mix(DrawEyes, vec2(-0.65f * std::cos(Phase), -0.56f), Smooth);
		GameClient()->m_Effects.SparkleTrail(DrawPosition, Alpha * Smooth);
		break;
	case ACTION_HEARTS:
	{
		const float Pulse = std::sin(Phase * 2.5f);
		DrawPosition += vec2(5.0f * std::sin(Phase), Pulse * 7.0f) * (Scale * Smooth);
		Tee.m_Size *= 1.0f + 0.12f * Smooth * -Pulse;
		DrawEyes = mix(DrawEyes, vec2(0.25f * std::sin(Phase), -0.7f * std::abs(Pulse)), Smooth);
		for(int Index = 0; Index < 3; ++Index)
		{
			const float Age = ActionTime * 1.4f - Index * 0.18f;
			if(Age < 0.0f || Age >= 1.0f)
				continue;
			const vec2 At = DrawPosition + vec2((Index - 1) * (12.0f + 20.0f * Age), -32.0f - 50.0f * Age) * Scale;
			DrawMark(At, 13.0f + 5.0f * Age, "♥", ColorRGBA(1.0f, 0.35f, 0.61f, Weight * Wave * std::sin(pi * Age)));
		}
		break;
	}
	case ACTION_CHEER:
	{
		const float Bow = std::sin(pi * std::clamp((ActionTime - 0.08f) / 0.60f, 0.0f, 1.0f));
		DrawPosition += vec2(11.0f * Bow, 14.0f * Bow * Bow) * (Scale * Weight);
		DrawEyes = mix(DrawEyes, vec2(0.47f, 0.78f), Bow * Weight);
		Tee.m_Size *= 1.0f - 0.15f * Bow * Weight;
		for(int Index = 0; Index < 5; ++Index)
		{
			const float Age = (ActionTime - 0.25f) * 1.9f - Index * 0.08f;
			if(Age <= 0.0f || Age >= 1.0f)
				continue;
			const vec2 At = DrawPosition + vec2(30.0f + 39.0f * Age, 3.0f - 64.0f * Age + 7.0f * std::sin(6.0f * Age + Index)) * Scale;
			DrawMark(At, mix(12.0f, 6.0f, Age), "✦", ReivStyle::MINT.WithAlpha(Weight * Wave * std::sin(pi * Age)));
		}
		break;
	}
	case ACTION_CONSTELLATION:
	{
		DrawPosition.y -= 10.0f * Smooth * Scale;
		DrawEyes = mix(DrawEyes, vec2(std::sin(Phase) * 0.7f, -0.7f), Smooth);
		for(int Index = 0; Index < 6; ++Index)
		{
			const float Arc = pi + Index * pi / 5.0f + 0.15f * std::sin(Phase);
			const float Twinkle = 0.65f + 0.35f * std::sin(3.0f * Phase - Index * 0.95f);
			const vec2 At = DrawPosition + direction(Arc) * ((36.0f + 12.0f * Wave) * Scale);
			DrawMark(At, (7.0f + 6.0f * Twinkle), Index % 2 == 0 ? "✦" : "✧",
				ReivStyle::MixColor(ReivStyle::VIOLET, ReivStyle::BLUE, Index / 5.0f).WithAlpha(Smooth * Twinkle));
		}
		break;
	}
	}
	if(Smooth > 0.45f && (Action == ACTION_DANCE || Action == ACTION_HEARTS || Action == ACTION_CHEER || Action == ACTION_CONSTELLATION))
		Emote = EMOTE_HAPPY;
	if(NumGlints)
	{
		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetSubset(-311.99f, 96.01f, -311.01f, 96.99f);
		for(int Index = 0; Index < NumGlints; ++Index)
		{
			const auto &Glint = aGlints[Index];
			Graphics()->SetColor(Glint.m_Color);
			Graphics()->QuadsSetRotation(Phase * 0.5f + Index * 0.4f);
			IGraphics::CQuadItem Item(Glint.m_Center.x, Glint.m_Center.y, Glint.m_Size, Glint.m_Size);
			Graphics()->QuadsDraw(&Item, 1);
		}
		Graphics()->QuadsEnd();
		Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
		Graphics()->QuadsSetRotation(0.0f);
	}
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}

void CPet::ResetLocal()
{
	m_HadCharacter = false;
	m_WasFrozen = false;
	m_IdleSince = m_StartledAt = m_CelebratedAt = 0;
	m_LastAttackTick = 0;
	m_ActionAt = 0;
	m_Action = -1;
	m_PreviousActionAt = 0;
	m_PreviousAction = -1;
	m_FlyingToRespawn = false;
	m_RouteLength = m_RouteIndex = 0;
	m_RouteNextRebuild = 0;
	m_RouteSearchLevel = 0;
	m_OwnerPathEnd = m_OwnerPathFollowed = 0;
	m_BlockedSince = 0;
	m_RetriedStalledRoute = false;
	m_HaveAnchor = false;
	m_NextAnchorChange = 0;
	m_AnchorRadius = 0.0f;
	m_AnchorOffset = m_LastFreeAnchor = m_DrawOffset = vec2(0, 0);
	m_Alpha = 0.0f;
	m_PlayerId = -1;
	m_Side = 1.0f;
}

void CPet::OnMapLoad()
{
	ResetLocal();
	m_aRemotePets = {};
	m_NextRemoteRefresh = 0;
}
