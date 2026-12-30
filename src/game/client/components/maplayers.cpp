/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "maplayers.h"

#include <engine/map.h>

#include <game/client/gameclient.h>
#include <game/localization.h>
#include <game/mapitems.h>

#include <utility>

CMapLayers::CMapLayers(ERenderType Type, bool OnlineOnly)
{
	m_Type = Type;
	m_OnlineOnly = OnlineOnly;

	// static parameters for ingame rendering
	m_Params.m_RenderType = m_Type;
	m_Params.m_RenderInvalidTiles = false;
	m_Params.m_RenderTileBorder = true;
}

void CMapLayers::OnInit()
{
	m_pLayers = Layers();
	m_pImages = &GameClient()->m_MapImages;
	m_MapRenderer.Clear();
}

CCamera *CMapLayers::GetCurCamera()
{
	return &GameClient()->m_Camera;
}

void CMapLayers::OnMapLoad()
{
	char aCaption[64 + MAX_MAP_LENGTH];
	str_format(aCaption, sizeof(aCaption), "%s: %s", Localize("Loading map"), m_pLayers->Map()->BaseName());

	FCallbackMapRendererInit ProgressBarCallback = [&](int GroupId, int NumGroups, int LayerId, int NumLayers) {
		GameClient()->m_Menus.RenderLoadingDirect(aCaption, Localize("Initializing layers"), std::make_optional((GroupId + (float)LayerId / NumLayers) / (float)NumGroups));
	};

	// can't do that in CMapLayers::OnInit, because some of this interfaces are not available yet
	m_MapRenderer.OnInit(Graphics(), TextRender(), RenderMap());

	m_EnvEvaluator = CEnvelopeState(m_pLayers->Map(), m_OnlineOnly);
	m_EnvEvaluator.OnInterfacesInit(GameClient());
	m_MapRenderer.Load(m_Type, m_pLayers, m_pImages, &m_EnvEvaluator, ProgressBarCallback, true);
}

void CMapLayers::OnRender()
{
	if(m_OnlineOnly && Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	m_EnvEvaluator.Update();

	// dynamic parameters for ingame rendering
	m_Params.m_EntityOverlayVal = m_Type == RENDERTYPE_FULL_DESIGN ? 0 : g_Config.m_ClOverlayEntities;
	m_Params.m_Center = GetCurCamera()->m_Center;
	m_Params.m_Zoom = GetCurCamera()->m_Zoom;
	m_Params.m_RenderText = g_Config.m_ClTextEntities;
	m_Params.m_DebugRenderGroupClips = g_Config.m_DbgRenderGroupClips;
	m_Params.m_DebugRenderQuadClips = g_Config.m_DbgRenderQuadClips;
	m_Params.m_DebugRenderClusterClips = g_Config.m_DbgRenderClusterClips;
	m_Params.m_DebugRenderTileClips = g_Config.m_DbgRenderTileClips;

	m_MapRenderer.Render(m_Params);
}

void CMapLayers::CacheTileOutlines()
{
	for(auto &vTiles : m_aOutlineTiles)
		vTiles.clear();

	const int Width = Collision()->GetWidth(), Height = Collision()->GetHeight();
	const CTile *pGame = Collision()->GameLayer();
	const CTile *pFront = Collision()->FrontLayer();
	const CTeleTile *pTele = Collision()->TeleLayer();
	const CSwitchTile *pSwitch = Collision()->SwitchLayer();
	if(!pGame || Width <= 0 || Height <= 0)
		return;

	const size_t Count = static_cast<size_t>(Width) * Height;
	std::vector<uint16_t> vTypes(Count);
	const auto Classify = [](int Tile) -> uint16_t {
		switch(Tile)
		{
		case TILE_FREEZE: return 1u << 0;
		case TILE_UNFREEZE: return 1u << 1;
		case TILE_DFREEZE: return 1u << 2;
		case TILE_DUNFREEZE: return 1u << 3;
		case TILE_LFREEZE: return 1u << 4;
		case TILE_LUNFREEZE: return 1u << 5;
		case TILE_DEATH: return 1u << 6;
		case TILE_SOLID: return 1u << 7;
		case TILE_NOHOOK: return 1u << 8;
		default: return 0;
		}
	};
	for(size_t Tile = 0; Tile < Count; ++Tile)
	{
		vTypes[Tile] = Classify(pGame[Tile].m_Index);
		if(pFront)
			vTypes[Tile] |= Classify(pFront[Tile].m_Index);
		// Only freeze-related types share semantics with the game/front layers.
		if(pSwitch)
		{
			const int Type = pSwitch[Tile].m_Type;
			if(Type == TILE_FREEZE || Type == TILE_DFREEZE || Type == TILE_DUNFREEZE ||
				Type == TILE_LFREEZE || Type == TILE_LUNFREEZE)
				vTypes[Tile] |= Classify(Type);
		}
		if(pTele)
		{
			const auto &Tele = pTele[Tile];
			if(Tele.m_Type == TILE_TELECHECKIN || Tele.m_Type == TILE_TELECHECKINEVIL || (Tele.m_Type && Tele.m_Number))
				vTypes[Tile] |= 1u << 9;
		}
	}

	for(int Y = 0; Y < Height; ++Y)
	{
		for(int X = 0; X < Width; ++X)
		{
			const size_t Index = static_cast<size_t>(Y) * Width + X;
			const auto Types = vTypes[Index];
			if(!Types)
				continue;
			for(int Type = 0; Type < NUM_OUTLINE_TYPES; ++Type)
			{
				const unsigned Mask = 1u << Type;
				if(!(Types & Mask))
					continue;
				unsigned char Outer = 0;
				if(X == 0 || !(vTypes[Index - 1] & Mask)) Outer |= 1u;
				if(X == Width - 1 || !(vTypes[Index + 1] & Mask)) Outer |= 2u;
				if(Y == 0 || !(vTypes[Index - Width] & Mask)) Outer |= 4u;
				if(Y == Height - 1 || !(vTypes[Index + Width] & Mask)) Outer |= 8u;
				m_aOutlineTiles[Type].push_back({X, Y, Outer});
			}
		}
	}
}

void CMapLayers::RenderTileOutlines()
{
	struct CStyle
	{
		int m_Mode, m_Outer, m_Width, m_Opacity;
		unsigned m_Color;
	};
	const CStyle aStyles[NUM_OUTLINE_TYPES] = {
		{g_Config.m_ClOutlineFreezeMode, g_Config.m_ClOutlineFreezeOuter, g_Config.m_ClOutlineFreezeWidth, g_Config.m_ClOutlineFreezeOpacity, g_Config.m_ClOutlineFreezeColor},
		{g_Config.m_ClOutlineUnfreezeMode, g_Config.m_ClOutlineUnfreezeOuter, g_Config.m_ClOutlineUnfreezeWidth, g_Config.m_ClOutlineUnfreezeOpacity, g_Config.m_ClOutlineUnfreezeColor},
		{g_Config.m_ClOutlineDeepFreezeMode, g_Config.m_ClOutlineDeepFreezeOuter, g_Config.m_ClOutlineDeepFreezeWidth, g_Config.m_ClOutlineDeepFreezeOpacity, g_Config.m_ClOutlineDeepFreezeColor},
		{g_Config.m_ClOutlineDeepUnfreezeMode, g_Config.m_ClOutlineDeepUnfreezeOuter, g_Config.m_ClOutlineDeepUnfreezeWidth, g_Config.m_ClOutlineDeepUnfreezeOpacity, g_Config.m_ClOutlineDeepUnfreezeColor},
		{g_Config.m_ClOutlineLiveFreezeMode, g_Config.m_ClOutlineLiveFreezeOuter, g_Config.m_ClOutlineLiveFreezeWidth, g_Config.m_ClOutlineLiveFreezeOpacity, g_Config.m_ClOutlineLiveFreezeColor},
		{g_Config.m_ClOutlineLiveUnfreezeMode, g_Config.m_ClOutlineLiveUnfreezeOuter, g_Config.m_ClOutlineLiveUnfreezeWidth, g_Config.m_ClOutlineLiveUnfreezeOpacity, g_Config.m_ClOutlineLiveUnfreezeColor},
		{g_Config.m_ClOutlineKillMode, g_Config.m_ClOutlineKillOuter, g_Config.m_ClOutlineKillWidth, g_Config.m_ClOutlineKillOpacity, g_Config.m_ClOutlineKillColor},
		{g_Config.m_ClOutlineHookableMode, g_Config.m_ClOutlineHookableOuter, g_Config.m_ClOutlineHookableWidth, g_Config.m_ClOutlineHookableOpacity, g_Config.m_ClOutlineHookableColor},
		{g_Config.m_ClOutlineUnhookableMode, g_Config.m_ClOutlineUnhookableOuter, g_Config.m_ClOutlineUnhookableWidth, g_Config.m_ClOutlineUnhookableOpacity, g_Config.m_ClOutlineUnhookableColor},
		{g_Config.m_ClOutlineTeleportMode, g_Config.m_ClOutlineTeleportOuter, g_Config.m_ClOutlineTeleportWidth, g_Config.m_ClOutlineTeleportOpacity, g_Config.m_ClOutlineTeleportColor},
	};
	const int Mode = m_Params.m_EntityOverlayVal > 0 ? 2 : 1;
	if(std::none_of(std::begin(aStyles), std::end(aStyles), [Mode](const CStyle &Style) { return (Style.m_Mode & Mode) && Style.m_Opacity; }))
		return;

	const auto Previous = Graphics()->GetScreen();
	const auto Screen = Graphics()->MapScreenToWorld(m_Params.m_Center.x, m_Params.m_Center.y, 100.0f, 100.0f,
		100.0f, 0.0f, 0.0f, Graphics()->ScreenAspect(), m_Params.m_Zoom);
	Graphics()->MapScreen(Screen);
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	constexpr float TileSize = 32.0f;
	const int MinX = static_cast<int>(std::floor(Screen.m_TopLeft.x / TileSize));
	const int MaxX = static_cast<int>(std::floor(Screen.m_BottomRight.x / TileSize));
	const int MinY = static_cast<int>(std::floor(Screen.m_TopLeft.y / TileSize));
	const int MaxY = static_cast<int>(std::floor(Screen.m_BottomRight.y / TileSize));

	for(int Type = 0; Type < NUM_OUTLINE_TYPES; ++Type)
	{
		const auto &Style = aStyles[Type];
		if(!(Style.m_Mode & Mode) || !Style.m_Opacity)
			continue;
		const auto &vTiles = m_aOutlineTiles[Type];
		const float Width = static_cast<float>(Style.m_Width);
		const auto Color = color_cast<ColorRGBA>(ColorHSLA(Style.m_Color));
		Graphics()->SetColor(Color.WithAlpha(Style.m_Opacity / 100.0f));
		const auto Before = [](const COutlineTile &Tile, std::pair<int, int> Position) {
			return std::pair{Tile.m_Y, Tile.m_X} < Position;
		};
		auto It = std::lower_bound(vTiles.begin(), vTiles.end(), std::pair{MinY, MinX}, Before);
		while(It != vTiles.end() && It->m_Y <= MaxY)
		{
			if(It->m_X < MinX || It->m_X > MaxX)
			{
				const int VisibleRow = It->m_Y + (It->m_X > MaxX ? 1 : 0);
				It = std::lower_bound(It + 1, vTiles.end(), std::pair{VisibleRow, MinX}, Before);
				continue;
			}
			const float X = It->m_X * TileSize, Y = It->m_Y * TileSize;
			const unsigned Edges = Style.m_Outer ? It->m_Outer : 15u;
			const float Top = (Edges & 4u) ? Width : 0.0f;
			const float Bottom = (Edges & 8u) ? Width : 0.0f;
			IGraphics::CQuadItem aQuads[4];
			int Count = 0;
			if(Top) aQuads[Count++] = {X, Y, TileSize, Top};
			if(Bottom) aQuads[Count++] = {X, Y + TileSize - Bottom, TileSize, Bottom};
			if(Edges & 1u) aQuads[Count++] = {X, Y + Top, Width, TileSize - Top - Bottom};
			if(Edges & 2u) aQuads[Count++] = {X + TileSize - Width, Y + Top, Width, TileSize - Top - Bottom};
			if(Count)
				Graphics()->QuadsDrawTL(aQuads, Count);
			++It;
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->MapScreen(Previous);
}
