#ifndef GAME_CLIENT_NULL_ML_H
#define GAME_CLIENT_NULL_ML_H
#include <game/client/component.h>
#include <engine/console.h>
#include "sim.h"
#include "ml_checkpoint.h"
#include <memory>
#include <vector>
#include <string>
class CNullMlSaveJob;
class CNullMlRoute;

class CNullMl : public CComponent
{
 friend struct CNullMlTestAccess;
public:
 struct CPerformanceSample { int64_t m_Time = 0, m_Training = 0, m_Drawing = 0, m_SaveQueue = 0; };
 static constexpr int MAX_TASKS = 64, MAX_CLONES = 128, MAX_ACTIVE_CLONES = 256, ROLLOUT = 128, ACTION_TICKS = 2, EVAL_TRIALS = 9, EVAL_INTERVAL = 10;
 struct CModel;
 struct CEnvironment {
  CNullSim m_Sim;
  std::shared_ptr<CNullMlRoute> m_Route;
  std::shared_ptr<CModel> m_Model;
  unsigned m_MapCrc = 0;
  bool m_HasMap = false;
  std::vector<std::unique_ptr<CEnvironment>> m_vClones;
  std::vector<CNullMlPolicy::CSample> m_vExperience;
  CNullMlPolicy::CObservation m_Observation{};
  bool m_ObservationReady = false;
  struct CHistory { vec2 m_Pos{}, m_Vel{}; };
  std::array<CHistory,64> m_History{};
  unsigned m_HistoryCount = 0, m_HistoryCursor = 0;
  uint32_t m_ActionRandom = 0;
  int m_HookHeldTicks = 0, m_HookStalledTicks = 0, m_HookReleaseTicks = 0;
  vec2 m_HookStallOrigin{};
  float m_HookBestDistance = -1;
  uint64_t m_SnapshotRevision = 0;
  const CEnvironment *m_EvaluationSource = nullptr;
  bool m_Training = false, m_InFreeze = false, m_Terminated = false, m_Success = false;
  int m_CloneCount = 1, m_Successes = 0, m_NextClone = 0;
  int m_GoalReward = 50, m_DeathPenalty = 25, m_FreezePenalty = 8;
  float m_Seconds = 10, m_Clock = 0, m_TotalReward = 0;
  vec2 m_Start = vec2(0, 0), m_Goal = vec2(0, 0);
  bool m_HasStart = false, m_HasGoal = false, m_Ready = false, m_Done = false;
  int m_Tick = 0, m_Episode = 0, m_Limit = 500;
  float m_Reward = 0;
  CNetObj_PlayerInput m_Input = {};
 };
 struct CModel {
  std::string m_Name;
  CNullMlPolicy m_Policy, m_Best;
  bool m_HasBest = false, m_SaveOk = true, m_Updating = false, m_Evaluating = false, m_Preparing = false, m_EvalBest = false, m_EvalCompareBest = false;
  float m_BestScore = -1000000, m_LastScore = -1000000, m_EvalReward = 0, m_CandidateScore = -1000000, m_BestReturn = -1000000, m_CandidateReturn = 0;
  uint64_t m_Suite = 0, m_EvalSuite = 0;
  int m_Speed = 1, m_Updates = 0, m_Epoch = 0, m_EvalLane = 0, m_EvalTrials = 0, m_EvalSuccesses = 0, m_Regressions = 0, m_Recoveries = 0, m_TaskCursor = 0;
  size_t m_UpdateIndex = 0; int m_PrepareTask = 0, m_PrepareLane = 0;
  size_t m_NormalizeIndex = 0, m_ShuffleRemaining = 0;
  int m_NormalizePass = 0;
  double m_AdvMean = 0, m_AdvVariance = 0, m_AdvScale = 1;
  std::vector<size_t> m_Order;
  bool m_Restarting = false;
  bool m_BuildingEvaluation = false, m_ResettingEvaluation = false;
  int m_EvalBuildTask = 0, m_EvalBuildLane = 0, m_EvalResetLane = 0;
  int m_RestartTask = 0, m_RestartLane = 0;
  int64_t m_LastSave = 0;
  std::vector<CNullMlPolicy::CSample> m_Samples;
  CNullMlPolicy::CStatistics m_Statistics;
  uint64_t m_CollectedDecisions = 0;
  int m_AppliedBatches = 0, m_KlStops = 0, m_InvalidUpdates = 0;
  int m_LastEvaluationUpdate = -1;
  bool m_LearningError = false;
  struct CProgress { int m_Update = 0; uint64_t m_Decisions = 0; float m_Latest = 0, m_Best = 0, m_Return = 0, m_Entropy = 0, m_Kl = 0; };
  std::array<CProgress,64> m_Progress{};
  uint64_t m_ProgressCount = 0;
  std::vector<float> m_BestTaskRates, m_LastTaskRates, m_EvalTaskRates, m_CandidateTaskRates;
  int m_EvalTaskSuccesses = 0;
  std::vector<std::unique_ptr<CEnvironment>> m_Evaluations;
  void Consider(float Rate, float Reward, const std::vector<float> &TaskRates = {}) {
   m_LastScore = 1000 * Rate;
   m_LastEvaluationUpdate = m_Updates;
   m_LastTaskRates = TaskRates;
   bool TaskRegression = false;
   if(TaskRates.size() == m_BestTaskRates.size()) for(size_t i = 0; i < TaskRates.size(); ++i)
    TaskRegression |= TaskRates[i]+0.2f < m_BestTaskRates[i];
   if(!m_HasBest || (!TaskRegression && (Rate > m_BestScore/1000 + 0.000001f || (std::abs(Rate-m_BestScore/1000) <= 0.000001f && Reward > m_BestReturn + 0.0001f)))) {
    m_Best = m_Policy; m_BestScore = m_LastScore; m_BestReturn = Reward; m_HasBest = true; m_Regressions = 0;
    m_BestTaskRates = TaskRates;
   } else if(TaskRegression || Rate + 0.2f < m_BestScore/1000) {
    // Keep the validated deployment snapshot, but let the learner explore.
    // Rolling Adam/weights back here repeatedly can prevent learning new skills.
    ++m_Regressions;
   } else m_Regressions = 0;
   m_Progress[m_ProgressCount++%m_Progress.size()] = {m_Updates,m_CollectedDecisions,m_LastScore/10,m_BestScore/10,Reward,m_Statistics.m_Entropy,m_Statistics.m_Kl};
  }
  void RestoreBestWeights() {
   const uint32_t Random = m_Policy.m_Random;
   m_Policy = m_Best; m_Policy.m_Random = Random;
   m_LearningError = false; m_Regressions = 0; ++m_Recoveries;
  }
 };
 int Sizeof() const override { return sizeof(*this); }
 void OnConsoleInit() override;
 void OnRender() override;
 void OnReset() override;
 void OnShutdown() override;
 bool OnInput(const IInput::CEvent &Event) override;
 bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
 bool Configure(int Count);
 bool SetPoint(int Id, bool Goal);
 bool ResetEnvironment(int Id);
 bool Step(int Id, int Direction, int Jump, int Hook, int AimX, int AimY);
 bool Export(int Id);
 bool Train(int Id, bool Enabled);
 bool SavePolicy(int Id, bool Load, const char *pModel = nullptr);
 bool SaveModel(CModel &Model);
 bool OpenModel(const char *pName);
 bool NewModel();
 bool CloseModel();
 int AddTask();
 bool RemoveTask(int Id);
 bool RestoreBest();
 bool StartPreview(int Id);
 void StopPreview();
 bool Previewing(int Id) const { return m_Preview && Environment(Id) == m_PreviewSource; }
 void TaskEdited(int Id);
 std::shared_ptr<CModel> SelectedModel() const { return m_SelectedModel; }
 void CollectModels(std::vector<std::string> &Names);
 int CreateFromModel(const char *pModel);
 bool BeginPointSelection(int Id, bool Goal);
 int m_Selected = 0;
 int AddSet();
 bool FollowPosition(vec2 *pOut) const;
 int Count() const { return (int)m_vEnvironments.size(); }
 const CEnvironment *Environment(int Id) const;
private:
 std::vector<std::unique_ptr<CEnvironment>> m_vEnvironments;
 std::vector<std::shared_ptr<CModel>> m_Models;
 std::shared_ptr<CModel> m_SelectedModel;
 std::unique_ptr<CEnvironment> m_Preview;
 std::unique_ptr<CModel> m_PreviewModel;
 const CEnvironment *m_PreviewSource = nullptr;
 std::shared_ptr<CNullMlSaveJob> m_SaveJob;
 std::string m_SaveName;
 std::array<CPerformanceSample,64> m_Performance{};
 uint64_t m_PerformanceCount = 0;
 void FinishSave(bool Wait);
 std::string LearningReport(const CModel &Model) const;
 int64_t m_NextPoll = 0;
 uint64_t m_SnapshotRevision = 0;
 int m_NextSet = 0, m_PickId = -1;
 bool m_PickGoal = false;
 vec2 m_PickCursor = vec2(0.5f, 0.5f);
 vec2 PickPosition() const;
 bool SetPointAt(int Id, bool Goal, vec2 Position);
 bool PrepareSnapshot(CEnvironment &Env);
 void Autosave(bool Force);
 void ReleaseMapWorlds();
 // Incremental: discard consumed samples after an update, preserving live episodes.
 // Otherwise: explicitly restart worlds after task/lifecycle changes.
 void RestartRollouts(CModel &Model, bool Incremental = false);
 void InvalidateEvaluation(CModel &Model);
 void StartEvaluation(CModel &Model);
 void BuildEvaluation(CModel &Model);
 bool ResetEvaluation(CEnvironment &Env, int Trial);
 bool Advance(CEnvironment &Env, CModel &Model, bool Evaluation);
 bool ResetState(CEnvironment &Env, bool ClearExperience = true);
 bool StepState(CEnvironment &Env, int Direction, int Jump, int Hook, int AimX, int AimY);
 bool HookAllowed(const CEnvironment &Env) const;
 CNullMlPolicy::CObservation Observe(const CEnvironment &Env) const;
 void TrainingFrame();
 void TrainingFrame(float Dt);
 void DrawSelected();
 static void ConConfigure(IConsole::IResult *, void *);
 static void ConStart(IConsole::IResult *, void *);
 static void ConGoal(IConsole::IResult *, void *);
 static void ConReset(IConsole::IResult *, void *);
 static void ConStep(IConsole::IResult *, void *);
 static void ConExport(IConsole::IResult *, void *);
};
#endif
