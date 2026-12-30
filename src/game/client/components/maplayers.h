/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_MAPLAYERS_H
#define GAME_CLIENT_COMPONENTS_MAPLAYERS_H

#include <game/client/component.h>
#include <game/client/components/envelope_state.h>
#include <game/map/map_renderer.h>

#include <array>
#include <vector>

class CCamera;
class CLayers;
class CMapImages;
class ColorRGBA;

class CMapLayers : public CComponent
{
	friend class CBackground;
	friend class CMenuBackground;

	CLayers *m_pLayers;
	CMapImages *m_pImages;
	ERenderType m_Type;
	bool m_OnlineOnly;

public:
	CMapLayers(ERenderType Type, bool OnlineOnly = true);
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnRender() override;
	void OnMapLoad() override;

	virtual CCamera *GetCurCamera();

	CEnvelopeState &EnvEvaluator() { return m_EnvEvaluator; }

private:
	CRenderLayerParams m_Params;
	CMapRenderer m_MapRenderer;
	CEnvelopeState m_EnvEvaluator;
	struct COutlineTile
	{
		int m_X;
		int m_Y;
		unsigned char m_Outer;
	};
	static constexpr int NUM_OUTLINE_TYPES = 10;
	std::array<std::vector<COutlineTile>, NUM_OUTLINE_TYPES> m_aOutlineTiles;
	void CacheTileOutlines();
	void RenderTileOutlines();
};

#endif
