// Headless regression probe linked against the client's actual engine objects.
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <vector>
#include <game/client/component.h>
#include <game/gamecore.h>
#include <game/mapitems.h>
#include <game/teamscore.h>
#define private public
#include <game/collision.h>
#undef private
#include <game/client/null/aimbot.h>
#include <game/client/null/aim_geometry.h>
#include <game/client/gameclient.h>
#include <engine/client/backend_sdl.h>
#include <engine/shared/config.h>

struct CWindowEventTestAccess
{
	static void Backend(CGraphics_Threaded &Graphics, IGraphicsBackend *pBackend) { Graphics.m_pBackend = pBackend; }
};

class CEventBackend : public CGraphicsBackend_SDL_GL
{
public:
	int m_Updates = 0;
	CEventBackend() : CGraphicsBackend_SDL_GL({}) {}
	bool UpdateDisplayMode(int Index, ivec2 *pDesktopSize) override
	{
		m_Updates++;
		if(Index < 0 || Index > 1)
			return false;
		g_Config.m_GfxScreen = Index;
		*pDesktopSize = ivec2(1920, 1080);
		return true;
	}
};

class CEventGraphics : public CGraphics_Threaded
{
public:
	int m_Moves = 0;
	int m_Resizes = 0;
	bool SetWindowScreen(int Index, bool MoveToCenter) override
	{
		m_Moves++;
		return false;
	}
	void GotResized(int w, int h, int RefreshRate) override { m_Resizes++; }
};

struct CNullAimbotTestAccess
{
	using CArc = CNullAimbot::CArc;
 static bool Fire(int Previous,int Current){return CNullAimbot::FireNeedsAim(Previous,Current);}
 static bool Hook(int State,int Previous,int Current){return CNullAimbot::HookNeedsAim(State,Previous,Current);}
	static int Arcs(vec2 Origin, vec2 Target, float Curvature, float Speed, float TickSpeed, CArc *pArcs)
	{
		return CNullAimbot::Arcs(Origin, Target, Curvature, Speed, TickSpeed, pArcs);
	}
	static bool CanTarget(CNullAimbot &Bot, int Target, int Weapon)
	{
		return Bot.CanTarget(0, Target, Weapon);
	}
};

namespace {
int s_Checks = 0;
void Check(bool Condition, const char *pMessage)
{
	if(!Condition)
	{
		std::printf("FAIL: %s\n", pMessage);
		std::exit(1);
	}
	s_Checks++;
}
struct CMap
{
	CCollision m_Collision;
	std::vector<CTile> m_Tiles = std::vector<CTile>(20 * 20);
	std::vector<CTile> m_Front = std::vector<CTile>(20 * 20);
	CMap()
	{
		m_Collision.m_Width = 20;
		m_Collision.m_Height = 20;
		m_Collision.m_pTiles = m_Tiles.data();
		m_Collision.m_pFront = m_Front.data();
	}
	void Tile(int X, int Y, int Type) { m_Tiles[Y * 20 + X].m_Index = Type; }
};
int EngineHook(CMap &Map, vec2 From, vec2 Target, vec2 Direction, float Reach = 380.0f)
{
	CWorldCore World{};
	CTeamsCore Teams;
	CCharacterCore Own, Other;
	Own.Init(&World, &Map.m_Collision, &Teams);
	Other.Init(&World, &Map.m_Collision, &Teams);
	Own.Reset();
	Other.Reset();
	Own.m_Id = 0;
	Other.m_Id = 1;
	Own.m_Pos = From;
	Other.m_Pos = Target;
	Own.m_Tuning.m_HookLength = Reach;
	Own.SetAntiPingInterfereCallback([](int, bool) {});
	World.m_apCharacters[0] = &Own;
	World.m_apCharacters[1] = &Other;
	Own.m_Input = {};
	Own.m_Input.m_Hook = 1;
	Own.m_Input.m_TargetX = round_to_int(Direction.x * null_aim::INPUT_SCALE);
	Own.m_Input.m_TargetY = round_to_int(Direction.y * null_aim::INPUT_SCALE);
	for(int i = 0; i < 20; i++)
	{
		Own.Tick(true, false);
		if(Own.HookedPlayer() == 1)
			return 1;
		if(Own.m_HookState != HOOK_FLYING)
			break;
	}
	return -1;
}
int Trace(CMap &Map, vec2 From, vec2 Target, vec2 Direction, float Reach = 380.0f)
{
	return null_aim::TraceHook(&Map.m_Collision, From, Direction, 28.0f, Reach, 80.0f,
		[&](int) { return From; },
		[&](vec2 A, vec2 B, int) { return null_aim::HitsBody(A, B, Target, 30.0f) ? 1 : -1; });
}
}

int wmain()
{
 Check(!CNullAimbotTestAccess::Fire(0,0),"idle aim is not published");
 Check(!CNullAimbotTestAccess::Fire(1,2),"fire release alone does not track target");
 Check(CNullAimbotTestAccess::Fire(0,2),"press and release in one packet still aims shot");
 Check(CNullAimbotTestAccess::Fire(INPUT_STATE_MASK-1,0),"wrapped click counter preserves press");
 Check(CNullAimbotTestAccess::Fire(1,1),"held firing remains aimed");
 Check(CNullAimbotTestAccess::Hook(HOOK_GRABBED,0,1),"new hook press aims despite stale predicted grip");
 Check(!CNullAimbotTestAccess::Hook(HOOK_FLYING,1,1),"flying hook is not continuously retargeted");
 Check(!CNullAimbotTestAccess::Hook(HOOK_GRABBED,1,1),"latched hook is not continuously retargeted");
 const float NarrowFov=std::cos(pi/180.0f);
 Check(null_aim::HookFovIntersects(vec2(1,0),vec2(60,12),30,NarrowFov),"nearby hook body overlaps narrow cone");
 Check(!null_aim::HookFovIntersects(vec2(1,0),vec2(-60,0),30,NarrowFov),"hook body behind aim excluded");
 Check(!null_aim::HookFovIntersects(vec2(1,0),vec2(300,100),30,NarrowFov),"distant body outside cone excluded");

	{
		CEventBackend Backend;
		auto pGraphics = std::make_unique<CEventGraphics>();
		auto &Graphics = *pGraphics;
		CWindowEventTestAccess::Backend(Graphics, &Backend);
		g_Config.m_GfxScreen = 0;
		for(int Mode = 0; Mode <= 3; Mode++)
		{
			g_Config.m_GfxFullscreen = Mode;
			Check(Graphics.SwitchWindowScreen(0, false), "same-display event is accepted without window transition");
			Check(g_Config.m_GfxFullscreen == Mode && Graphics.m_Moves == 0, "display notification preserves each fullscreen mode");
		}
		Check(Graphics.SwitchWindowScreen(1, false), "actual monitor notification updates desktop state");
		Check(Backend.m_Updates == 1 && Graphics.m_Resizes == 1 && Graphics.m_Moves == 0, "monitor notification refreshes viewport without moving window");
		for(int i = 0; i < 100; i++)
			Graphics.SwitchWindowScreen(1, false);
		Check(Backend.m_Updates == 1 && Graphics.m_Resizes == 1 && Graphics.m_Moves == 0, "repeated display events cannot feed fullscreen transitions");
		Check(!Graphics.SwitchWindowScreen(2, false) && g_Config.m_GfxScreen == 1, "invalid display notification preserves current monitor");
		Graphics.SwitchWindowScreen(1, true);
		Check(Graphics.m_Moves == 1, "explicit monitor selection still enters the window move path");
	}
	{
		auto pClient = std::make_unique<CGameClient>();
		CNullAimbot Bot;
		Bot.OnInterfacesInit(pClient.get());
		pClient->m_Snap.m_aCharacters[1].m_Active = true;
		pClient->m_aClients[0].m_Team = 0;
		pClient->m_aClients[1].m_Team = 0;
		pClient->m_Teams.Team(0, 0);
		pClient->m_Teams.Team(1, 0);
		pClient->m_aClients[0].m_Solo = false;
		pClient->m_aClients[1].m_Solo = false;
		pClient->m_aClients[1].m_Paused = false;
		pClient->m_aClients[0].m_HookHitDisabled = false;
		pClient->m_aClients[0].m_LaserHitDisabled = false;
		pClient->m_aClients[0].m_HammerHitDisabled = false;
		const_cast<CTuningParams *>(pClient->GetTuning(0))->m_PlayerHooking = 1.0f;
		Check(CNullAimbotTestAccess::CanTarget(Bot, 1, -1), "snapshot-only target supported");
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 0, -1), "self excluded");
		pClient->m_aClients[1].m_Paused = true;
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 1, -1), "paused target excluded");
		pClient->m_aClients[1].m_Paused = false;
		pClient->m_aClients[1].m_Solo = true;
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 1, -1), "solo target excluded");
		pClient->m_aClients[1].m_Solo = false;
		pClient->m_Teams.Team(1, 1);
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 1, -1), "different DDRace team excluded");
		pClient->m_Teams.Team(1, 0);
		pClient->m_aClients[0].m_HookHitDisabled = true;
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 1, -1), "disabled player-hook respected");
		pClient->m_aClients[0].m_HookHitDisabled = false;
		pClient->m_aClients[0].m_LaserHitDisabled = true;
		Check(!CNullAimbotTestAccess::CanTarget(Bot, 1, WEAPON_LASER), "disabled weapon-hit respected");
		Check(CNullAimbotTestAccess::CanTarget(Bot, 1, WEAPON_HAMMER), "weapon hit gates independent");
	}
	const vec2 From(80.0f, 80.0f), Target(272.0f, 264.0f);
	CMap Map;
	Check(Trace(Map, From, Target, normalize(Target - From)) == 1, "open hook");
	Map.Tile(4, 3, TILE_SOLID);
	Map.Tile(3, 4, TILE_SOLID);
	Check(Trace(Map, From, Target, normalize(Target - From)) == -1, "blocked center ray");
	bool Alternative = false;
	for(float Angle : null_aim::HookAngles(&Map.m_Collision, From, Target, 28.0f))
	{
		const vec2 Direction(std::cos(Angle), std::sin(Angle));
		const int Result = Trace(Map, From, Target, Direction);
		Check(Result == EngineHook(Map, From, Target, Direction), "hook candidate matches real core");
		Alternative |= Result == 1;
	}
	Check(Alternative, "diagonal opening reaches body despite blocked center");
	for(int i = -100; i <= 100; i++)
	{
		const float Angle = pi / 4.0f + i * 0.0001f;
		const vec2 Direction(std::cos(Angle), std::sin(Angle));
		Check(Trace(Map, From, Target, Direction) == EngineHook(Map, From, Target, Direction), "corner quantization parity");
	}
	for(int Angle=0;Angle<360;Angle++)
	{
		const float Radians=Angle*pi/180.0f;
		const vec2 Direction(std::cos(Radians),std::sin(Radians));
		const ivec2 Packet=null_aim::RoundAim(Direction);
		Check(Packet.x!=0 || Packet.y!=0,"unit-length rotating aim never becomes zero packet");
		Check(dot(normalize(vec2(Packet.x,Packet.y)),Direction)>0.7f,"short rotating aim keeps its quadrant");
	}
	Check(null_aim::RoundAim(vec2(0,0))==ivec2(1,0),"zero aim has deterministic protocol-safe fallback");
	{
		struct CCandidate { int m_Id; float m_Score; };
		for(int Count : {0, 1, 16, 64, (int)MAX_CLIENTS})
		{
			std::vector<CCandidate> Reference;
			for(int Id=0; Id<Count; Id++) Reference.push_back({Id, (float)((Id*17)%7)});
			auto Optimized=Reference;
			std::stable_sort(Reference.begin(),Reference.end(),[](const auto &A,const auto &B){return A.m_Score<B.m_Score;});
			if(Count) null_aim::SortCandidates(Optimized.data(),Optimized.size());
			for(int Id=0;Id<Count;Id++) Check(Reference[Id].m_Id==Optimized[Id].m_Id,"allocation-free ranking preserves all ties and candidates");
		}
		CMap MotionMap;
		MotionMap.Tile(8,8,TILE_SOLID);
		int CachedComputes=0;
		constexpr int Bodies=64, Rays=64, Ticks=9;
		std::array<null_aim::CShortMotionCache,Bodies> Caches;
		for(int Ray=0;Ray<Rays;Ray++)
			for(int Tick=0;Tick<Ticks;Tick++)
				for(int Body=0;Body<Bodies;Body++)
				{
					const vec2 Pos(150+Body%8*20,150+Body/8*20),Velocity(Body%5-2,Body%7-3);
					auto Compute=[&](float Time){vec2 At=Pos,Vel=Velocity*Time;MotionMap.m_Collision.MoveBox(&At,&Vel,vec2(28,28),vec2(0,0));return At;};
					const vec2 Expected=Compute(std::min((float)Tick,4.0f));
					const vec2 Actual=Caches[Body].At((float)Tick,[&](float Time){CachedComputes++;return Compute(Time);});
					Check(std::memcmp(&Expected,&Actual,sizeof(Expected))==0,"crowded repeated-ray motion is bit-identical to uncached movement");
				}
		Check(CachedComputes==Bodies*5,"motion work depends on bodies and unique ticks rather than ray count");
		int Fractional=0;
		null_aim::CShortMotionCache FractionalCache;
		for(float Time:{0.25f,0.5f,1.25f,4.0f,7.0f})
		{
			const vec2 At=FractionalCache.At(Time,[&](float T){Fractional++;return vec2(T,T*2);});
			Check(At==vec2(std::min(Time,4.0f),std::min(Time,4.0f)*2),"fractional flight time remains exact");
		}
		Check(Fractional==4,"fractional motion is not rounded into integer cache");
		volatile float Sink=0;
		auto Measure=[&](bool Cached) {
			const auto Start=std::chrono::steady_clock::now();
			for(int Repeat=0;Repeat<8;Repeat++) {
				std::array<null_aim::CShortMotionCache,Bodies> LocalCaches;
				for(int Ray=0;Ray<Rays;Ray++) for(int Tick=0;Tick<Ticks;Tick++) for(int Body=0;Body<Bodies;Body++) {
					auto Compute=[&](float Time){vec2 At(150+Body%8*20,150+Body/8*20),Vel=vec2(Body%5-2,Body%7-3)*Time;MotionMap.m_Collision.MoveBox(&At,&Vel,vec2(28,28),vec2(0,0));return At;};
					const vec2 At=Cached?LocalCaches[Body].At((float)Tick,Compute):Compute(std::min((float)Tick,4.0f));
					Sink=Sink+At.x;
				}
			}
			return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-Start).count();
		};
		const auto BaselineUs=Measure(false),CachedUs=Measure(true);
		std::printf("Isolated crowded MoveBox benchmark: baseline=%lld us cache=%lld us (not gameplay FPS)\n",(long long)BaselineUs,(long long)CachedUs);
		std::printf("Crowded motion parity: %d queries, %d cached MoveBox calls\n",Bodies*Rays*Ticks,CachedComputes);
	}
	CMap Close;
 for(float Dist : {10.0f,20.0f,30.0f,42.0f,60.0f,80.0f})
  for(float Offset : {-12.0f,0.0f,12.0f})
   Check(Trace(Close,From,From+vec2(Dist,Offset),vec2(1,0))==EngineHook(Close,From,From+vec2(Dist,Offset),vec2(1,0)),"nearby hook contact matches real core");
 CMap Open;
	Check(Trace(Open, From, vec2(480, 80), vec2(1, 0)) == 1, "hook reaches body at range edge");
	Check(Trace(Open, From, vec2(500, 80), vec2(1, 0)) == -1, "body beyond hook range rejected");
	Open.Tile(5, 2, TILE_NOHOOK);
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == -1, "nohook blocks before player");
	Check(Trace(Open, From, vec2(145, 80), vec2(1, 0)) == 1, "player contact precedes wall contact");
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == EngineHook(Open, From, vec2(300, 80), vec2(1, 0)), "nohook parity");
	Open.m_Front[2 * 20 + 5].m_Index = TILE_THROUGH_ALL;
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == 1, "hook-specific through tile permits solid crossing");
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == EngineHook(Open, From, vec2(300, 80), vec2(1, 0)), "through tile engine parity");
	Open.Tile(5, 2, TILE_AIR);
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == -1, "through-all on empty space acts as hook blocker");
	int RehookTele=0;
	Check(Open.m_Collision.IntersectLine(From,vec2(300,80),nullptr,nullptr)==0,"generic wall query misses front-layer hook blocker");
	Check(Open.m_Collision.IntersectLineTeleHook(From,vec2(300,80),nullptr,nullptr,&RehookTele)!=0,"rehook query respects front-layer hook blocker");
	Check(Trace(Open, From, vec2(300, 80), vec2(1, 0)) == EngineHook(Open, From, vec2(300, 80), vec2(1, 0)), "front-layer blocker engine parity");

	for(float Curvature : {0.0f, 0.001f, 1.25f, 7.0f})
		for(vec2 Point : {vec2(100, 0), vec2(-200, 40), vec2(0, 100), vec2(0, -100), vec2(300, 150)})
		{
			CNullAimbotTestAccess::CArc Arcs[2];
			const int Count = CNullAimbotTestAccess::Arcs(vec2(0, 0), Point, Curvature, 1000.0f, 50.0f, Arcs);
			Check(Count > 0, "reachable ballistic point has arc");
			for(int i = 0; i < Count; i++)
			{
				if(Arcs[i].m_Ticks > 100.0f)
					continue; // the production solver also excludes these long arcs
				const vec2 End = CalcPos(vec2(0, 0), Arcs[i].m_Dir, Curvature, 1000.0f, Arcs[i].m_Ticks / 50.0f);
				Check(distance(End, Point) < 0.2f, "analytic arc arrives at target using engine CalcPos");
			}
		}
	std::printf("PASS: %d engine/geometry/ballistic checks\n", s_Checks);
	return 0;
}
