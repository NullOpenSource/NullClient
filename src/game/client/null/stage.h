#ifndef GAME_CLIENT_NULL_STAGE_H
#define GAME_CLIENT_NULL_STAGE_H

#include <base/color.h>
#include <base/vmath.h>

#include <engine/graphics.h>

#include <generated/protocol.h>

#include <game/client/component.h>
#include <game/client/render.h>
#include <game/client/ui_rect.h>
#include <game/collision.h>
#include <game/gamecore.h>
#include <game/mapitems.h>
#include <game/teamscore.h>

#include <cstdint>
#include <vector>

/**
 * Live gameplay-vignette director for the start screen.
 *
 * Powered by DDNet's ACTUAL 50Hz physics engine (CWorldCore, CTeamsCore,
 * CCollision, CCharacterCore::Tick/Move/Quantize, real gravity, real hook
 * physics, real grenade explosion impulses, real hammer knockback and real
 * freeze/unfreeze tiles) and DDNet's ACTUAL map tilesets (grass_main,
 * winter_main, jungle_main, desert_main, ddmax_freeze, generic_unhookable)
 * plus real in-game particles, weapons, hooks, skins and emoticons.
 *
 * Each sequence plays like a short, authentic gameplay clip taken straight out
 * of Null Client, softly feathered into the dark backdrop with no hard frame
 * border, smoothly following the action with an in-game style camera.
 */
class CNullStage : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnShutdown() override;

	void Reset();
	void Render(const CUIRect &Screen, float SafeLeft, float MasterAlpha);

	// Exposed for headless physics verification of every sequence
	struct SSeqStats
	{
		int m_Ticks = 0;
		bool m_HookGrabbed = false;
		bool m_AirJumped = false;
		bool m_GrenadeExploded = false;
		bool m_HammerHit = false;
		bool m_LaserFired = false;
		bool m_TargetFroze = false;
		bool m_TargetRescued = false;
		bool m_ReachedGoal = false;
		vec2 m_FinalPos = vec2(0.0f, 0.0f);
	};
	void RunHeadlessCheck(int SeqIndex, SSeqStats *pOut);

private:
	enum ESequence
	{
		SEQ_CHILL_VISIT = 0,
		SEQ_PARKOUR_GRENADE,
		SEQ_ARENA_CLASH,
		SEQ_HOOK_FLOW,
		SEQ_FREEZE_RESCUE,
		SEQ_WALL_CLIMB,
		SEQ_LASER_DUEL,
		SEQ_DUMMY_HAMMERFLY,
		SEQ_ROCKET_CHAIN,
		NUM_SEQUENCES
	};

	enum ETheme
	{
		THEME_GRASS = 0,
		THEME_WINTER,
		THEME_JUNGLE,
		THEME_DESERT
	};

	enum ETransition
	{
		TRANS_WAVE_LR = 0,
		TRANS_RADIAL,
		TRANS_DROP,
		TRANS_SCATTER
	};

	struct STileVisual
	{
		int m_Gx = 0;
		int m_Gy = 0;
		unsigned char m_TileType = TILE_AIR; // TILE_SOLID, TILE_NOHOOK, TILE_FREEZE, TILE_UNFREEZE
		int m_TexIndex = 1; // 16x16 index in mapres tileset
		int m_Flags = 0; // TILEFLAG_XFLIP / YFLIP / ROTATE
		float m_Delay = 0.0f;
		vec2 m_Scatter = vec2(0.0f, 0.0f);
	};

	struct SActor
	{
		int m_Id = 0;
		bool m_Active = false;
		bool m_IsPlayer = false;
		const char *m_pSkinName = "default";

		CCharacterCore m_Core;
		vec2 m_PrevPos = vec2(0.0f, 0.0f);
		vec2 m_PrevHookPos = vec2(0.0f, 0.0f);

		int m_Weapon = WEAPON_HAMMER;
		int m_Emote = EMOTE_NORMAL;
		int m_FreezeTicks = 0;
		int m_ReloadTicks = 0;
		int m_AttackTick = -100;
		float m_WalkTime = 0.0f;
		bool m_Grounded = false;
		float m_Alpha = 1.0f;

		// Emoticon & speech bubble
		int m_Emoticon = -1;
		float m_EmoticonTimer = 0.0f;
		float m_EmoticonDuration = 1.8f;
		char m_aSpeech[48] = {};
		float m_SpeechTimer = 0.0f;
		float m_SpeechDuration = 2.4f;
	};

	struct SProjectile
	{
		int m_OwnerId = 0;
		int m_Weapon = WEAPON_GRENADE;
		vec2 m_StartPos = vec2(0.0f, 0.0f);
		vec2 m_Dir = vec2(1.0f, 0.0f);
		vec2 m_Pos = vec2(0.0f, 0.0f);
		vec2 m_PrevPos = vec2(0.0f, 0.0f);
		int m_StartTick = 0;
		int m_LifeTicks = 100;
	};

	struct SParticle
	{
		enum EKind
		{
			PART_AIRJUMP = 0,
			PART_SMOKE,
			PART_EXPLOSION,
			PART_HIT,
			PART_LASER,
			PART_ICE
		};

		EKind m_Kind = PART_SMOKE;
		vec2 m_Pos = vec2(0.0f, 0.0f);
		vec2 m_Pos2 = vec2(0.0f, 0.0f); // velocity or laser end
		ColorRGBA m_Color = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
		float m_Age = 0.0f;
		float m_Life = 0.45f;
		float m_Size = 24.0f;
		float m_Rot = 0.0f;
		float m_RotSpeed = 0.0f;
	};

	// Real DDNet tileset textures loaded from data/mapres/
	bool m_TexturesLoaded = false;
	IGraphics::CTextureHandle m_TexGrass;
	IGraphics::CTextureHandle m_TexWinter;
	IGraphics::CTextureHandle m_TexJungle;
	IGraphics::CTextureHandle m_TexDesert;
	IGraphics::CTextureHandle m_TexUnhookable;
	IGraphics::CTextureHandle m_TexFreeze;
	IGraphics::CTextureHandle m_TexEntities;

	// Real 50Hz DDNet physics world
	static constexpr int MAP_W = 44;
	static constexpr int MAP_H = 26;
	static constexpr float TILE_WORLD = 32.0f;
	static constexpr float TICK_DT = 1.0f / 50.0f;

	std::vector<CTile> m_vMapTiles;
	CCollision m_Collision;
	CWorldCore m_World;
	CTeamsCore m_Teams;
	CTuningParams m_Tuning;

	std::vector<STileVisual> m_vTileVisuals;
	std::vector<SActor> m_vActors;
	std::vector<SProjectile> m_vProjectiles;
	std::vector<SParticle> m_vParticles;

	// Director state
	bool m_Initialized = false;
	ESequence m_CurrentSeq = SEQ_CHILL_VISIT;
	ETheme m_Theme = THEME_GRASS;
	ETransition m_Transition = TRANS_WAVE_LR;
	int m_Variant = 0;
	int m_Tick = 0;
	int m_MaxTicks = 450; // 9 seconds @ 50Hz
	float m_TickAccum = 0.0f;
	uint32_t m_RngState = 0x9E3779B9u;
	uint32_t m_TriggeredEvents = 0;
	std::vector<ESequence> m_vBag;

	// Camera & screen transform (world units -> screen pixels)
	vec2 m_CamPos = vec2(0.0f, 0.0f);
	vec2 m_CamTarget = vec2(0.0f, 0.0f);
	vec2 m_ViewportCenter = vec2(0.0f, 0.0f);
	vec2 m_ViewportHalf = vec2(1.0f, 1.0f);
	float m_Zoom = 0.72f; // screen px per world unit (32 world units * 0.72 = ~23px/tile)
	float m_SafeLeft = 0.0f;
	CUIRect m_Screen = {};

	// Telemetry for headless checks
	SSeqStats m_Stats;

	// Helpers
	void EnsureTextures();
	float Rand01();
	int RandInt(int MinVal, int MaxVal);
	bool TriggerOnce(int Bit);
	void NextSequence();
	void StartSequence(ESequence Seq);

	// Map grid authoring & real DDNet automapping
	void ClearMap();
	void FillRect(int x0, int y0, int x1, int y1, unsigned char TileType);
	unsigned char TileAt(int gx, int gy) const;
	void BakeAutomap();
	SActor &SpawnActor(int Id, vec2 TilePos, bool IsPlayer, const char *pSkin, int Weapon);

	// Sequence builders (real map geometry + initial actor spawns)
	void BuildChillVisit();
	void BuildParkourGrenade();
	void BuildArenaClash();
	void BuildHookFlow();
	void BuildFreezeRescue();
	void BuildWallClimb();
	void BuildLaserDuel();
	void BuildDummyHammerfly();
	void BuildRocketChain();

	// 50Hz real physics simulation & AI input drivers
	void StepPhysicsTick();
	CNetObj_PlayerInput DriveChillVisit(SActor &A);
	CNetObj_PlayerInput DriveParkourGrenade(SActor &A);
	CNetObj_PlayerInput DriveArenaClash(SActor &A);
	CNetObj_PlayerInput DriveHookFlow(SActor &A);
	CNetObj_PlayerInput DriveFreezeRescue(SActor &A);
	CNetObj_PlayerInput DriveWallClimb(SActor &A);
	CNetObj_PlayerInput DriveLaserDuel(SActor &A);
	CNetObj_PlayerInput DriveDummyHammerfly(SActor &A);
	CNetObj_PlayerInput DriveRocketChain(SActor &A);

	void FireWeapon(SActor &A, vec2 AimDir);
	void ExplodeAt(vec2 Pos, int OwnerId);
	void StepProjectiles();
	void UpdateParticlesAndOverlays(float Dt);

	void Say(SActor &A, const char *pText, float Duration = 2.4f);
	void EmoteBubble(SActor &A, int Emoticon, float Duration = 1.9f);
	void SpawnParticle(SParticle::EKind Kind, vec2 Pos, vec2 Pos2, ColorRGBA Color, float Life, float Size, float RotSpeed = 0.0f);

	// Rendering helpers
	vec2 WorldToScreen(vec2 WorldPos) const;
	float VignetteAlpha(vec2 ScreenPos) const;
	IGraphics::CTextureHandle ThemeTexture() const;
	CTeeRenderInfo BuildTeeInfo(const SActor &A, float Size) const;

	void DrawTiles(float MasterAlpha, float BuildT, float DissolveT);
	void DrawHooks(float MasterAlpha, float IntraTick);
	void DrawProjectiles(float MasterAlpha, float IntraTick);
	void DrawActors(float MasterAlpha, float IntraTick);
	void DrawParticles(float MasterAlpha);
	void DrawOverlays(float MasterAlpha, float IntraTick);
	void DrawSpeechBubble(vec2 ScreenPos, const char *pText, float Alpha, float PopScale);
};

#endif // GAME_CLIENT_NULL_STAGE_H
