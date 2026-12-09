#include <game/client/null/ml_checkpoint.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <base/time.h>
#include <base/fs.h>
#include <fstream>
#include <iterator>
#include <numeric>
#include <engine/shared/jobs.h>
#include <game/gamecore.h>
#include <game/mapitems.h>
#include <game/mapbugs.h>
#include <engine/shared/config.h>
#define private public
#include <game/collision.h>
#undef private
#include <game/client/null/ml.h>
#include <game/client/null/ml_route.h>
#include <game/client/prediction/entities/character.h>

struct CNullSimTestAccess
{
	static bool HookerPresent(CNullSim &Sim) { return Sim.m_Base.GetCharacterById(1) != nullptr; }
 static void AddHooker(CNullSim &Sim) {
  CNetObj_Character N{}; N.m_X = 320; N.m_Y = 320; N.m_HookState = HOOK_GRABBED; N.m_HookedPlayer = 0;
  auto *C = new CCharacter(&Sim.m_Base, 1, &N); Sim.m_Base.InsertEntity(C);
 }
 static void Init(CNullSim &Sim, CCollision &Collision, CTuningParams *pTune, CMapBugs &Bugs)
	{
		Sim.m_ClientId = 0;
		Sim.m_pCollision = &Collision;
		Sim.m_Base.Init(&Collision, pTune, &Bugs);
		Sim.m_Base.m_GameTick = 100;
		Sim.m_Base.m_WorldConfig = {};
		Sim.m_Base.m_WorldConfig.m_IsDDRace = true;
		Sim.m_Base.m_WorldConfig.m_PredictDDRace = true;
		Sim.m_Base.m_WorldConfig.m_PredictTiles = true;
		Sim.m_Base.m_WorldConfig.m_PredictFreeze = 2;
		CNetObj_Character Net{};
		Net.m_X = 320; Net.m_Y = 320;
		Net.m_HookState = HOOK_IDLE; Net.m_HookedPlayer = -1;
		Net.m_Weapon = WEAPON_HAMMER;
		auto *pChar = new CCharacter(&Sim.m_Base, 0, &Net);
		pChar->m_IsLocal = true;
		Sim.m_Base.InsertEntity(pChar);
		Sim.Rewind();
	}
};
struct CNullMlTestAccess
{
	static CNullMl::CEnvironment &Get(CNullMl &Ml, int Id) { return *Ml.m_vEnvironments[Id]; }
	static void Frame(CNullMl &Ml, float Dt) { Ml.TrainingFrame(Dt); }
 static void Evaluate(CNullMl &Ml, CNullMl::CModel &M) { Ml.StartEvaluation(M); }
 static void Build(CNullMl &Ml, CNullMl::CModel &M) { Ml.BuildEvaluation(M); }
 static void SelectFirst(CNullMl &Ml) { Ml.m_SelectedModel = Ml.m_Models[0]; }
 static bool Advance(CNullMl &Ml, CNullMl::CEnvironment &E, bool Eval) { return Ml.Advance(E, *E.m_Model, Eval); }
 static CNullMlPolicy::CObservation Observe(CNullMl &Ml, CNullMl::CEnvironment &E) { return Ml.Observe(E); }
 static void Share(CNullMl &Ml) { Ml.m_vEnvironments[1]->m_Model = Ml.m_vEnvironments[0]->m_Model; Ml.m_Models.resize(1); Ml.m_SelectedModel = Ml.m_Models[0]; }
 static void ShareAll(CNullMl &Ml) { for(auto &E : Ml.m_vEnvironments) E->m_Model = Ml.m_Models[0]; Ml.m_Models.resize(1); Ml.m_SelectedModel = Ml.m_Models[0]; }
 static bool Reset(CNullMl &Ml, CNullMl::CEnvironment &E) { return Ml.ResetState(E); }
 static void Prepare(CNullMl &Ml, CNullMl::CModel &M) { M.m_Preparing = true; M.m_PrepareTask = Ml.Count(); }
 static bool StepClone(CNullMl &Ml, int Id) { return Ml.StepState(*Ml.m_vEnvironments[Id]->m_vClones[0], 1, 0, 0, 100, -100); }
 static const CNullMl::CEnvironment *Preview(CNullMl &Ml) { return Ml.m_Preview.get(); }
 static std::string Report(CNullMl &Ml, const CNullMl::CModel &M) { return Ml.LearningReport(M); }
 static bool HookAllowed(CNullMl &Ml, const CNullMl::CEnvironment &E) { return Ml.HookAllowed(E); }
};
static int s_Checks;
bool NullMlWriteCheckpoint(const CNullMlCheckpoint &, const std::string &);
std::shared_ptr<IJob> NullMlCreateCheckpointJob(CNullMlCheckpoint, std::string);
static void Check(bool Value, const char *pMessage)
{
	if(!Value) { std::printf("FAIL: %s\n", pMessage); std::exit(1); }
	++s_Checks;
}
#include "null_ml_policy_checks.h"
#include "null_ml_curriculum_checks.h"
static void LegacyInputFixture(int OldInputs, const char *Magic)
{
 auto Original = std::make_unique<CNullMlPolicy>(1703);
 Original->m_AdamStep = 71;
 for(int i = 0; i < Original->PARAMETERS; ++i) { Original->m_Moment[i] = (i%17-8)*0.01f; Original->m_Variance[i] = (i%13)*0.01f; }
 for(int j = 0; j < Original->HIDDEN; ++j) for(int i = OldInputs; i < Original->INPUTS; ++i) Original->m_First[j*(Original->INPUTS+1)+i] = 0;
 std::ostringstream O; O.precision(9); O << Magic << "\n1 14 1 600 12 789\n";
 const auto WriteOld = [&]() {
  O << Original->m_Random << ' ' << Original->m_AdamStep << '\n';
  for(int j = 0; j < Original->HIDDEN; ++j) for(int i = 0; i <= OldInputs; ++i) O << Original->m_First[j*(Original->INPUTS+1)+(i == OldInputs ? Original->INPUTS : i)] << ' ';
  O << '\n'; CNullMlCheckpoint::WriteArray(O,Original->m_Second); CNullMlCheckpoint::WriteArray(O,Original->m_Critic);
  for(const auto *A : {&Original->m_Moment,&Original->m_Variance}) {
   for(int j = 0; j < Original->HIDDEN; ++j) for(int i = 0; i <= OldInputs; ++i) O << (*A)[j*(Original->INPUTS+1)+(i == OldInputs ? Original->INPUTS : i)] << ' ';
   for(int i = Original->FIRST; i < Original->PARAMETERS; ++i) O << (*A)[i] << ' ';
   O << '\n';
  }
 };
 WriteOld(); WriteOld(); O << "0\n";
 auto Migrated = std::make_unique<CNullMlCheckpoint>();
 Check(CNullMlCheckpoint::Decode(O.str(),*Migrated) && Migrated->m_HasBest && Migrated->m_Updates == 14 && Migrated->m_Suite == 0,"legacy input layout migrates both policies and requires fresh evaluation");
 for(int j = 0; j < Original->HIDDEN; ++j) for(int i = OldInputs; i < Original->INPUTS; ++i) {
  Original->m_Moment[j*(Original->INPUTS+1)+i] = 0; Original->m_Variance[j*(Original->INPUTS+1)+i] = 0;
 }
 Check(SamePolicy(*Original,Migrated->m_Policy) && SamePolicy(*Original,Migrated->m_Best),"legacy migration exactly remaps all weights, Adam slots and RNG; new channels start at zero");
 CNullMlPolicy::CObservation X; X.fill(0.3f);
 std::array<float,CNullMlPolicy::HIDDEN> H;
 std::array<float,CNullMlPolicy::ACTIONS> Before, After;
 Original->Forward(X,H,Before); Migrated->m_Policy.Forward(X,H,After);
 Check(Before == After && Original->Value(X) == Migrated->m_Policy.Value(X),"legacy policy keeps exact outputs before learning new inputs");
 auto Reloaded = std::make_unique<CNullMlCheckpoint>();
 Check(CNullMlCheckpoint::Decode(Migrated->Encode(),*Reloaded) && SamePolicy(Migrated->m_Policy,Reloaded->m_Policy),"version 7 re-save preserves migrated optimizer and behavior");
}
static void ContextPreviewFixture(CTuningParams &Tune, CMapBugs &Bugs)
{
 CCollision Collision; std::vector<CTile> Tiles(256*32), Front(256*32);
 Collision.m_Width = 256; Collision.m_Height = 32; Collision.m_pTiles = Tiles.data(); Collision.m_pFront = Front.data();
 for(int x = 0; x < 256; ++x) Tiles[12*256+x].m_Index = TILE_SOLID;
 CNullMl Ml; Check(Ml.Configure(1),"context fixture allocated");
 auto &E = CNullMlTestAccess::Get(Ml,0); auto &M = *E.m_Model;
 CNullSimTestAccess::Init(E.m_Sim,Collision,&Tune,Bugs);
 E.m_Start = vec2(320,368); E.m_Goal = vec2(4000,368); E.m_HasStart = E.m_HasGoal = true;
 E.m_Sim.SetSandboxStart(E.m_Start); Check(Ml.ResetEnvironment(0),"context fixture resets");
 const auto Near = CNullMlTestAccess::Observe(Ml,E); E.m_Goal.x = 6000;
 const auto Far = CNullMlTestAccess::Observe(Ml,E);
 Check(Near[0] == Far[0] && Near[96] != Far[96],"far targets remain distinguishable after legacy distance saturates");
 for(int i = 0; i < 70; ++i) Check(CNullMlTestAccess::Advance(Ml,E,false),"history rolls over at bounded capacity");
 const auto Moving = CNullMlTestAccess::Observe(Ml,E);
 Check(E.m_HistoryCount == 64 && E.m_HistoryCursor == 6 && std::all_of(Moving.begin(),Moving.end(),[](float X) { return std::isfinite(X); }),"history is bounded and observation remains finite");
 Check(Ml.ResetEnvironment(0) && E.m_HistoryCount == 0,"episode reset discards movement memory");
 const auto Reset = CNullMlTestAccess::Observe(Ml,E);
 Check(std::all_of(Reset.begin()+100,Reset.begin()+112,[](float V){return V == 0;}),"new episode does not observe previous episode history");
 M.m_HasBest = true; M.m_Best = M.m_Policy; Ml.m_Selected = 0;
 auto Before = std::make_unique<CNullMlPolicy>(M.m_Policy);
 const int Episode = E.m_Episode; const auto Pos = E.m_Sim.Char()->m_Pos;
 Check(Ml.StartPreview(0) && Ml.Previewing(0),"best preview creates independent sandbox and frozen policy");
 for(int i = 0; i < 1000 && !E.m_Route->Ready(); ++i) CNullMlTestAccess::Frame(Ml,0.02f);
 for(int i = 0; i < 20; ++i) CNullMlTestAccess::Frame(Ml,0.02f);
 Check(CNullMlTestAccess::Preview(Ml)->m_Tick > 0 && E.m_Tick == 0 && E.m_Episode == Episode && E.m_Sim.Char()->m_Pos == Pos && SamePolicy(M.m_Policy,*Before),"preview cannot alter training world, episode counters, policy or RNG");
 Ml.StopPreview(); Check(!Ml.Previewing(0),"preview stops independently");
 for(int i = 0; i < 70; ++i) M.Consider(0.5f,(float)i);
 const std::string Report = CNullMlTestAccess::Report(Ml,M);
 Check(Report.find("\"schema\":1") != std::string::npos && Report.find("\"last_minibatch\"") != std::string::npos && Report.size() < 20000 && M.m_ProgressCount == 70,"diagnostic report retains bounded evaluation history");
 M.m_Updating = true; M.m_Samples.resize(32); M.m_Order.resize(32); std::iota(M.m_Order.begin(),M.m_Order.end(),0);
 E.m_Training = true; *Before = M.m_Policy;
 CNullMlTestAccess::Frame(Ml,0.1f);
 Check(M.m_LearningError && M.m_InvalidUpdates == 1 && !E.m_Training && M.m_Updates == 0 && SamePolicy(M.m_Policy,*Before),"production scheduler pauses invalid data without reporting a successful update");
}
static void HookReleaseFixture()
{
 // Flat semantic heads: the exploration objective must not favor hook merely
 // because its aim head has 64 variants.
 auto P = std::make_unique<CNullMlPolicy>(); P->m_First.fill(0); P->m_Second.fill(0);
 CNullMlPolicy::CSample S; S.m_Action = 4*P->AIMS;
 std::array<float,CNullMlPolicy::HIDDEN> H; std::array<float,CNullMlPolicy::OUTPUTS> Q;
 P->Heads(S.m_Observation,H,Q); S.m_Probability = P->Probability(Q,S.m_Action);
 CNullMlPolicy::CGradient G; CNullMlPolicy::CStatistics Stats;
 Check(P->Gradient(&S,1,G,Stats),"balanced semantic entropy gradient is valid");
 for(int A = 5; A < 7; ++A) for(int J = 0; J <= P->HIDDEN; ++J)
  Check(std::abs(G[P->FIRST+A*(P->HIDDEN+1)+J]) < 1e-8f,"uniform aim choices do not push hook toward holding");
 S.m_Advantage = 1;
 Check(P->Gradient(&S,1,G,Stats) && G[P->FIRST+5*(P->HIDDEN+1)+P->HIDDEN] > 0 && G[P->FIRST+6*(P->HIDDEN+1)+P->HIDDEN] < 0,"successful release can increase release preference through PPO");
 const float OffBefore = Q[5];
 Check(P->Update(&S,1),"release advantage applies a real PPO update");
 P->Heads(S.m_Observation,H,Q); Check(Q[5] > OffBefore,"learning actually increases release probability");
 P->m_Second[6*(P->HIDDEN+1)+P->HIDDEN] = 30;
 P->m_Second[5*(P->HIDDEN+1)+P->HIDDEN] = -30;
 P->Heads(S.m_Observation,H,Q);
 Check(Q[5] >= 0.04999f && Q[6] <= 0.95001f,"collapsed hook policy retains a real release exploration probability");
 int Releases = 0; for(int I = 0; I < 4000; ++I) Releases += P->Sample(S.m_Observation)/P->AIMS%2 == 0;
 Check(Releases > 100 && Releases < 300,"strong hold preference still samples release repeatedly");
 auto Saved = std::make_unique<CNullMlPolicy>(*P);
 S.m_HookAllowed = false; S.m_Action = P->AIMS; S.m_Probability = 0.5f;
 Check(!P->Update(&S,1,nullptr,&Stats) && Stats.m_Result == CNullMlPolicy::EUpdateResult::INVALID && SamePolicy(*P,*Saved),"forbidden held-hook sample is rejected without partial optimizer changes");
 // Real physics: attach to a ceiling, let motion settle, then exercise the
 // production action mask with an actor that always greedily holds upward.
 CMlCourse Course(3); Course.m_Tune.m_HookDuration = 20;
 CNullMl Ml; Check(Ml.Configure(1),"hook release environment allocated");
 auto &E = CNullMlTestAccess::Get(Ml,0); auto &M = *E.m_Model;
 CNullSimTestAccess::Init(E.m_Sim,Course.m_Collision,&Course.m_Tune,Course.m_Bugs);
 E.m_Start = Course.Start(); E.m_Goal = vec2(640,368); E.m_HasStart = E.m_HasGoal = true; E.m_Limit = 1000;
 E.m_Sim.SetSandboxStart(E.m_Start); Check(CNullMlTestAccess::Reset(Ml,E),"hook fixture resets");
 while(!E.m_Route->Ready()) E.m_Route->Build();
 M.m_Policy = *P;
 M.m_Policy.m_Second[(7+48)*(P->HIDDEN+1)+P->HIDDEN] = 30;
 M.m_Policy.m_Second[(P->HIDDEN+1)+P->HIDDEN] = 30; // idle direction
 M.m_Policy.m_Second[3*(P->HIDDEN+1)+P->HIDDEN] = 30; // no jump
 for(int I = 0; I < 20; ++I) Check(Ml.Step(0,0,0,1,0,-1000),"productive hook ascent advances");
 Check(E.m_Sim.Char()->m_Pos.y < E.m_Start.y-64 && CNullMlTestAccess::HookAllowed(Ml,E),"productive ascent is allowed to keep holding hook");
 for(int I = 0; I < 400 && E.m_HookStalledTicks < 100; ++I) Check(Ml.Step(0,0,0,1,0,-1000),"ceiling hold advances real prediction");
 std::printf("Hook hang fixture: tick=%d state=%d hold=%d stall=%d pos=(%.2f,%.2f) origin=(%.2f,%.2f) best=%.2f\n",E.m_Tick,E.m_Sim.Char()->Core()->m_HookState,E.m_HookHeldTicks,E.m_HookStalledTicks,E.m_Sim.Char()->m_Pos.x,E.m_Sim.Char()->m_Pos.y,E.m_HookStallOrigin.x,E.m_HookStallOrigin.y,E.m_HookBestDistance);
 Check(E.m_Sim.Char()->Core()->m_HookState == HOOK_GRABBED && E.m_HookStalledTicks == 100 && !CNullMlTestAccess::HookAllowed(Ml,E),"two stationary seconds detect held-hook deadlock");
 const auto Before = CNullMlTestAccess::Observe(Ml,E);
 Check(Before[128] == 1 && Before[129] > 2 && Before[130] == 1 && Before[131] == 0,"actor observes hold duration, stall and release availability");
 Check(CNullMlTestAccess::Advance(Ml,E,false),"production learner applies forced release distribution");
 const auto &Actual = E.m_vExperience.back();
 Check(!Actual.m_HookAllowed && Actual.m_Action/P->AIMS%2 == 0 && !E.m_Input.m_Hook && E.m_Sim.Char()->Core()->m_HookState == HOOK_IDLE,"release sample matches actual input and detached physical hook");
 M.m_Policy.Heads(Actual.m_Observation,H,Q,nullptr,false);
 Check(std::abs(Actual.m_Probability-M.m_Policy.Probability(Q,Actual.m_Action)) < 1e-7 && M.m_Policy.Gradient(&Actual,1,G,Stats),"PPO records the masked likelihood without post-sampling input rewriting");
 for(int A = 5; A < 7; ++A) for(int J = 0; J <= P->HIDDEN; ++J)
  Check(G[P->FIRST+A*(P->HIDDEN+1)+J] == 0,"forced release does not invent a learnable hook choice");
 for(int I = 0; I < 3; ++I) Check(CNullMlTestAccess::Advance(Ml,E,true) && !E.m_Input.m_Hook,"stalled hook remains released for eight physics ticks");
 Check(CNullMlTestAccess::HookAllowed(Ml,E),"hook becomes available after release interval");
 Check(CNullMlTestAccess::Advance(Ml,E,true) && E.m_Input.m_Hook,"moving actor can fire hook again after release");
 // A failed shot must be released to arm the next launch, even without stall.
 Check(CNullMlTestAccess::Reset(Ml,E),"failed hook scenario resets timers");
 for(int I = 0; I < 45; ++I) Check(Ml.Step(0,0,0,1,1000,0),"missed hook shot advances");
 Check(E.m_Sim.Char()->Core()->m_HookState == HOOK_RETRACTED && !CNullMlTestAccess::HookAllowed(Ml,E),"spent hook requires release rather than endlessly held input");
 Check(CNullMlTestAccess::Advance(Ml,E,true) && !E.m_Input.m_Hook && E.m_Sim.Char()->Core()->m_HookState == HOOK_IDLE,"missed hook is physically rearmed by release");
 Check(CNullMlTestAccess::Reset(Ml,E) && E.m_HookHeldTicks == 0 && E.m_HookStalledTicks == 0 && E.m_HookReleaseTicks == 0,"episode resets all hook context");
}
static void DetourAndReconnectFixture()
{
 CMlCourse Course(0); auto &C = Course.m_Collision;
 // A pocket close to the goal, with its only exit on the opposite side.
 for(int X = 10; X <= 20; ++X) Course.m_Tiles[7*64+X].m_Index = TILE_SOLID;
 for(int Y = 7; Y < 12; ++Y) Course.m_Tiles[Y*64+20].m_Index = TILE_SOLID;
 CNullMl Ml; Check(Ml.Configure(1),"detour workspace allocated");
 CNullMlTestAccess::SelectFirst(Ml);
 auto &E = CNullMlTestAccess::Get(Ml,0); auto Model = E.m_Model;
 CNullSimTestAccess::Init(E.m_Sim,C,&Course.m_Tune,Course.m_Bugs);
 E.m_Start = vec2(624,368); E.m_Goal = vec2(720,368); E.m_HasStart = E.m_HasGoal = E.m_HasMap = true; E.m_MapCrc = 713;
 E.m_Sim.SetSandboxStart(E.m_Start); E.m_Seconds = 20; E.m_CloneCount = 2;
 Check(CNullMlTestAccess::Reset(Ml,E),"detour snapshot reset");
 E.m_Route->Build(1); Check(!E.m_Route->Ready(),"route build is incremental");
 for(int I = 0; I < 10000 && !E.m_Route->Ready(); ++I) E.m_Route->Build();
 Check(E.m_Route->Ready(),"detour route completes within bounded work");
 const vec2 Away = E.m_Start-vec2(32,0);
 Check(distance(Away,E.m_Goal) > distance(E.m_Start,E.m_Goal) && E.m_Route->Distance(Away) < E.m_Route->Distance(E.m_Start),"moving away from finish toward the exit improves route distance");
 const auto X = CNullMlTestAccess::Observe(Ml,E);
 Check(X[0] < 0 && X[96] > 0,"policy sees left exit while retaining true goal on the right");
 Check(Ml.Step(0,-1,0,0,0,-1000) && E.m_Reward > -0.01f,"real movement toward detour receives progress reward");
 Check(CNullMlTestAccess::Reset(Ml,E) && Ml.Step(0,0,0,0,0,-1000) && E.m_Reward <= -0.009f,"waiting near wall earns no proximity reward");
 Check(Ml.Train(0,true) && E.m_vClones.size() == 1 && E.m_vClones[0]->m_Route == E.m_Route,"task clones share one prepared route field");
 const auto Start = E.m_Start, Goal = E.m_Goal; const int Episodes = E.m_Episode;
 auto Policy = std::make_unique<CNullMlPolicy>(Model->m_Policy);
 Ml.OnReset();
 const auto &Retained = *Ml.Environment(0);
 Check(Ml.Count() == 1 && Ml.SelectedModel() == Model && Retained.m_Model == Model,"disconnect retains selected model and tasks");
 Check(Retained.m_HasStart && Retained.m_HasGoal && Retained.m_HasMap && Retained.m_MapCrc == 713 && Retained.m_Start == Start && Retained.m_Goal == Goal && Retained.m_Seconds == 20 && Retained.m_CloneCount == 2 && Retained.m_Episode == Episodes,"disconnect retains points, map identity and task settings");
 Check(!Retained.m_Ready && !Retained.m_Training && !Retained.m_Sim.Char() && !Retained.m_Sim.Collision() && !Retained.m_Route && SamePolicy(Model->m_Policy,*Policy),"disconnect destroys collision pointers without losing learned policy");
 auto &Reloaded = CNullMlTestAccess::Get(Ml,0);
 CNullSimTestAccess::Init(Reloaded.m_Sim,C,&Course.m_Tune,Course.m_Bugs); Reloaded.m_Sim.SetSandboxStart(Reloaded.m_Start);
 Check(CNullMlTestAccess::Reset(Ml,Reloaded) && Reloaded.m_Start == Start && Reloaded.m_Goal == Goal,"same-map fresh snapshot reuses saved points");
 Ml.OnReset(); Ml.OnReset(); Check(Ml.Count() == 1 && Ml.Environment(0)->m_Start == Start,"repeated resets preserve points");
 Model->m_Name = "retained-model";
 Check(Ml.OpenModel("retained-model") && Ml.Count() == 1 && Ml.SelectedModel() == Model && Ml.m_Selected == 0,"opening retained model selects its task without duplication");
 Model->m_Name.clear();
 // Seal the exit: there must be no fabricated distance through the wall.
 for(int Y = 7; Y < 12; ++Y) Course.m_Tiles[Y*64+9].m_Index = TILE_SOLID;
 CNullMlRoute Closed(&C,Goal); while(!Closed.Ready()) Closed.Build();
 Check(Closed.Distance(Start) < 0 && Closed.Waypoint(Start) == Start,"disconnected pocket has no false geometric shortcut");
 CCollision Oversized; Oversized.m_Width = 1048577; Oversized.m_Height = 1;
 CNullMlRoute Bounded(&Oversized,vec2(16,16));
 Check(Bounded.Ready() && Bounded.Distance(Start) < 0 && Bounded.Waypoint(Start) == Start,"oversized maps safely decline route allocation");
}
static void PerformanceFixture(CCollision &Collision, CTuningParams &Tune, CMapBugs &Bugs)
{
 CNullMl Cached, Uncached;
 Check(Cached.Configure(1) && Uncached.Configure(1), "performance comparison allocates independent fixtures");
 for(auto *Ml : {&Cached, &Uncached}) {
  auto &E = CNullMlTestAccess::Get(*Ml, 0); CNullSimTestAccess::Init(E.m_Sim, Collision, &Tune, Bugs);
  E.m_Start = vec2(320,368); E.m_Goal = vec2(640,368); E.m_HasStart = E.m_HasGoal = true;
  E.m_Sim.SetSandboxStart(E.m_Start); Check(CNullMlTestAccess::Reset(*Ml, E), "performance fixture resets");
 }
 int64_t Times[2]{}; int Index = 0;
 for(auto *Ml : {&Uncached, &Cached}) {
  auto &E = CNullMlTestAccess::Get(*Ml, 0); const int64_t Begin = time_get();
  for(int i = 0; i < 2048; ++i) {
   if(Ml == &Uncached) E.m_ObservationReady = false;
   if(E.m_vExperience.size() == CNullMl::ROLLOUT) E.m_vExperience.clear();
   Check(CNullMlTestAccess::Advance(*Ml, E, false), "cached rollout advances");
  }
  Times[Index++] = time_get() - Begin;
 }
 const auto &A = *Cached.Environment(0), &B = *Uncached.Environment(0);
 Check(A.m_Tick == B.m_Tick && A.m_Episode == B.m_Episode && A.m_Sim.Char()->m_Pos == B.m_Sim.Char()->m_Pos && A.m_Model->m_Policy.m_Random == B.m_Model->m_Policy.m_Random, "observation reuse preserves physics and exploration sequence");
 Check(A.m_vExperience.size() == B.m_vExperience.size(), "cached and uncached sample counts match");
 for(size_t i = 0; i < A.m_vExperience.size(); ++i) {
  const auto &X = A.m_vExperience[i], &Y = B.m_vExperience[i];
  Check(X.m_Observation == Y.m_Observation && X.m_Action == Y.m_Action && X.m_Probability == Y.m_Probability && X.m_NextValue == Y.m_NextValue && X.m_Reward == Y.m_Reward, "observation reuse preserves PPO samples exactly");
 }
 std::printf("2048 rollout decisions: uncached=%lld us cached=%lld us\n", (long long)(Times[0]*1000000/time_freq()), (long long)(Times[1]*1000000/time_freq()));
 CNullMlPolicy::CObservation X{}; X[0] = 0.25f;
 std::array<float, CNullMlPolicy::HIDDEN> H; std::array<float, CNullMlPolicy::OUTPUTS> Q;
 A.m_Model->m_Policy.Heads(X,H,Q);
 Check(A.m_Model->m_Policy.Value(X) == A.m_Model->m_Policy.Value(H), "critic-only inference is numerically identical");
 auto &M = *CNullMlTestAccess::Get(Cached,0).m_Model;
 M.m_Samples.resize(16384);
 for(size_t i = 0; i < M.m_Samples.size(); ++i) M.m_Samples[i].m_Advantage = (float)((int)(i%137)-68)/7;
 auto Expected = M.m_Samples; CNullMlPolicy::Normalize(Expected);
 CNullMlTestAccess::Prepare(Cached,M);
 for(int i = 0; i < 1000 && M.m_Preparing; ++i) CNullMlTestAccess::Frame(Cached,0.001f);
 Check(!M.m_Preparing && M.m_Updating && M.m_Order.size() == Expected.size(), "chunked preparation finishes a large batch");
 for(size_t i = 0; i < Expected.size(); ++i) Check(M.m_Samples[i].m_Advantage == Expected[i].m_Advantage && M.m_Order[i] == i, "chunked normalization matches reference exactly");
 auto C = std::make_unique<CNullMlCheckpoint>(); C->m_Policy = A.m_Model->m_Policy;
 const std::string Path = "ml-checkpoint-probe-" + std::to_string(time_get()) + ".model";
 CJobPool Pool; Pool.Init(1);
 auto Writer = NullMlCreateCheckpointJob(*C,Path); Pool.Add(Writer);
 C->m_Policy.m_First[0] += 1;
 Pool.Shutdown();
 Check(Writer->State() == IJob::STATE_DONE, "engine worker completes non-abortable checkpoint before shutdown");
 std::ifstream File(Path); std::string Data((std::istreambuf_iterator<char>(File)), {}); File.close();
 auto Loaded = std::make_unique<CNullMlCheckpoint>();
 Check(CNullMlCheckpoint::Decode(Data, *Loaded) && Loaded->m_Policy.m_First[0] == A.m_Model->m_Policy.m_First[0], "background writer owns immutable snapshot");
 Check(NullMlWriteCheckpoint(*C, Path), "checkpoint atomically replaces existing file");
 Check(!NullMlWriteCheckpoint(*C, Path + "/missing/model"), "invalid checkpoint destination reports failure");
 Check(fs_remove(Path.c_str()) == 0, "checkpoint probe removes only its own file");
 CNullMl Reuse; Check(Reuse.Configure(1), "evaluation reuse fixture allocated");
 auto &R = CNullMlTestAccess::Get(Reuse,0); CNullSimTestAccess::Init(R.m_Sim,Collision,&Tune,Bugs);
 R.m_Start = vec2(320,368); R.m_Goal = vec2(640,368); R.m_HasStart = R.m_HasGoal = true;
 R.m_Sim.SetSandboxStart(R.m_Start); Check(CNullMlTestAccess::Reset(Reuse,R), "evaluation reuse source resets");
 auto &RM = *R.m_Model; CNullMlTestAccess::Evaluate(Reuse,RM);
 Check(RM.m_Evaluations.empty() && RM.m_BuildingEvaluation, "starting evaluation does not allocate all worlds in the current frame");
 while(RM.m_BuildingEvaluation) CNullMlTestAccess::Build(Reuse,RM);
 auto *Retained = RM.m_Evaluations[0].get(); auto Copies = Retained->m_Sim.Copies();
 CNullMlTestAccess::Evaluate(Reuse,RM); while(RM.m_BuildingEvaluation) CNullMlTestAccess::Build(Reuse,RM);
 Check(RM.m_Evaluations[0].get() == Retained && Retained->m_Sim.Copies() == Copies+1, "unchanged evaluation reuses allocation and snapshot with only one rewind");
 Copies = Retained->m_Sim.Copies(); ++R.m_SnapshotRevision;
 CNullMlTestAccess::Evaluate(Reuse,RM); while(RM.m_BuildingEvaluation) CNullMlTestAccess::Build(Reuse,RM);
 Check(Retained->m_Sim.Copies() > Copies+1, "changed snapshot revision refreshes evaluation base physics");
 CNullMlTestAccess::SelectFirst(Reuse);
 for(int i = 1; i < CNullMl::MAX_TASKS; ++i) {
  const int Id = Reuse.AddTask(); Check(Id == i, "many-task evaluation fixture appends explicit tasks");
  auto &Task = CNullMlTestAccess::Get(Reuse,Id); Task.m_Sim.SeedFrom(R.m_Sim);
  Task.m_Start = R.m_Start; Task.m_Goal = R.m_Goal; Task.m_HasStart = Task.m_HasGoal = true;
  Check(CNullMlTestAccess::Reset(Reuse,Task), "many-task fixture preserves ready physics");
 }
 const int64_t BeginEvaluation = time_get(); CNullMlTestAccess::Evaluate(Reuse,RM);
 const int64_t StartLatency = time_get()-BeginEvaluation; int64_t BuildPeak = 0;
 while(RM.m_BuildingEvaluation) {
  const size_t Before = RM.m_Evaluations.size(); const int64_t Begin = time_get(); CNullMlTestAccess::Build(Reuse,RM);
  BuildPeak = std::max(BuildPeak,time_get()-Begin);
  Check(RM.m_Evaluations.size() <= Before+1, "evaluation construction creates at most one task world per operation");
 }
 Check(RM.m_Evaluations.size() == CNullMl::MAX_TASKS, "incremental evaluation retains all 64 configured tasks");
 std::printf("64-task evaluation: start=%lld us peak build operation=%lld us\n", (long long)(StartLatency*1000000/time_freq()), (long long)(BuildPeak*1000000/time_freq()));
 CNullMl Load; Check(Load.Configure(1), "frame latency fixture allocated");
 auto &E = CNullMlTestAccess::Get(Load, 0); CNullSimTestAccess::Init(E.m_Sim, Collision, &Tune, Bugs);
 E.m_Start = vec2(320,368); E.m_Goal = vec2(640,368); E.m_HasStart = E.m_HasGoal = true;
 E.m_CloneCount = 128; E.m_Seconds = 2.5f; E.m_Model->m_Speed = 100;
 E.m_Sim.SetSandboxStart(E.m_Start);
 Check(CNullMlTestAccess::Reset(Load,E) && Load.Train(0,true), "128-lane production latency fixture starts");
 std::vector<int64_t> Frames;
 for(int i = 0; i < 30000 && E.m_Model->m_Updates < 2; ++i) {
  const int64_t Begin = time_get(); CNullMlTestAccess::Frame(Load,0.001f); Frames.push_back(time_get()-Begin);
 }
 Check(E.m_Model->m_Updates >= 2, "small frame budget still completes large shared PPO batches");
 std::sort(Frames.begin(), Frames.end());
 std::printf("128-lane training, 1ms game frames: p50=%lld p99=%lld max=%lld us (%zu frames)\n", (long long)(Frames[Frames.size()/2]*1000000/time_freq()), (long long)(Frames[Frames.size()*99/100]*1000000/time_freq()), (long long)(Frames.back()*1000000/time_freq()), Frames.size());
}
static void SpeedFixture(CCollision &Collision, CTuningParams &Tune, CMapBugs &Bugs)
{
 CNullMl Slow, Fast; Check(Slow.Configure(1) && Fast.Configure(1), "speed comparison fixtures allocated");
 for(auto *Ml : {&Slow, &Fast}) {
  auto &E = CNullMlTestAccess::Get(*Ml, 0); CNullSimTestAccess::Init(E.m_Sim, Collision, &Tune, Bugs);
  E.m_Start = vec2(320,368); E.m_Goal = vec2(1600,368); E.m_HasStart = E.m_HasGoal = true; E.m_Sim.SetSandboxStart(E.m_Start);
  E.m_Model->m_HasBest = true; E.m_Model->m_Best = E.m_Model->m_Policy; E.m_Model->m_Suite = 1;
  Check(Ml->ResetEnvironment(0) && Ml->Train(0, true), "speed comparison starts training");
  while(!E.m_Route->Ready()) E.m_Route->Build();
 }
 CNullMlTestAccess::Get(Fast, 0).m_Model->m_Speed = 20;
 const auto RunToTick = [](CNullMl &Ml, int Target) {
  int Frames = 0; auto &E = CNullMlTestAccess::Get(Ml,0);
  while(E.m_Tick < Target && Frames < 2000) {
   // Compare equal physical time without assuming every frame can fit a
   // whole accelerated burst. Existing queued time is counted too.
   const float Dt = std::clamp(((Target-E.m_Tick)*0.02f-E.m_Clock)/E.m_Model->m_Speed,0.0f,0.02f);
   CNullMlTestAccess::Frame(Ml,Dt); ++Frames;
  }
  return Frames;
 };
 const int FastFrames = RunToTick(Fast,20), SlowFrames = RunToTick(Slow,20);
 Check(FastFrames < SlowFrames, "training acceleration runs more original physics ticks per frame");
 Check(Fast.Environment(0)->m_Tick == Slow.Environment(0)->m_Tick && Fast.Environment(0)->m_Sim.Char()->m_Pos == Slow.Environment(0)->m_Sim.Char()->m_Pos && Fast.Environment(0)->m_Sim.Char()->Core()->m_Vel == Slow.Environment(0)->m_Sim.Char()->Core()->m_Vel, "training speed does not change physics at equal simulated time");
 Check(Fast.Environment(0)->m_Model->m_Policy.m_Random == Slow.Environment(0)->m_Model->m_Policy.m_Random, "speed preserves the same action sequence in a single lane");
 CNullMlTestAccess::Get(Fast, 0).m_Model->m_Speed = 1;
 CNullMlTestAccess::Get(Slow, 0).m_Model->m_Speed = 20;
 const int TargetTick = Fast.Environment(0)->m_Tick + 20;
 RunToTick(Fast,TargetTick); RunToTick(Slow,TargetTick);
 Check(Fast.Environment(0)->m_Tick == Slow.Environment(0)->m_Tick && Fast.Environment(0)->m_Tick >= TargetTick && Fast.Environment(0)->m_Sim.Char()->m_Pos == Slow.Environment(0)->m_Sim.Char()->m_Pos && Fast.Environment(0)->m_Model->m_Policy.m_Random == Slow.Environment(0)->m_Model->m_Policy.m_Random, "changing speed in both directions mid-rollout preserves physics and exploration");
}
static void ContinuousEpisodeFixture(CCollision &Collision, CTuningParams &Tune, CMapBugs &Bugs)
{
 CNullMl Ml; Check(Ml.Configure(1), "continuous episode fixture allocated");
 auto &E = CNullMlTestAccess::Get(Ml, 0); auto &M = *E.m_Model;
 CNullSimTestAccess::Init(E.m_Sim, Collision, &Tune, Bugs);
 E.m_Start = vec2(320,368); E.m_Goal = vec2(1600,368);
 E.m_HasStart = E.m_HasGoal = true; E.m_Seconds = 12; E.m_CloneCount = 2;
 E.m_Sim.SetSandboxStart(E.m_Start);
 // Stay still so this tests time continuity, not success of a learned policy.
 M.m_Policy.m_First.fill(0); M.m_Policy.m_Second.fill(0);
 for(int Head : {1, 3, 5}) M.m_Policy.m_Second[Head*(CNullMlPolicy::HIDDEN+1)+CNullMlPolicy::HIDDEN] = 20;
 M.m_HasBest = true; M.m_Best = M.m_Policy; M.m_Suite = 1;
 Check(Ml.ResetEnvironment(0) && Ml.Train(0, true), "continuous episode starts");
 const int Episode = E.m_Episode, CloneEpisode = E.m_vClones[0]->m_Episode;
 M.m_Speed = 100;
 int Boundaries = 0;
 for(int Frame = 0; Frame < 20000 && Boundaries < 2; ++Frame) {
  if(M.m_Restarting) {
   const int Tick = E.m_Tick, CloneTick = E.m_vClones[0]->m_Tick;
   const auto Pos = E.m_Sim.Char()->m_Pos, Vel = E.m_Sim.Char()->Core()->m_Vel;
   const int Hook = E.m_Sim.Char()->Core()->m_HookState, Freeze = E.m_Sim.FreezeTicksLeft();
   const float Reward = E.m_TotalReward;
   const auto Weights = M.m_Policy.m_First;
   const auto Moments = M.m_Policy.m_Moment;
   const auto Random = M.m_Policy.m_Random, Adam = M.m_Policy.m_AdamStep;
   M.m_Speed = Boundaries == 0 ? 1 : 100;
   for(int i = 0; i < 100 && M.m_Restarting; ++i) CNullMlTestAccess::Frame(Ml, 0.02f);
   Check(!M.m_Restarting && E.m_vExperience.empty() && E.m_vClones[0]->m_vExperience.empty(), "policy boundary clears all consumed rollout samples");
   Check(E.m_Tick == Tick && E.m_vClones[0]->m_Tick == CloneTick && E.m_Episode == Episode && E.m_vClones[0]->m_Episode == CloneEpisode, "policy update preserves elapsed time and episode for every lane");
   Check(E.m_Sim.Char()->m_Pos == Pos && E.m_Sim.Char()->Core()->m_Vel == Vel && E.m_TotalReward == Reward && E.m_Sim.Char()->Core()->m_HookState == Hook && E.m_Sim.FreezeTicksLeft() == Freeze, "policy boundary preserves physical state and episode return");
   Check(M.m_Policy.m_First == Weights && M.m_Policy.m_Moment == Moments && M.m_Policy.m_Random == Random && M.m_Policy.m_AdamStep == Adam, "speed changes and rollout cleanup preserve learner state");
   ++Boundaries;
  } else CNullMlTestAccess::Frame(Ml, 0.1f);
 }
 Check(Boundaries == 2 && E.m_Tick == 512 && E.m_vClones[0]->m_Tick == 512, "production learner reaches beyond 5.12 seconds across two updates");
 while(!E.m_Done) Check(CNullMlTestAccess::Advance(Ml, E, false), "continued episode reaches configured timeout");
 Check(E.m_Tick == 600 && !E.m_Terminated, "12 second timeout remains a truncation");
 Check(CNullMlTestAccess::Advance(Ml, E, false) && E.m_Episode == Episode+1 && E.m_Tick == 2, "actual episode end still resets the physical world");
}
static void MultiLaneSpeedFixture(CCollision &Collision, CTuningParams &Tune, CMapBugs &Bugs)
{
 CNullMl Slow, Fast;
 for(auto *Ml : {&Slow,&Fast}) {
  Check(Ml->Configure(2),"multi-lane speed fixture allocated"); CNullMlTestAccess::ShareAll(*Ml);
  auto &M = *CNullMlTestAccess::Get(*Ml,0).m_Model;
  M.m_Policy = CNullMlPolicy(73); M.m_Best = M.m_Policy; M.m_HasBest = true; M.m_Suite = 1;
  M.m_Speed = Ml == &Slow ? 1 : 100;
  for(int Id = 0; Id < 2; ++Id) {
   auto &E = CNullMlTestAccess::Get(*Ml,Id); CNullSimTestAccess::Init(E.m_Sim,Collision,&Tune,Bugs);
   E.m_Start = vec2(320,368); E.m_Goal = vec2(640+Id*96,368); E.m_HasStart = E.m_HasGoal = true;
   E.m_CloneCount = 2; E.m_Seconds = 3; E.m_Sim.SetSandboxStart(E.m_Start);
   Check(Ml->ResetEnvironment(Id) && Ml->Train(Id,true),"independent lane streams start");
  }
  for(int Frame = 0; Frame < 20000 && M.m_Updates < 2; ++Frame) CNullMlTestAccess::Frame(*Ml,0.1f);
  Check(M.m_Updates == 2,"multi-lane speed fixture completes two updates");
 }
 Check(SamePolicy(Slow.Environment(0)->m_Model->m_Policy,Fast.Environment(0)->m_Model->m_Policy),"speed and CPU interleaving preserve exact shared weights, optimizer and RNG across multiple tasks and clones");
 for(int Id = 0; Id < 2; ++Id) {
  const auto &A = *Slow.Environment(Id), &B = *Fast.Environment(Id);
  Check(A.m_ActionRandom == B.m_ActionRandom && A.m_Sim.Char()->m_Pos == B.m_Sim.Char()->m_Pos && A.m_vClones[0]->m_ActionRandom == B.m_vClones[0]->m_ActionRandom,"per-lane random streams preserve physical trajectories across speed changes");
 }
}
static void LearningFixture(CCollision &Collision, CTuningParams &Tune, CMapBugs &Bugs)
{
 for(unsigned Seed : {1u, 17u, 131u}) {
  CNullMl Ml; Check(Ml.Configure(1), "learning fixture allocated");
  auto &E = CNullMlTestAccess::Get(Ml, 0); auto &P = E.m_Model->m_Policy;
  P = CNullMlPolicy(Seed);
  CNullSimTestAccess::Init(E.m_Sim, Collision, &Tune, Bugs);
  E.m_Start = vec2(320, 368); E.m_Goal = vec2(640, 368); E.m_HasStart = E.m_HasGoal = true; E.m_Seconds = 2.5f; E.m_Limit = 125;
  E.m_Sim.SetSandboxStart(E.m_Start);
  const auto Evaluate = [&]() {
   CNullMlTestAccess::Reset(Ml, E);
   while(!E.m_Done) Check(CNullMlTestAccess::Advance(Ml, E, true), "learning evaluation uses real physics");
   return E.m_Success;
  };
  const bool Before = Evaluate();
  const auto CompareBest = [&]() {
   CNullMlTestAccess::Evaluate(Ml, *E.m_Model);
   for(int i = 0; i < 2000 && E.m_Model->m_Evaluating; ++i) CNullMlTestAccess::Frame(Ml, 0.1f);
   Check(!E.m_Model->m_Evaluating && E.m_Model->m_HasBest, "learning checkpoint uses separate fixed evaluation");
  };
  CompareBest();
  for(int Update = 0; Update < 100; ++Update) {
   CNullMlTestAccess::Reset(Ml, E);
   for(int i = 0; i < CNullMl::ROLLOUT; ++i) Check(CNullMlTestAccess::Advance(Ml, E, false), "learning rollout uses real physics");
   CNullMlPolicy::Advantages(E.m_vExperience); CNullMlPolicy::Normalize(E.m_vExperience);
   auto Samples = E.m_vExperience;
   for(int Epoch = 0; Epoch < 4; ++Epoch) {
    for(size_t i = Samples.size() - 1; i > 0; --i) std::swap(Samples[i], Samples[P.Random() % (i+1)]);
    bool Continue = true;
    for(size_t i = 0; i < Samples.size(); i += 32) if(!P.Update(Samples.data()+i, (int)std::min<size_t>(32, Samples.size()-i))) { Continue = false; break; }
    if(!Continue) break;
   }
   if(Update % 5 == 4) CompareBest();
  }
  const bool Latest = Evaluate(); P = E.m_Model->m_Best; const bool After = Evaluate();
  std::printf("Flat walking seed %u: before=%d best=%d ticks=%d updates=%u pos=(%.1f,%.1f) successes=%d\n", Seed, Before, After, E.m_Tick, P.m_AdamStep, E.m_Sim.Char()->m_Pos.x, E.m_Sim.Char()->m_Pos.y, E.m_Successes);
  std::printf("Latest success=%d best score=%.3f\n", Latest, E.m_Model->m_BestScore);
  Check(After, "PPO best checkpoint learns a flat walking goal without scripted direction");
 }
}
int wmain(int Argc, wchar_t **ppArgv)
{
 if(Argc == 2 && std::wstring(ppArgv[1]) == L"--curriculum") { g_Config.m_NullMlEnabled = 1; g_Config.m_SvFreezeDelay = 3; CurriculumBenchmark(); return 0; }
 PolicyMathFixture();
 LegacyInputFixture(96,"NULLML5"); LegacyInputFixture(128,"NULLML6");
	CCollision Collision;
	std::vector<CTile> vTiles(64 * 64), vFront(64 * 64);
	Collision.m_Width = 64; Collision.m_Height = 64;
	Collision.m_pTiles = vTiles.data(); Collision.m_pFront = vFront.data();
	CTuningParams Tune;
	CMapBugs Bugs;
	CNullMl Ml;
	g_Config.m_SvFreezeDelay = 3;
	g_Config.m_NullMlEnabled = 0;
	Check(!Ml.Configure(4), "disabled ML allocates no environments");
	g_Config.m_NullMlEnabled = 1;
	Check(!Ml.Configure(0) && !Ml.Configure(17), "environment budget bounded");
	Check(Ml.Configure(2), "two environments allocated");
	Check(!Ml.Step(-1, 1, 0, 0, 0, 0) && !Ml.ResetEnvironment(2), "invalid id rejected");
	Check(!Ml.ResetEnvironment(0), "missing points rejected");
	for(int i = 0; i < 2; ++i)
	{
		auto &Env = CNullMlTestAccess::Get(Ml, i);
		CNullSimTestAccess::Init(Env.m_Sim, Collision, &Tune, Bugs);
		Env.m_Start = vec2(320, 320); Env.m_Goal = vec2(640, 320);
		Env.m_HasStart = Env.m_HasGoal = true;
		Check(Ml.ResetEnvironment(i), "episode reset succeeds");
	}
	const vec2 Initial = Ml.Environment(1)->m_Sim.Char()->m_Pos;
	Check(Ml.Step(0, 1, 0, 0, 100, 0), "real engine step succeeds");
	Check(Ml.Environment(1)->m_Tick == 0 && Ml.Environment(1)->m_Sim.Char()->m_Pos == Initial, "stepping lane zero cannot mutate lane one");
	const vec2 First = Ml.Environment(0)->m_Sim.Char()->m_Pos;
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 1, 0, 0, 100, 0), "repeat episode");
	Check(Ml.Environment(0)->m_Sim.Char()->m_Pos == First, "reset produces deterministic first step");
	auto &Env = CNullMlTestAccess::Get(Ml, 0);
	Env.m_Goal = Env.m_Start;
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 0, 0, 0, 0, 0), "goal episode steps");
	Check(Env.m_Done && Env.m_Reward > 9, "goal terminates and rewards success");
	Check(!Ml.Step(0, 1, 0, 0, 0, 0), "terminal episode cannot advance");
	Env.m_Goal = vec2(640, 320); Env.m_Limit = 1;
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 0, 0, 0, 0, 0) && Env.m_Done, "time limit terminates");
	Env.m_Limit = 1500;
	for(int x = 0; x < 64; ++x) vTiles[6*64+x].m_Index = TILE_SOLID;
 Check(Ml.ResetEnvironment(0), "hook fixture reset");
 const float BeforeHookY = Env.m_Sim.Char()->m_Pos.y;
 for(int i = 0; i < 4; ++i) Check(Ml.Step(0, 0, 0, 1, 0, -1000), "hook flight follows real tick physics");

 Check(Env.m_Sim.Char()->Core()->m_HookState == HOOK_GRABBED && Env.m_Sim.Char()->m_Pos.y < BeforeHookY, "hook reaches a ceiling and pulls the tee upward");
 for(int x = 0; x < 64; ++x) vTiles[6*64+x].m_Index = TILE_NOHOOK;
 Check(Ml.ResetEnvironment(0), "nohook fixture reset");
 for(int i = 0; i < 4; ++i) Ml.Step(0, 0, 0, 1, 0, -1000);
 Check(Env.m_Sim.Char()->Core()->m_HookState != HOOK_GRABBED, "nohook ceiling cannot anchor the rope");
 for(int x = 0; x < 64; ++x) vTiles[6*64+x].m_Index = 0;
 vTiles[10 * 64 + 10].m_Index = TILE_FREEZE;
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 0, 0, 0, 0, -1) && !Env.m_Done && Env.m_Reward < -7, "freeze strongly penalizes without terminating");
	Check(Ml.Step(0, 0, 0, 0, 0, -1) && !Env.m_Done && Env.m_Reward > -1, "freeze entry penalty is not repeated every tick");
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 0, 0, 0, 0, -1), "freeze crossing starts in real tile physics");
 auto FrozenCore = Env.m_Sim.Char()->GetCore(); FrozenCore.m_Vel.x = 15; Env.m_Sim.Char()->SetCore(FrozenCore);
 const float FrozenX = Env.m_Sim.Char()->m_Pos.x;
 for(int i = 0; i < 8; ++i) Check(Ml.Step(0, 0, 0, 0, 0, -1), "frozen tee retains momentum");
 Check(Env.m_Sim.Char()->m_Pos.x > FrozenX + 64 && Env.m_Sim.Frozen(), "freeze is traversable with momentum and remains timed after leaving tile");
 for(int i = 0; i < 155; ++i) if(!Env.m_Done) Ml.Step(0, 0, 0, 0, 0, -1);
 Check(!Env.m_Sim.Frozen(), "tee naturally unfreezes after exiting freeze");
 vTiles[10 * 64 + 10].m_Index = TILE_DEATH;
	Check(Ml.ResetEnvironment(0) && Ml.Step(0, 0, 0, 0, 0, -1) && Env.m_Done && Env.m_Reward < -9, "death tile terminates with failure reward");
	vTiles[10 * 64 + 10].m_Index = 0;
	Env.m_CloneCount = 3; Env.m_Seconds = 7;
	Check(Ml.Train(0, true) && Env.m_vClones.size() == 2 && Env.m_Limit == 350, "training creates shared-set background clones and seconds limit");
	const vec2 RootPosition = Env.m_Sim.Char()->m_Pos;
	Check(CNullMlTestAccess::StepClone(Ml, 0) && Env.m_Tick == 0 && Env.m_Sim.Char()->m_Pos == RootPosition, "background clone cannot alter visible tee");
	Check(!Ml.Step(0, 1, 0, 0, 0, 0), "external action cannot interrupt internal training");
	Check(Ml.Train(0, false) && !Env.m_Training, "pause stops training");
	CNullSimTestAccess::AddHooker(Env.m_Sim);
 Check(CNullSimTestAccess::HookerPresent(Env.m_Sim), "sandbox fixture contains an external hooker");
 Env.m_Sim.IsolateSandbox();
 Check(!CNullSimTestAccess::HookerPresent(Env.m_Sim) && Env.m_Sim.Char(), "ML isolation removes hookers and retains own physics tee");
 CNullMlTestAccess::Share(Ml);
 auto Shared = Ml.Environment(0)->m_Model; Shared->m_Name = "test-model";
 const int BeforeOpen = Ml.Count();
 Check(Ml.OpenModel("test-model") && Ml.OpenModel("test-model") && Ml.Count() == BeforeOpen, "opening an already loaded model never creates or duplicates tasks");
 Shared->m_Name.clear();
 Shared->m_HasBest = true; Shared->m_Best.m_Critic[0] = 7; Shared->m_Suite = 123;
 const int NewTask = Ml.AddTask();
 Check(Shared->m_HasBest && Shared->m_Best.m_Critic[0] == 7 && Shared->m_Suite == 0, "adding a task retains best weights and invalidates only comparison score");
 Check(NewTask == 2 && Ml.Environment(NewTask)->m_Model == Shared && Ml.Environment(1)->m_Model == Shared, "new tasks share the selected model weights");
 Shared->m_Policy.m_Critic[0] = 1.25f;
 Check(Ml.Environment(1)->m_Model->m_Policy.m_Critic[0] == 1.25f, "shared model update reaches all tasks");
 Check(Ml.Environment(1)->m_Goal != Ml.Environment(NewTask)->m_Goal, "sharing weights preserves independent task coordinates");
 std::vector<CNullMlPolicy::CSample> Gae(2);
 Gae[0].m_Reward = 1; Gae[0].m_Value = 2; Gae[0].m_NextValue = 3; Gae[0].m_Discount = 0.9f; Gae[0].m_TraceDiscount = 0.8f;
 Gae[1].m_Reward = 4; Gae[1].m_End = true; Gae[1].m_Discount = 0.9f; Gae[1].m_NextValue = 10;
 CNullMlPolicy::Advantages(Gae);
 Check(std::abs(Gae[1].m_Return - 13) < 0.001f, "timeout bootstrap preserves value beyond artificial time limit");
 Check(std::abs(Gae[0].m_Advantage - 12.1f) < 0.001f, "GAE includes discounted next advantage");
 Gae[0].m_End = true; CNullMlPolicy::Advantages(Gae);
 Check(std::abs(Gae[0].m_Advantage - 1.7f) < 0.001f, "episode boundary blocks advantage leakage");
 Gae[1].m_NextValue = 0; CNullMlPolicy::Advantages(Gae);
 Check(Gae[1].m_Return == 4, "true terminal does not bootstrap");
 const auto EvaluationWeights = Shared->m_Policy.m_First;
 const auto EvaluationRandom = Shared->m_Policy.m_Random;
 CNullMlTestAccess::Evaluate(Ml, *Shared);
 Check(Shared->m_Evaluating && Shared->m_EvalCompareBest, "new task suite reevaluates retained best against current candidate");
 for(int i = 0; i < 2000 && Shared->m_Evaluating; ++i) CNullMlTestAccess::Frame(Ml, 0.1f);
 Check(!Shared->m_Evaluating && Shared->m_HasBest && Shared->m_Suite != 0, "independent evaluation completes and saves comparable best score");
 Check(Shared->m_Policy.m_First == EvaluationWeights && Shared->m_Policy.m_Random == EvaluationRandom, "evaluation changes neither training weights nor exploration random stream");
 Check(Shared->m_EvalTrials == 2*CNullMl::EVAL_TRIALS, "best comparison evaluates nine fixed velocity states per configured task");
 Shared->m_Speed = 100;
 CNullMlTestAccess::Get(Ml,0).m_CloneCount = CNullMlTestAccess::Get(Ml,1).m_CloneCount = 2;
 Check(Ml.Train(0,true) && Ml.Train(1,true), "two tasks start one coordinated learner");
 for(int i = 0; i < 2000 && Shared->m_Updates < 2; ++i) CNullMlTestAccess::Frame(Ml, 0.1f);
 Check(Shared->m_Updates >= 2 && Shared->m_HasBest, "production scheduler completes shared rollout, PPO and evaluation phases");
 Check(Ml.Train(0,false) && Ml.Environment(0)->m_vClones.empty(), "pausing releases clone memory");
 Check(Ml.Train(1,false), "shared learner pauses second task cleanly");
 CNullMlPolicy Policy;
	CNullMlPolicy::CObservation X{}; X[0] = 0.7f;
	std::array<float, CNullMlPolicy::HIDDEN> H;
	std::array<float, CNullMlPolicy::ACTIONS> P;
	Policy.Forward(X, H, P);
	const float BeforeProbability = P[CNullMlPolicy::AIMS + 1];
	for(int i = 0; i < 100; ++i) Policy.Learn(X, CNullMlPolicy::AIMS + 1, 10);
	Policy.Forward(X, H, P);
	Check(P[CNullMlPolicy::AIMS + 1] > BeforeProbability, "positive reward increases learned action probability");
	const float Positive = P[CNullMlPolicy::AIMS + 1];
	for(int i = 0; i < 100; ++i) Policy.Learn(X, CNullMlPolicy::AIMS + 1, -10);
	Policy.Forward(X, H, P);
	Check(P[CNullMlPolicy::AIMS + 1] < Positive, "negative reward decreases learned action probability");
	float Sum = 0;
	for(float Probability : P) { Check(std::isfinite(Probability) && Probability >= 0, "policy probabilities remain finite"); Sum += Probability; }
	Check(std::abs(Sum - 1) < 0.001f, "policy probabilities sum to one");
	auto SavedPtr = std::make_unique<CNullMlCheckpoint>(), LoadedPtr = std::make_unique<CNullMlCheckpoint>(); auto &Saved = *SavedPtr; auto &Loaded = *LoadedPtr;
 Saved.m_HasStart = Saved.m_HasGoal = Saved.m_HasMap = true;
 Saved.m_Start = vec2(123, 456); Saved.m_Goal = vec2(789, 321);
 Saved.m_MapCrc = 123456; Saved.m_Episodes = 42; Saved.m_Successes = 7; Saved.m_Tasks.push_back(Saved);
 Check(CNullMlCheckpoint::Decode(Saved.Encode(), Loaded), "checkpoint roundtrip");
 Check(Loaded.m_Start == Saved.m_Start && Loaded.m_Goal == Saved.m_Goal && Loaded.m_MapCrc == Saved.m_MapCrc, "checkpoint preserves task and map");
 Check(Loaded.m_Policy.m_First == Saved.m_Policy.m_First && Loaded.m_Policy.m_Second == Saved.m_Policy.m_Second && Loaded.m_Policy.m_Random == Saved.m_Policy.m_Random, "checkpoint preserves weights and random stream");
 Check(Loaded.m_Episodes == 42 && Loaded.m_Successes == 7, "checkpoint preserves progress");
 Check(!CNullMlCheckpoint::Decode(Saved.Encode().substr(0, 300), Loaded) && Loaded.m_Episodes == 42, "truncated checkpoint rejected atomically");
 Check(!CNullMlCheckpoint::Decode(Saved.Encode() + "garbage", Loaded), "checkpoint rejects trailing data");
 Saved.m_Tasks[0].m_Clones = 999;
 Check(!CNullMlCheckpoint::Decode(Saved.Encode(), Loaded), "checkpoint rejects invalid clone count");
 for(bool Metadata : {false, true}) {
  std::ostringstream Legacy; Legacy << (Metadata ? "NULLML4\n" : "NULLML3\n") << "10 1 50 25 8\n";
  if(Metadata) Legacy << "1 123 1 1 320 368 640 368 42 7 1234\n";
  for(int j = 0; j < 24; ++j) for(int i = 0; i < 41; ++i) Legacy << i/1000.0f << ' ';
  for(int i = 0; i < 25*192; ++i) Legacy << "0 ";
  Check(CNullMlCheckpoint::Decode(Legacy.str(), Loaded) && Loaded.m_Tasks.size() == 1 && Loaded.m_Policy.m_First[16] == 0.008f, "legacy checkpoint migrates observation and factorized actor layout");
  Check(Loaded.m_HasStart == Metadata && (!Metadata || Loaded.m_MapCrc == 123 && Loaded.m_Episodes == 42), "legacy migration preserves task metadata when present");
 }
 auto Recovery = std::make_unique<CNullMl::CModel>();
 Recovery->m_Policy.m_Critic[0] = 2; Recovery->Consider(1, 50);
 Recovery->m_Policy.m_Critic[0] = 3; Recovery->Consider(1, 50.2f);
 Check(Recovery->m_Best.m_Critic[0] == 3, "equal success rate selects faster higher-return candidate without compressed score precision loss");
 Recovery->m_Policy.m_Critic[0] = 9; Recovery->Consider(0, 0); Recovery->Consider(0, 0);
 Check(Recovery->m_Policy.m_Critic[0] == 9, "single poor evaluations do not immediately erase exploration");
 const auto RecoveryRandom = Recovery->m_Policy.Random();
 Recovery->Consider(0, 0);
 Check(Recovery->m_Policy.m_Random == RecoveryRandom, "best recovery retains current exploration stream");
 Check(Recovery->m_Policy.m_Critic[0] == 9 && Recovery->m_Best.m_Critic[0] == 3 && Recovery->m_Recoveries == 0, "poor evaluation protects best without repeatedly resetting exploration");
 Recovery->RestoreBestWeights();
 Check(Recovery->m_Policy.m_Critic[0] == 3 && Recovery->m_Policy.m_Random == RecoveryRandom && Recovery->m_Recoveries == 1, "explicit best restore preserves current exploration stream");
 Recovery->m_HasBest = false; Recovery->m_Policy.m_Critic[0] = 4;
 Recovery->Consider(0.5f,10,{1.0f,0.0f});
 Recovery->m_Policy.m_Critic[0] = 8;
 for(int i = 0; i < 3; ++i) Recovery->Consider(0.75f,20,{0.5f,1.0f});
 Check(Recovery->m_Policy.m_Critic[0] == 8 && Recovery->m_Best.m_Critic[0] == 4 && Recovery->m_BestScore == 500 && Recovery->m_BestTaskRates[0] == 1, "higher average success cannot conceal catastrophic loss of an earlier task");
 auto EmptyPtr = std::make_unique<CNullMlCheckpoint>(), EmptyLoadedPtr = std::make_unique<CNullMlCheckpoint>(); auto &Empty = *EmptyPtr; auto &EmptyLoaded = *EmptyLoadedPtr;
 Check(CNullMlCheckpoint::Decode(Empty.Encode(), EmptyLoaded) && EmptyLoaded.m_Tasks.empty(), "empty model checkpoint does not manufacture an active task");
 auto OptimizerPtr = std::make_unique<CNullMlCheckpoint>(); auto &Optimizer = *OptimizerPtr; Optimizer.m_Policy = Policy; Optimizer.m_Best = Policy; Optimizer.m_HasBest = true; Optimizer.m_BestScore = 1000; Optimizer.m_BestReturn = 55; Optimizer.m_Speed = 100;
 Check(CNullMlCheckpoint::Decode(Optimizer.Encode(), EmptyLoaded) && EmptyLoaded.m_Policy.m_Moment == Policy.m_Moment && EmptyLoaded.m_Policy.m_Variance == Policy.m_Variance && EmptyLoaded.m_Policy.m_AdamStep == Policy.m_AdamStep && EmptyLoaded.m_Best.m_First == Policy.m_First, "checkpoint retains optimizer and best weights independently");
 for(int x = 0; x < 64; ++x) vTiles[12 * 64 + x].m_Index = TILE_SOLID;
 SpeedFixture(Collision, Tune, Bugs);
 ContextPreviewFixture(Tune,Bugs);
 DetourAndReconnectFixture();
 HookReleaseFixture();
 ContinuousEpisodeFixture(Collision, Tune, Bugs);
 MultiLaneSpeedFixture(Collision,Tune,Bugs);
 PerformanceFixture(Collision, Tune, Bugs);
 LearningFixture(Collision, Tune, Bugs);
 g_Config.m_NullMlEnabled = 0;
	Check(!Ml.Step(1, 1, 0, 0, 0, 0), "disable stops simulation");
	Ml.OnReset();
	Check(Ml.Count() > 0 && !Ml.Environment(0)->m_Ready && !Ml.Environment(0)->m_Sim.Collision(), "map reset discards collision worlds and retains tasks");
	std::printf("ML checks: %d passed\n", s_Checks);
	return 0;
}
