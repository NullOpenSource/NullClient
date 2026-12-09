#include "ml.h"
#include <base/io.h>
#include <base/fs.h>
#include <base/str.h>
#include <base/time.h>
#include <engine/keys.h>
#include <engine/map.h>
#include <engine/storage.h>
#include <engine/engine.h>
#include <engine/shared/jobs.h>
#include <thread>
#include <chrono>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <algorithm>
namespace {
bool ValidName(const char *p) {
 if(!p || !*p || str_length(p) > 48) return false;
 for(; *p; ++p) if(!(*p >= 'a' && *p <= 'z') && !(*p >= 'A' && *p <= 'Z') && !(*p >= '0' && *p <= '9') && *p != '-' && *p != '_') return false;
 return true;
}
CNullMlTask Task(const CNullMl::CEnvironment &E) {
 CNullMlTask T;
 T.m_Seconds = E.m_Seconds; T.m_Clones = E.m_CloneCount;
 T.m_GoalReward = E.m_GoalReward; T.m_DeathPenalty = E.m_DeathPenalty; T.m_FreezePenalty = E.m_FreezePenalty;
 T.m_Start = E.m_Start; T.m_Goal = E.m_Goal; T.m_HasStart = E.m_HasStart; T.m_HasGoal = E.m_HasGoal;
 T.m_HasMap = E.m_HasMap; T.m_MapCrc = E.m_MapCrc; T.m_Episodes = E.m_Episode; T.m_Successes = E.m_Successes;
 return T;
}
void ApplyTask(CNullMl::CEnvironment &E, const CNullMlTask &T) {
 E.m_Seconds = T.m_Seconds; E.m_CloneCount = T.m_Clones;
 E.m_GoalReward = T.m_GoalReward; E.m_DeathPenalty = T.m_DeathPenalty; E.m_FreezePenalty = T.m_FreezePenalty;
 E.m_Start = T.m_Start; E.m_Goal = T.m_Goal; E.m_HasStart = T.m_HasStart; E.m_HasGoal = T.m_HasGoal;
 E.m_HasMap = T.m_HasMap; E.m_MapCrc = T.m_MapCrc; E.m_Episode = T.m_Episodes; E.m_Successes = T.m_Successes;
}
}
void CNullMl::ReleaseMapWorlds()
{
 for(auto &E : m_vEnvironments) {
  auto Saved = Task(*E);
  auto Fresh = std::make_unique<CEnvironment>();
  ApplyTask(*Fresh,Saved); Fresh->m_Model = E->m_Model;
  E = std::move(Fresh);
 }
}
void CNullMl::CollectModels(std::vector<std::string> &Names)
{
 Names.clear();
 Storage()->ListDirectory(IStorage::TYPE_SAVE, "ml", [](const char *pName, int IsDir, int, void *pUser) -> int {
  const char *pExt = str_endswith(pName, ".model");
  if(!IsDir && pExt && pExt != pName) {
   const std::string Name(pName, pExt - pName);
   if(ValidName(Name.c_str())) static_cast<std::vector<std::string> *>(pUser)->push_back(Name);
  }
  return 0;
 }, &Names);
 for(const auto &M : m_Models) if(!M->m_Name.empty()) Names.push_back(M->m_Name);
 std::sort(Names.begin(), Names.end()); Names.erase(std::unique(Names.begin(), Names.end()), Names.end());
}
bool CNullMl::NewModel()
{
 if(!g_Config.m_NullMlEnabled || m_Models.size() >= 16) return false;
 std::vector<std::string> Names; CollectModels(Names);
 auto M = std::make_shared<CModel>(); M->m_Policy = CNullMlPolicy((uint32_t)time_get() | 1);
 for(int n = 1; n < 100000; ++n) {
  char aName[48]; str_format(aName, sizeof(aName), "model-%04d", n);
  if(std::none_of(Names.begin(), Names.end(), [&](const std::string &Name) { return str_comp_nocase(Name.c_str(), aName) == 0; })) { M->m_Name = aName; break; }
 }
 if(M->m_Name.empty()) return false;
 M->m_LastSave = time_get(); m_Models.push_back(M); m_SelectedModel = M; m_Selected = -1;
 return true;
}
bool CNullMl::CloseModel()
{
 if(!m_SelectedModel || !SaveModel(*m_SelectedModel)) return false;
 StopPreview();
 const auto M = m_SelectedModel;
 m_vEnvironments.erase(std::remove_if(m_vEnvironments.begin(), m_vEnvironments.end(), [&](const auto &E) { return E->m_Model == M; }), m_vEnvironments.end());
 m_Models.erase(std::remove(m_Models.begin(), m_Models.end(), M), m_Models.end());
 m_SelectedModel.reset(); m_Selected = m_PickId = -1;
 return true;
}
int CNullMl::AddTask()
{
 if(!g_Config.m_NullMlEnabled || !m_SelectedModel || Count() >= MAX_TASKS) return -1;
 auto E = std::make_unique<CEnvironment>(); E->m_Model = m_SelectedModel;
 m_vEnvironments.emplace_back(std::move(E)); m_Selected = Count() - 1;
 InvalidateEvaluation(*m_SelectedModel);
 return m_Selected;
}
bool CNullMl::RemoveTask(int Id)
{
 if(!Environment(Id)) return false;
 StopPreview();
 auto M = m_vEnvironments[Id]->m_Model;
 m_vEnvironments.erase(m_vEnvironments.begin() + Id);
 m_Selected = std::clamp(m_Selected, 0, std::max(0, Count() - 1)); m_PickId = -1;
 InvalidateEvaluation(*M); return SaveModel(*M);
}
bool CNullMl::RestoreBest()
{
 if(!m_SelectedModel || !m_SelectedModel->m_HasBest) return false;
 RestartRollouts(*m_SelectedModel); m_SelectedModel->RestoreBestWeights(); m_SelectedModel->m_Regressions = 0;
 return SaveModel(*m_SelectedModel);
}
bool CNullMl::OpenModel(const char *pName)
{
 if(!g_Config.m_NullMlEnabled || !ValidName(pName)) return false;
 for(const auto &M : m_Models) if(str_comp_nocase(M->m_Name.c_str(), pName) == 0) {
  m_SelectedModel = M; m_Selected = -1;
  for(int Id = 0; Id < Count(); ++Id) if(m_vEnvironments[Id]->m_Model == M) { m_Selected = Id; break; }
  return true;
 }
 if(m_Models.size() >= 16) return false;
 const std::string Path = "ml/" + std::string(pName) + ".model";
 IOHANDLE F = Storage()->OpenFile(Path.c_str(), IOFLAG_READ, IStorage::TYPE_SAVE); if(!F) return false;
 const int64_t Size = io_length(F); if(Size <= 0 || Size > 2000000) { io_close(F); return false; }
 std::string Data((size_t)Size, '\0'); const bool Read = io_read(F, Data.data(), (unsigned)Size) == Size; io_close(F);
 CNullMlCheckpoint C; if(!Read || !CNullMlCheckpoint::Decode(Data, C) || Count() + C.m_Tasks.size() > MAX_TASKS) return false;
 // Preserve the original file before the first version-7 autosave.
 if(Data.compare(0,7,"NULLML7") != 0) {
  const std::string Backup = Path+".pre-v7.bak";
  if(!Storage()->FileExists(Backup.c_str(),IStorage::TYPE_SAVE)) {
   const std::string Temp = Backup+".tmp";
   IOHANDLE B = Storage()->OpenFile(Temp.c_str(),IOFLAG_WRITE,IStorage::TYPE_SAVE);
   if(!B) return false;
   bool Ok = io_write(B,Data.data(),Data.size()) == Data.size();
   if(io_sync(B) != 0) Ok = false;
   if(io_close(B) != 0) Ok = false;
   if(Ok) Ok = Storage()->RenameFile(Temp.c_str(),Backup.c_str(),IStorage::TYPE_SAVE);
   if(!Ok) { Storage()->RemoveFile(Temp.c_str(),IStorage::TYPE_SAVE); return false; }
  }
 }
 auto M = std::make_shared<CModel>(); M->m_Name = pName;
 M->m_Policy = C.m_Policy; M->m_Best = C.m_Best; M->m_HasBest = C.m_HasBest; M->m_BestScore = C.m_BestScore; M->m_BestReturn = C.m_BestReturn;
 M->m_Suite = C.m_Suite; M->m_Speed = C.m_Speed; M->m_Updates = C.m_Updates; M->m_LastSave = time_get();
 // Resume the actual latest optimizer/weights/RNG. Best is an explicit user choice.
 for(const auto &T : C.m_Tasks) {
  auto E = std::make_unique<CEnvironment>(); ApplyTask(*E, T); E->m_Model = M; m_vEnvironments.emplace_back(std::move(E));
 }
 m_Models.push_back(M); m_SelectedModel = M; m_Selected = -1; return true;
}
int CNullMl::CreateFromModel(const char *pName) { return OpenModel(pName) ? 0 : -1; }
bool CNullMl::SavePolicy(int Id, bool Load, const char *pName) {
 if(Load) return pName && OpenModel(pName);
 return Environment(Id) && m_vEnvironments[Id]->m_Model && SaveModel(*m_vEnvironments[Id]->m_Model);
}
bool NullMlWriteCheckpoint(const CNullMlCheckpoint &C, const std::string &Path)
{
 const std::string Data = C.Encode(), Temp = Path + ".tmp";
 IOHANDLE F = io_open(Temp.c_str(), IOFLAG_WRITE);
 if(!F) return false;
 bool Ok = io_write(F, Data.data(), Data.size()) == Data.size();
 if(io_sync(F) != 0) Ok = false;
 if(io_close(F) != 0) Ok = false;
 return Ok && fs_rename(Temp.c_str(), Path.c_str()) == 0;
}
class CNullMlSaveJob : public IJob
{
 CNullMlCheckpoint m_Checkpoint;
 std::string m_Path;
 void Run() override {
  try { m_Ok = NullMlWriteCheckpoint(m_Checkpoint, m_Path); } catch(...) { m_Ok = false; }
  if(!m_Report.empty()) {
   const std::string Path = m_Path+".training.json", Temp = Path+".tmp";
   if(IOHANDLE F = io_open(Temp.c_str(),IOFLAG_WRITE)) {
    bool Ok = io_write(F,m_Report.data(),m_Report.size()) == m_Report.size();
    if(io_close(F) != 0) Ok = false;
    if(Ok) fs_rename(Temp.c_str(),Path.c_str());
   }
  }
  // A bounded trace of slow ML frames, written on the existing IO worker.
  const size_t Slash = m_Path.find_last_of("/\\");
  if(Slash != std::string::npos && m_TraceCount) {
   const std::string Path = m_Path.substr(0, Slash+1) + "performance.txt";
   if(IOHANDLE F = io_open(Path.c_str(), IOFLAG_WRITE)) {
    const char *Header = "ML slow frames (microseconds): time training drawing save-queue\n";
    io_write(F, Header, str_length(Header));
    const uint64_t Count = std::min<uint64_t>(m_TraceCount, m_Trace.size());
    for(uint64_t i = m_TraceCount-Count; i < m_TraceCount; ++i) {
     const auto &S = m_Trace[i%m_Trace.size()]; char aLine[160];
     const int64_t TimeUs = (S.m_Time/time_freq())*1000000 + (S.m_Time%time_freq())*1000000/time_freq();
     str_format(aLine,sizeof(aLine),"%lld %lld %lld %lld\n", (long long)TimeUs, (long long)(S.m_Training*1000000/time_freq()), (long long)(S.m_Drawing*1000000/time_freq()), (long long)(S.m_SaveQueue*1000000/time_freq()));
     io_write(F,aLine,str_length(aLine));
    }
    io_close(F);
   }
  }
 }
public:
 bool m_Ok = false;
 std::array<CNullMl::CPerformanceSample,64> m_Trace{};
 uint64_t m_TraceCount = 0;
 std::string m_Report;
 CNullMlSaveJob(CNullMlCheckpoint C, std::string Path) : m_Checkpoint(std::move(C)), m_Path(std::move(Path)) { Abortable(false); }
};
std::string CNullMl::LearningReport(const CModel &M) const
{
 std::ostringstream O; O.imbue(std::locale::classic()); O.precision(7);
 const auto Number = [&](float V) { if(std::isfinite(V)) O << V; else O << "null"; };
 O << "{\"schema\":1,\"observation_version\":8,\"inputs\":132,\"hidden\":24,\"gamma_per_tick\":0.99,\"lambda_per_tick\":0.95,\"rollout_decisions_per_lane\":128,\"evaluation_interval\":10,\"session_counters\":true,\"updates\":" << M.m_Updates
  << ",\"last_evaluation_update\":" << M.m_LastEvaluationUpdate << ",\"decisions\":" << M.m_CollectedDecisions << ",\"applied_batches\":" << M.m_AppliedBatches
  << ",\"kl_stops\":" << M.m_KlStops << ",\"invalid_updates\":" << M.m_InvalidUpdates
  << ",\"recoveries\":" << M.m_Recoveries << ",\"paused_on_error\":" << (M.m_LearningError ? "true" : "false")
  << ",\"last_minibatch\":{\"entropy\":"; Number(M.m_Statistics.m_Entropy);
 O << ",\"kl\":"; Number(M.m_Statistics.m_Kl);
 O << ",\"clip_fraction\":"; Number(M.m_Statistics.m_ClipFraction);
 O << ",\"value_mse\":"; Number(M.m_Statistics.m_ValueError);
 O << ",\"gradient_norm\":"; Number(M.m_Statistics.m_GradientNorm);
 O << "},\"task_success\":[";
 for(size_t i = 0; i < M.m_LastTaskRates.size(); ++i) {
  if(i) O << ',';
  O << "{\"evaluation_task_index\":" << i << ",\"latest\":"; Number(M.m_LastTaskRates[i]);
  O << ",\"best\":"; if(i < M.m_BestTaskRates.size()) Number(M.m_BestTaskRates[i]); else O << "null";
  O << '}';
 }
 O << "],\"evaluations\":[";
 const uint64_t Count = std::min<uint64_t>(M.m_ProgressCount,M.m_Progress.size());
 for(uint64_t i = M.m_ProgressCount-Count; i < M.m_ProgressCount; ++i) {
  if(i != M.m_ProgressCount-Count) O << ',';
  const auto &P = M.m_Progress[i%M.m_Progress.size()];
  O << "{\"update\":" << P.m_Update << ",\"decisions\":" << P.m_Decisions << ",\"latest_percent\":"; Number(P.m_Latest);
  O << ",\"best_percent\":"; Number(P.m_Best); O << ",\"mean_return\":"; Number(P.m_Return);
  O << ",\"entropy\":"; Number(P.m_Entropy); O << ",\"kl\":"; Number(P.m_Kl); O << '}';
 }
 O << "]}\n"; return O.str();
}
std::shared_ptr<IJob> NullMlCreateCheckpointJob(CNullMlCheckpoint C, std::string Path)
{
 return std::make_shared<CNullMlSaveJob>(std::move(C), std::move(Path));
}
void CNullMl::FinishSave(bool Wait)
{
 if(!m_SaveJob) return;
 if(Wait) while(!m_SaveJob->Done()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(!m_SaveJob->Done()) return;
 const bool Ok = m_SaveJob->State() == IJob::STATE_DONE && m_SaveJob->m_Ok;
 for(const auto &M : m_Models) if(M->m_Name == m_SaveName) M->m_SaveOk = Ok;
 m_SaveName.clear();
 m_SaveJob.reset();
}
bool CNullMl::SaveModel(CModel &M)
{
 FinishSave(true); // Explicit saves/close never race a periodic writer.
 if(!ValidName(M.m_Name.c_str())) return false;
 CNullMlCheckpoint C; C.m_Policy = M.m_Policy; C.m_Best = M.m_Best; C.m_HasBest = M.m_HasBest;
 C.m_BestScore = M.m_BestScore; C.m_BestReturn = M.m_BestReturn; C.m_Suite = M.m_Suite; C.m_Speed = M.m_Speed; C.m_Updates = M.m_Updates;
 for(const auto &E : m_vEnvironments) if(E->m_Model.get() == &M) C.m_Tasks.push_back(Task(*E));
 const std::string Data = C.Encode(), Path = "ml/" + M.m_Name + ".model", Temp = Path + ".tmp";
 Storage()->CreateFolder("ml", IStorage::TYPE_SAVE);
 IOHANDLE F = Storage()->OpenFile(Temp.c_str(), IOFLAG_WRITE, IStorage::TYPE_SAVE);
 bool Ok = false;
 if(F) {
  Ok = io_write(F, Data.data(), Data.size()) == Data.size();
  if(io_sync(F) != 0) Ok = false;
  if(io_close(F) != 0) Ok = false;
  if(Ok) Ok = Storage()->RenameFile(Temp.c_str(), Path.c_str(), IStorage::TYPE_SAVE);
 }
 M.m_LastSave = time_get(); M.m_SaveOk = Ok; return Ok;
}
bool CNullMl::PrepareSnapshot(CEnvironment &E)
{
 if(Client()->State() != IClient::STATE_ONLINE || !E.m_HasStart || !GameClient()->Map()) return false;
 if(E.m_HasMap && E.m_MapCrc != GameClient()->Map()->Crc()) return false;
 const auto ValidPoint = [&](vec2 P) {
  return std::isfinite(P.x) && std::isfinite(P.y) && P.x >= 14 && P.y >= 14 && P.x < Collision()->GetWidth()*32-14 && P.y < Collision()->GetHeight()*32-14 && !Collision()->TestBox(P, CCharacterCore::PhysicalSizeVec2());
 };
 if(!ValidPoint(E.m_Start) || (E.m_HasGoal && !ValidPoint(E.m_Goal))) return false;
 const int Local = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
 if(!E.m_Sim.Snapshot(GameClient(), Local)) return false;
 E.m_Sim.IsolateSandbox(); E.m_Sim.SetAdversarial(CNullSim::ADVERSARY_NONE); E.m_Sim.SetSandboxStart(E.m_Start);
 E.m_Route.reset();
 E.m_HasMap = true; E.m_MapCrc = GameClient()->Map()->Crc(); E.m_SnapshotRevision = ++m_SnapshotRevision; return true;
}
bool CNullMl::SetPointAt(int Id, bool Goal, vec2 P)
{
 if(!g_Config.m_NullMlEnabled || !Environment(Id) || Client()->State() != IClient::STATE_ONLINE || !GameClient()->Map()) return false;
 if(!std::isfinite(P.x) || !std::isfinite(P.y) || P.x < 0 || P.y < 0 || P.x >= Collision()->GetWidth()*32 || P.y >= Collision()->GetHeight()*32 || Collision()->TestBox(P, CCharacterCore::PhysicalSizeVec2())) return false;
 auto &E = *m_vEnvironments[Id];
 if(Previewing(Id)) StopPreview();
 if(E.m_HasMap && E.m_MapCrc != GameClient()->Map()->Crc()) E.m_HasStart = E.m_HasGoal = false;
 E.m_Training = false; E.m_Ready = false; E.m_vClones.clear();
 E.m_Route.reset();
 E.m_HasMap = true; E.m_MapCrc = GameClient()->Map()->Crc();
 if(Goal) { E.m_Goal = P; E.m_HasGoal = true; } else { E.m_Start = P; E.m_HasStart = true; }
 if(!Goal && !PrepareSnapshot(E)) { E.m_HasStart = false; return false; }
 InvalidateEvaluation(*E.m_Model); if(!E.m_Model->m_Name.empty()) SaveModel(*E.m_Model); return true;
}
bool CNullMl::BeginPointSelection(int Id, bool Goal)
{
 if(!g_Config.m_NullMlEnabled || !Environment(Id) || Client()->State() != IClient::STATE_ONLINE) return false;
 Train(Id, false); m_PickId = Id; m_PickGoal = Goal; m_PickCursor = vec2(0.5f, 0.5f);
 GameClient()->m_Menus.SetActive(false); return true;
}
vec2 CNullMl::PickPosition() const
{
 const vec2 Center = GameClient()->m_Camera.m_Center;
 const CScreenRect Screen = Graphics()->MapScreenToWorld(Center.x, Center.y, 100, 100, 100, 0, 0, Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom);
 const vec2 P = Screen.m_TopLeft + vec2(m_PickCursor.x * Screen.Width(), m_PickCursor.y * Screen.Height());
 return vec2(std::floor(P.x/32)*32+16, std::floor(P.y/32)*32+16);
}
bool CNullMl::OnCursorMove(float x, float y, IInput::ECursorType)
{
 if(m_PickId < 0 || !g_Config.m_NullMlEnabled || GameClient()->m_Menus.IsActive()) return false;
 const float S = g_Config.m_InpMousesens / 100.0f;
 m_PickCursor.x = std::clamp(m_PickCursor.x + x*S/std::max(1, Graphics()->WindowWidth()), 0.0f, 1.0f);
 m_PickCursor.y = std::clamp(m_PickCursor.y + y*S/std::max(1, Graphics()->WindowHeight()), 0.0f, 1.0f); return true;
}
bool CNullMl::OnInput(const IInput::CEvent &Event)
{
 if(m_PickId < 0 || !g_Config.m_NullMlEnabled || GameClient()->m_Menus.IsActive()) return false;
 if(Event.m_Key != KEY_MOUSE_1 && Event.m_Key != KEY_MOUSE_2) return false;
 if(Event.m_Flags & IInput::FLAG_PRESS) if(Event.m_Key == KEY_MOUSE_2 || SetPointAt(m_PickId, m_PickGoal, PickPosition())) { m_PickId = -1; GameClient()->m_Menus.SetActive(true); }
 return true;
}
void CNullMl::Autosave(bool Force)
{
 FinishSave(Force);
 if(m_SaveJob) return;
 for(const auto &M : m_Models) {
  if(M->m_Name.empty() || (!Force && time_get()-M->m_LastSave < time_freq()*5)) continue;
  if(Force) { SaveModel(*M); continue; }
  // Copy immutable state on the game thread. Serialization/fsync/rename use no
  // component, physics or storage pointers and run in one bounded writer job.
  if(!ValidName(M->m_Name.c_str())) continue;
  CNullMlCheckpoint C; C.m_Policy = M->m_Policy; C.m_Best = M->m_Best; C.m_HasBest = M->m_HasBest;
  C.m_BestScore = M->m_BestScore; C.m_BestReturn = M->m_BestReturn; C.m_Suite = M->m_Suite; C.m_Speed = M->m_Speed; C.m_Updates = M->m_Updates;
  for(const auto &E : m_vEnvironments) if(E->m_Model == M) C.m_Tasks.push_back(Task(*E));
  char aPath[IO_MAX_PATH_LENGTH]; const std::string Relative = "ml/" + M->m_Name + ".model";
  Storage()->GetCompletePath(IStorage::TYPE_SAVE, Relative.c_str(), aPath, sizeof(aPath));
  M->m_LastSave = time_get(); m_SaveName = M->m_Name;
  try {
   m_SaveJob = std::make_shared<CNullMlSaveJob>(std::move(C), std::string(aPath));
   m_SaveJob->m_Trace = m_Performance; m_SaveJob->m_TraceCount = m_PerformanceCount;
   m_SaveJob->m_Report = LearningReport(*M);
   Engine()->AddJob(m_SaveJob);
  }
  catch(...) { M->m_SaveOk = false; m_SaveName.clear(); m_SaveJob.reset(); }
  break;
 }
}
void CNullMl::OnShutdown() { Autosave(true); }
void CNullMl::TaskEdited(int Id) { if(Previewing(Id)) StopPreview(); if(Environment(Id) && m_vEnvironments[Id]->m_Model) InvalidateEvaluation(*m_vEnvironments[Id]->m_Model); }
