/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_EFFECTS_H
#define GAME_CLIENT_COMPONENTS_EFFECTS_H

#include <base/vmath.h>
#include <vector>
#include <array>

#include <game/client/component.h>
#include <engine/graphics.h>

class CEffects : public CComponent
{
private:
	bool m_Add5hz;
	int64_t m_LastUpdate5hz = 0;

	bool m_Add50hz;
	int64_t m_LastUpdate50hz = 0;

	bool m_Add100hz;
	int64_t m_LastUpdate100hz = 0;

	int64_t m_SkidSoundTimer = 0;

	struct SJumpRing
	{
		vec2 m_Pos;
		float m_Alpha;
		float m_Age;
	};
	std::vector<SJumpRing> m_vJumpRings;
	struct SFluidWave { vec2 m_Pos{}; int64_t m_At = 0; float m_Alpha = 0.0f; };
	std::array<SFluidWave, 24> m_aFluidWaves{};
	size_t m_NextWave = 0;
	struct SWeatherParticle
	{
		vec2 m_Position{}, m_Velocity{};
		float m_Size = 0.0f, m_Angle = 0.0f, m_Spin = 0.0f;
		float m_Life = 0.0f, m_Age = 0.0f, m_BirthFade = 0.0f, m_GroundTime = -1.0f;
		float m_LandingOffset = 0.0f, m_LandingAge = 0.0f;
		float m_SpawnDelay = 0.0f;
		bool m_Foreground = false, m_Reacts = false, m_Ballistic = false;
		int64_t m_Surface = 0;
	};
	std::vector<SWeatherParticle> m_vWeather, m_vWeatherGround;
	void DisturbWeather(vec2 Pos);
	std::array<IGraphics::CTextureHandle, 8> m_aWeatherSprites;
	bool m_WeatherTextureAttempted = false;
	float m_WeatherAccumulator = 0.0f;
	int m_WeatherStyle = -1;

public:
	CEffects();
	int Sizeof() const override { return sizeof(*this); }

	void OnRender() override;

	void BulletTrail(vec2 Pos, float Alpha, float TimePassed);
	void LandingDust(vec2 Pos, float Alpha, float FallSpeed);
	void SmokeTrail(vec2 Pos, vec2 Vel, float Alpha, float TimePassed);
	void SkidTrail(vec2 Pos, vec2 Vel, int Direction, float Alpha, float Volume);
	void Explosion(vec2 Pos, float Alpha);
	void HammerHit(vec2 Pos, float Alpha, float Volume);
	void AirJump(vec2 Pos, float Alpha, float Volume);
	void RenderJumpRings();
	void OnReset() override { m_vJumpRings.clear(); m_aFluidWaves = {}; m_vWeather.clear(); m_vWeatherGround.clear(); m_WeatherAccumulator = 0.0f; }
	void FluidWave(vec2 Pos, float Alpha);
	void RenderAtmosphere();
	void RenderWeather(bool Foreground);
	IGraphics::CTextureHandle WeatherSprite(int Style);
	void OnShutdown() override;
	void ReivBurst(vec2 Pos, float Alpha, int Count, float Speed, float Spread);
	void DamageIndicator(vec2 Pos, vec2 Dir, float Alpha);
	void PlayerSpawn(vec2 Pos, float Alpha, float Volume);
	void PlayerDeath(vec2 Pos, int ClientId, float Alpha);
	void PowerupShine(vec2 Pos, vec2 Size, float Alpha);
	void FreezingFlakes(vec2 Pos, vec2 Size, float Alpha);
	void SparkleTrail(vec2 Pos, float Alpha);
	void Confetti(vec2 Pos, float Alpha);

	void Update();
};
#endif
