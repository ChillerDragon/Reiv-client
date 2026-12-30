#ifndef GAME_CLIENT_COMPONENTS_PET_H
#define GAME_CLIENT_COMPONENTS_PET_H

#include <game/client/component.h>
#include <game/client/reiv_sync.h>
#include <engine/shared/protocol.h>

#include <array>

class CTeeRenderInfo;

class CPet : public CComponent
{
private:
	vec2 m_Position;
	vec2 m_Velocity{0.0f, 0.0f};
	vec2 m_Eyes{0.0f, 0.0f};
	float m_RespawnProgress = 0.0f;
	float m_RespawnDuration = 0.35f;
	bool m_FlyingToRespawn = false;
	bool m_HadCharacter = false;
	bool m_WasFrozen = false;
	int m_PlayerId = -1;
	float m_Side = 1.0f;
	float m_Alpha = 0.0f;
	int m_LastAttackTick = 0;
	int64_t m_IdleSince = 0;
	int64_t m_StartledAt = 0;
	int64_t m_CelebratedAt = 0;
	int64_t m_ActionAt = 0;
	int m_Action = -1;
	int64_t m_PreviousActionAt = 0;
	int m_PreviousAction = -1;
	vec2 m_LastOwnerPosition{};
	vec2 m_AnchorOffset{}, m_LastFreeAnchor{}, m_DrawOffset{};
	int64_t m_NextAnchorChange = 0;
	float m_AnchorRadius = 0.0f;
	bool m_HaveAnchor = false;
	std::array<vec2, 64> m_aRoute{};
	int m_RouteLength = 0;
	int m_RouteIndex = 0;
	int64_t m_RouteNextRebuild = 0;
	int m_RouteSearchLevel = 0;
	std::array<vec2, 128> m_aOwnerPath{};
	int m_OwnerPathEnd = 0, m_OwnerPathFollowed = 0;
	int64_t m_BlockedSince = 0;
	bool m_RetriedStalledRoute = false;
	vec2 m_StallPosition = vec2(0, 0);
	bool m_RouteSearchUsedThisRender = false;
	int m_RouteSearchCursor = 0;
	struct SRemotePet
	{
		CReivSync::SServerPeer m_Peer;
		vec2 m_Position{};
		vec2 m_LastOwnerPosition{};
		bool m_HavePosition = false;
		bool m_HadCharacter = false;
		bool m_WasFrozen = false;
		vec2 m_DrawOffset{};
		vec2 m_AnchorOffset{}, m_LastFreeAnchor{};
		int m_NextAnchorTick = 0;
		std::array<vec2, 64> m_aRoute{};
		int m_RouteLength = 0;
		int m_RouteIndex = 0;
		int64_t m_RouteNextRebuild = 0;
		int m_RouteSearchLevel = 0;
		int m_RespawnTick = 0;
		int m_ActionPlaybackTick = 0;
		int m_PreviousActionTick = 0;
		int m_PreviousAction = -1;
		int m_ActionChangedTick = 0;
		int m_FinishPlaybackTick = 0;
		int m_Companion = -1;
		int m_IdleSince = 0;
		int m_StartleTick = 0;
	};
	std::array<SRemotePet, MAX_CLIENTS> m_aRemotePets{};
	int64_t m_NextRemoteRefresh = 0;

	void ResetLocal();
	vec2 MoveTowards(vec2 Goal);
	void RenderOtherPets();
	void RenderAction(int Action, float Time, float Weight, CTeeRenderInfo &Tee, int &Emote, vec2 &Eyes, vec2 &Position, float Alpha);

public:
	enum
	{
		ACTION_DANCE,
		ACTION_SPIN,
		ACTION_SPARKLES,
		ACTION_HEARTS,
		ACTION_CHEER,
		ACTION_CONSTELLATION,
		NUM_ACTIONS
	};

	static const char *ActionName(int Action);
	static const char *ActionIcon(int Action);
	static int ActionRequiredLevel(int Action);
	bool CanPlayAction() const;
	bool ActionUnlocked(int Action) const;
	void PlayAction(int Action);

	static vec2 Offset(float Scale, float Side);
	static vec2 Hover(double Seconds);
	static vec2 LookAt(vec2 RelativeCursor);

	int Sizeof() const override { return sizeof(*this); }
	void NotifyOwnerActivity();
	void Startle(vec2 Position);
	void Celebrate();
	void OnRender() override;
	void OnMapLoad() override;
};

#endif
