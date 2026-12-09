#include "ml.h"
#include "ml_route.h"
#include <base/io.h>
#include <base/str.h>
#include <base/time.h>
#include <engine/storage.h>
#include <engine/map.h>
#include <engine/shared/config.h>
#include <engine/graphics.h>
#include <engine/textrender.h>
#include <game/client/render.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <locale>
#include <numeric>

int CNullMl::AddSet()
{
 if(!NewModel()) return -1;
 return AddTask();
}

bool CNullMl::Train(int Id, bool Enabled)
{
 if(!g_Config.m_NullMlEnabled || !Environment(Id)) return false;
 auto &Set = *m_vEnvironments[Id];
 if(!Set.m_Model) return false;
 auto &Model = *Set.m_Model;
 if(!Enabled) { Set.m_Training = false; Set.m_vClones.clear(); Set.m_vExperience.clear(); RestartRollouts(Model); Model.m_LastSave = 0; return true; }
 if(g_Config.m_NullMlBridge || !Set.m_HasStart || !Set.m_HasGoal) return false;
 if(Model.m_LearningError) return false;
 if(!Set.m_Ready && !PrepareSnapshot(Set)) return false;
 if(Set.m_CloneCount < 1 || Set.m_CloneCount > MAX_CLONES) return false;
 int Total = 0;
 for(const auto &Other : m_vEnvironments) if(Other->m_Training && Other.get() != &Set) Total += 1 + (int)Other->m_vClones.size();
 if(Total + Set.m_CloneCount > MAX_ACTIVE_CLONES) return false;
 Set.m_Limit = std::clamp((int)(Set.m_Seconds * 50), 50, 6000);
 if(!ResetState(Set)) return false;
 Set.m_ActionRandom = Model.m_Policy.Random();
 Set.m_vClones.clear();
 for(int i = 1; i < Set.m_CloneCount; ++i) {
  auto Clone = std::make_unique<CEnvironment>();
  Clone->m_Sim.SeedFrom(Set.m_Sim);
  Clone->m_Start = Set.m_Start; Clone->m_Goal = Set.m_Goal;
  Clone->m_Route = Set.m_Route;
  Clone->m_HasStart = Clone->m_HasGoal = true;
  Clone->m_Limit = Set.m_Limit;
  Clone->m_GoalReward = Set.m_GoalReward; Clone->m_DeathPenalty = Set.m_DeathPenalty; Clone->m_FreezePenalty = Set.m_FreezePenalty;
  Clone->m_ActionRandom = Set.m_ActionRandom ^ (0x9e3779b9u*(unsigned)i);
  if(!Clone->m_ActionRandom) Clone->m_ActionRandom = 1;
  if(!ResetState(*Clone)) { Set.m_vClones.clear(); return false; }
  Set.m_vClones.emplace_back(std::move(Clone));
 }
 Set.m_Training = true; RestartRollouts(Model);
 if(!Model.m_HasBest || !Model.m_Suite) StartEvaluation(Model);
 return true;
}

CNullMlPolicy::CObservation CNullMl::Observe(const CEnvironment &Env) const
{
 CNullMlPolicy::CObservation X{};
 const auto *pChar = Env.m_Sim.Char(); if(!pChar) return X;
 const auto *pCollision = Env.m_Sim.Collision(); if(!pCollision) return X;
 const auto *C = pChar->Core(); const vec2 Delta = Env.m_Goal - pChar->m_Pos;
 const vec2 Guide = (Env.m_Route ? Env.m_Route->Waypoint(pChar->m_Pos) : Env.m_Goal)-pChar->m_Pos;
 X[0] = std::clamp(Guide.x / 512, -4.0f, 4.0f); X[1] = std::clamp(Guide.y / 512, -4.0f, 4.0f);
 X[2] = std::clamp(C->m_Vel.x / 20, -4.0f, 4.0f); X[3] = std::clamp(C->m_Vel.y / 20, -4.0f, 4.0f);
 X[4] = C->m_HookState / 5.0f; X[5] = C->m_Jumped / 3.0f; X[6] = Env.m_Sim.Frozen() ? 1 : 0;
 X[7] = Env.m_Tick / (float)std::max(1, Env.m_Limit);
 X[8] = std::clamp(Env.m_Sim.FreezeTicksLeft() / 150.0f, 0.0f, 4.0f);
 X[9] = std::clamp((C->m_HookPos.x - pChar->m_Pos.x) / 512, -4.0f, 4.0f);
 X[10] = std::clamp((C->m_HookPos.y - pChar->m_Pos.y) / 512, -4.0f, 4.0f);
 X[11] = C->m_Jumps > 0 ? std::clamp((C->m_Jumps - C->m_JumpedTotal) / 2.0f, -1.0f, 4.0f) : 0;
 X[12] = C->m_Tuning.m_Gravity / 2.0f; X[13] = C->m_Tuning.m_HookLength / 512.0f;
 X[14] = C->m_Tuning.m_HookDragAccel / 10.0f; X[15] = C->m_Tuning.m_HookDragSpeed / 30.0f;
 for(int i = 0; i < 16; ++i) {
  const float A = 2 * pi * i / 16; const vec2 D(std::cos(A), std::sin(A));
  for(int d = 1; d <= 12; ++d) {
   const vec2 P = pChar->m_Pos + D * (d * 32.0f);
   const int Index = pCollision->GetMapIndex(P), Tile = pCollision->GetTileIndex(Index), Front = pCollision->GetFrontTileIndex(Index);
   const float Proximity = (13 - d) / 12.0f;
   if(!X[16+i] && pCollision->GetCollisionAt(P.x, P.y)) X[16+i] = Proximity;
   if(!X[32+i] && (Tile == TILE_FREEZE || Front == TILE_FREEZE || Tile == TILE_DFREEZE || Front == TILE_DFREEZE || Tile == TILE_LFREEZE || Front == TILE_LFREEZE)) X[32+i] = Proximity;
   if(!X[48+i] && (Tile == TILE_DEATH || Front == TILE_DEATH)) X[48+i] = Proximity;
   if(!X[80+i] && (Tile == TILE_NOHOOK || Front == TILE_NOHOOK)) X[80+i] = Proximity;
  }
  vec2 Hit; int Teleport = 0;
  const float Reach = std::clamp((float)C->m_Tuning.m_HookLength, 32.0f, 1024.0f);
  const int Type = pCollision->IntersectLineTeleHook(pChar->m_Pos, pChar->m_Pos + D * Reach, &Hit, nullptr, &Teleport);
  if(Type) X[64+i] = (Type == TILE_SOLID ? 1 : Type == TILE_TELEINHOOK ? 2 : -1) * std::max(0.01f, 1 - distance(Hit, pChar->m_Pos) / Reach);
 }
 // Keep legacy channels unchanged. Additional channels retain distant-goal
 // direction, map-relative location and bounded decision history.
 const float Width = std::max(32.0f, pCollision->GetWidth()*32.0f), Height = std::max(32.0f, pCollision->GetHeight()*32.0f);
 X[96] = std::clamp(Delta.x/Width,-1.0f,1.0f); X[97] = std::clamp(Delta.y/Height,-1.0f,1.0f);
 X[98] = std::clamp(pChar->m_Pos.x/Width,0.0f,1.0f); X[99] = std::clamp(pChar->m_Pos.y/Height,0.0f,1.0f);
 int Offset = 100;
 for(unsigned Lag : {4u,16u,64u}) {
  if(Env.m_HistoryCount) {
   const auto &Past = Env.m_History[(Env.m_HistoryCursor+64-std::min(Lag,Env.m_HistoryCount))%64];
   X[Offset] = std::clamp((pChar->m_Pos.x-Past.m_Pos.x)/512,-4.0f,4.0f);
   X[Offset+1] = std::clamp((pChar->m_Pos.y-Past.m_Pos.y)/512,-4.0f,4.0f);
   X[Offset+2] = std::clamp((C->m_Vel.x-Past.m_Vel.x)/20,-4.0f,4.0f);
   X[Offset+3] = std::clamp((C->m_Vel.y-Past.m_Vel.y)/20,-4.0f,4.0f);
  }
  Offset += 4;
 }
 // Coarse context, not a route oracle: sparse samples may miss thin obstacles.
 for(int i = 0; i < 8; ++i) {
  const float A = 2*pi*i/8; const vec2 D(std::cos(A),std::sin(A));
  int Sample = 0;
  for(int Tiles : {16,24,32,48}) {
   const vec2 P = pChar->m_Pos+D*(Tiles*32.0f);
   const float Near = (4-Sample++)/4.0f;
   if(!X[112+i] && pCollision->GetCollisionAt(P.x,P.y)) X[112+i] = Near;
   const int Index = pCollision->GetMapIndex(P);
   for(int T : {pCollision->GetTileIndex(Index),pCollision->GetFrontTileIndex(Index)})
    if(!X[120+i] && (T == TILE_FREEZE || T == TILE_DFREEZE || T == TILE_LFREEZE || T == TILE_DEATH)) X[120+i] = Near;
  }
 }
 X[128] = Env.m_Input.m_Hook ? 1 : 0;
 X[129] = std::min(4.0f,Env.m_HookHeldTicks/50.0f);
 X[130] = std::min(1.0f,Env.m_HookStalledTicks/100.0f);
 X[131] = HookAllowed(Env) ? 1 : 0;
 return X;
}

bool CNullMl::HookAllowed(const CEnvironment &Env) const
{
 const auto *C = Env.m_Sim.Char();
 return Env.m_HookReleaseTicks == 0 && (!C || !Env.m_Input.m_Hook || (C->Core()->m_HookState != HOOK_RETRACTED && Env.m_HookStalledTicks < 100));
}

void CNullMl::RestartRollouts(CModel &Model, bool Incremental)
{
 Model.m_Updating = Model.m_Evaluating = Model.m_Preparing = false;
 Model.m_Samples.clear(); Model.m_UpdateIndex = 0;
 Model.m_BuildingEvaluation = Model.m_ResettingEvaluation = false;
 Model.m_Restarting = Incremental; Model.m_RestartTask = Model.m_RestartLane = 0;
 if(Incremental) return;
 for(auto &Set : m_vEnvironments) if(Set->m_Model.get() == &Model && Set->m_Training) {
  ResetState(*Set); Set->m_Clock = 0;
  for(auto &Clone : Set->m_vClones) ResetState(*Clone);
 }
}
void CNullMl::InvalidateEvaluation(CModel &Model)
{
 RestartRollouts(Model); Model.m_LastScore = -1000000; Model.m_Suite = 0; Model.m_Regressions = 0;
}

bool CNullMl::Advance(CEnvironment &Env, CModel &Model, bool Evaluation)
{
 if(!Evaluation && Env.m_vExperience.size() >= ROLLOUT) return true;
 if(Env.m_Done && !ResetState(Env, Evaluation)) return false;
 CNullMlPolicy::CSample S; S.m_Observation = Env.m_ObservationReady ? Env.m_Observation : Observe(Env);
 const auto *pChar = Env.m_Sim.Char(); if(!pChar) return false;
 const CEnvironment::CHistory History{pChar->m_Pos,pChar->Core()->m_Vel};
 auto &Policy = Evaluation && Model.m_EvalBest ? Model.m_Best : Model.m_Policy;
 if(!Evaluation && !Env.m_ActionRandom) Env.m_ActionRandom = Policy.Random();
 S.m_HookAllowed = HookAllowed(Env);
 if(!S.m_HookAllowed && Env.m_Input.m_Hook) Env.m_HookReleaseTicks = Env.m_HookStalledTicks >= 100 ? 8 : 2;
 S.m_Action = Policy.Act(S.m_Observation, Evaluation, &S.m_Probability, &S.m_Value, &Env.m_ActionRandom, S.m_HookAllowed);
 const int Aim = S.m_Action % CNullMlPolicy::AIMS; const float A = 2 * pi * Aim / CNullMlPolicy::AIMS;
 for(int Tick = 0; Tick < ACTION_TICKS && !Env.m_Done; ++Tick) {
  if(!StepState(Env, S.m_Action / (4*CNullMlPolicy::AIMS) - 1, (S.m_Action / (2*CNullMlPolicy::AIMS)) % 2, (S.m_Action / CNullMlPolicy::AIMS) % 2, (int)(std::cos(A) * 1000), (int)(std::sin(A) * 1000))) return false;
  S.m_Reward += S.m_Discount * Env.m_Reward;
  S.m_Discount *= 0.99f; S.m_TraceDiscount *= 0.99f * 0.95f;
 }
 S.m_End = Env.m_Done;
 Env.m_History[Env.m_HistoryCursor] = History;
 Env.m_HistoryCursor = (Env.m_HistoryCursor+1)%64;
 Env.m_HistoryCount = std::min(64u,Env.m_HistoryCount+1);
 if(!Evaluation && !Env.m_Terminated) {
  Env.m_Observation = Observe(Env); Env.m_ObservationReady = true;
  S.m_NextValue = Policy.Value(Env.m_Observation);
 }
 if(!Evaluation) { Env.m_vExperience.push_back(S); ++Model.m_CollectedDecisions; }
 return true;
}

void CNullMl::StartEvaluation(CModel &Model)
{
 Model.m_EvalLane = Model.m_EvalTrials = Model.m_EvalSuccesses = 0; Model.m_EvalReward = 0;
 Model.m_EvalTaskSuccesses = 0; Model.m_EvalTaskRates.clear(); Model.m_CandidateTaskRates.clear();
 Model.m_EvalSuite = 1469598103934665603ull ^ 8; // Hook context, exploration and release mask.
 Model.m_EvalBest = false; Model.m_EvalCompareBest = Model.m_HasBest;
 Model.m_EvalBuildTask = Model.m_EvalBuildLane = 0;
 Model.m_ResettingEvaluation = false;
 Model.m_BuildingEvaluation = Model.m_Evaluating = true;
}
bool CNullMl::ResetEvaluation(CEnvironment &Env, int Trial)
{
 if(!ResetState(Env)) return false;
 auto C = Env.m_Sim.Char()->GetCore();
 C.m_Vel = vec2((Trial%3-1)*2.0f,(Trial/3-1)*2.0f);
 Env.m_Sim.Char()->SetCore(C);
 return true;
}
void CNullMl::BuildEvaluation(CModel &Model)
{
 if(Model.m_EvalBuildTask < Count()) {
  const auto &Set = m_vEnvironments[Model.m_EvalBuildTask++];
  if(Set->m_Model.get() != &Model || !Set->m_HasStart || !Set->m_HasGoal) return;
  if(!Set->m_Ready && (!PrepareSnapshot(*Set) || !ResetState(*Set))) return;
  auto &Suite = Model.m_EvalSuite;
  // Fixed suite; neither exploration nor evaluation contributes gradients.
  for(float V : {Set->m_Start.x, Set->m_Start.y, Set->m_Goal.x, Set->m_Goal.y, Set->m_Seconds, (float)Set->m_GoalReward, (float)Set->m_DeathPenalty, (float)Set->m_FreezePenalty}) {
   uint32_t Bits; mem_copy(&Bits, &V, sizeof(Bits)); Suite = (Suite ^ Bits) * 1099511628211ull;
  }
  Suite = (Suite ^ Set->m_MapCrc) * 1099511628211ull;
  if(Model.m_EvalBuildLane == (int)Model.m_Evaluations.size()) Model.m_Evaluations.push_back(std::make_unique<CEnvironment>());
  auto &E = Model.m_Evaluations[Model.m_EvalBuildLane];
  if(E->m_EvaluationSource != Set.get() || E->m_SnapshotRevision != Set->m_SnapshotRevision || E->m_Start != Set->m_Start || E->m_Goal != Set->m_Goal) {
   E->m_Sim.SeedFrom(Set->m_Sim); E->m_EvaluationSource = Set.get(); E->m_SnapshotRevision = Set->m_SnapshotRevision;
  }
  E->m_Start = Set->m_Start; E->m_Goal = Set->m_Goal; E->m_HasStart = E->m_HasGoal = true;
  E->m_Route = Set->m_Route;
  E->m_Limit = (int)(Set->m_Seconds * 50); E->m_GoalReward = Set->m_GoalReward; E->m_DeathPenalty = Set->m_DeathPenalty; E->m_FreezePenalty = Set->m_FreezePenalty;
  if(ResetEvaluation(*E,0)) { auto C = E->m_Sim.Char()->GetCore();
   for(int i = 0; i < CTuningParams::Num(); ++i) { float V; C.m_Tuning.Get(i, &V); uint32_t Bits; mem_copy(&Bits, &V, sizeof(Bits)); Suite = (Suite ^ Bits) * 1099511628211ull; }
   Suite = (Suite ^ (unsigned)g_Config.m_SvFreezeDelay) * 1099511628211ull;
   ++Model.m_EvalBuildLane; }
  return;
 }
 // Obsolete worlds are released one per scheduler operation, not as a batch.
 if((int)Model.m_Evaluations.size() > Model.m_EvalBuildLane) { Model.m_Evaluations.pop_back(); return; }
 Model.m_BuildingEvaluation = false;
 Model.m_EvalCompareBest = Model.m_HasBest && (Model.m_EvalSuite != Model.m_Suite || Model.m_BestTaskRates.empty());
 if(Model.m_EvalSuite != Model.m_Suite) Model.m_Regressions = 0;
 Model.m_Evaluating = !Model.m_Evaluations.empty();
 if(!Model.m_Evaluating) RestartRollouts(Model, true);
}

bool CNullMl::StartPreview(int Id)
{
 if(!g_Config.m_NullMlEnabled || g_Config.m_NullMlBridge || !Environment(Id)) return false;
 auto &Source = *m_vEnvironments[Id];
 if(!Source.m_Model || !Source.m_Model->m_HasBest || !Source.m_HasStart || !Source.m_HasGoal) return false;
 if(!Source.m_Ready && !PrepareSnapshot(Source)) return false;
 if(!Source.m_Route) Source.m_Route = std::make_shared<CNullMlRoute>(Source.m_Sim.Collision(),Source.m_Goal);
 auto E = std::make_unique<CEnvironment>();
 E->m_Sim.SeedFrom(Source.m_Sim); E->m_Start = Source.m_Start; E->m_Goal = Source.m_Goal;
 E->m_Route = Source.m_Route;
 E->m_HasStart = E->m_HasGoal = true; E->m_HasMap = Source.m_HasMap; E->m_MapCrc = Source.m_MapCrc;
 E->m_Limit = (int)(Source.m_Seconds*50); E->m_GoalReward = Source.m_GoalReward;
 E->m_DeathPenalty = Source.m_DeathPenalty; E->m_FreezePenalty = Source.m_FreezePenalty;
 if(!ResetState(*E)) return false;
 auto M = std::make_unique<CModel>(); M->m_Policy = Source.m_Model->m_Best;
 m_Preview = std::move(E); m_PreviewModel = std::move(M); m_PreviewSource = &Source;
 return true;
}
void CNullMl::StopPreview() { m_Preview.reset(); m_PreviewModel.reset(); m_PreviewSource = nullptr; }

void CNullMl::TrainingFrame()
{
 TrainingFrame(std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f));
}

void CNullMl::TrainingFrame(float Dt)
{
 if(g_Config.m_NullMlBridge || m_Models.empty()) return;
 const int64_t Deadline = time_get() + (int64_t)(time_freq() * std::clamp(Dt * 0.15f, 0.0001f, 0.001f));
 Dt = std::clamp(Dt, 0.0f, 0.1f);
 // Do not mix Euclidean and route rewards inside a rollout. All lanes wait
 // until their shared static guidance is ready, within the existing deadline.
 bool RoutesPending = false;
 for(auto &E : m_vEnvironments) if(E->m_Route && !E->m_Route->Ready() && (E->m_Training || m_PreviewSource == E.get() || (E->m_Model && E->m_Model->m_Evaluating))) {
  while(!E->m_Route->Ready() && time_get() < Deadline) E->m_Route->Build();
  RoutesPending |= !E->m_Route->Ready();
 }
 if(RoutesPending) return;
 if(m_Preview && Environment(m_Selected) != m_PreviewSource) StopPreview();
 if(m_Preview) {
  m_Preview->m_Clock = std::min(0.1f,m_Preview->m_Clock+Dt);
  while(m_Preview->m_Clock >= 0.02f*ACTION_TICKS && time_get() < Deadline) {
   m_Preview->m_Clock -= 0.02f*ACTION_TICKS;
   if(!Advance(*m_Preview,*m_PreviewModel,true)) { StopPreview(); break; }
   if(m_Preview->m_Done) { m_Preview->m_Clock = -1; break; }
  }
 }
 for(int n = 0; n < (int)m_Models.size() && time_get() < Deadline; ++n) {
  auto &Model = *m_Models[(m_NextSet + n) % m_Models.size()];
  if(Model.m_LearningError) continue;
  if(Model.m_BuildingEvaluation) {
   while(Model.m_BuildingEvaluation && time_get() < Deadline) BuildEvaluation(Model);
   continue;
  }
  if(Model.m_ResettingEvaluation) {
   while(Model.m_EvalResetLane < (int)Model.m_Evaluations.size() && time_get() < Deadline) {
    auto &E = *Model.m_Evaluations[Model.m_EvalResetLane++]; ResetEvaluation(E,0);
   }
   Model.m_ResettingEvaluation = Model.m_EvalResetLane < (int)Model.m_Evaluations.size();
   continue;
  }
  if(Model.m_Restarting) {
   while(Model.m_RestartTask < Count() && time_get() < Deadline) {
    auto &Set = *m_vEnvironments[Model.m_RestartTask];
    if(Set.m_Model.get() != &Model || !Set.m_Training) { ++Model.m_RestartTask; Model.m_RestartLane = 0; continue; }
    auto &E = Model.m_RestartLane == 0 ? Set : *Set.m_vClones[Model.m_RestartLane-1];
    // A rollout boundary is not an episode boundary. Keep position, momentum,
    // hook/freeze state and elapsed episode time across policy updates.
    // Advance recomputes values with the new policy; observations contain no weights.
    E.m_vExperience.clear(); E.m_Clock = 0;
    if(++Model.m_RestartLane > (int)Set.m_vClones.size()) { ++Model.m_RestartTask; Model.m_RestartLane = 0; }
   }
   Model.m_Restarting = Model.m_RestartTask < Count();
   continue;
  }
  if(Model.m_Evaluating) {
   while(time_get() < Deadline && Model.m_EvalLane < (int)Model.m_Evaluations.size()) {
    auto &E = *Model.m_Evaluations[Model.m_EvalLane];
    if(!Advance(E, Model, true)) { Model.m_Evaluating = false; break; }
    if(E.m_Done) {
     Model.m_EvalReward += E.m_TotalReward; Model.m_EvalSuccesses += E.m_Success;
     Model.m_EvalTaskSuccesses += E.m_Success;
     ++Model.m_EvalTrials;
     if(Model.m_EvalTrials % EVAL_TRIALS == 0) {
      Model.m_EvalTaskRates.push_back(Model.m_EvalTaskSuccesses/(float)EVAL_TRIALS);
      Model.m_EvalTaskSuccesses = 0; ++Model.m_EvalLane;
     }
     else ResetEvaluation(E, Model.m_EvalTrials % EVAL_TRIALS);
    }
   }
   if(Model.m_EvalLane == (int)Model.m_Evaluations.size()) {
    const float Rate = Model.m_EvalSuccesses / (float)std::max(1, Model.m_EvalTrials), Reward = Model.m_EvalReward / std::max(1, Model.m_EvalTrials);
    if(!Model.m_EvalBest && Model.m_EvalCompareBest) {
     Model.m_CandidateScore = 1000 * Rate; Model.m_CandidateReturn = Reward; Model.m_EvalBest = true;
     Model.m_CandidateTaskRates = Model.m_EvalTaskRates; Model.m_EvalTaskRates.clear();
     Model.m_EvalLane = Model.m_EvalTrials = Model.m_EvalSuccesses = 0; Model.m_EvalReward = 0;
     Model.m_ResettingEvaluation = true; Model.m_EvalResetLane = 0;
     continue;
    }
    if(Model.m_EvalBest) { Model.m_BestScore = 1000*Rate; Model.m_BestReturn = Reward; Model.m_BestTaskRates = Model.m_EvalTaskRates; }
    Model.Consider(Model.m_EvalBest ? Model.m_CandidateScore/1000 : Rate, Model.m_EvalBest ? Model.m_CandidateReturn : Reward, Model.m_EvalBest ? Model.m_CandidateTaskRates : Model.m_EvalTaskRates);
    Model.m_Suite = Model.m_EvalSuite;
    RestartRollouts(Model, true); Model.m_LastSave = 0;
   }
   continue;
  }
  if(Model.m_Preparing) {
   while(Model.m_PrepareTask < Count() && time_get() < Deadline) {
    auto &Set = *m_vEnvironments[Model.m_PrepareTask];
    if(Set.m_Model.get() != &Model || !Set.m_Training) { ++Model.m_PrepareTask; Model.m_PrepareLane = 0; continue; }
    auto &E = Model.m_PrepareLane == 0 ? Set : *Set.m_vClones[Model.m_PrepareLane - 1];
    CNullMlPolicy::Advantages(E.m_vExperience); Model.m_Samples.insert(Model.m_Samples.end(), E.m_vExperience.begin(), E.m_vExperience.end());
    if(++Model.m_PrepareLane > (int)Set.m_vClones.size()) { ++Model.m_PrepareTask; Model.m_PrepareLane = 0; }
   }
   while(Model.m_PrepareTask == Count() && Model.m_NormalizePass < 3 && time_get() < Deadline) {
    const size_t End = std::min(Model.m_NormalizeIndex + 256, Model.m_Samples.size());
    for(; Model.m_NormalizeIndex < End; ++Model.m_NormalizeIndex) {
     auto &S = Model.m_Samples[Model.m_NormalizeIndex];
     if(Model.m_NormalizePass == 0) Model.m_AdvMean += S.m_Advantage;
     else if(Model.m_NormalizePass == 1) Model.m_AdvVariance += (S.m_Advantage - Model.m_AdvMean) * (S.m_Advantage - Model.m_AdvMean);
     else S.m_Advantage = (float)((S.m_Advantage - Model.m_AdvMean) / Model.m_AdvScale);
    }
    if(End == Model.m_Samples.size()) {
     if(Model.m_NormalizePass == 0) Model.m_AdvMean /= std::max<size_t>(1, End);
     if(Model.m_NormalizePass == 1) Model.m_AdvScale = std::sqrt(Model.m_AdvVariance / std::max<size_t>(1, End) + 1e-8);
     ++Model.m_NormalizePass; Model.m_NormalizeIndex = 0;
    }
   }
   if(Model.m_NormalizePass == 3) {
    Model.m_Preparing = false; Model.m_Updating = true; Model.m_Epoch = 0; Model.m_UpdateIndex = 0;
    Model.m_Order.resize(Model.m_Samples.size()); std::iota(Model.m_Order.begin(), Model.m_Order.end(), 0);
    Model.m_ShuffleRemaining = Model.m_Order.empty() ? 0 : Model.m_Order.size()-1;
   }
   continue;
  }
  if(Model.m_Updating) {
   while(time_get() < Deadline && Model.m_Epoch < 4 && !Model.m_Samples.empty()) {
    // Shuffle small indices, not hundreds of bytes of observation per sample.
    while(Model.m_ShuffleRemaining && time_get() < Deadline) {
     const size_t i = Model.m_ShuffleRemaining--;
     std::swap(Model.m_Order[i], Model.m_Order[Model.m_Policy.Random() % (i+1)]);
    }
    if(time_get() >= Deadline) break;
    const int Batch = (int)std::min<size_t>(32, Model.m_Samples.size() - Model.m_UpdateIndex);
    std::array<CNullMlPolicy::CSample, 32> Samples;
    for(int i = 0; i < Batch; ++i) Samples[i] = Model.m_Samples[Model.m_Order[Model.m_UpdateIndex+i]];
    if(!Model.m_Policy.Update(Samples.data(), Batch, nullptr, &Model.m_Statistics)) {
     if(Model.m_Statistics.m_Result == CNullMlPolicy::EUpdateResult::KL_LIMIT) { ++Model.m_KlStops; Model.m_Epoch = 4; }
     else {
      ++Model.m_InvalidUpdates; Model.m_LearningError = true; Model.m_Updating = false;
      for(auto &Set : m_vEnvironments) if(Set->m_Model.get() == &Model) Set->m_Training = false;
     }
     break;
    }
    ++Model.m_AppliedBatches;
    Model.m_UpdateIndex += Batch;
    if(Model.m_UpdateIndex == Model.m_Samples.size()) { Model.m_UpdateIndex = 0; ++Model.m_Epoch; Model.m_ShuffleRemaining = Model.m_Order.size()-1; }
   }
   if(Model.m_Epoch == 4 || Model.m_Samples.empty()) {
    Model.m_Updating = false; ++Model.m_Updates;
    if(!Model.m_HasBest || !Model.m_Suite || Model.m_Updates%EVAL_INTERVAL == 0) StartEvaluation(Model);
    else RestartRollouts(Model,true);
   }
   continue;
  }
  bool Any = false, Ready = true;
  for(int t = 0; t < Count(); ++t) {
   auto &Set = *m_vEnvironments[(Model.m_TaskCursor + t) % Count()]; if(Set.m_Model.get() != &Model || !Set.m_Training) continue;
   Any = true; Set.m_Clock = std::min(0.4f, Set.m_Clock + Dt * Model.m_Speed);
   while(Set.m_Clock >= 0.02f * ACTION_TICKS && Set.m_vExperience.size() < ROLLOUT && time_get() < Deadline) {
    if(!Advance(Set, Model, false)) { Set.m_Training = false; RestartRollouts(Model); break; }
    Set.m_Clock -= 0.02f * ACTION_TICKS;
   }
   const int Lanes = (int)Set.m_vClones.size();
   int IdleLanes = 0;
   for(int Work = 0; Work < 256 && Lanes && IdleLanes < Lanes && time_get() < Deadline; ++Work) {
    const int Lane = Set.m_NextClone % Lanes;
    auto &E = *Set.m_vClones[Lane]; Set.m_NextClone = (Lane + 1) % Lanes;
    if(E.m_vExperience.size() >= ROLLOUT) { ++IdleLanes; continue; }
    IdleLanes = 0;
    if(!Advance(E, Model, false)) { Set.m_Training = false; RestartRollouts(Model); break; }
   }
   Ready &= Set.m_vExperience.size() >= ROLLOUT;
   for(const auto &E : Set.m_vClones) Ready &= E->m_vExperience.size() >= ROLLOUT;
  }
  if(Count()) Model.m_TaskCursor = (Model.m_TaskCursor + 1) % Count();
  if(Any && Ready) {
   Model.m_Preparing = true; Model.m_PrepareTask = Model.m_PrepareLane = 0; Model.m_Samples.clear();
   size_t Total = 0;
   for(const auto &Set : m_vEnvironments) if(Set->m_Model.get() == &Model && Set->m_Training) Total += (1+Set->m_vClones.size())*ROLLOUT;
   Model.m_Samples.reserve(Total);
   Model.m_NormalizePass = 0; Model.m_NormalizeIndex = 0; Model.m_AdvMean = Model.m_AdvVariance = 0;
  }
 }
 m_NextSet = (m_NextSet + 1) % m_Models.size();
}

void CNullMl::DrawSelected()
{
	const auto *pEnv = Previewing(m_Selected) ? m_Preview.get() : Environment(m_Selected);
	if(!pEnv || Client()->State() != IClient::STATE_ONLINE || !GameClient()->Map()) return;
	const bool SameMap = !pEnv->m_HasMap || pEnv->m_MapCrc == GameClient()->Map()->Crc();
	const CScreenRect Saved = Graphics()->GetScreen();
	const vec2 Center = GameClient()->m_Camera.m_Center;
	Graphics()->MapScreen(Graphics()->MapScreenToWorld(Center.x, Center.y, 100, 100, 100, 0, 0, Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom));
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	const auto Marker = [&](vec2 Pos, ColorRGBA Color) {
		Graphics()->SetColor(Color);
		for(int i = 0; i < 24; ++i)
		{
			const float A = 2.0f * pi * i / 24, B = 2.0f * pi * (i + 1) / 24;
			const vec2 U(std::cos(A), std::sin(A)), V(std::cos(B), std::sin(B));
			const IGraphics::CFreeformItem Q(Pos + U * 22, Pos + V * 22, Pos + U * 25, Pos + V * 25);
			Graphics()->QuadsDrawFreeform(&Q, 1);
		}
	};
	if(SameMap && pEnv->m_HasStart) Marker(pEnv->m_Start, ColorRGBA(0.3f, 0.7f, 1, 0.9f));
	if(SameMap && pEnv->m_HasGoal) Marker(pEnv->m_Goal, ColorRGBA(0.3f, 1, 0.4f, 0.9f));
	if(m_PickId >= 0) Marker(PickPosition(), ColorRGBA(1, 0.8f, 0.3f, 1));
	Graphics()->QuadsEnd();
	if(SameMap && pEnv->m_HasStart) TextRender()->Text(pEnv->m_Start.x - 20, pEnv->m_Start.y - 43, 12, "START", -1);
	if(SameMap && pEnv->m_HasGoal) TextRender()->Text(pEnv->m_Goal.x - 17, pEnv->m_Goal.y - 43, 12, "GOAL", -1);
	if(m_PickId >= 0) { const vec2 P = PickPosition(); TextRender()->Text(P.x - 100, P.y - 60, 12, "Click to select / right-click to cancel", -1); }
	const int Local = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	if(!SameMap || !pEnv->m_Ready || !pEnv->m_Sim.Char() || Local < 0 || Local >= MAX_CLIENTS) { Graphics()->MapScreen(Saved); return; }
	const auto *pChar = pEnv->m_Sim.Char();
	CNetObj_Character Snap{};
	pChar->Core()->Write(&Snap);
	Snap.m_Weapon = pChar->GetActiveWeapon(); Snap.m_Health = 10;
	Snap.m_Tick = Client()->PredGameTick(g_Config.m_ClDummy);
	Snap.m_AttackTick = Snap.m_Tick - Client()->GameTickSpeed();
	CTeeRenderInfo Info = GameClient()->m_aClients[Local].m_RenderInfo;
	Info.m_TeeRenderFlags = pEnv->m_Sim.Frozen() ? TEE_EFFECT_FROZEN | TEE_NO_WEAPON : 0;
	CScreenRect Screen = Graphics()->GetScreen(); Screen.Expand(100.0f);
	GameClient()->m_Players.RenderStandalone(Screen, &Snap, &Snap, &Info, 1.0f);
	Graphics()->MapScreen(Saved);
}

bool CNullMl::FollowPosition(vec2 *pOut) const
{
	const auto *pEnv = Previewing(m_Selected) ? m_Preview.get() : Environment(m_Selected);
	if(!g_Config.m_NullMlEnabled || !g_Config.m_NullMlFollow || !pEnv || (!pEnv->m_Training && !Previewing(m_Selected)) || !pEnv->m_Ready || !pEnv->m_Sim.Char()) return false;
	*pOut = pEnv->m_Sim.Char()->m_Pos;
	return true;
}

const CNullMl::CEnvironment *CNullMl::Environment(int Id) const
{
	return Id >= 0 && Id < Count() ? m_vEnvironments[Id].get() : nullptr;
}

void CNullMl::OnReset()
{
	Autosave(true);
 StopPreview();
 // Retain task coordinates, settings and learned models across disconnects.
 // Only the worlds referencing the departing collision map are discarded.
 ReleaseMapWorlds();
 for(auto &M : m_Models) {
  M->m_Updating = M->m_Preparing = M->m_Evaluating = M->m_BuildingEvaluation = M->m_ResettingEvaluation = M->m_Restarting = false;
  M->m_Evaluations.clear(); M->m_Samples.clear(); M->m_Order.clear(); M->m_Suite = 0;
  M->m_LastScore = -1000000; M->m_LastEvaluationUpdate = -1;
 }
	m_PickId = -1;
	m_NextPoll = 0;
}

bool CNullMl::Configure(int Count)
{
	if(!g_Config.m_NullMlEnabled || Count < 1 || Count > 16)
		return false;
	Autosave(true);
 StopPreview();
	m_vEnvironments.clear(); m_Models.clear(); m_SelectedModel.reset();
	for(int i = 0; i < Count; ++i)
		{
   auto Model = std::make_shared<CModel>(); m_Models.push_back(Model);
   auto Env = std::make_unique<CEnvironment>(); Env->m_Model = Model; m_vEnvironments.emplace_back(std::move(Env));
  }
	return true;
}

bool CNullMl::SetPoint(int Id, bool Goal)
{
	if(!g_Config.m_NullMlEnabled || !Environment(Id))
		return false;
	const int Local = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	const auto *pChar = GameClient()->m_PredictedWorld.GetCharacterById(Local);
	if(!pChar)
		return false;
	return SetPointAt(Id, Goal, pChar->m_Pos);
}

bool CNullMl::ResetEnvironment(int Id)
{
	if(!g_Config.m_NullMlEnabled || !Environment(Id))
		return false;
	auto &Env = *m_vEnvironments[Id];
	Env.m_Training = false;
	if(Env.m_Model) RestartRollouts(*Env.m_Model);
	return ResetState(Env);
}

bool CNullMl::ResetState(CEnvironment &Env, bool ClearExperience)
{
 Env.m_ObservationReady = false;
 Env.m_HistoryCount = Env.m_HistoryCursor = 0;
 Env.m_HookHeldTicks = Env.m_HookStalledTicks = Env.m_HookReleaseTicks = 0;
 Env.m_HookStallOrigin = Env.m_Start; Env.m_HookBestDistance = -1;
	if(!Env.m_HasStart || !Env.m_HasGoal)
		return false;
 if(Env.m_Sim.Collision() && (!Env.m_Route || !Env.m_Route->Matches(Env.m_Sim.Collision(),Env.m_Goal)))
  Env.m_Route = std::make_shared<CNullMlRoute>(Env.m_Sim.Collision(),Env.m_Goal);
	Env.m_Sim.Rewind();
	auto *pChar = Env.m_Sim.Char();
	if(!pChar) return false;
	pChar->ResetInput();
	pChar->ResetHook();
	pChar->ResetVelocity();
	pChar->Unfreeze();
	auto Core = pChar->GetCore();
	Core.m_HookState = HOOK_IDLE;
	Core.m_HookPos = Core.m_HookTeleBase = Core.m_Pos;
	Core.m_HookDir = vec2(0, 0);
	Core.m_HookTick = 0;
	Core.m_NewHook = false;
	Core.SetHookedPlayer(-1);
	Core.m_Jumped = 0;
	Core.m_JumpedTotal = 0;
	Core.m_DeepFrozen = Core.m_LiveFrozen = false;
	Core.m_FreezeStart = Core.m_FreezeEnd = 0;
	pChar->SetCore(Core);
	Env.m_Input = {};
	Env.m_Input.m_TargetY = -1;
	Env.m_Tick = 0;
	Env.m_Reward = 0;
	Env.m_TotalReward = 0;
	Env.m_InFreeze = false;
	if(ClearExperience) Env.m_vExperience.clear();
	Env.m_Done = Env.m_Terminated = Env.m_Success = false;
	Env.m_Ready = true;
	++Env.m_Episode;
	return true;
}

bool CNullMl::Step(int Id, int Direction, int Jump, int Hook, int AimX, int AimY)
{
	if(!g_Config.m_NullMlEnabled || !Environment(Id))
		return false;
	auto &Env = *m_vEnvironments[Id];
	if(Env.m_Training) return false;
	return StepState(Env, Direction, Jump, Hook, AimX, AimY);
}

bool CNullMl::StepState(CEnvironment &Env, int Direction, int Jump, int Hook, int AimX, int AimY)
{
 Env.m_ObservationReady = false;
	if(!Env.m_Ready || Env.m_Done || !Env.m_Sim.Char())
		return false;
	const float Before = Env.m_Route && Env.m_Route->Ready() ? Env.m_Route->Distance(Env.m_Sim.Char()->m_Pos) : distance(Env.m_Sim.Char()->m_Pos, Env.m_Goal);
 const vec2 BeforePos = Env.m_Sim.Char()->m_Pos;
	Env.m_Input = {};
	Env.m_Input.m_Direction = std::clamp(Direction, -1, 1);
	Env.m_Input.m_Jump = Jump != 0;
	Env.m_Input.m_Hook = Hook != 0;
	Env.m_Input.m_TargetX = std::clamp(AimX, -10000, 10000);
	Env.m_Input.m_TargetY = std::clamp(AimY, -10000, 10000);
	if(!Env.m_Input.m_TargetX && !Env.m_Input.m_TargetY)
		Env.m_Input.m_TargetY = -1;
	const bool Alive = Env.m_Sim.Step(&Env.m_Input);
	++Env.m_Tick;
	const bool Failed = !Alive || Env.m_Sim.Dead();
	const bool Freeze = Env.m_Sim.Frozen();
	const float After = Env.m_Sim.Char() ? distance(Env.m_Sim.Char()->m_Pos, Env.m_Goal) : Before;
	const bool Success = !Failed && !Freeze && After <= 24.0f && (!Env.m_Route || Env.m_Route->Clear(Env.m_Sim.Char()->m_Pos,Env.m_Goal));
 const float RouteAfter = Env.m_Sim.Char() && Env.m_Route && Env.m_Route->Ready() ? Env.m_Route->Distance(Env.m_Sim.Char()->m_Pos) : After;
 if(Env.m_Input.m_Hook) {
  if(!Env.m_HookHeldTicks) { Env.m_HookStallOrigin = BeforePos; Env.m_HookBestDistance = Before; }
  Env.m_HookHeldTicks = std::min(100000,Env.m_HookHeldTicks+1);
  const auto *C = Env.m_Sim.Char();
  // Hanging hooks oscillate: instantaneous speed cannot identify deadlock.
  // Meaningful movement or route progress restarts the stationary-region timer.
  const bool Progressed = RouteAfter >= 0 && Env.m_HookBestDistance >= 0 && RouteAfter < Env.m_HookBestDistance-8;
  if(!C || C->Core()->m_HookState != HOOK_GRABBED || distance(C->m_Pos,Env.m_HookStallOrigin) > 64 || Progressed) {
   Env.m_HookStalledTicks = 0; Env.m_HookStallOrigin = C ? C->m_Pos : BeforePos; Env.m_HookBestDistance = RouteAfter;
  } else Env.m_HookStalledTicks = std::min(100,Env.m_HookStalledTicks+1);
 } else Env.m_HookHeldTicks = Env.m_HookStalledTicks = 0;
 if(Env.m_HookReleaseTicks > 0) --Env.m_HookReleaseTicks;
 const float Progress = Before >= 0 && RouteAfter >= 0 ? std::clamp((Before-RouteAfter)/32.0f,-2.0f,2.0f) : 0.0f;
 Env.m_Terminated = Failed || Success; Env.m_Success = Success;
	Env.m_Done = Failed || Success || Env.m_Tick >= Env.m_Limit;
	Env.m_Reward = Progress - 0.01f + (Success ? (float)Env.m_GoalReward : 0.0f) - (Failed ? (float)Env.m_DeathPenalty : 0.0f)
		- (Freeze && !Env.m_InFreeze ? (float)Env.m_FreezePenalty : 0.0f) - (Freeze ? 0.02f : 0.0f);
	Env.m_InFreeze = Freeze;
	Env.m_TotalReward += Env.m_Reward;
	if(Success) ++Env.m_Successes;
	return true;
}

bool CNullMl::Export(int Id)
{
	if(!g_Config.m_NullMlEnabled || !Environment(Id))
		return false;
	const auto &Env = *m_vEnvironments[Id];
	auto *pChar = Env.m_Sim.Char();
	if(!Env.m_Ready || !pChar)
		return false;
	std::ostringstream Out;
	Out.imbue(std::locale::classic());
	const auto *pCore = pChar->Core();
	Out << "{\"schema\":1,\"environment\":" << Id << ",\"episode\":" << Env.m_Episode
		<< ",\"tick\":" << Env.m_Tick << ",\"reward\":" << Env.m_Reward << ",\"done\":" << (Env.m_Done ? "true" : "false")
		<< ",\"position\":[" << pChar->m_Pos.x << ',' << pChar->m_Pos.y << "],\"velocity\":[" << pCore->m_Vel.x << ',' << pCore->m_Vel.y
		<< "],\"goal\":[" << Env.m_Goal.x << ',' << Env.m_Goal.y << "],\"hook\":[" << pCore->m_HookState << ',' << pCore->m_HookPos.x << ',' << pCore->m_HookPos.y
		<< "],\"jumps\":[" << pCore->m_Jumped << ',' << pCore->m_JumpedTotal << "],\"weapon\":" << pChar->GetActiveWeapon()
		<< ",\"action\":[" << Env.m_Input.m_Direction << ',' << Env.m_Input.m_Jump << ',' << Env.m_Input.m_Hook << ',' << Env.m_Input.m_TargetX << ',' << Env.m_Input.m_TargetY
		<< "],\"freeze\":" << pChar->m_FreezeTime << ",\"tune_zone\":" << pChar->GetPureTuneZone() << ",\"tuning\":[";
	for(int i = 0; i < CTuningParams::Num(); ++i)
	{
		float Value = 0;
		pCore->m_Tuning.Get(i, &Value);
		if(i) Out << ',';
		Out << Value;
	}
	Out << "],\"weapons\":[";
	for(int i = 0; i < NUM_WEAPONS; ++i)
	{
		if(i) Out << ',';
		Out << '[' << (pChar->GetWeaponGot(i) ? 1 : 0) << ',' << pChar->GetWeaponAmmo(i) << ']';
	}
	Out << "],\"tiles\":[";
	for(int y = -8; y <= 8; ++y)
		for(int x = -8; x <= 8; ++x)
		{
			if(x != -8 || y != -8) Out << ',';
			const vec2 Pos = pChar->m_Pos + vec2(x * 32.0f, y * 32.0f);
			const int Index = Collision()->GetMapIndex(Pos);
			Out << '[' << Collision()->GetTileIndex(Index) << ',' << Collision()->GetFrontTileIndex(Index)
				<< ',' << Collision()->GetTileFlags(Index) << ',' << Collision()->GetFrontTileFlags(Index)
				<< ',' << Collision()->IsTeleport(Index) << ',' << Collision()->IsEvilTeleport(Index)
				<< ',' << Collision()->IsTune(Index) << ',' << Collision()->GetSwitchType(Index)
				<< ',' << Collision()->GetSwitchNumber(Index) << ']';
		}
	Out << "]}\n";
	Storage()->CreateFolder("ml", IStorage::TYPE_SAVE);
	char aPath[64];
	str_format(aPath, sizeof(aPath), "ml/environment-%d.jsonl", Id);
	IOHANDLE File = Storage()->OpenFile(aPath, IOFLAG_APPEND, IStorage::TYPE_SAVE);
	if(!File) return false;
	const std::string Text = Out.str();
	const bool Ok = io_write(File, Text.data(), Text.size()) == Text.size();
	io_close(File);
	return Ok;
}

#define ML_COMMAND(Name, Expression) \
void CNullMl::Name(IConsole::IResult *pResult, void *pUser) \
{ auto *pSelf = static_cast<CNullMl *>(pUser); const bool Ok = (Expression); \
pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "ml", Ok ? "OK" : "Unavailable: enable ML, configure an environment and select both points first."); }
ML_COMMAND(ConConfigure, pSelf->Configure(pResult->GetInteger(0)))
ML_COMMAND(ConStart, pSelf->SetPoint(pResult->GetInteger(0), false))
ML_COMMAND(ConGoal, pSelf->SetPoint(pResult->GetInteger(0), true))
ML_COMMAND(ConReset, pSelf->ResetEnvironment(pResult->GetInteger(0)))
ML_COMMAND(ConExport, pSelf->Export(pResult->GetInteger(0)))
ML_COMMAND(ConStep, pSelf->Step(pResult->GetInteger(0), pResult->GetInteger(1), pResult->GetInteger(2), pResult->GetInteger(3), pResult->GetInteger(4), pResult->GetInteger(5)))
#undef ML_COMMAND

void CNullMl::OnConsoleInit()
{
	Console()->Register("ml_environments", "i[count]", CFGFLAG_CLIENT, ConConfigure, this, "Create 1-16 independent ML sandbox environments (replaces current environments)");
	Console()->Register("ml_start", "i[id]", CFGFLAG_CLIENT, ConStart, this, "Select current tee position as environment start");
	Console()->Register("ml_goal", "i[id]", CFGFLAG_CLIENT, ConGoal, this, "Select current tee position as environment goal");
	Console()->Register("ml_reset", "i[id]", CFGFLAG_CLIENT, ConReset, this, "Reset selected sandbox episode from current map/world");
	Console()->Register("ml_step", "i[id] i[direction] i[jump] i[hook] i[aim-x] i[aim-y]", CFGFLAG_CLIENT, ConStep, this, "Advance one sandbox tick; never controls the live tee");
	Console()->Register("ml_export", "i[id]", CFGFLAG_CLIENT, ConExport, this, "Append current observation to ml/environment-ID.jsonl");
}

void CNullMl::OnRender()
{
	if(!g_Config.m_NullMlEnabled || GameClient()->m_Menus.IsActive()) m_PickId = -1;
	if(g_Config.m_NullMlEnabled)
	{
		const int64_t Begin = time_get();
		TrainingFrame();
		const int64_t Trained = time_get();
		DrawSelected();
		const int64_t Drawn = time_get();
		Autosave(false);
		const int64_t End = time_get();
		if(End-Begin >= time_freq()/1000) {
			auto &S = m_Performance[m_PerformanceCount++ % m_Performance.size()];
			S = {Begin, Trained-Begin, Drawn-Trained, End-Drawn};
		}
	}
	if(!g_Config.m_NullMlEnabled || !g_Config.m_NullMlBridge || Count() == 0 || time_get() < m_NextPoll)
		return;
	m_NextPoll = time_get() + time_freq() / 20;
	IOHANDLE File = Storage()->OpenFile("ml/request.txt", IOFLAG_READ, IStorage::TYPE_SAVE);
	if(!File) return;
	char aBuffer[4097];
	const unsigned Read = io_read(File, aBuffer, sizeof(aBuffer));
	io_close(File);
	bool Valid = Read < sizeof(aBuffer);
	if(Valid) aBuffer[Read] = 0;
	std::istringstream Input(Valid ? aBuffer : "");
	int Sequence = 0;
	Valid = Valid && bool(Input >> Sequence) && Sequence > 0;
	struct CAction { int m_Id, m_Direction, m_Jump, m_Hook, m_X, m_Y; };
	std::vector<CAction> vActions;
	bool aSeen[16] = {};
	while(Valid)
	{
		Input >> std::ws;
		if(Input.eof()) break;
		CAction Action;
		Valid = bool(Input >> Action.m_Id >> Action.m_Direction >> Action.m_Jump >> Action.m_Hook >> Action.m_X >> Action.m_Y);
		if(!Valid) break;
		const auto *pEnv = Environment(Action.m_Id);
		Valid = pEnv && !aSeen[Action.m_Id] && pEnv->m_HasStart && pEnv->m_HasGoal &&
			Action.m_Direction >= -2 && Action.m_Direction <= 1 &&
			(Action.m_Direction == -2 || (pEnv->m_Ready && !pEnv->m_Done)) &&
			Action.m_Jump >= 0 && Action.m_Jump <= 1 && Action.m_Hook >= 0 && Action.m_Hook <= 1 &&
			Action.m_X >= -10000 && Action.m_X <= 10000 && Action.m_Y >= -10000 && Action.m_Y <= 10000;
		if(Valid) { aSeen[Action.m_Id] = true; vActions.push_back(Action); }
	}
	Valid = Valid && !vActions.empty();
	if(Valid)
		for(const auto &Action : vActions)
		{
			const bool Ok = Action.m_Direction == -2 ? ResetEnvironment(Action.m_Id) : Step(Action.m_Id, Action.m_Direction, Action.m_Jump, Action.m_Hook, Action.m_X, Action.m_Y);
			Valid = Ok && Export(Action.m_Id) && Valid;
		}
	char aReply[128];
	str_format(aReply, sizeof(aReply), "{\"sequence\":%d,\"ok\":%s}\n", Sequence, Valid ? "true" : "false");
	File = Storage()->OpenFile("ml/reply.tmp", IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(File)
	{
		io_write(File, aReply, str_length(aReply));
		io_close(File);
		Storage()->RemoveFile("ml/reply.json", IStorage::TYPE_SAVE);
		Storage()->RenameFile("ml/reply.tmp", "ml/reply.json", IStorage::TYPE_SAVE);
	}
	Storage()->RemoveFile("ml/request.txt", IStorage::TYPE_SAVE);
}
