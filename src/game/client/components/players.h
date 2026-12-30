/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_PLAYERS_H
#define GAME_CLIENT_COMPONENTS_PLAYERS_H
#include <generated/protocol.h>
#include <array>

#include <game/client/component.h>
#include <game/client/render.h>

class CPlayers : public CComponent
{
	friend class CGhost;
	friend class CFreezeBars;

	void RenderHand6(const CTeeRenderInfo *pInfo, vec2 HandPos, float HandAngle, float Alpha);
	void RenderHand7(const CTeeRenderInfo *pInfo, vec2 HandPos, float HandAngle, float Alpha);

	void RenderHand(const CTeeRenderInfo *pInfo, vec2 CenterPos, vec2 Dir, float AngleOffset, vec2 PostRotOffset, float Alpha);
	void RenderHookTimer(int ClientId, vec2 Position);
	void RenderFreezeTimer(int ClientId, vec2 Position, float Alpha, float Seconds, float Progress);
	void RenderPlayer(
		const CScreenRect &ScreenRect,
		const CNetObj_Character *pPrevChar,
		const CNetObj_Character *pPlayerChar,
		const CTeeRenderInfo *pRenderInfo,
		int ClientId,
		float Intra = 0.f);
	void RenderHook(
		const CScreenRect &ScreenRect,
		const CNetObj_Character *pPrevChar,
		const CNetObj_Character *pPlayerChar,
		const CTeeRenderInfo *pRenderInfo,
		int ClientId,
		float Intra = 0.f);
	void RenderHookCollLine(
		const CScreenRect &ScreenRect,
		const CNetObj_Character *pPrevChar,
		const CNetObj_Character *pPlayerChar,
		int ClientId);
	bool IsPlayerInfoAvailable(int ClientId) const;

	struct SVisualState
	{
		vec2 m_LastMotion{};
		int m_AttackTick = 0, m_Angle = 0;
		int64_t m_IdleSince = 0;
		int64_t m_NextIdleAnimation = 0;
		int64_t m_IdleAnimationAt = 0;
		float m_IdlePoseTime = 0.0f;
		int m_IdleAnimation = 0;
		int m_PreviousIdleAnimation = -1;
		float m_IdleAnimationBlend = 0.0f;
		struct STrailPoint { vec2 m_Pos{}; int64_t m_Time = 0; };
		std::array<STrailPoint, 192> m_aTrail{};
		int m_TrailHead = 0;
		int64_t m_TrailStoppedAt = 0;
		vec2 m_TrailHeadPosition{};
		float m_StretchX = 0.0f, m_StretchY = 0.0f;
		float m_FreezeBlend = 0.0f;
	};
	SVisualState m_aVisual[MAX_CLIENTS];
	void ApplyFreezeColors(int ClientId, CTeeRenderInfo &Info);
	void RenderDecorations(const CScreenRect &Screen, int64_t Now, int Id, bool Controlled);

	int m_aLastLandingTick[MAX_CLIENTS]{};
	int m_WeaponEmoteQuadContainerIndex;
	int m_aWeaponSpriteMuzzleQuadContainerIndex[NUM_WEAPONS];

	void CreateNinjaTeeRenderInfo();
	void CreateSpectatorTeeRenderInfo();

	std::shared_ptr<CManagedTeeRenderInfo> m_pNinjaTeeRenderInfo;
	std::shared_ptr<CManagedTeeRenderInfo> m_pSpectatorTeeRenderInfo;

public:
	float GetPlayerTargetAngle(
		const CNetObj_Character *pPrevChar,
		const CNetObj_Character *pPlayerChar,
		int ClientId,
		float Intra = 0.0f);

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnReset() override;
	void OnRender() override;
	struct SRadarMarker
	{
		float m_Visibility = 0.0f;
		vec2 m_Position{};
		CTeeRenderInfo m_Icon;
		bool m_Frozen = false;
	};
	SRadarMarker m_aRadarMarkers[MAX_CLIENTS]{};
	void RenderWorldOverlays();

	const std::shared_ptr<CManagedTeeRenderInfo> &NinjaTeeRenderInfo() const { return m_pNinjaTeeRenderInfo; }
	const std::shared_ptr<CManagedTeeRenderInfo> &SpectatorTeeRenderInfo() const { return m_pSpectatorTeeRenderInfo; }
};

#endif
