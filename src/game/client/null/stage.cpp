#include "stage.h"

#include <base/color.h>
#include <base/math.h>
#include <base/mem.h>
#include <base/str.h>
#include <base/time.h>

#if !defined(NULL_STAGE_HEADLESS)
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/client_data.h>
#include <game/client/animstate.h>
#include <game/client/gameclient.h>
#include <game/client/null/style.h>
#include <game/client/ui.h>
#endif

#include <generated/protocol.h>

#include <algorithm>
#include <cmath>

namespace {

float SmoothStep(float Edge0, float Edge1, float x)
{
	const float t = std::clamp((x - Edge0) / std::max(0.0001f, Edge1 - Edge0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

float EaseOutBack(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	constexpr float c1 = 1.45f;
	constexpr float c3 = c1 + 1.0f;
	const float u = t - 1.0f;
	return 1.0f + c3 * u * u * u + c1 * u * u;
}

CNetObj_PlayerInput MakeInput(int Dir, bool Jump, bool Hook, bool Fire, vec2 AimWorld, int Weapon)
{
	CNetObj_PlayerInput In;
	mem_zero(&In, sizeof(In));
	In.m_Direction = Dir;
	In.m_Jump = Jump ? 1 : 0;
	In.m_Hook = Hook ? 1 : 0;
	In.m_Fire = Fire ? 1 : 0;
	if(length(AimWorld) < 0.01f)
		AimWorld = vec2(200.0f, 0.0f);
	else
		AimWorld = normalize(AimWorld) * 200.0f;
	In.m_TargetX = round_to_int(AimWorld.x);
	In.m_TargetY = round_to_int(AimWorld.y);
	In.m_WantedWeapon = Weapon + 1;
	return In;
}

} // namespace

#if !defined(NULL_STAGE_HEADLESS)
void CNullStage::OnInit()
{
	EnsureTextures();
}

void CNullStage::OnShutdown()
{
	if(m_TexturesLoaded && Graphics())
	{
		Graphics()->UnloadTexture(&m_TexGrass);
		Graphics()->UnloadTexture(&m_TexWinter);
		Graphics()->UnloadTexture(&m_TexJungle);
		Graphics()->UnloadTexture(&m_TexDesert);
		Graphics()->UnloadTexture(&m_TexUnhookable);
		Graphics()->UnloadTexture(&m_TexFreeze);
		Graphics()->UnloadTexture(&m_TexEntities);
		m_TexturesLoaded = false;
	}
}

void CNullStage::EnsureTextures()
{
	if(m_TexturesLoaded || !Graphics())
		return;
	m_TexGrass = Graphics()->LoadTexture("mapres/grass_main.png", IStorage::TYPE_ALL);
	m_TexWinter = Graphics()->LoadTexture("mapres/winter_main.png", IStorage::TYPE_ALL);
	m_TexJungle = Graphics()->LoadTexture("mapres/jungle_main.png", IStorage::TYPE_ALL);
	m_TexDesert = Graphics()->LoadTexture("mapres/desert_main.png", IStorage::TYPE_ALL);
	m_TexUnhookable = Graphics()->LoadTexture("mapres/generic_unhookable.png", IStorage::TYPE_ALL);
	m_TexFreeze = Graphics()->LoadTexture("mapres/ddmax_freeze.png", IStorage::TYPE_ALL);
	m_TexEntities = Graphics()->LoadTexture("mapres/entities.png", IStorage::TYPE_ALL);
	m_TexturesLoaded = true;
}
#else
void CNullStage::OnInit() {}
void CNullStage::OnShutdown() {}
void CNullStage::EnsureTextures() {}
#endif

float CNullStage::Rand01()
{
	uint32_t x = m_RngState;
	x ^= x << 13u;
	x ^= x >> 17u;
	x ^= x << 5u;
	m_RngState = x;
	return (float)(x & 0x00ffffffu) / (float)0x01000000;
}

int CNullStage::RandInt(int MinVal, int MaxVal)
{
	if(MaxVal <= MinVal)
		return MinVal;
	return MinVal + (int)(Rand01() * (float)(MaxVal - MinVal + 1));
}

bool CNullStage::TriggerOnce(int Bit)
{
	const uint32_t Mask = 1u << (unsigned)Bit;
	if(m_TriggeredEvents & Mask)
		return false;
	m_TriggeredEvents |= Mask;
	return true;
}

void CNullStage::Reset()
{
	m_Initialized = false;
	m_vBag.clear();
	m_vTileVisuals.clear();
	m_vActors.clear();
	m_vProjectiles.clear();
	m_vParticles.clear();
	m_Tick = 0;
	m_TickAccum = 0.0f;
	m_TriggeredEvents = 0;
}

void CNullStage::ClearMap()
{
	m_vMapTiles.assign(MAP_W * MAP_H, CTile{TILE_AIR, 0, 0, 0});
	m_vTileVisuals.clear();
	m_vActors.clear();
	m_vProjectiles.clear();
	m_vParticles.clear();
	m_Teams.Reset();
	for(auto &pC : m_World.m_apCharacters)
		pC = nullptr;
}

void CNullStage::FillRect(int x0, int y0, int x1, int y1, unsigned char TileType)
{
	x0 = std::clamp(x0, 0, MAP_W - 1);
	y0 = std::clamp(y0, 0, MAP_H - 1);
	x1 = std::clamp(x1, 0, MAP_W - 1);
	y1 = std::clamp(y1, 0, MAP_H - 1);
	for(int y = y0; y <= y1; y++)
	{
		for(int x = x0; x <= x1; x++)
		{
			m_vMapTiles[y * MAP_W + x].m_Index = TileType;
		}
	}
}

unsigned char CNullStage::TileAt(int gx, int gy) const
{
	if(gx < 0 || gy < 0 || gx >= MAP_W || gy >= MAP_H)
		return TILE_AIR;
	return m_vMapTiles[gy * MAP_W + gx].m_Index;
}

void CNullStage::BakeAutomap()
{
	m_Collision.InitGrid(MAP_W, MAP_H, m_vMapTiles.data());
	m_vTileVisuals.clear();

	// Compute bounds of non-empty tiles for normalized stagger delays
	int MinX = MAP_W, MaxX = 0, MinY = MAP_H, MaxY = 0;
	for(int y = 0; y < MAP_H; y++)
	{
		for(int x = 0; x < MAP_W; x++)
		{
			if(TileAt(x, y) != TILE_AIR)
			{
				MinX = std::min(MinX, x);
				MaxX = std::max(MaxX, x);
				MinY = std::min(MinY, y);
				MaxY = std::max(MaxY, y);
			}
		}
	}
	const float SpanX = std::max(1.0f, (float)(MaxX - MinX));
	const float MidX = 0.5f * (MinX + MaxX);
	const float MidY = 0.5f * (MinY + MaxY);
	const float MaxRad = std::max(1.0f, std::sqrt(SpanX * SpanX * 0.25f + (MaxY - MinY) * (MaxY - MinY) * 0.25f));

	const auto SameGroup = [&](int gx, int gy, unsigned char Kind) {
		const unsigned char t = TileAt(gx, gy);
		if(Kind == TILE_SOLID)
			return t == TILE_SOLID;
		return t == Kind;
	};

	for(int y = 0; y < MAP_H; y++)
	{
		for(int x = 0; x < MAP_W; x++)
		{
			const unsigned char Kind = TileAt(x, y);
			if(Kind == TILE_AIR)
				continue;

			STileVisual V;
			V.m_Gx = x;
			V.m_Gy = y;
			V.m_TileType = Kind;
			V.m_Flags = 0;

			const bool Up = SameGroup(x, y - 1, Kind);
			const bool Down = SameGroup(x, y + 1, Kind);
			const bool Left = SameGroup(x - 1, y, Kind);
			const bool Right = SameGroup(x + 1, y, Kind);
			const bool UpLeft = SameGroup(x - 1, y - 1, Kind);
			const bool UpRight = SameGroup(x + 1, y - 1, Kind);
			const bool DownLeft = SameGroup(x - 1, y + 1, Kind);
			const bool DownRight = SameGroup(x + 1, y + 1, Kind);
			const uint32_t TileHash = (uint32_t)(x * 73856093u ^ y * 19349663u);

			if(Kind == TILE_SOLID)
			{
				if(m_Theme == THEME_WINTER)
				{
					// Exact winter_main.rules mapping
					if(!Up && !Down)
					{
						if(!Left)
							V.m_TexIndex = 112;
						else if(!Right)
							V.m_TexIndex = 116;
						else
							V.m_TexIndex = (TileHash % 3 == 0) ? 113 : ((TileHash % 3 == 1) ? 114 : 115);
					}
					else if(!Up && !Left)
						V.m_TexIndex = 16;
					else if(!Up && !Right)
						V.m_TexIndex = 20;
					else if(!Down && !Left)
						V.m_TexIndex = 96;
					else if(!Down && !Right)
						V.m_TexIndex = 100;
					else if(!Up)
						V.m_TexIndex = (TileHash % 3 == 0) ? 17 : ((TileHash % 3 == 1) ? 18 : 19);
					else if(!Down)
						V.m_TexIndex = (TileHash % 3 == 0) ? 98 : ((TileHash % 3 == 1) ? 99 : 97);
					else if(!Left)
						V.m_TexIndex = 2;
					else if(!Right)
					{
						V.m_TexIndex = 2;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else if(!UpRight)
						V.m_TexIndex = 3;
					else if(!UpLeft)
						V.m_TexIndex = 4;
					else if(!DownRight)
						V.m_TexIndex = 7;
					else if(!DownLeft)
						V.m_TexIndex = 8;
					else
						V.m_TexIndex = 1;
				}
				else if(m_Theme == THEME_DESERT)
				{
					// Exact desert_main.rules mapping (distinct edge & corner indices!)
					if(!Up && !Left)
						V.m_TexIndex = 32;
					else if(!Up && !Right)
						V.m_TexIndex = 33;
					else if(!Down && !Right)
						V.m_TexIndex = 34;
					else if(!Down && !Left)
						V.m_TexIndex = 35;
					else if(!Up)
						V.m_TexIndex = 16;
					else if(!Right)
						V.m_TexIndex = 17;
					else if(!Down)
						V.m_TexIndex = 18;
					else if(!Left)
						V.m_TexIndex = 19;
					else if(!UpLeft)
						V.m_TexIndex = 48;
					else if(!UpRight)
						V.m_TexIndex = 49;
					else if(!DownRight)
						V.m_TexIndex = 50;
					else if(!DownLeft)
						V.m_TexIndex = 51;
					else
						V.m_TexIndex = (TileHash % 14 == 0) ? 2 : ((TileHash % 14 == 1) ? 3 : 1);
				}
				else if(m_Theme == THEME_JUNGLE)
				{
					// Exact jungle_main.rules mapping (uses XFLIP for left edges & corners)
					if(!Up && !Right)
						V.m_TexIndex = 5;
					else if(!Up && !Left)
					{
						V.m_TexIndex = 5;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else if(!Down && !Right)
						V.m_TexIndex = 37;
					else if(!Down && !Left)
					{
						V.m_TexIndex = 37;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else if(!Up)
						V.m_TexIndex = 16;
					else if(!Right)
						V.m_TexIndex = 21;
					else if(!Left)
					{
						V.m_TexIndex = 21;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else if(!Down)
						V.m_TexIndex = 52;
					else if(!UpLeft)
						V.m_TexIndex = 48;
					else if(!UpRight)
					{
						V.m_TexIndex = 48;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else if(!DownLeft)
						V.m_TexIndex = 54;
					else if(!DownRight)
					{
						V.m_TexIndex = 54;
						V.m_Flags = TILEFLAG_XFLIP;
					}
					else
						V.m_TexIndex = 1;
				}
				else
				{
					// Exact grass_main.rules mapping
					if(!Up && !Left)
						V.m_TexIndex = 4;
					else if(!Up && !Right)
						V.m_TexIndex = 5;
					else if(!Down && !Left)
						V.m_TexIndex = 36;
					else if(!Down && !Right)
						V.m_TexIndex = 37;
					else if(!Up)
						V.m_TexIndex = 16;
					else if(!Down)
						V.m_TexIndex = 52;
					else if(!Left)
						V.m_TexIndex = 20;
					else if(!Right)
						V.m_TexIndex = 21;
					else if(!UpLeft)
						V.m_TexIndex = 48;
					else if(!UpRight)
						V.m_TexIndex = 49;
					else if(!DownRight)
						V.m_TexIndex = 53;
					else if(!DownLeft)
						V.m_TexIndex = 54;
					else
						V.m_TexIndex = 1;
				}
			}
			else if(Kind == TILE_NOHOOK)
			{
				V.m_TexIndex = (TileHash % 4 == 0) ? 17 : 16; // generic_unhookable.png metallic tile
			}
			else if(Kind == TILE_FREEZE)
			{
				// Exact ddmax_freeze.rules rounded corners & caps
				if(!Up && !Down && !Left && !Right)
					V.m_TexIndex = 20;
				else if(!Up && !Left && !Right)
					V.m_TexIndex = 17;
				else if(!Up && !Right && !Down)
				{
					V.m_TexIndex = 17;
					V.m_Flags = TILEFLAG_ROTATE;
				}
				else if(!Down && !Right && !Left)
				{
					V.m_TexIndex = 17;
					V.m_Flags = TILEFLAG_XFLIP | TILEFLAG_YFLIP;
				}
				else if(!Up && !Left && !Down)
				{
					V.m_TexIndex = 17;
					V.m_Flags = TILEFLAG_ROTATE | TILEFLAG_XFLIP | TILEFLAG_YFLIP;
				}
				else if(!Up && !Left && !UpLeft)
					V.m_TexIndex = 16;
				else if(!Up && !Right && !UpRight)
				{
					V.m_TexIndex = 16;
					V.m_Flags = TILEFLAG_ROTATE;
				}
				else if(!Down && !Right && !DownRight)
				{
					V.m_TexIndex = 16;
					V.m_Flags = TILEFLAG_XFLIP | TILEFLAG_YFLIP;
				}
				else if(!Down && !Left && !DownLeft)
				{
					V.m_TexIndex = 16;
					V.m_Flags = TILEFLAG_ROTATE | TILEFLAG_XFLIP | TILEFLAG_YFLIP;
				}
				else
					V.m_TexIndex = 1;
			}
			else if(Kind == TILE_UNFREEZE)
			{
				V.m_TexIndex = TILE_UNFREEZE;
			}

			if(m_Transition == TRANS_RADIAL)
			{
				const float d = std::sqrt((x - MidX) * (x - MidX) + (y - MidY) * (y - MidY));
				V.m_Delay = std::clamp(d / MaxRad, 0.0f, 1.0f);
			}
			else
			{
				V.m_Delay = std::clamp((float)(x - MinX) / SpanX, 0.0f, 1.0f);
			}

			const float Ang = Rand01() * 2.0f * pi;
			const float Mag = 1.2f + Rand01() * 1.8f;
			V.m_Scatter = vec2(std::cos(Ang) * Mag, std::sin(Ang) * Mag);
			m_vTileVisuals.push_back(V);
		}
	}
}

CNullStage::SActor &CNullStage::SpawnActor(int Id, vec2 TilePos, bool IsPlayer, const char *pSkin, int Weapon)
{
	if((int)m_vActors.size() <= Id)
		m_vActors.resize(Id + 1);
	SActor &A = m_vActors[Id];
	A = SActor{};
	A.m_Id = Id;
	A.m_Active = true;
	A.m_IsPlayer = IsPlayer;
	A.m_pSkinName = pSkin;
	A.m_Weapon = Weapon;
	A.m_Core.Init(&m_World, &m_Collision, &m_Teams);
	A.m_Core.Reset();
	A.m_Core.m_Id = Id;
	A.m_Core.m_Tuning = m_Tuning;
	A.m_Core.m_Pos = TilePos * TILE_WORLD;
	A.m_Core.m_Vel = vec2(0.0f, 0.0f);
	A.m_Core.m_Jumps = 2;
	A.m_Core.m_ActiveWeapon = Weapon;
	A.m_PrevPos = A.m_Core.m_Pos;
	A.m_PrevHookPos = A.m_Core.m_Pos;
	return A;
}

void CNullStage::NextSequence()
{
	if(m_vBag.empty())
	{
		for(int i = 0; i < NUM_SEQUENCES; i++)
			m_vBag.push_back((ESequence)i);
		for(int i = (int)m_vBag.size() - 1; i > 0; i--)
		{
			const int j = RandInt(0, i);
			std::swap(m_vBag[i], m_vBag[j]);
		}
		if(m_Initialized && m_vBag.back() == m_CurrentSeq && m_vBag.size() > 1)
			std::swap(m_vBag.back(), m_vBag.front());
	}
	const ESequence Seq = m_vBag.back();
	m_vBag.pop_back();
	StartSequence(Seq);
}

void CNullStage::StartSequence(ESequence Seq)
{
	m_Initialized = true;
	m_CurrentSeq = Seq;
	m_Tick = 0;
	m_TickAccum = 0.0f;
	m_TriggeredEvents = 0;
	m_Variant = RandInt(0, 2);
	m_Stats = SSeqStats{};

	ClearMap();

	switch(Seq)
	{
	case SEQ_CHILL_VISIT:
		BuildChillVisit();
		break;
	case SEQ_PARKOUR_GRENADE:
		BuildParkourGrenade();
		break;
	case SEQ_ARENA_CLASH:
		BuildArenaClash();
		break;
	case SEQ_HOOK_FLOW:
		BuildHookFlow();
		break;
	case SEQ_FREEZE_RESCUE:
		BuildFreezeRescue();
		break;
	case SEQ_WALL_CLIMB:
		BuildWallClimb();
		break;
	case SEQ_LASER_DUEL:
		BuildLaserDuel();
		break;
	case SEQ_DUMMY_HAMMERFLY:
		BuildDummyHammerfly();
		break;
	case SEQ_ROCKET_CHAIN:
		BuildRocketChain();
		break;
	default:
		BuildChillVisit();
		break;
	}

	// Register active cores in m_World AFTER m_vActors has finished resizing (stable pointers!)
	for(SActor &A : m_vActors)
	{
		A.m_Core.SetCoreWorld(&m_World, &m_Collision, &m_Teams);
		if(A.m_Active && A.m_Id >= 0 && A.m_Id < MAX_CLIENTS)
			m_World.m_apCharacters[A.m_Id] = &A.m_Core;
	}
}

void CNullStage::BuildChillVisit()
{
	m_Theme = (m_Variant == 1) ? THEME_JUNGLE : THEME_GRASS;
	m_Transition = (ETransition)RandInt(0, 3);
	m_MaxTicks = 440; // 8.8s

	// Cozy grassy main island (3 tiles thick so grass_main edges & corners look authentic)
	FillRect(16, 16, 28, 18, TILE_SOLID);
	// Overhead hookable rock blocks on left & right for genuine swing entry/exit
	FillRect(15, 9, 17, 10, TILE_SOLID);
	FillRect(27, 9, 29, 10, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(1);
	SActor &P = SpawnActor(0, vec2(11.0f, 13.0f), true, "default", WEAPON_HAMMER);
	P.m_Core.m_Vel = vec2(9.2f, -3.5f);

	m_CamPos = vec2(22.0f, 14.2f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildParkourGrenade()
{
	m_Theme = (m_Variant % 2 == 0) ? THEME_WINTER : THEME_GRASS;
	m_Transition = TRANS_WAVE_LR;
	m_MaxTicks = 500; // 10.0s

	// Start platform (left)
	FillRect(7, 17, 13, 19, TILE_SOLID);
	// Freeze pit under the hook gap
	FillRect(14, 19, 20, 20, TILE_FREEZE);
	FillRect(14, 21, 20, 21, TILE_NOHOOK);
	// Overhead hookable block over the freeze pit
	FillRect(17, 10, 20, 11, TILE_SOLID);
	// Mid island (launch pad for the real grenade rocket-jump!)
	FillRect(21, 16, 26, 18, TILE_SOLID);
	// Right freeze pit
	FillRect(27, 19, 31, 20, TILE_FREEZE);
	// High victory platform (5 tiles above mid island â€” requires real grenade boost + airjump)
	FillRect(28, 11, 38, 13, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(1);
	SActor &P = SpawnActor(0, vec2(9.0f, 16.0f), true, "default", WEAPON_GRENADE);
	P.m_Core.m_Vel = vec2(3.0f, 0.0f);

	m_CamPos = vec2(14.0f, 15.0f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildArenaClash()
{
	m_Theme = (m_Variant % 2 == 0) ? THEME_DESERT : THEME_JUNGLE;
	m_Transition = TRANS_RADIAL;
	m_MaxTicks = 500; // 10.0s

	// Center arena floor
	FillRect(15, 16, 28, 18, TILE_SOLID);
	// Freeze pits flanking both sides with solid containment walls
	FillRect(10, 17, 14, 18, TILE_FREEZE);
	FillRect(10, 19, 14, 19, TILE_SOLID);
	FillRect(9, 10, 9, 19, TILE_NOHOOK);
	FillRect(29, 16, 33, 18, TILE_FREEZE);
	FillRect(29, 19, 33, 19, TILE_SOLID);
	FillRect(34, 10, 34, 19, TILE_NOHOOK);
	// Upper center perch + hook ceilings
	FillRect(20, 11, 23, 12, TILE_SOLID);
	FillRect(13, 9, 15, 10, TILE_SOLID);
	FillRect(28, 9, 30, 10, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(3);
	SActor &RivalA = SpawnActor(0, vec2(17.5f, 15.0f), false, "bluekitty", WEAPON_HAMMER);
	RivalA.m_Emote = EMOTE_ANGRY;
	SActor &RivalB = SpawnActor(1, vec2(26.0f, 15.0f), false, "redbopp", WEAPON_HAMMER);
	RivalB.m_Emote = EMOTE_ANGRY;
	// Player drops in from above at tick 175
	SActor &Player = SpawnActor(2, vec2(21.5f, 6.0f), true, "default", WEAPON_HAMMER);
	Player.m_Active = false;
	Player.m_Alpha = 0.0f;

	m_CamPos = vec2(22.0f, 14.5f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildHookFlow()
{
	m_Theme = THEME_WINTER;
	m_Transition = TRANS_DROP;
	m_MaxTicks = 420; // 8.4s

	// Floorless freeze bed far below
	FillRect(7, 20, 37, 21, TILE_FREEZE);
	// Three spaced overhead winter islands for chained pendulum swinging
	FillRect(13, 9, 16, 10, TILE_SOLID);
	FillRect(21, 8, 24, 9, TILE_SOLID);
	FillRect(29, 9, 32, 10, TILE_SOLID);
	// Ending landing ledge far right
	FillRect(33, 14, 40, 16, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(1);
	SActor &P = SpawnActor(0, vec2(8.5f, 13.5f), true, "default", WEAPON_HAMMER);
	P.m_Core.m_Vel = vec2(9.5f, -3.5f);

	m_CamPos = vec2(14.0f, 13.5f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildFreezeRescue()
{
	m_Theme = THEME_GRASS;
	m_Transition = TRANS_WAVE_LR;
	m_MaxTicks = 470; // 9.4s

	// Safe grassy island on the left
	FillRect(11, 16, 22, 18, TILE_SOLID);
	// Freeze pool on the right with solid basin underneath
	FillRect(24, 17, 29, 17, TILE_FREEZE);
	FillRect(23, 18, 30, 19, TILE_SOLID);
	FillRect(30, 15, 31, 19, TILE_SOLID);
	// Overhead block for quick approach
	FillRect(21, 10, 23, 11, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(2);
	SActor &Buddy = SpawnActor(0, vec2(26.5f, 16.5f), false, "twinbop", WEAPON_HAMMER);
	Buddy.m_FreezeTicks = 250;
	Buddy.m_Emote = EMOTE_SURPRISE;

	SActor &Player = SpawnActor(1, vec2(12.5f, 15.0f), true, "default", WEAPON_HAMMER);
	Player.m_Core.m_Vel = vec2(4.0f, 0.0f);

	m_CamPos = vec2(21.5f, 15.0f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildWallClimb()
{
	m_Theme = (m_Variant % 2 == 0) ? THEME_JUNGLE : THEME_GRASS;
	m_Transition = TRANS_DROP;
	m_MaxTicks = 480; // 9.6s

	// Entry floor on the left leading into a vertical wall-hook chimney
	FillRect(10, 18, 17, 20, TILE_SOLID);
	// Left chimney wall
	FillRect(16, 8, 17, 15, TILE_SOLID);
	// Freeze hazard at the very bottom of the chimney
	FillRect(18, 20, 22, 21, TILE_FREEZE);
	FillRect(18, 22, 22, 22, TILE_SOLID);
	// Right chimney wall
	FillRect(23, 10, 24, 21, TILE_SOLID);
	// Summit balcony at the top right
	FillRect(24, 9, 32, 11, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(1);
	SActor &P = SpawnActor(0, vec2(12.0f, 17.0f), true, "default", WEAPON_HAMMER);
	P.m_Core.m_Vel = vec2(5.0f, 0.0f);

	m_CamPos = vec2(20.0f, 15.5f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildLaserDuel()
{
	m_Theme = THEME_DESERT;
	m_Transition = TRANS_RADIAL;
	m_MaxTicks = 510; // 10.2s

	// Two-tier desert arena with a central freeze trench and bounce walls
	FillRect(10, 16, 18, 18, TILE_SOLID);
	FillRect(24, 16, 32, 18, TILE_SOLID);
	// Central freeze pit with solid floor beneath
	FillRect(19, 17, 23, 18, TILE_FREEZE);
	FillRect(19, 19, 23, 20, TILE_SOLID);
	// Overhead desert bridge & laser bounce pillars
	FillRect(19, 10, 23, 11, TILE_SOLID);
	FillRect(9, 9, 10, 18, TILE_SOLID);
	FillRect(32, 9, 33, 18, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(2);
	SActor &Player = SpawnActor(0, vec2(13.5f, 15.0f), true, "default", WEAPON_LASER);
	SActor &Rival = SpawnActor(1, vec2(28.5f, 15.0f), false, "warpaint", WEAPON_GRENADE);
	Rival.m_Emote = EMOTE_ANGRY;

	m_CamPos = vec2(21.0f, 14.5f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildDummyHammerfly()
{
	m_Theme = THEME_WINTER;
	m_Transition = TRANS_WAVE_LR;
	m_MaxTicks = 480; // 9.6s

	// Left icy launch island
	FillRect(8, 17, 15, 19, TILE_SOLID);
	// Huge freeze chasm across the middle
	FillRect(16, 20, 27, 21, TILE_FREEZE);
	// High winter tower on the far right (reachable by real 2-tee hammerfly!)
	FillRect(26, 11, 36, 13, TILE_SOLID);
	FillRect(27, 14, 35, 15, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(2);
	// Actor 0: Player (bottom flyer delivering real upward hammer hits)
	SpawnActor(0, vec2(12.2f, 16.0f), true, "default", WEAPON_HAMMER);
	// Actor 1: Dummy / partner (starts directly above Flyer on the launch hop for genuine vertical hammerfly!)
	SpawnActor(1, vec2(12.8f, 14.4f), false, "cammo", WEAPON_HAMMER);

	m_CamPos = vec2(16.0f, 15.0f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::BuildRocketChain()
{
	m_Theme = (m_Variant % 2 == 0) ? THEME_DESERT : THEME_GRASS;
	m_Transition = TRANS_SCATTER;
	m_MaxTicks = 500; // 10.0s

	// Speedrun horizontal chain: launch pad -> mid high step -> overhead hook -> summit finish
	FillRect(5, 17, 11, 19, TILE_SOLID);
	FillRect(12, 19, 16, 20, TILE_FREEZE);
	// Mid elevated island (reached by 1st real grenade boost)
	FillRect(16, 13, 21, 15, TILE_SOLID);
	// Freeze trench 2 + overhead hook block
	FillRect(22, 19, 29, 20, TILE_FREEZE);
	FillRect(24, 7, 26, 8, TILE_SOLID);
	// High finish platform (reached by 2nd real grenade boost + hook)
	FillRect(29, 10, 38, 12, TILE_SOLID);
	BakeAutomap();

	m_vActors.reserve(1);
	SActor &P = SpawnActor(0, vec2(7.0f, 16.0f), true, "default", WEAPON_GRENADE);
	P.m_Core.m_Vel = vec2(4.0f, 0.0f);

	m_CamPos = vec2(12.0f, 15.5f) * TILE_WORLD;
	m_CamTarget = m_CamPos;
}

void CNullStage::Say(SActor &A, const char *pText, float Duration)
{
	str_copy(A.m_aSpeech, pText, sizeof(A.m_aSpeech));
	A.m_SpeechTimer = 0.001f;
	A.m_SpeechDuration = Duration;
}

void CNullStage::EmoteBubble(SActor &A, int Emoticon, float Duration)
{
	A.m_Emoticon = Emoticon;
	A.m_EmoticonTimer = 0.001f;
	A.m_EmoticonDuration = Duration;
}

void CNullStage::SpawnParticle(SParticle::EKind Kind, vec2 Pos, vec2 Pos2, ColorRGBA Color, float Life, float Size, float RotSpeed)
{
	SParticle P;
	P.m_Kind = Kind;
	P.m_Pos = Pos;
	P.m_Pos2 = Pos2;
	P.m_Color = Color;
	P.m_Age = 0.0f;
	P.m_Life = Life;
	P.m_Size = Size;
	P.m_Rot = Rand01() * 2.0f * pi;
	P.m_RotSpeed = RotSpeed;
	m_vParticles.push_back(P);
}

void CNullStage::FireWeapon(SActor &A, vec2 AimDir)
{
	if(A.m_ReloadTicks > 0 || A.m_FreezeTicks > 0)
		return;
	if(length(AimDir) < 0.01f)
		AimDir = vec2(1.0f, 0.0f);
	else
		AimDir = normalize(AimDir);

	A.m_AttackTick = m_Tick;

	if(A.m_Weapon == WEAPON_HAMMER)
	{
		A.m_ReloadTicks = 12;
		const vec2 HitPos = A.m_Core.m_Pos + AimDir * 24.0f;
		bool HitAny = false;
		for(SActor &Other : m_vActors)
		{
			if(!Other.m_Active || Other.m_Id == A.m_Id)
				continue;
			const float Dist = distance(Other.m_Core.m_Pos, A.m_Core.m_Pos);
			if(Dist < 28.0f * 2.35f)
			{
				vec2 Dir = (Dist > 0.1f) ? (Other.m_Core.m_Pos - A.m_Core.m_Pos) / Dist : AimDir;
				// Authentic DDNet hammer knockback + unfreeze
				Other.m_Core.m_Vel += normalize(Dir + vec2(0.0f, -0.25f)) * 13.5f;
				if(Other.m_FreezeTicks > 0)
				{
					Other.m_FreezeTicks = 0;
					m_Stats.m_TargetRescued = true;
				}
				HitAny = true;
				m_Stats.m_HammerHit = true;
			}
		}
		if(HitAny)
		{
			SpawnParticle(SParticle::PART_HIT, HitPos, vec2(0.0f, 0.0f), ColorRGBA(1.0f, 0.92f, 0.72f, 1.0f), 0.30f, 44.0f, 4.0f);
			for(int i = 0; i < 6; i++)
			{
				const float Ang = Rand01() * 2.0f * pi;
				SpawnParticle(SParticle::PART_SMOKE, HitPos, vec2(std::cos(Ang), std::sin(Ang)) * (80.0f + Rand01() * 120.0f), ColorRGBA(1.0f, 0.85f, 0.55f, 0.8f), 0.35f, 16.0f, 2.0f);
			}
		}
	}
	else if(A.m_Weapon == WEAPON_GRENADE)
	{
		A.m_ReloadTicks = 25;
		SProjectile Proj;
		Proj.m_OwnerId = A.m_Id;
		Proj.m_Weapon = WEAPON_GRENADE;
		Proj.m_StartPos = A.m_Core.m_Pos + AimDir * 24.0f;
		Proj.m_Dir = AimDir;
		Proj.m_Pos = Proj.m_StartPos;
		Proj.m_PrevPos = Proj.m_StartPos;
		Proj.m_StartTick = m_Tick;
		Proj.m_LifeTicks = 100;
		m_vProjectiles.push_back(Proj);
	}
	else if(A.m_Weapon == WEAPON_LASER)
	{
		A.m_ReloadTicks = 32;
		m_Stats.m_LaserFired = true;
		vec2 From = A.m_Core.m_Pos;
		vec2 Dir = AimDir;
		for(int Bounce = 0; Bounce < 2; Bounce++)
		{
			vec2 To = From + Dir * 700.0f;
			vec2 Hit, Before;
			const bool HitWall = m_Collision.IntersectLine(From, To, &Hit, &Before) != 0;
			if(HitWall)
				To = Hit;

			// Check hit against other actors along the segment
			for(SActor &Other : m_vActors)
			{
				if(!Other.m_Active || (Bounce == 0 && Other.m_Id == A.m_Id))
					continue;
				vec2 Closest;
				if(closest_point_on_line(From, To, Other.m_Core.m_Pos, Closest) && distance(Closest, Other.m_Core.m_Pos) < 28.0f)
				{
					To = Other.m_Core.m_Pos;
					Other.m_Core.m_Vel += normalize(Dir + vec2(0.0f, -0.2f)) * 7.5f;
					SpawnParticle(SParticle::PART_HIT, To, vec2(0.0f, 0.0f), ColorRGBA(0.55f, 0.88f, 1.0f, 1.0f), 0.28f, 34.0f, 3.0f);
					break;
				}
			}

			SpawnParticle(SParticle::PART_LASER, From, To, ColorRGBA(0.45f, 0.84f, 1.0f, 1.0f), 0.24f, 7.5f);
			if(!HitWall)
				break;

			// Reflect direction off horizontal or vertical surface
			const vec2 ProbeX(Before.x + (Dir.x > 0.0f ? 4.0f : -4.0f), Before.y);
			if(m_Collision.CheckPoint(ProbeX))
				Dir.x = -Dir.x;
			else
				Dir.y = -Dir.y;
			From = Before;
		}
	}
}

void CNullStage::ExplodeAt(vec2 Pos, int OwnerId)
{
	m_Stats.m_GrenadeExploded = true;
	// Real DDNet explosion physics (Radius = 135, Strength = 6.0f)
	constexpr float Radius = 135.0f;
	constexpr float InnerRadius = 48.0f;
	for(SActor &A : m_vActors)
	{
		if(!A.m_Active)
			continue;
		const vec2 Diff = A.m_Core.m_Pos - Pos;
		const float Dist = length(Diff);
		if(Dist < Radius)
		{
			const vec2 ForceDir = (Dist > 0.1f) ? (Diff / Dist) : vec2(0.0f, -1.0f);
			const float Factor = 1.0f - std::clamp((Dist - InnerRadius) / (Radius - InnerRadius), 0.0f, 1.0f);
			const float Strength = m_Tuning.m_ExplosionStrength; // 6.0f real DDNet value
			A.m_Core.m_Vel += ForceDir * (Strength * Factor * 1.15f);
		}
	}

	// Real DDNet explosion & smoke sprites
	SpawnParticle(SParticle::PART_EXPLOSION, Pos, vec2(0.0f, 0.0f), ColorRGBA(1.0f, 0.92f, 0.78f, 1.0f), 0.34f, 140.0f, 1.5f);
	for(int i = 0; i < 10; i++)
	{
		const float Ang = Rand01() * 2.0f * pi;
		const float Spd = 60.0f + Rand01() * 140.0f;
		SpawnParticle(SParticle::PART_SMOKE, Pos, vec2(std::cos(Ang) * Spd, std::sin(Ang) * Spd - 25.0f), ColorRGBA(0.95f, 0.78f, 0.55f, 0.75f), 0.45f + Rand01() * 0.25f, 22.0f + Rand01() * 16.0f, (Rand01() - 0.5f) * 6.0f);
	}
}

void CNullStage::StepProjectiles()
{
	for(size_t i = 0; i < m_vProjectiles.size();)
	{
		SProjectile &P = m_vProjectiles[i];
		P.m_PrevPos = P.m_Pos;
		const float Time = (float)(m_Tick - P.m_StartTick) * TICK_DT;
		const vec2 NextPos = CalcPos(P.m_StartPos, P.m_Dir, m_Tuning.m_GrenadeCurvature, m_Tuning.m_GrenadeSpeed, Time);

		vec2 CollidePos;
		const bool HitWall = m_Collision.IntersectLine(P.m_Pos, NextPos, &CollidePos, nullptr) != 0;
		bool HitActor = false;
		vec2 HitPos = CollidePos;
		if(!HitWall)
		{
			for(const SActor &A : m_vActors)
			{
				if(!A.m_Active || (A.m_Id == P.m_OwnerId && m_Tick - P.m_StartTick < 3))
					continue;
				if(distance(A.m_Core.m_Pos, NextPos) < 28.0f)
				{
					HitActor = true;
					HitPos = NextPos;
					break;
				}
			}
		}

		P.m_Pos = NextPos;
		if((m_Tick % 2) == 0)
			SpawnParticle(SParticle::PART_SMOKE, P.m_Pos, vec2(0.0f, -15.0f), ColorRGBA(0.85f, 0.85f, 0.90f, 0.45f), 0.30f, 14.0f, 1.0f);

		if(HitWall || HitActor || (m_Tick - P.m_StartTick) >= P.m_LifeTicks)
		{
			ExplodeAt(HitWall || HitActor ? HitPos : P.m_Pos, P.m_OwnerId);
			m_vProjectiles.erase(m_vProjectiles.begin() + i);
		}
		else
		{
			i++;
		}
	}
}

// ============================================================================
// REAL 50Hz INPUT DRIVERS FOR EACH SEQUENCE (NO FAKE POSITIONS â€” PURE PHYSICS!)
// ============================================================================

CNetObj_PlayerInput CNullStage::DriveChillVisit(SActor &A)
{
	const vec2 Pos = A.m_Core.m_Pos;
	const float TileX = Pos.x / TILE_WORLD;
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	vec2 Aim(1.0f, 0.0f);

	if(m_Tick < 42)
	{
		// Swing cleanly onto the grassy island via the overhead left block
		const vec2 Anchor = vec2(16.2f, 10.4f) * TILE_WORLD;
		Aim = Anchor - Pos;
		Dir = 1;
		Hook = (m_Tick >= 2 && m_Tick < 26 && TileX < 17.5f);
	}
	else if(m_Tick < 130)
	{
		// Walk toward the middle of the island and settle
		if(TileX < 21.8f)
		{
			Dir = 1;
			Aim = vec2(1.0f, -0.05f);
		}
		else
		{
			Dir = 0;
			Aim = vec2(-1.0f, -0.1f);
		}
	}
	else if(m_Tick < 310)
	{
		// Chill on the island: look around, blink, emote, speech bubble, joyful double-jump!
		Dir = 0;
		const float Look = std::sin((float)(m_Tick - 130) * 0.055f);
		Aim = vec2(Look >= 0.0f ? 1.0f : -1.0f, -0.15f + 0.14f * std::cos((float)m_Tick * 0.04f));
		A.m_Emote = ((m_Tick % 95) > 86) ? EMOTE_BLINK : EMOTE_HAPPY;

		if(m_Tick == 150 && TriggerOnce(0))
		{
			const char *apLines[3] = {"hey.", "nice view.", "ready?"};
			Say(A, apLines[m_Variant % 3], 2.5f);
		}
		if(m_Tick == 185 && TriggerOnce(1))
		{
			const int aEmotes[3] = {EMOTICON_HEARTS, EMOTICON_EYES, EMOTICON_MUSIC};
			EmoteBubble(A, aEmotes[m_Variant % 3], 2.0f);
		}
		// Real ground jump + real mid-air jump!
		if(m_Tick == 240 || m_Tick == 256)
			Jump = true;
	}
	else
	{
		// Sprint right, jump, and hook out off the right overhead block!
		const vec2 ExitAnchor = vec2(28.0f, 10.4f) * TILE_WORLD;
		Dir = 1;
		Aim = ExitAnchor - Pos;
		if(m_Tick == 325 || m_Tick == 352)
			Jump = true;
		Hook = (m_Tick >= 332 && m_Tick < 375 && TileX < 29.5f);
		if(TileX > 28.0f)
			m_Stats.m_ReachedGoal = true;
	}

	return MakeInput(Dir, Jump, Hook, false, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveParkourGrenade(SActor &A)
{
	const vec2 Pos = A.m_Core.m_Pos;
	const float TileX = Pos.x / TILE_WORLD;
	const float TileY = Pos.y / TILE_WORLD;
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, -0.2f);

	const bool ReachedMid = (m_TriggeredEvents & (1u << 1)) != 0;
	const bool ReachedTop = (m_TriggeredEvents & (1u << 4)) != 0;

	if(!ReachedMid)
	{
		if(m_Tick == 18 && TriggerOnce(0))
			Say(A, "watch this", 1.7f);

		Dir = 1;
		const vec2 CeilingAnchor = vec2(18.5f, 11.6f) * TILE_WORLD;
		Aim = CeilingAnchor - Pos;
		if(TileX > 12.2f && A.m_Grounded)
			Jump = true;
		// Real DDNet hook onto the overhead block while crossing the freeze gap, release once swung past x=18.2 or high enough
		if(TileX > 13.0f && TileX < 18.2f && TileY > 13.2f && !A.m_Grounded)
			Hook = true;
		// Airjump near the mid island if slightly low
		if(TileX > 18.6f && TileX < 22.0f && TileY > 14.5f && A.m_Core.m_Vel.y > 0.0f && A.m_Core.m_JumpedTotal == 0)
			Jump = true;

		if(TileX >= 21.5f && TileY < 16.0f && A.m_Grounded)
			TriggerOnce(1);
	}
	else if(!ReachedTop)
	{
		// Phase 2: Position near the right edge of mid island, then REAL GRENADE ROCKET JUMP!
		const bool Launched = (m_TriggeredEvents & (1u << 2)) != 0;
		if(!Launched)
		{
			if(TileX < 24.4f)
			{
				Dir = 1;
				Aim = vec2(-0.35f, 0.94f);
			}
			else
			{
				// Jump and fire real grenade right beneath feet for a true DDNet rocket jump!
				Dir = 1;
				Jump = true;
				Fire = true;
				Aim = vec2(-0.42f, 0.91f);
				TriggerOnce(2);
			}
		}
		else
		{
			// Steer onto the victory ledge and brake cleanly once above it
			Dir = (TileX < 30.5f) ? 1 : (TileX > 33.5f ? -1 : 0);
			Aim = vec2(0.8f, -0.4f);
			// Use real mid-air jump once ascending slows down to clear the high platform cleanly
			if(A.m_Core.m_Vel.y > -4.5f && !A.m_Grounded && TileY > 9.0f && TileX > 25.0f && TriggerOnce(3))
				Jump = true;
			if(TileX >= 28.0f && TileX <= 38.0f && TileY < 11.2f && A.m_Grounded)
			{
				TriggerOnce(4);
				m_Stats.m_ReachedGoal = true;
			}
		}
	}
	else
	{
		// Victory celebration on the high ledge!
		Dir = (TileX < 31.2f) ? 1 : 0;
		Aim = vec2(-1.0f, -0.1f);
		A.m_Emote = EMOTE_HAPPY;
		if(TriggerOnce(5))
		{
			Say(A, m_Variant % 2 == 0 ? "clean." : "ez.", 2.2f);
			EmoteBubble(A, EMOTICON_MUSIC, 2.0f);
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveArenaClash(SActor &A)
{
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, 0.0f);

	// Activate player surprise drop-in at tick 175
	if(m_Tick == 175 && m_vActors.size() >= 3 && TriggerOnce(0))
	{
		SActor &Player = m_vActors[2];
		Player.m_Active = true;
		Player.m_Alpha = 1.0f;
		Player.m_Core.m_Pos = vec2(21.5f, 5.5f) * TILE_WORLD;
		Player.m_PrevPos = Player.m_Core.m_Pos;
		Player.m_Core.m_Vel = vec2(2.0f, 2.0f);
		m_World.m_apCharacters[2] = &Player.m_Core;
		Say(Player, "my turn", 1.6f);
	}

	if(A.m_Id == 0 && m_vActors.size() >= 2)
	{
		// Rival A (bluekitty): fights Rival B until player drops in, then watches in surprise
		const SActor &B = m_vActors[1];
		const vec2 ToB = B.m_Core.m_Pos - A.m_Core.m_Pos;
		Aim = ToB;
		if(m_Tick < 175)
		{
			Dir = (ToB.x > 40.0f) ? 1 : (ToB.x < -40.0f ? -1 : 0);
			if(m_Tick == 35 || m_Tick == 95)
				Jump = true;
			Hook = (m_Tick >= 55 && m_Tick < 88);
			if(length(ToB) < 62.0f && A.m_ReloadTicks == 0)
				Fire = true;
		}
		else
		{
			// Back off left & watch player knock B into freeze
			Dir = (A.m_Core.m_Pos.x > 17.5f * TILE_WORLD) ? -1 : 0;
			Aim = m_vActors[2].m_Core.m_Pos - A.m_Core.m_Pos;
			A.m_Emote = EMOTE_SURPRISE;
			if(m_Tick == 310 && TriggerOnce(3))
				EmoteBubble(A, EMOTICON_EXCLAMATION, 1.6f);
		}
	}
	else if(A.m_Id == 1 && m_vActors.size() >= 2)
	{
		// Rival B (redbopp): fights Rival A, then gets hooked & hammered into the right freeze pit by Player!
		const SActor &Other = (m_Tick < 185) ? m_vActors[0] : m_vActors[2];
		const vec2 ToOther = Other.m_Core.m_Pos - A.m_Core.m_Pos;
		Aim = ToOther;
		if(A.m_FreezeTicks > 0)
		{
			m_Stats.m_TargetFroze = true;
			A.m_Emote = EMOTE_SURPRISE;
		}
		else if(m_Tick < 185)
		{
			Dir = (ToOther.x > 48.0f) ? 1 : (ToOther.x < -48.0f ? -1 : 0);
			if(m_Tick == 60 || m_Tick == 125)
				Jump = true;
			Hook = (m_Tick >= 110 && m_Tick < 140);
			if(length(ToOther) < 60.0f && A.m_ReloadTicks == 0)
				Fire = true;
		}
		else
		{
			// Stand near right edge of arena so player's real hammer sends B cleanly into the right freeze pit
			if(A.m_Core.m_Pos.x < 26.5f * TILE_WORLD)
				Dir = 1;
			else if(A.m_Core.m_Pos.x > 27.8f * TILE_WORLD && A.m_Core.m_Pos.x < 28.8f * TILE_WORLD)
				Dir = -1;
			else
				Dir = 0; // don't air-strafe back out of the freeze pit once knocked off!
		}
	}
	else if(A.m_Id == 2 && m_vActors.size() >= 2)
	{
		// Player: chase Rival B from the left side and hammer them straight into the right freeze pit!
		const SActor &B = m_vActors[1];
		const vec2 ToB = B.m_Core.m_Pos - A.m_Core.m_Pos;
		Aim = ToB;
		if(B.m_FreezeTicks == 0 && B.m_Core.m_Pos.x < 29.0f * TILE_WORLD)
		{
			// Approach from B's left side so hammer vector pushes B right into the freeze pit
			const float DesiredX = B.m_Core.m_Pos.x - 36.0f;
			Dir = (A.m_Core.m_Pos.x < DesiredX - 6.0f) ? 1 : (A.m_Core.m_Pos.x > DesiredX + 6.0f ? -1 : 0);
			if(A.m_Core.m_Pos.y < 14.0f * TILE_WORLD && A.m_Grounded)
				Dir = 1; // hop off upper perch onto main floor
			// Real tee-to-tee hook if slightly far, then real hammer hit rightwards!
			if(length(ToB) > 85.0f && length(ToB) < 280.0f && A.m_Core.m_Pos.y > 13.0f * TILE_WORLD)
				Hook = true;
			if(length(ToB) < 66.0f && ToB.x > 0.0f && A.m_ReloadTicks == 0)
			{
				Fire = true;
				Aim = vec2(1.0f, -0.22f);
			}
		}
		else
		{
			// B is frozen in the pit! Celebrate!
			m_Stats.m_ReachedGoal = true;
			Dir = (A.m_Core.m_Pos.x > 25.0f * TILE_WORLD) ? -1 : 0;
			Aim = vec2(0.85f, 0.35f);
			A.m_Emote = EMOTE_HAPPY;
			if(TriggerOnce(2))
			{
				Say(A, "gg", 2.0f);
				EmoteBubble(A, EMOTICON_SPLATTEE, 1.9f);
			}
			if(m_Tick == 360)
				Jump = true;
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveHookFlow(SActor &A)
{
	const vec2 Pos = A.m_Core.m_Pos;
	const float TileX = Pos.x / TILE_WORLD;
	const float TileY = Pos.y / TILE_WORLD;
	int Dir = 1;
	bool Jump = false;
	bool Hook = false;
	vec2 Aim(1.0f, -0.5f);

	// Chain real DDNet wall-hooks across three spaced winter overhead islands (no floor!)
	const vec2 aAnchors[3] = {
		vec2(14.5f, 10.6f) * TILE_WORLD,
		vec2(22.5f, 9.6f) * TILE_WORLD,
		vec2(30.5f, 10.6f) * TILE_WORLD,
	};

	if(TileX < 16.5f)
	{
		Aim = aAnchors[0] - Pos;
		Hook = (TileX > 9.5f && TileX < 14.6f && TileY > 12.2f);
	}
	else if(TileX < 24.5f)
	{
		Aim = aAnchors[1] - Pos;
		if(TileX < 18.2f && A.m_Core.m_Vel.y > 0.0f && TriggerOnce(0))
			Jump = true;
		Hook = (TileX > 17.4f && TileX < 22.6f && TileY > 11.4f);
	}
	else if(TileX < 32.8f)
	{
		Aim = aAnchors[2] - Pos;
		if(TileX < 26.2f && A.m_Core.m_Vel.y > 0.0f && TriggerOnce(1))
			Jump = true;
		Hook = (TileX > 25.4f && TileX < 30.0f && TileY > 12.2f);
		if(TriggerOnce(2))
		{
			Say(A, m_Variant % 2 == 0 ? "no floor needed" : "smooth.", 2.2f);
			EmoteBubble(A, EMOTICON_MUSIC, 2.0f);
		}
	}
	else
	{
		// Land and brake cleanly on the far-right winter ledge
		Dir = (TileX < 35.0f) ? 1 : (TileX > 37.0f ? -1 : 0);
		Aim = vec2(-1.0f, -0.1f);
		A.m_Emote = EMOTE_HAPPY;
		if(A.m_Grounded)
			m_Stats.m_ReachedGoal = true;
	}

	return MakeInput(Dir, Jump, Hook, false, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveFreezeRescue(SActor &A)
{
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, 0.0f);

	if(m_vActors.size() < 2)
		return MakeInput(0, false, false, false, Aim, A.m_Weapon);

	SActor &Buddy = m_vActors[0];
	SActor &Player = m_vActors[1];

	if(A.m_Id == 0)
	{
		// Frozen buddy calls for help, then celebrates once unfrozen by Player's hammer!
		Aim = Player.m_Core.m_Pos - Buddy.m_Core.m_Pos;
		if(Buddy.m_FreezeTicks > 0)
		{
			Buddy.m_Emote = EMOTE_SURPRISE;
			if(m_Tick == 25 && TriggerOnce(0))
				Say(Buddy, "help!", 2.0f);
		}
		else
		{
			Buddy.m_Emote = EMOTE_HAPPY;
			if(TriggerOnce(2))
			{
				Say(Buddy, "ty!", 2.0f);
				EmoteBubble(Buddy, EMOTICON_HEARTS, 2.1f);
			}
			// Happy little hops once rescued
			if(Buddy.m_Grounded && (m_Tick % 45) == 0)
				Jump = true;
		}
	}
	else
	{
		// Player: approach right edge of safe island, hook frozen buddy onto grass, then real hammer unfreeze!
		const vec2 ToBuddy = Buddy.m_Core.m_Pos - Player.m_Core.m_Pos;
		Aim = ToBuddy;

		if(Buddy.m_FreezeTicks > 0)
		{
			const bool BuddyOnSafeGrass = Buddy.m_Core.m_Pos.x < 21.8f * TILE_WORLD && Buddy.m_Core.m_Pos.y < 16.5f * TILE_WORLD;
			if(!BuddyOnSafeGrass)
			{
				// Stand near x=19.8, jump slightly when hooking to arc buddy over the edge onto the grass
				const float EdgeX = 19.8f * TILE_WORLD;
				if(Player.m_Core.m_HookState != HOOK_GRABBED)
				{
					Dir = (Player.m_Core.m_Pos.x < EdgeX - 8.0f) ? 1 : (Player.m_Core.m_Pos.x > EdgeX + 8.0f ? -1 : 0);
				}
				else
				{
					// Pull buddy leftward onto the safe grassy island!
					Dir = (Player.m_Core.m_Pos.x > 14.8f * TILE_WORLD) ? -1 : 0;
					if(Player.m_Grounded && Buddy.m_Core.m_Pos.x > 22.0f * TILE_WORLD)
						Jump = true;
				}
				if(Player.m_Core.m_Pos.x > 17.0f * TILE_WORLD && length(ToBuddy) < 340.0f)
					Hook = true;
			}
			else
			{
				// Buddy is on the safe island â€” walk close and deliver a real hammer unfreeze!
				Dir = (ToBuddy.x > 36.0f) ? 1 : (ToBuddy.x < -36.0f ? -1 : 0);
				if(length(ToBuddy) < 58.0f && Player.m_ReloadTicks == 0)
					Fire = true;
			}
		}
		else
		{
			m_Stats.m_ReachedGoal = true;
			Player.m_Emote = EMOTE_HAPPY;
			Dir = 0;
			if(Player.m_Grounded && (m_Tick % 55) == 0)
				Jump = true;
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveWallClimb(SActor &A)
{
	const vec2 Pos = A.m_Core.m_Pos;
	const float TileX = Pos.x / TILE_WORLD;
	const float TileY = Pos.y / TILE_WORLD;
	int Dir = 1;
	bool Jump = false;
	bool Hook = false;
	vec2 Aim(1.0f, -0.5f);

	const bool ReachedTop = (m_TriggeredEvents & (1u << 4)) != 0;
	if(ReachedTop)
	{
		Dir = (TileX < 27.5f) ? 1 : (TileX > 29.0f ? -1 : 0);
		Aim = vec2(-1.0f, 0.1f);
		A.m_Emote = EMOTE_HAPPY;
		if(TriggerOnce(5))
		{
			Say(A, m_Variant % 2 == 0 ? "too easy" : "up we go", 2.2f);
			EmoteBubble(A, EMOTICON_EYES, 2.0f);
		}
		return MakeInput(Dir, false, false, false, Aim, A.m_Weapon);
	}

	if(TileX < 18.0f && TileY > 15.5f)
	{
		// Run right and leap into the chimney
		Dir = 1;
		Aim = vec2(23.2f, 13.5f) * TILE_WORLD - Pos;
		if(TileX > 16.0f && A.m_Grounded)
			Jump = true;
	}
	else if(TileY > 11.2f)
	{
		// Alternate real wall hooks between right wall (x=23) and left wall (x=17) to climb up!
		const int Phase = (m_Tick / 26) % 2;
		if(Phase == 0)
		{
			// Hook right wall slightly above us and pull upward
			const vec2 Anchor(23.1f * TILE_WORLD, std::max(10.4f * TILE_WORLD, Pos.y - 3.6f * TILE_WORLD));
			Aim = Anchor - Pos;
			Hook = (TileX < 21.8f);
			Dir = 1;
		}
		else
		{
			// Hook left wall higher up
			const vec2 Anchor(17.9f * TILE_WORLD, std::max(8.8f * TILE_WORLD, Pos.y - 3.8f * TILE_WORLD));
			Aim = Anchor - Pos;
			Hook = (TileX > 19.0f);
			Dir = -1;
		}
		if(A.m_Core.m_Vel.y > 0.5f && A.m_Core.m_JumpedTotal == 0)
			Jump = true;
	}
	else
	{
		// Above y=11.2: hook onto the summit lip (24.5, 9.5) and vault cleanly onto the balcony!
		Dir = 1;
		Aim = vec2(25.0f, 9.6f) * TILE_WORLD - Pos;
		Hook = (TileX < 24.4f && TileY > 9.4f);
		if(A.m_Core.m_Vel.y > -1.0f && TileY > 8.8f && A.m_Core.m_JumpedTotal == 0)
			Jump = true;
		if(TileX >= 24.5f && TileY < 9.2f && A.m_Grounded)
		{
			TriggerOnce(4);
			m_Stats.m_ReachedGoal = true;
		}
	}

	return MakeInput(Dir, Jump, Hook, false, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveLaserDuel(SActor &A)
{
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, 0.0f);

	if(m_vActors.size() < 2)
		return MakeInput(0, false, false, false, Aim, A.m_Weapon);

	SActor &Player = m_vActors[0];
	SActor &Rival = m_vActors[1];

	if(A.m_Id == 0)
	{
		// Player: laser bounces -> hook jump to center bridge -> grenade knock Rival into central freeze trench!
		const vec2 ToRival = Rival.m_Core.m_Pos - Player.m_Core.m_Pos;
		if(Rival.m_FreezeTicks > 0)
		{
			m_Stats.m_ReachedGoal = true;
			Dir = 0;
			Aim = ToRival;
			Player.m_Emote = EMOTE_HAPPY;
			if(TriggerOnce(4))
			{
				Say(Player, "outplayed", 2.2f);
				EmoteBubble(Player, EMOTICON_DEVILTEE, 2.0f);
			}
		}
		else if(m_Tick < 135)
		{
			// Exchange real bouncing lasers from the left desert ledge
			Player.m_Weapon = WEAPON_LASER;
			Player.m_Core.m_ActiveWeapon = WEAPON_LASER;
			Dir = (Player.m_Core.m_Pos.x < 15.5f * TILE_WORLD) ? 1 : (Player.m_Core.m_Pos.x > 16.8f * TILE_WORLD ? -1 : 0);
			if(m_Tick == 35 || m_Tick == 95)
				Jump = true;
			// Aim either directly at rival or bounce off the overhead bridge!
			Aim = (m_Tick < 75) ? (vec2(21.0f, 11.4f) * TILE_WORLD - Player.m_Core.m_Pos) : ToRival;
			if(Player.m_ReloadTicks == 0 && m_Tick >= 25)
				Fire = true;
		}
		else
		{
			// Switch to grenade/hammer, jump onto rival's platform & knock rival left into the central freeze trench!
			Player.m_Weapon = WEAPON_HAMMER;
			Player.m_Core.m_ActiveWeapon = WEAPON_HAMMER;
			const float TargetX = Rival.m_Core.m_Pos.x + 36.0f; // get to rival's RIGHT to knock them LEFT into freeze!
			const bool OverGap = Player.m_Core.m_Pos.x < 24.5f * TILE_WORLD;
			if(OverGap)
			{
				Dir = 1;
				Aim = vec2(21.5f, 11.4f) * TILE_WORLD - Player.m_Core.m_Pos;
				if(Player.m_Grounded)
					Jump = true;
				Hook = (Player.m_Core.m_Pos.x > 17.5f * TILE_WORLD && Player.m_Core.m_Pos.x < 21.4f * TILE_WORLD && Player.m_Core.m_Pos.y > 13.0f * TILE_WORLD);
				if(Player.m_Core.m_Pos.x > 21.4f * TILE_WORLD && Player.m_Core.m_Vel.y > 0.0f && Player.m_Core.m_JumpedTotal == 0)
					Jump = true;
			}
			else
			{
				Dir = (Player.m_Core.m_Pos.x < TargetX - 6.0f) ? 1 : (Player.m_Core.m_Pos.x > TargetX + 6.0f ? -1 : 0);
				if(Player.m_Grounded && Player.m_Core.m_Pos.x < Rival.m_Core.m_Pos.x + 20.0f && std::abs(ToRival.x) < 60.0f)
					Jump = true; // hop over rival to get to their right side
				Aim = ToRival;
				if(length(ToRival) < 66.0f && ToRival.x < 0.0f && Player.m_ReloadTicks == 0)
				{
					Fire = true;
					Aim = vec2(-1.0f, -0.22f);
				}
			}
		}
	}
	else
	{
		// Rival on right desert ledge: fires real parabolic grenades toward player, then stays near the inner edge
		const vec2 ToPlayer = Player.m_Core.m_Pos - Rival.m_Core.m_Pos;
		Aim = ToPlayer + vec2(0.0f, -90.0f);
		if(Rival.m_FreezeTicks > 0)
		{
			Rival.m_Emote = EMOTE_SURPRISE;
		}
		else
		{
			if(Rival.m_Core.m_Pos.x > 26.2f * TILE_WORLD)
				Dir = -1;
			else if(Rival.m_Core.m_Pos.x < 25.0f * TILE_WORLD && Rival.m_Core.m_Pos.x > 23.8f * TILE_WORLD)
				Dir = 1;
			else
				Dir = 0; // don't air-strafe out once hammered into the central freeze trench

			if(m_Tick < 150 && Rival.m_ReloadTicks == 0 && m_Tick >= 45)
				Fire = true;
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveDummyHammerfly(SActor &A)
{
	int Dir = 0;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, -0.5f);

	if(m_vActors.size() < 2)
		return MakeInput(0, false, false, false, Aim, A.m_Weapon);

	SActor &Flyer = m_vActors[0]; // Player (bottom tee hammering Dummy upward-right)
	SActor &Dummy = m_vActors[1]; // Partner (top tee hooking Flyer upward!)

	const bool BothLanded = (m_TriggeredEvents & (1u << 4)) != 0;
	if(BothLanded)
	{
		Dir = (A.m_Core.m_Pos.x < 30.5f * TILE_WORLD) ? 1 : (A.m_Core.m_Pos.x > 32.5f * TILE_WORLD ? -1 : 0);
		Aim = vec2(A.m_Id == 0 ? 1.0f : -1.0f, -0.1f);
		A.m_Emote = EMOTE_HAPPY;
		if(A.m_Id == 0 && TriggerOnce(5))
		{
			Say(Flyer, "nice fly", 2.2f);
			EmoteBubble(Dummy, EMOTICON_HEARTS, 2.2f);
		}
		return MakeInput(Dir, false, false, false, Aim, A.m_Weapon);
	}

	const vec2 FlyerToDummy = Dummy.m_Core.m_Pos - Flyer.m_Core.m_Pos;

	if(A.m_Id == 0)
	{
		// Bottom flyer: stays slightly underneath Dummy and delivers genuine upward DDNet hammerfly hits!
		const float TileX = Flyer.m_Core.m_Pos.x / TILE_WORLD;
		const float TileY = Flyer.m_Core.m_Pos.y / TILE_WORLD;
		const bool OverTower = TileX >= 27.0f;
		if(!OverTower)
			Dir = (Flyer.m_Core.m_Pos.x < Dummy.m_Core.m_Pos.x - 4.0f) ? 1 : (Flyer.m_Core.m_Pos.x > Dummy.m_Core.m_Pos.x + 12.0f ? -1 : 1);
		else
			Dir = (TileX < 30.5f) ? 1 : (TileX > 32.5f ? -1 : 0);

		Aim = (length(FlyerToDummy) > 1.0f) ? FlyerToDummy : vec2(0.25f, -0.96f);

		if(m_Tick == 12 && Flyer.m_Grounded)
			Jump = true;

		// Real hammerfly rhythm: hammer Dummy upward whenever Dummy is above us and in hammer reach
		const bool NeedClimb = (TileX < 27.8f || TileY > 10.6f);
		if(m_Tick >= 14 && NeedClimb && length(FlyerToDummy) < 70.0f && FlyerToDummy.y < 4.0f && Flyer.m_ReloadTicks == 0)
		{
			Fire = true;
			Aim = FlyerToDummy;
		}
		if(TileY > 11.2f && TileX > 18.0f && Flyer.m_Core.m_Vel.y > 0.5f && Flyer.m_Core.m_JumpedTotal == 0)
			Jump = true;

		if(TileX >= 26.2f && TileX <= 36.0f && TileY < 11.2f && Flyer.m_Grounded && Dummy.m_Core.m_Pos.x >= 26.0f * TILE_WORLD && Dummy.m_Core.m_Pos.y < 11.2f * TILE_WORLD && Dummy.m_Grounded)
		{
			TriggerOnce(4);
			m_Stats.m_ReachedGoal = true;
		}
	}
	else
	{
		// Top partner (Dummy): jumps upward-right and holds real tee-to-tee hook on Flyer to pull them up & across!
		const float TileX = Dummy.m_Core.m_Pos.x / TILE_WORLD;
		const float TileY = Dummy.m_Core.m_Pos.y / TILE_WORLD;
		Dir = (TileX < 29.8f) ? 1 : (TileX > 32.5f ? -1 : 0);
		Aim = Flyer.m_Core.m_Pos - Dummy.m_Core.m_Pos;

		if(m_Tick == 10 && Dummy.m_Core.m_JumpedTotal == 0)
			Jump = true;
		if(m_Tick >= 20 && TileY > 11.2f && Dummy.m_Core.m_Vel.y > 0.5f && Dummy.m_Core.m_JumpedTotal == 0)
			Jump = true;

		// Keep hooking Flyer while climbing across the freeze chasm; re-hook immediately when DDNet retracts
		const bool NeedCarry = (Flyer.m_Core.m_Pos.x < 27.6f * TILE_WORLD || Flyer.m_Core.m_Pos.y > 10.4f * TILE_WORLD);
		if(m_Tick >= 14 && NeedCarry)
		{
			Hook = (Dummy.m_Core.m_HookState != HOOK_RETRACTED);
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

CNetObj_PlayerInput CNullStage::DriveRocketChain(SActor &A)
{
	const vec2 Pos = A.m_Core.m_Pos;
	const float TileX = Pos.x / TILE_WORLD;
	const float TileY = Pos.y / TILE_WORLD;
	int Dir = 1;
	bool Jump = false;
	bool Hook = false;
	bool Fire = false;
	vec2 Aim(1.0f, -0.2f);

	const bool ReachedMid = (m_TriggeredEvents & (1u << 1)) != 0;
	const bool ReachedFinish = (m_TriggeredEvents & (1u << 5)) != 0;

	if(ReachedFinish)
	{
		Dir = (TileX < 33.5f) ? 1 : (TileX > 35.5f ? -1 : 0);
		Aim = vec2(-1.0f, -0.1f);
		A.m_Emote = EMOTE_HAPPY;
		if(TriggerOnce(6))
		{
			Say(A, m_Variant % 2 == 0 ? "pb!" : "clean run", 2.2f);
			EmoteBubble(A, EMOTICON_MUSIC, 2.0f);
		}
		return MakeInput(Dir, false, false, false, Aim, A.m_Weapon);
	}

	if(!ReachedMid)
	{
		// Rocket jump #1 from start ledge (x ~ 9.8) straight up onto mid elevated platform (x=16..21, y=13)
		const bool Fired1 = (m_TriggeredEvents & (1u << 0)) != 0;
		if(!Fired1)
		{
			Dir = 1;
			Aim = vec2(-0.42f, 0.91f);
			if(TileX >= 9.6f && A.m_Grounded)
			{
				Jump = true;
				Fire = true;
				TriggerOnce(0);
			}
		}
		else
		{
			Dir = (TileX < 18.5f) ? 1 : 0;
			Aim = vec2(0.8f, -0.3f);
			if(!A.m_Grounded && A.m_Core.m_Vel.y > -2.5f && TileX > 12.0f && TileY > 12.0f && A.m_Core.m_JumpedTotal == 0)
				Jump = true;
			if(TileX >= 16.0f && TileY < 13.2f && A.m_Grounded)
				TriggerOnce(1);
		}
	}
	else
	{
		// Rocket jump #2 from mid platform + overhead hook at (25, 8.2) -> fly onto high finish platform (x=29..38, y=10)
		const bool Fired2 = (m_TriggeredEvents & (1u << 2)) != 0;
		if(!Fired2)
		{
			Dir = 1;
			Aim = vec2(-0.40f, 0.92f);
			if(TileX >= 19.6f && A.m_Grounded && A.m_ReloadTicks == 0)
			{
				Jump = true;
				Fire = true;
				TriggerOnce(2);
			}
		}
		else
		{
			Dir = (TileX < 32.0f) ? 1 : (TileX > 35.0f ? -1 : 0);
			const vec2 CeilingAnchor = vec2(25.0f, 8.6f) * TILE_WORLD;
			Aim = (TileX < 26.5f) ? (CeilingAnchor - Pos) : vec2(0.8f, -0.2f);
			Hook = (TileX > 21.5f && TileX < 25.4f && TileY > 10.2f && !A.m_Grounded);
			if(!A.m_Grounded && TileX > 25.5f && A.m_Core.m_Vel.y > -1.0f && TileY > 9.4f && A.m_Core.m_JumpedTotal == 0)
				Jump = true;
			if(TileX >= 29.2f && TileX <= 38.0f && TileY < 10.2f && A.m_Grounded)
			{
				TriggerOnce(5);
				m_Stats.m_ReachedGoal = true;
			}
		}
	}

	return MakeInput(Dir, Jump, Hook, Fire, Aim, A.m_Weapon);
}

void CNullStage::StepPhysicsTick()
{
	m_Tick++;
	m_Stats.m_Ticks = m_Tick;

	// Save previous positions for smooth intra-tick render interpolation
	for(SActor &A : m_vActors)
	{
		A.m_PrevPos = A.m_Core.m_Pos;
		A.m_PrevHookPos = A.m_Core.m_HookPos;
		if(A.m_ReloadTicks > 0)
			A.m_ReloadTicks--;
	}

	// Step each active actor with real DDNet 50Hz CCharacterCore physics
	for(SActor &A : m_vActors)
	{
		if(!A.m_Active)
			continue;

		CNetObj_PlayerInput Input;
		switch(m_CurrentSeq)
		{
		case SEQ_CHILL_VISIT:
			Input = DriveChillVisit(A);
			break;
		case SEQ_PARKOUR_GRENADE:
			Input = DriveParkourGrenade(A);
			break;
		case SEQ_ARENA_CLASH:
			Input = DriveArenaClash(A);
			break;
		case SEQ_HOOK_FLOW:
			Input = DriveHookFlow(A);
			break;
		case SEQ_FREEZE_RESCUE:
			Input = DriveFreezeRescue(A);
			break;
		case SEQ_WALL_CLIMB:
			Input = DriveWallClimb(A);
			break;
		case SEQ_LASER_DUEL:
			Input = DriveLaserDuel(A);
			break;
		case SEQ_DUMMY_HAMMERFLY:
			Input = DriveDummyHammerfly(A);
			break;
		case SEQ_ROCKET_CHAIN:
			Input = DriveRocketChain(A);
			break;
		default:
			Input = MakeInput(0, false, false, false, vec2(1.0f, 0.0f), A.m_Weapon);
			break;
		}

		const bool WantFire = Input.m_Fire != 0;
		const vec2 AimDir((float)Input.m_TargetX, (float)Input.m_TargetY);

		if(A.m_FreezeTicks > 0)
		{
			A.m_FreezeTicks--;
			Input.m_Direction = 0;
			Input.m_Jump = 0;
			Input.m_Hook = 0;
			Input.m_Fire = 0;
			A.m_Core.m_HookState = HOOK_IDLE;
			A.m_Core.SetHookedPlayer(-1);
		}

		A.m_Core.m_Input = Input;
		A.m_Core.m_TriggeredEvents = 0;
		A.m_Core.Tick(true);
		A.m_Core.Move();
		A.m_Core.Quantize();

		// Grounded check & real walk cycle driven by actual velocity
		A.m_Grounded = m_Collision.IsOnGround(A.m_Core.m_Pos, CCharacterCore::PhysicalSize());
		if(A.m_Grounded && std::abs(A.m_Core.m_Vel.x) > 0.35f)
			A.m_WalkTime += A.m_Core.m_Vel.x * TICK_DT * 0.12f;

		// Real tile freeze/unfreeze detection (GetCollisionAt only returns solid..nolaser, so read raw game layer)
		const unsigned char TileIndex = TileAt((int)std::floor(A.m_Core.m_Pos.x / TILE_WORLD), (int)std::floor(A.m_Core.m_Pos.y / TILE_WORLD));
		if(TileIndex == TILE_FREEZE)
		{
			if(!A.m_IsPlayer)
				m_Stats.m_TargetFroze = true;
			if(A.m_FreezeTicks == 0)
			{
				for(int k = 0; k < 6; k++)
				{
					const float Ang = Rand01() * 2.0f * pi;
					SpawnParticle(SParticle::PART_ICE, A.m_Core.m_Pos, vec2(std::cos(Ang), std::sin(Ang)) * (45.0f + Rand01() * 75.0f), ColorRGBA(0.55f, 0.88f, 1.0f, 0.9f), 0.45f, 14.0f, 3.0f);
				}
			}
			A.m_FreezeTicks = 150;
			A.m_Core.m_HookState = HOOK_IDLE;
			A.m_Core.SetHookedPlayer(-1);
		}
		else if(TileIndex == TILE_UNFREEZE)
		{
			A.m_FreezeTicks = 0;
		}

		// Real DDNet CoreEvents -> real particles & stats
		if(A.m_Core.m_TriggeredEvents & COREEVENT_AIR_JUMP)
		{
			m_Stats.m_AirJumped = true;
			SpawnParticle(SParticle::PART_AIRJUMP, A.m_Core.m_Pos + vec2(0.0f, 16.0f), vec2(0.0f, 18.0f), ColorRGBA(1.0f, 1.0f, 1.0f, 0.9f), 0.36f, 42.0f, 0.0f);
		}
		if(A.m_Core.m_TriggeredEvents & COREEVENT_GROUND_JUMP)
		{
			SpawnParticle(SParticle::PART_SMOKE, A.m_Core.m_Pos + vec2(0.0f, 14.0f), vec2(-A.m_Core.m_Vel.x * 4.0f, -10.0f), ColorRGBA(0.85f, 0.85f, 0.9f, 0.45f), 0.30f, 16.0f, 1.0f);
		}
		if(A.m_Core.m_HookState == HOOK_GRABBED)
		{
			m_Stats.m_HookGrabbed = true;
		}

		if(WantFire && A.m_FreezeTicks == 0)
		{
			FireWeapon(A, AimDir);
		}

		if(A.m_IsPlayer)
			m_Stats.m_FinalPos = A.m_Core.m_Pos;
	}

	StepProjectiles();

	// Smooth in-game camera tracking the focal point of the scene
	vec2 FocusSum(0.0f, 0.0f);
	int FocusCount = 0;
	for(const SActor &A : m_vActors)
	{
		if(!A.m_Active)
			continue;
		const int Weight = A.m_IsPlayer ? 2 : 1;
		FocusSum += A.m_Core.m_Pos * (float)Weight;
		FocusCount += Weight;
	}
	if(FocusCount > 0)
	{
		m_CamTarget = FocusSum / (float)FocusCount;
		m_CamTarget.x = std::clamp(m_CamTarget.x, 12.0f * TILE_WORLD, (MAP_W - 12.0f) * TILE_WORLD);
		m_CamTarget.y = std::clamp(m_CamTarget.y, 9.0f * TILE_WORLD, (MAP_H - 9.0f) * TILE_WORLD);
	}

	if(m_Tick >= m_MaxTicks)
		NextSequence();
}

void CNullStage::UpdateParticlesAndOverlays(float Dt)
{
	for(size_t i = 0; i < m_vParticles.size();)
	{
		SParticle &P = m_vParticles[i];
		P.m_Age += Dt;
		if(P.m_Kind == SParticle::PART_SMOKE || P.m_Kind == SParticle::PART_ICE)
		{
			P.m_Pos += P.m_Pos2 * Dt;
			P.m_Pos2 *= std::max(0.0f, 1.0f - Dt * 3.5f);
		}
		else if(P.m_Kind == SParticle::PART_AIRJUMP)
		{
			P.m_Pos += P.m_Pos2 * Dt;
		}
		P.m_Rot += P.m_RotSpeed * Dt;
		if(P.m_Age >= P.m_Life)
			m_vParticles.erase(m_vParticles.begin() + i);
		else
			i++;
	}

	for(SActor &A : m_vActors)
	{
		if(A.m_EmoticonTimer > 0.0f)
		{
			A.m_EmoticonTimer += Dt;
			if(A.m_EmoticonTimer >= A.m_EmoticonDuration)
			{
				A.m_EmoticonTimer = 0.0f;
				A.m_Emoticon = -1;
			}
		}
		if(A.m_SpeechTimer > 0.0f)
		{
			A.m_SpeechTimer += Dt;
			if(A.m_SpeechTimer >= A.m_SpeechDuration)
			{
				A.m_SpeechTimer = 0.0f;
				A.m_aSpeech[0] = '\0';
			}
		}
	}

	m_CamPos += (m_CamTarget - m_CamPos) * std::clamp(Dt * 4.5f, 0.0f, 1.0f);
}

void CNullStage::RunHeadlessCheck(int SeqIndex, SSeqStats *pOut)
{
	m_RngState = 0x12345678u + (uint32_t)SeqIndex * 7919u;
	StartSequence((ESequence)std::clamp(SeqIndex, 0, NUM_SEQUENCES - 1));
	const int TargetTicks = m_MaxTicks - 1;
	for(int i = 0; i < TargetTicks; i++)
		StepPhysicsTick();
	if(pOut)
		*pOut = m_Stats;
}

// ============================================================================
// REAL DDNET RENDERING (ACTUAL TILESETS, TEES, HOOKS, WEAPONS, PARTICLES)
// ============================================================================
#if !defined(NULL_STAGE_HEADLESS)

vec2 CNullStage::WorldToScreen(vec2 WorldPos) const
{
	return m_ViewportCenter + (WorldPos - m_CamPos) * m_Zoom;
}

float CNullStage::VignetteAlpha(vec2 ScreenPos) const
{
	const float LeftFade = SmoothStep(m_SafeLeft, m_SafeLeft + 88.0f, ScreenPos.x);
	const float RightFade = SmoothStep(0.0f, 58.0f, (m_Screen.x + m_Screen.w) - ScreenPos.x);
	const float TopFade = SmoothStep(m_Screen.y, m_Screen.y + 52.0f, ScreenPos.y);
	const float BottomFade = SmoothStep(0.0f, 68.0f, (m_Screen.y + m_Screen.h) - ScreenPos.y);

	const vec2 Rel((ScreenPos.x - m_ViewportCenter.x) / std::max(1.0f, m_ViewportHalf.x),
		(ScreenPos.y - m_ViewportCenter.y) / std::max(1.0f, m_ViewportHalf.y));
	const float Radial = 1.0f - SmoothStep(0.68f, 1.15f, length(Rel));

	return LeftFade * RightFade * TopFade * BottomFade * Radial;
}

IGraphics::CTextureHandle CNullStage::ThemeTexture() const
{
	switch(m_Theme)
	{
	case THEME_WINTER:
		return m_TexWinter;
	case THEME_JUNGLE:
		return m_TexJungle;
	case THEME_DESERT:
		return m_TexDesert;
	case THEME_GRASS:
	default:
		return m_TexGrass;
	}
}

CTeeRenderInfo CNullStage::BuildTeeInfo(const SActor &A, float Size) const
{
	CTeeRenderInfo Info;
	if(A.m_FreezeTicks > 0)
	{
		// Authentic DDNet frozen look (ninja/ice-tinted player skin)
		Info.Apply(GameClient()->m_Skins.Find(A.m_IsPlayer ? g_Config.m_ClPlayerSkin : A.m_pSkinName));
		Info.ApplyColors(true, 130 * 65536 + 180 * 256 + 165, 130 * 65536 + 200 * 256 + 140);
	}
	else if(A.m_IsPlayer)
	{
		Info.Apply(GameClient()->m_Skins.Find(g_Config.m_ClPlayerSkin));
		Info.ApplyColors(g_Config.m_ClPlayerUseCustomColor != 0, g_Config.m_ClPlayerColorBody, g_Config.m_ClPlayerColorFeet);
	}
	else
	{
		Info.Apply(GameClient()->m_Skins.Find(A.m_pSkinName));
		Info.ApplyColors(false, 0, 0);
	}
	Info.m_Size = Size;
	return Info;
}

void CNullStage::DrawTiles(float MasterAlpha, float BuildT, float DissolveT)
{
	const IGraphics::CTextureHandle SolidTex = ThemeTexture();
	const float TilePx = TILE_WORLD * m_Zoom;
	constexpr float UV_PAD = 0.002f;

	const auto DrawBatch = [&](unsigned char Kind, IGraphics::CTextureHandle Tex, ColorRGBA Tint) {
		if(!Tex.IsValid())
			return;
		Graphics()->TextureSet(Tex);
		Graphics()->QuadsBegin();
		for(const STileVisual &T : m_vTileVisuals)
		{
			if(T.m_TileType != Kind)
				continue;

			const float InLocal = std::clamp((BuildT - T.m_Delay * 0.55f) / 0.45f, 0.0f, 1.0f);
			const float OutLocal = std::clamp((DissolveT - T.m_Delay * 0.45f) / 0.55f, 0.0f, 1.0f);
			const float Enter = EaseOutBack(InLocal);
			const float Exit = 1.0f - SmoothStep(0.0f, 1.0f, OutLocal);
			const float Life = SmoothStep(0.0f, 0.8f, InLocal) * Exit;
			if(Life <= 0.01f)
				continue;

			vec2 OffsetWorld(0.0f, 0.0f);
			if(m_Transition == TRANS_DROP)
			{
				OffsetWorld.y -= (1.0f - SmoothStep(0.0f, 1.0f, InLocal)) * 54.0f;
				OffsetWorld.y += OutLocal * OutLocal * 64.0f;
			}
			else if(m_Transition == TRANS_SCATTER)
			{
				OffsetWorld += T.m_Scatter * (1.0f - SmoothStep(0.0f, 1.0f, InLocal)) * 32.0f;
				OffsetWorld += T.m_Scatter * OutLocal * 44.0f;
			}
			else
			{
				OffsetWorld += T.m_Scatter * OutLocal * 22.0f;
			}

			const vec2 WorldCenter((T.m_Gx + 0.5f) * TILE_WORLD + OffsetWorld.x, (T.m_Gy + 0.5f) * TILE_WORLD + OffsetWorld.y);
			const vec2 ScreenCenter = WorldToScreen(WorldCenter);
			const float Alpha = MasterAlpha * Life * VignetteAlpha(ScreenCenter);
			if(Alpha <= 0.01f)
				continue;

			const float Scale = std::clamp(Enter, 0.0f, 1.05f) * mix(0.75f, 1.0f, Exit);
			// Overlap by 0.6px so adjacent real map tiles never show hairline seams
			const float DrawSize = TilePx * Scale + 0.6f;

			const int Tx = T.m_TexIndex % 16;
			const int Ty = T.m_TexIndex / 16;
			const float u0 = (Tx + UV_PAD) / 16.0f;
			const float v0 = (Ty + UV_PAD) / 16.0f;
			const float u1 = (Tx + 1.0f - UV_PAD) / 16.0f;
			const float v1 = (Ty + 1.0f - UV_PAD) / 16.0f;

			// Exact DDNet render_layer.cpp UV orientation transform (TL, TR, BR, BL)
			float aU[4] = {u0, u1, u1, u0};
			float aV[4] = {v0, v0, v1, v1};
			if(T.m_Flags & TILEFLAG_XFLIP)
				std::rotate(aU, aU + 2, aU + 4);
			if(T.m_Flags & TILEFLAG_YFLIP)
				std::rotate(aV, aV + 2, aV + 4);
			if(T.m_Flags & TILEFLAG_ROTATE)
			{
				std::rotate(aU, aU + 3, aU + 4);
				std::rotate(aV, aV + 3, aV + 4);
			}

			Graphics()->QuadsSetSubsetFree(aU[0], aV[0], aU[1], aV[1], aU[2], aV[2], aU[3], aV[3]);
			Graphics()->SetColor(Tint.r, Tint.g, Tint.b, Tint.a * Alpha);
			const IGraphics::CQuadItem Q(ScreenCenter.x - DrawSize * 0.5f, ScreenCenter.y - DrawSize * 0.5f, DrawSize, DrawSize);
			Graphics()->QuadsDrawTL(&Q, 1);
		}
		Graphics()->QuadsEnd();
	};

	// Slightly cool-darkened atmospheric tint so authentic DDNet tiles blend naturally into Null's dark start screen
	DrawBatch(TILE_SOLID, SolidTex, ColorRGBA(0.84f, 0.88f, 0.94f, 0.96f));
	DrawBatch(TILE_NOHOOK, m_TexUnhookable, ColorRGBA(0.82f, 0.86f, 0.92f, 0.95f));
	DrawBatch(TILE_FREEZE, m_TexFreeze, ColorRGBA(0.88f, 0.94f, 1.0f, 0.90f));
	DrawBatch(TILE_UNFREEZE, m_TexEntities, ColorRGBA(0.9f, 1.0f, 0.95f, 0.85f));
}

void CNullStage::DrawHooks(float MasterAlpha, float IntraTick)
{
	for(const SActor &A : m_vActors)
	{
		if(!A.m_Active || A.m_Alpha <= 0.01f)
			continue;
		if(A.m_Core.m_HookState != HOOK_FLYING && A.m_Core.m_HookState != HOOK_GRABBED && A.m_Core.m_HookState != HOOK_RETRACT_START)
			continue;

		const vec2 StartW = mix(A.m_PrevPos, A.m_Core.m_Pos, IntraTick);
		vec2 EndW = mix(A.m_PrevHookPos, A.m_Core.m_HookPos, IntraTick);
		const int HookedId = A.m_Core.HookedPlayer();
		if(HookedId >= 0 && HookedId < (int)m_vActors.size() && m_vActors[HookedId].m_Active)
			EndW = mix(m_vActors[HookedId].m_PrevPos, m_vActors[HookedId].m_Core.m_Pos, IntraTick);

		const vec2 Start = WorldToScreen(StartW);
		const vec2 End = WorldToScreen(EndW);
		const float Alpha = MasterAlpha * A.m_Alpha * std::max(VignetteAlpha(Start), VignetteAlpha(End));
		if(Alpha <= 0.01f)
			continue;

		const vec2 Diff = End - Start;
		const float Dist = length(Diff);
		if(Dist < 2.0f)
			continue;
		const vec2 Dir = Diff / Dist;
		const float Angle = angle(Dir);

		if(GameClient()->m_GameSkinLoaded && GameClient()->m_GameSkin.m_SpriteHookChain.IsValid())
		{
			const float LinkSize = 24.0f * m_Zoom;
			const float Step = 18.0f * m_Zoom;
			Graphics()->TextureSet(GameClient()->m_GameSkin.m_SpriteHookChain);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
			Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
			Graphics()->QuadsSetRotation(Angle);
			for(float d = Step; d < Dist - LinkSize * 0.4f; d += Step)
			{
				const vec2 P = Start + Dir * d;
				const IGraphics::CQuadItem Q(P.x - LinkSize * 0.5f, P.y - LinkSize * 0.32f, LinkSize, LinkSize * 0.64f);
				Graphics()->QuadsDrawTL(&Q, 1);
			}
			Graphics()->QuadsEnd();

			if(GameClient()->m_GameSkin.m_SpriteHookHead.IsValid())
			{
				const float HeadSize = 26.0f * m_Zoom;
				Graphics()->TextureSet(GameClient()->m_GameSkin.m_SpriteHookHead);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
				Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
				Graphics()->QuadsSetRotation(Angle);
				const IGraphics::CQuadItem HQ(End.x - HeadSize * 0.5f, End.y - HeadSize * 0.5f, HeadSize, HeadSize);
				Graphics()->QuadsDrawTL(&HQ, 1);
				Graphics()->QuadsEnd();
			}
		}
	}
}

void CNullStage::DrawProjectiles(float MasterAlpha, float IntraTick)
{
	if(m_vProjectiles.empty() || !GameClient()->m_GameSkinLoaded)
		return;
	const IGraphics::CTextureHandle Tex = GameClient()->m_GameSkin.m_SpriteWeaponGrenadeProjectile;
	if(!Tex.IsValid())
		return;

	Graphics()->TextureSet(Tex);
	Graphics()->QuadsBegin();
	for(const SProjectile &P : m_vProjectiles)
	{
		const vec2 WorldPos = mix(P.m_PrevPos, P.m_Pos, IntraTick);
		const vec2 ScreenPos = WorldToScreen(WorldPos);
		const float Alpha = MasterAlpha * VignetteAlpha(ScreenPos);
		if(Alpha <= 0.01f)
			continue;
		const float Size = 28.0f * m_Zoom;
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
		Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
		Graphics()->QuadsSetRotation((float)(m_Tick - P.m_StartTick) * 0.35f);
		const IGraphics::CQuadItem Q(ScreenPos.x - Size * 0.5f, ScreenPos.y - Size * 0.5f, Size, Size);
		Graphics()->QuadsDrawTL(&Q, 1);
	}
	Graphics()->QuadsEnd();
}

void CNullStage::DrawActors(float MasterAlpha, float IntraTick)
{
	const float TeeSize = 64.0f * m_Zoom;

	for(const SActor &A : m_vActors)
	{
		if(!A.m_Active || A.m_Alpha <= 0.01f)
			continue;

		const vec2 WorldPos = mix(A.m_PrevPos, A.m_Core.m_Pos, IntraTick);
		const vec2 ScreenPos = WorldToScreen(WorldPos);
		const float Alpha = MasterAlpha * A.m_Alpha * VignetteAlpha(ScreenPos);
		if(Alpha <= 0.01f)
			continue;

		vec2 AimDir((float)A.m_Core.m_Input.m_TargetX, (float)A.m_Core.m_Input.m_TargetY);
		AimDir = length(AimDir) > 0.01f ? normalize(AimDir) : vec2(1.0f, 0.0f);

		// Authentic DDNet CAnimState driven directly by real physics velocity & groundedness
		CAnimState Anim;
		Anim.Set(&g_pData->m_aAnimations[ANIM_BASE], 0.0f);
		if(!A.m_Grounded)
		{
			Anim.Add(&g_pData->m_aAnimations[ANIM_INAIR], 0.0f, 1.0f);
		}
		else if(std::abs(A.m_Core.m_Vel.x) > 0.35f)
		{
			float Wt = std::fmod(A.m_WalkTime, 1.0f);
			if(Wt < 0.0f)
				Wt += 1.0f;
			Anim.Add(&g_pData->m_aAnimations[ANIM_WALK], Wt, 1.0f);
		}
		else
		{
			Anim.Add(&g_pData->m_aAnimations[ANIM_IDLE], 0.0f, 1.0f);
		}

		const float AttackAge = (float)(m_Tick - A.m_AttackTick) * TICK_DT + IntraTick * TICK_DT;
		if(A.m_Weapon == WEAPON_HAMMER && AttackAge >= 0.0f && AttackAge < 0.25f)
		{
			Anim.Add(&g_pData->m_aAnimations[ANIM_HAMMER_SWING], std::clamp(AttackAge / 0.25f, 0.0f, 1.0f), 1.0f);
		}

		// Render real in-game weapon sprite (hidden while frozen, matching real DDNet)
		if(A.m_FreezeTicks == 0 && GameClient()->m_GameSkinLoaded && A.m_Weapon >= 0 && A.m_Weapon < NUM_WEAPONS)
		{
			const IGraphics::CTextureHandle WepTex = GameClient()->m_GameSkin.m_aSpriteWeapons[A.m_Weapon];
			if(WepTex.IsValid())
			{
				float WepAngle = angle(AimDir);
				if(A.m_Weapon == WEAPON_HAMMER && AttackAge >= 0.0f && AttackAge < 0.25f)
					WepAngle += (AimDir.x >= 0.0f ? 1.0f : -1.0f) * std::sin((AttackAge / 0.25f) * pi) * 1.45f;

				const vec2 WepPos = ScreenPos + AimDir * (TeeSize * 0.34f);
				const float WepW = TeeSize * (A.m_Weapon == WEAPON_HAMMER ? 0.85f : 1.02f);
				const float WepH = WepW * 0.56f;
				Graphics()->TextureSet(WepTex);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
				if(AimDir.x < 0.0f)
					Graphics()->QuadsSetSubset(0.0f, 1.0f, 1.0f, 0.0f);
				else
					Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
				Graphics()->QuadsSetRotation(WepAngle);
				const IGraphics::CQuadItem WQ(WepPos.x - WepW * 0.5f, WepPos.y - WepH * 0.5f, WepW, WepH);
				Graphics()->QuadsDrawTL(&WQ, 1);
				Graphics()->QuadsEnd();
			}
		}

		const CTeeRenderInfo TeeInfo = BuildTeeInfo(A, TeeSize);
		const int Emote = (A.m_FreezeTicks > 0) ? EMOTE_SURPRISE : A.m_Emote;
		RenderTools()->RenderTee(&Anim, &TeeInfo, Emote, AimDir, ScreenPos, Alpha);
	}
}

void CNullStage::DrawParticles(float MasterAlpha)
{
	if(m_vParticles.empty())
		return;

	for(const SParticle &P : m_vParticles)
	{
		const float u = std::clamp(P.m_Age / std::max(0.01f, P.m_Life), 0.0f, 1.0f);
		const float Fade = 1.0f - u;
		const vec2 ScreenPos = WorldToScreen(P.m_Pos);
		const float Alpha = MasterAlpha * Fade * VignetteAlpha(ScreenPos);
		if(Alpha <= 0.01f)
			continue;

		if(P.m_Kind == SParticle::PART_LASER)
		{
			const vec2 P2 = WorldToScreen(P.m_Pos2);
			const vec2 Diff = P2 - ScreenPos;
			const float Len = length(Diff);
			if(Len > 1.0f)
			{
				const vec2 Perp = vec2(-Diff.y, Diff.x) / Len;
				const float W = (P.m_Size * m_Zoom) * (1.0f - u * 0.5f);
				Graphics()->TextureClear();
				Graphics()->BlendAdditive();
				Graphics()->QuadsBegin();
				Graphics()->SetColor(P.m_Color.WithAlpha(0.85f * Alpha));
				const IGraphics::CFreeformItem Outer(ScreenPos + Perp * W, P2 + Perp * W, ScreenPos - Perp * W, P2 - Perp * W);
				Graphics()->QuadsDrawFreeform(&Outer, 1);
				Graphics()->SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, Alpha));
				const IGraphics::CFreeformItem Core(ScreenPos + Perp * (W * 0.35f), P2 + Perp * (W * 0.35f), ScreenPos - Perp * (W * 0.35f), P2 - Perp * (W * 0.35f));
				Graphics()->QuadsDrawFreeform(&Core, 1);
				Graphics()->QuadsEnd();
				Graphics()->BlendNormal();
			}
			continue;
		}

		IGraphics::CTextureHandle Tex;
		if(GameClient()->m_ParticlesSkinLoaded)
		{
			if(P.m_Kind == SParticle::PART_AIRJUMP)
				Tex = GameClient()->m_ParticlesSkin.m_SpriteParticleAirJump;
			else if(P.m_Kind == SParticle::PART_EXPLOSION)
				Tex = GameClient()->m_ParticlesSkin.m_SpriteParticleExpl;
			else if(P.m_Kind == SParticle::PART_HIT)
				Tex = GameClient()->m_ParticlesSkin.m_SpriteParticleHit;
			else
				Tex = GameClient()->m_ParticlesSkin.m_SpriteParticleSmoke;
		}

		const float Scale = (P.m_Kind == SParticle::PART_EXPLOSION || P.m_Kind == SParticle::PART_AIRJUMP) ? (0.45f + 0.85f * u) : (1.0f - 0.3f * u);
		const float DrawSize = P.m_Size * m_Zoom * Scale;

		if(Tex.IsValid())
		{
			Graphics()->TextureSet(Tex);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(P.m_Color.r, P.m_Color.g, P.m_Color.b, P.m_Color.a * Alpha);
			Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
			Graphics()->QuadsSetRotation(P.m_Rot);
			const IGraphics::CQuadItem Q(ScreenPos.x - DrawSize * 0.5f, ScreenPos.y - DrawSize * 0.5f, DrawSize, DrawSize);
			Graphics()->QuadsDrawTL(&Q, 1);
			Graphics()->QuadsEnd();
		}
	}
}

void CNullStage::DrawSpeechBubble(vec2 ScreenPos, const char *pText, float Alpha, float PopScale)
{
	if(Alpha <= 0.01f || pText == nullptr || pText[0] == '\0')
		return;

	const float FontSize = 10.5f;
	const float TextW = TextRender()->TextWidth(FontSize, pText);
	const float W = (TextW + 16.0f) * PopScale;
	const float H = (FontSize + 8.0f) * PopScale;

	CUIRect Bubble;
	Bubble.x = ScreenPos.x - W * 0.5f;
	Bubble.y = ScreenPos.y - H - 6.0f;
	Bubble.w = W;
	Bubble.h = H;

	Bubble.Draw(ColorRGBA(0.04f, 0.05f, 0.09f, 0.84f * Alpha), IGraphics::CORNER_ALL, 5.0f);
	CUIRect Edge = Bubble;
	Edge.w = 2.0f;
	Edge.HMargin(3.0f, &Edge);
	Edge.Draw(GameClient()->m_NullStyle.Accent(0.35f).WithAlpha(0.85f * Alpha), IGraphics::CORNER_ALL, 1.0f);

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.04f, 0.05f, 0.09f, 0.84f * Alpha);
	const vec2 Tip(ScreenPos.x, Bubble.y + Bubble.h + 4.5f);
	const vec2 L(ScreenPos.x - 4.0f, Bubble.y + Bubble.h - 0.5f);
	const vec2 R(ScreenPos.x + 4.0f, Bubble.y + Bubble.h - 0.5f);
	const IGraphics::CFreeformItem Tail(L, R, Tip, Tip);
	Graphics()->QuadsDrawFreeform(&Tail, 1);
	Graphics()->QuadsEnd();

	SLabelProperties Props;
	Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.94f * Alpha));
	Ui()->DoLabel(&Bubble, pText, FontSize * PopScale, TEXTALIGN_MC, Props);
}

void CNullStage::DrawOverlays(float MasterAlpha, float IntraTick)
{
	const float TeeSize = 64.0f * m_Zoom;

	for(const SActor &A : m_vActors)
	{
		if(!A.m_Active || A.m_Alpha <= 0.01f)
			continue;

		const vec2 WorldPos = mix(A.m_PrevPos, A.m_Core.m_Pos, IntraTick);
		const vec2 ScreenPos = WorldToScreen(WorldPos);
		const float BaseAlpha = MasterAlpha * A.m_Alpha * VignetteAlpha(ScreenPos);
		if(BaseAlpha <= 0.01f)
			continue;

		float TopOffset = TeeSize * 0.62f;

		if(A.m_Emoticon >= 0 && A.m_Emoticon < NUM_EMOTICONS && A.m_EmoticonTimer > 0.0f)
		{
			const float u = A.m_EmoticonTimer / std::max(0.01f, A.m_EmoticonDuration);
			const float Pop = EaseOutBack(std::clamp(u / 0.16f, 0.0f, 1.0f));
			const float Fade = 1.0f - SmoothStep(0.75f, 1.0f, u);
			const float EmoteSize = 36.0f * m_Zoom * Pop;
			const vec2 EmotePos(ScreenPos.x, ScreenPos.y - TopOffset - EmoteSize * 0.45f);

			const IGraphics::CTextureHandle Tex = GameClient()->m_EmoticonsSkin.m_aSpriteEmoticons[A.m_Emoticon];
			if(Tex.IsValid())
			{
				Graphics()->TextureSet(Tex);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, BaseAlpha * Fade);
				Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
				Graphics()->QuadsSetRotation(0.0f);
				const IGraphics::CQuadItem Q(EmotePos.x - EmoteSize * 0.5f, EmotePos.y - EmoteSize * 0.5f, EmoteSize, EmoteSize);
				Graphics()->QuadsDrawTL(&Q, 1);
				Graphics()->QuadsEnd();
			}
			TopOffset += EmoteSize * 0.92f;
		}

		if(A.m_SpeechTimer > 0.0f && A.m_aSpeech[0] != '\0')
		{
			const float u = A.m_SpeechTimer / std::max(0.01f, A.m_SpeechDuration);
			const float Pop = std::clamp(EaseOutBack(std::clamp(u / 0.16f, 0.0f, 1.0f)), 0.0f, 1.05f);
			const float Fade = 1.0f - SmoothStep(0.78f, 1.0f, u);
			DrawSpeechBubble(vec2(ScreenPos.x, ScreenPos.y - TopOffset), A.m_aSpeech, BaseAlpha * Fade, Pop);
		}
	}
}

void CNullStage::Render(const CUIRect &Screen, float SafeLeft, float MasterAlpha)
{
	if(MasterAlpha <= 0.005f)
		return;

	EnsureTextures();

	if(!m_Initialized)
	{
		m_RngState = (uint32_t)(time_get() ^ 0xA511E9B3u);
		if(m_RngState == 0)
			m_RngState = 0x9E3779B9u;
		NextSequence();
	}

	const float Dt = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.05f);
	m_TickAccum += Dt;
	int Steps = 0;
	while(m_TickAccum >= TICK_DT && Steps < 4)
	{
		m_TickAccum -= TICK_DT;
		StepPhysicsTick();
		Steps++;
	}
	UpdateParticlesAndOverlays(Dt);

	const float IntraTick = std::clamp(m_TickAccum / TICK_DT, 0.0f, 1.0f);

	m_Screen = Screen;
	m_SafeLeft = SafeLeft;
	const float RightAvailW = std::max(180.0f, (Screen.x + Screen.w) - SafeLeft);
	m_ViewportCenter = vec2(SafeLeft + RightAvailW * 0.52f, Screen.y + Screen.h * 0.50f);
	m_ViewportHalf = vec2(RightAvailW * 0.48f, Screen.h * 0.45f);
	m_Zoom = std::clamp(std::min(RightAvailW / 580.0f, Screen.h / 420.0f), 0.52f, 0.92f);

	const float SeqSec = (float)m_Tick * TICK_DT;
	const float TotalSec = (float)m_MaxTicks * TICK_DT;
	const float BuildT = std::clamp(SeqSec / 1.05f, 0.0f, 1.0f);
	const float DissolveT = std::clamp((SeqSec - (TotalSec - 1.05f)) / 1.05f, 0.0f, 1.0f);

	DrawTiles(MasterAlpha, BuildT, DissolveT);
	DrawHooks(MasterAlpha, IntraTick);
	DrawProjectiles(MasterAlpha, IntraTick);
	DrawActors(MasterAlpha, IntraTick);
	DrawParticles(MasterAlpha);
	DrawOverlays(MasterAlpha, IntraTick);
}
#else
void CNullStage::Render(const CUIRect &, float, float) {}
#endif
